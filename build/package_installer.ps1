param(
    [ValidateSet('Prepare', 'Export')]
    [string]$Mode = 'Prepare',
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [ValidateSet('64')]
    [string]$Architecture = '64',
    [string]$InstallerPath,
    [string]$InstallerObjectDirectory
)

$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Split-Path $PSScriptRoot -Parent))

function Get-GitValue([string[]]$Arguments) {
    $value = & git -C $projectRoot @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Git failed: $($Arguments -join ' ')" }
    return ($value | Out-String).Trim()
}

function Assert-ProjectPath([string]$Path) {
    $absolute = [IO.Path]::GetFullPath($Path)
    if (-not $absolute.StartsWith($projectRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Packaging paths must remain inside the project: $absolute"
    }
    # Packaging must not follow a junction into another directory when cleaning
    # a previous staging directory or writing a completed artifact.
    $ancestor = $absolute
    while ($ancestor.Length -gt $projectRoot.Length) {
        if (Test-Path -LiteralPath $ancestor) {
            $item = Get-Item -LiteralPath $ancestor -Force
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "Packaging paths cannot contain reparse points: $ancestor"
            }
        }
        $ancestor = Split-Path $ancestor -Parent
    }
    return $absolute
}

function Get-Sha256([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Write-Utf8([string]$Path, [string]$Text) {
    [IO.File]::WriteAllText($Path, $Text, [Text.UTF8Encoding]::new($false))
}

function Copy-Verified([string]$Source, [string]$Destination) {
    $Destination = Assert-ProjectPath $Destination
    if (-not (Test-Path -LiteralPath $Source -PathType Leaf)) { throw "Required file missing: $Source" }
    [IO.Directory]::CreateDirectory((Split-Path $Destination -Parent)) | Out-Null
    Copy-Item -LiteralPath $Source -Destination $Destination -Force
    if ((Get-Sha256 $Source) -ne (Get-Sha256 $Destination)) { throw "Copy verification failed: $Destination" }
}

function Remove-OwnedDirectory([string]$Directory) {
    $Directory = Assert-ProjectPath $Directory
    if (-not (Test-Path -LiteralPath $Directory)) { return }
    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($Directory)
    while ($pending.Count) {
        foreach ($child in Get-ChildItem -LiteralPath $pending.Pop() -Force) {
            if ($child.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Refusing to clean a staging tree containing a reparse point: $($child.FullName)" }
            if ($child.PSIsContainer) { $pending.Push($child.FullName) }
        }
    }
    Remove-Item -LiteralPath $Directory -Recurse -Force
}

function Get-RelativeFiles([string]$Directory) {
    $paths = @(Get-ChildItem -LiteralPath $Directory -File -Recurse -Force | ForEach-Object {
        $_.FullName.Substring($Directory.Length + 1).Replace('\', '/')
    })
    [Array]::Sort($paths, [StringComparer]::Ordinal)
    return $paths
}

function Assert-SameFiles([string]$Directory, [string[]]$Expected) {
    $actual = @(Get-RelativeFiles $Directory)
    if (@(Compare-Object -ReferenceObject $Expected -DifferenceObject $actual).Count) {
        throw "Unexpected or missing files in $Directory"
    }
    if (@($actual | Where-Object { [IO.Path]::GetFileName($_) -ieq 'language.txt' }).Count) {
        throw 'The installer payload must not ship a language.txt default.'
    }
}

$branch = Get-GitValue @('branch', '--show-current')
$commit = Get-GitValue @('rev-parse', '--short=9', 'HEAD')
$fullCommit = Get-GitValue @('rev-parse', 'HEAD')
if (-not $branch -or $commit -notmatch '^[0-9a-f]{9,}$') { throw 'A named Git branch and a short commit hash are required.' }
$branchPart = (($branch -replace '^codex/', '') -replace '[\\/:*?"<>|]', '-')
$available = 28 - "sysinf--setup-$commit.exe".Length
if ($available -lt 1 -or -not $branchPart) { throw 'Cannot preserve the branch, commit, and setup variant within 28 characters.' }
$branchPart = $branchPart.Substring(0, [Math]::Min($available, $branchPart.Length))
$installerName = "sysinf-$branchPart-setup-$commit.exe"
if ($installerName.Length -gt 28) { throw "Installer filename exceeds 28 characters: $installerName" }

$buildDirectory = Join-Path $projectRoot "bin/$Configuration$Architecture"
$payload = Assert-ProjectPath (Join-Path $projectRoot "bin/distribution/installer-payload-$commit")
$output = Assert-ProjectPath (Join-Path $projectRoot 'build/output')
$archive = Assert-ProjectPath (Join-Path $output 'systeminformer-build-bin.7z')
$base64Path = Assert-ProjectPath (Join-Path $output 'systeminformer-build-bin.b64')
$recordPath = Assert-ProjectPath (Join-Path $output "installer-payload-$commit.json")
$plugins = @(
    'AgentTools', 'DotNetTools', 'ExtendedNotifications', 'ExtendedServices',
    'ExtendedTools', 'HardwareDevices', 'NetworkTools', 'OnlineChecks',
    'ToolStatus', 'Updater', 'UserNotes', 'WindowExplorer'
)

if ($Mode -eq 'Prepare') {
    $inspector = (Get-Command dumpbin.exe -ErrorAction Stop).Source
    $mainExecutable = Join-Path $buildDirectory 'SystemInformer.exe'
    if (-not (Test-Path -LiteralPath $mainExecutable -PathType Leaf)) {
        throw 'Build the generic SystemInformer.exe and rebuild its plugins before preparing an installer. Renaming another executable is not supported.'
    }
    $exports = (& $inspector /nologo /exports $mainExecutable | Out-String)
    if ($LASTEXITCODE -ne 0) { throw 'Cannot inspect SystemInformer.exe exports.' }
    if ($exports -notmatch '(?im)^\s*Section contains the following exports for SystemInformer\.exe\s*$') {
        throw 'SystemInformer.exe was linked with another export/import name. Rebuild it with TargetName=SystemInformer instead of renaming it.'
    }
    foreach ($symbol in @('PhTranslate', 'PhSetUILanguage', 'PhGetUILanguage', 'PhGetInstallUILanguage')) {
        if ($exports -notmatch "(?m)\b$([regex]::Escape($symbol))\b") { throw "The application is missing the current localization ABI: $symbol" }
    }
    $abiInputs = @('phlib/include/localization.h', 'phlib/include/guisup.h') | ForEach-Object {
        Get-Item -LiteralPath (Join-Path $projectRoot $_)
    }
    $abiTime = ($abiInputs | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1).LastWriteTimeUtc
    if ((Get-Item -LiteralPath $mainExecutable).LastWriteTimeUtc -lt $abiTime) { throw 'Rebuild SystemInformer.exe after the localization ABI changes.' }

    $files = @([pscustomobject]@{ Source = $mainExecutable; Path = 'SystemInformer.exe' })
    foreach ($plugin in $plugins) {
        $pluginPath = Join-Path $buildDirectory "plugins/$plugin.dll"
        if (-not (Test-Path -LiteralPath $pluginPath -PathType Leaf)) { throw "Required default plugin missing: $plugin.dll" }
        $imports = (& $inspector /nologo /imports $pluginPath | Out-String)
        if ($LASTEXITCODE -ne 0 -or $imports -notmatch '(?im)^\s*SystemInformer\.exe\s*$' -or
            $imports -match '(?im)^\s*sysinf-[^\r\n]+\.exe\s*$') {
            throw "$plugin.dll must be rebuilt against the generic SystemInformer.exe."
        }
        if ((Get-Item -LiteralPath $pluginPath).LastWriteTimeUtc -lt $abiTime) { throw "Rebuild $plugin.dll after the localization ABI changes." }
        $files += [pscustomobject]@{ Source = $pluginPath; Path = "plugins/$plugin.dll" }
    }

    # The installed application uses PE Viewer by default for binary inspection.
    # Require a completed matching build rather than producing a broken shortcut.
    $viewer = Join-Path $buildDirectory 'peview.exe'
    if (-not (Test-Path -LiteralPath $viewer -PathType Leaf)) { throw 'Build the default PE Viewer into the same native output directory before packaging.' }
    $files += [pscustomobject]@{ Source = $viewer; Path = 'peview.exe' }
    foreach ($license in @('LICENSE.txt', 'COPYRIGHT.txt')) {
        $files += [pscustomobject]@{ Source = (Join-Path $projectRoot $license); Path = $license }
    }
    $resources = [ordered]@{
        'systeminformer.png' = 'icon.png'; 'capslist.txt' = 'CapsList.txt';
        'etwguids.txt' = 'EtwGuids.txt'; 'pooltag.txt' = 'PoolTag.txt';
        'settings.schema.json' = 'settings.schema.json'
    }
    foreach ($resource in $resources.GetEnumerator()) {
        $files += [pscustomobject]@{ Source = (Join-Path $projectRoot "SystemInformer/resources/$($resource.Key)"); Path = "Resources/$($resource.Value)" }
    }
    foreach ($companion in @('dbgcore.dll', 'dbghelp.dll', 'symsrv.dll', 'ksi.dll')) {
        $source = Join-Path $buildDirectory $companion
        if (Test-Path -LiteralPath $source -PathType Leaf) { $files += [pscustomobject]@{ Source = $source; Path = $companion } }
    }
    foreach ($file in $files) {
        if (-not (Test-Path -LiteralPath $file.Source -PathType Leaf)) { throw "Required payload file missing: $($file.Source)" }
    }

    $sevenZipCandidates = @(
        (Join-Path $env:ProgramFiles '7-Zip/7z.exe'),
        (Join-Path ${env:ProgramFiles(x86)} '7-Zip/7z.exe')
    )
    $sevenZip = $sevenZipCandidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (-not $sevenZip) { $sevenZip = (Get-Command 7z.exe -ErrorAction Stop).Source }
    if ($sevenZip -match '(?i)[\\/]WindowsApps[\\/]') { throw 'An installed 7-Zip CLI is required; Windows Store execution aliases are not used.' }

    # Only this resolved, task-owned staging directory is replaced.
    Remove-OwnedDirectory $payload
    [IO.Directory]::CreateDirectory($payload) | Out-Null
    [IO.Directory]::CreateDirectory($output) | Out-Null
    foreach ($file in $files) { Copy-Verified $file.Source (Join-Path $payload $file.Path) }
    $dirty = Get-GitValue @('status', '--porcelain', '--untracked-files=normal')
    $buildInfo = @"
System Informer installer payload
Configuration: $Configuration x64
Branch: $branch
Commit: $fullCommit
Installer: $installerName
Application: SystemInformer.exe (linked name retained)
Plugins: all 12 default plugins, linked against SystemInformer.exe
Languages: catalogs embedded in application and installer; setup writes language.txt after installation.
Driver: no kernel driver is included by this packaging script.
Corresponding source: the working repository three directories above this bundle.
Source state: $(if ($dirty) { 'contains local changes; use the accompanying working repository' } else { 'clean at the commit above' })
"@
    Write-Utf8 (Join-Path $payload 'BUILD-INFO.txt') ($buildInfo + "`n")
    $manifest = [ordered]@{
        Commit = $fullCommit; Branch = $branch; Configuration = $Configuration; Architecture = 'x64';
        Installer = $installerName; DefaultPlugins = $plugins; SourceState = $dirty;
        Files = @((Get-RelativeFiles $payload) | ForEach-Object {
            $path = Join-Path $payload $_
            [ordered]@{ Path = $_; Length = (Get-Item -LiteralPath $path).Length; SHA256 = (Get-Sha256 $path) }
        })
    }
    Write-Utf8 (Join-Path $payload 'PAYLOAD-MANIFEST.json') ($manifest | ConvertTo-Json -Depth 5)
    $expected = @($files.Path) + @('BUILD-INFO.txt', 'PAYLOAD-MANIFEST.json')
    Assert-SameFiles $payload $expected
    $listPath = Assert-ProjectPath (Join-Path $output "installer-inputs-$commit.txt")
    Write-Utf8 $listPath ((Get-RelativeFiles $payload) -join "`n")
    $temporaryArchive = Assert-ProjectPath (Join-Path $output "installer-payload-$commit.pending.7z")
    if (Test-Path -LiteralPath $temporaryArchive) { Remove-Item -LiteralPath $temporaryArchive -Force }
    $verifyDirectory = Assert-ProjectPath (Join-Path $output "installer-verify-$commit")
    Remove-OwnedDirectory $verifyDirectory
    $archiveLog = Assert-ProjectPath (Join-Path $output "installer-archive-$commit.log")
    try {
        Push-Location -LiteralPath $payload
        try {
            & $sevenZip a -t7z -mx=7 -m0=lzma2 -mmt=1 -mtc=off -mta=off -mtm=off -scsUTF-8 -sccUTF-8 -sse $temporaryArchive "@$listPath" *> $archiveLog
            if ($LASTEXITCODE -ne 0) { throw "7-Zip archive creation failed; inspect $archiveLog" }
        } finally { Pop-Location }
        & $sevenZip t $temporaryArchive *> $archiveLog
        if ($LASTEXITCODE -ne 0) { throw "7-Zip integrity verification failed; inspect $archiveLog" }
        & $sevenZip x -y $temporaryArchive "-o$verifyDirectory" *> $archiveLog
        if ($LASTEXITCODE -ne 0) { throw "7-Zip extraction verification failed; inspect $archiveLog" }
        Assert-SameFiles $verifyDirectory $expected
        foreach ($path in $expected) {
            if ((Get-Sha256 (Join-Path $payload $path)) -ne (Get-Sha256 (Join-Path $verifyDirectory $path))) {
                throw "Archive content verification failed: $path"
            }
        }
        Move-Item -LiteralPath $temporaryArchive -Destination $archive -Force
        [IO.File]::WriteAllText($base64Path, [Convert]::ToBase64String([IO.File]::ReadAllBytes($archive)), [Text.Encoding]::ASCII)
        $decoded = [Convert]::FromBase64String([IO.File]::ReadAllText($base64Path, [Text.Encoding]::ASCII))
        $sha = [Security.Cryptography.SHA256]::Create()
        try { $decodedHash = ([BitConverter]::ToString($sha.ComputeHash($decoded))).Replace('-', '').ToLowerInvariant() } finally { $sha.Dispose() }
        if ($decodedHash -ne (Get-Sha256 $archive)) { throw 'Base64 payload verification failed.' }
        $record = [ordered]@{
            Commit = $fullCommit; Branch = $branch; Configuration = $Configuration; Architecture = 'x64'; Installer = $installerName;
            PayloadManifestSHA256 = (Get-Sha256 (Join-Path $payload 'PAYLOAD-MANIFEST.json'));
            ArchiveSHA256 = (Get-Sha256 $archive); Base64SHA256 = (Get-Sha256 $base64Path);
            Files = $expected
        }
        Write-Utf8 $recordPath ($record | ConvertTo-Json -Depth 4)
    } finally {
        Remove-OwnedDirectory $verifyDirectory
        if (Test-Path -LiteralPath $temporaryArchive) { Remove-Item -LiteralPath $temporaryArchive -Force }
    }
    Write-Output "Prepared $($expected.Count) verified payload files: $payload"
    Write-Output "Embedded payload input: $base64Path"
    Write-Output "Build CustomSetupTool with PH_BUILD_API and PH_SETUP_FULL_INSTALL; final filename: $installerName"
    return
}

$record = Get-Content -LiteralPath $recordPath -Raw | ConvertFrom-Json
if ($record.Commit -ne $fullCommit -or $record.Branch -ne $branch -or $record.Configuration -ne $Configuration -or $record.Installer -ne $installerName) {
    throw 'Prepared payload does not match the current branch, commit, or configuration. Run Prepare again.'
}
if ((Get-Sha256 $archive) -ne $record.ArchiveSHA256 -or (Get-Sha256 $base64Path) -ne $record.Base64SHA256 -or
    (Get-Sha256 (Join-Path $payload 'PAYLOAD-MANIFEST.json')) -ne $record.PayloadManifestSHA256) { throw 'Prepared payload changed after verification.' }
Assert-SameFiles $payload @($record.Files)
$manifest = Get-Content -LiteralPath (Join-Path $payload 'PAYLOAD-MANIFEST.json') -Raw | ConvertFrom-Json
foreach ($file in $manifest.Files) {
    if ((Get-Sha256 (Join-Path $payload $file.Path)) -ne $file.SHA256) { throw "Staged payload changed: $($file.Path)" }
}
if (-not $InstallerPath) { $InstallerPath = Join-Path $projectRoot "tools/CustomSetupTool/bin/$Configuration$Architecture/CustomSetupTool.exe" }
if (-not $InstallerObjectDirectory) { $InstallerObjectDirectory = Join-Path $projectRoot "tools/CustomSetupTool/obj/$Configuration$Architecture" }
$InstallerPath = Assert-ProjectPath $InstallerPath
$InstallerObjectDirectory = Assert-ProjectPath $InstallerObjectDirectory
if (-not (Test-Path -LiteralPath $InstallerPath -PathType Leaf)) { throw 'The completed native installer executable is missing.' }
foreach ($tool in @('CL', 'RC')) {
    $commandLogs = @(Get-ChildItem -LiteralPath $InstallerObjectDirectory -Filter "$tool.command.1.tlog" -File -Recurse)
    if ($commandLogs.Count -ne 1) { throw "Cannot uniquely verify $tool build flags under $InstallerObjectDirectory" }
    $commands = @(Get-Content -LiteralPath $commandLogs[0].FullName | Where-Object {
        $_ -and -not $_.StartsWith('^') -and
        ($tool -ne 'RC' -or $_ -match '(?i)(?:[\\/]|\b)(?:resource|version)\.rc(?:"|\s|$)')
    })
    if (-not $commands.Count) { throw "$tool compiler command log is empty." }
    foreach ($command in $commands) {
        if ($command -notmatch '(?i)/D\s*"?PH_BUILD_API(?:=1)?(?:"|\s|$)') { throw "$tool must be built with PH_BUILD_API." }
        if ($command -notmatch '(?i)/D\s*"?PH_SETUP_FULL_INSTALL(?:=1)?(?:"|\s|$)') { throw "$tool must be built with PH_SETUP_FULL_INSTALL." }
    }
}

# Load the completed PE strictly as data. This never executes installer code,
# starts a process, changes the registry, or requests elevation.
if (-not ('InstallerPayloadResource' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class InstallerPayloadResource {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] private static extern IntPtr LoadLibraryEx(string path, IntPtr file, uint flags);
    [DllImport("kernel32.dll", SetLastError = true)] private static extern IntPtr FindResource(IntPtr module, IntPtr name, IntPtr type);
    [DllImport("kernel32.dll", SetLastError = true)] private static extern uint SizeofResource(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", SetLastError = true)] private static extern IntPtr LoadResource(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll")] private static extern IntPtr LockResource(IntPtr resource);
    [DllImport("kernel32.dll")] private static extern bool FreeLibrary(IntPtr module);
    public static byte[] Read(string path) {
        IntPtr module = LoadLibraryEx(path, IntPtr.Zero, 2);
        if (module == IntPtr.Zero) throw new InvalidOperationException("Cannot load completed installer as data.");
        try {
            IntPtr resource = FindResource(module, new IntPtr(102), new IntPtr(10));
            if (resource == IntPtr.Zero) throw new InvalidOperationException("Installer has no embedded PH_BUILD_API payload.");
            uint size = SizeofResource(module, resource);
            if (size == 0 || size > int.MaxValue) throw new InvalidOperationException("Invalid installer payload size.");
            IntPtr address = LockResource(LoadResource(module, resource));
            if (address == IntPtr.Zero) throw new InvalidOperationException("Cannot read embedded installer payload.");
            byte[] data = new byte[(int)size]; Marshal.Copy(address, data, 0, data.Length); return data;
        } finally { FreeLibrary(module); }
    }
}
'@
}
$embedded = [InstallerPayloadResource]::Read($InstallerPath)
$sha = [Security.Cryptography.SHA256]::Create()
try { $embeddedHash = ([BitConverter]::ToString($sha.ComputeHash($embedded))).Replace('-', '').ToLowerInvariant() } finally { $sha.Dispose() }
if ($embeddedHash -ne $record.Base64SHA256) { throw 'The completed installer does not embed the prepared payload. Rebuild it before Export.' }
$distribution = Assert-ProjectPath (Join-Path $projectRoot "bin/distribution/installer-$commit")
[IO.Directory]::CreateDirectory($distribution) | Out-Null
Copy-Verified $InstallerPath (Join-Path $distribution $installerName)
foreach ($file in @('LICENSE.txt', 'COPYRIGHT.txt', 'BUILD-INFO.txt', 'PAYLOAD-MANIFEST.json')) {
    Copy-Verified (Join-Path $payload $file) (Join-Path $distribution $file)
}
Copy-Verified $recordPath (Join-Path $distribution 'INSTALLER-PAYLOAD.json')
Write-Output (Join-Path $distribution $installerName)
