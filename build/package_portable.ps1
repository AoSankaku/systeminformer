param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [ValidateSet('64', '32', 'ARM64')]
    [string]$Architecture = '64'
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$branch = (& git -C $projectRoot branch --show-current).Trim()
$commit = (& git -C $projectRoot rev-parse --short HEAD).Trim()
if (-not $branch -or -not $commit) { throw 'A named Git branch and commit are required.' }
$branchShort = (($branch -replace '^codex/', '') -split '-')[0] -replace '[\\/:*?"<>|]', '-'
$name = "sysinf-$branchShort-$commit.exe"
if ($name.Length -gt 28) { throw "Executable filename exceeds 28 characters: $name" }

$buildDirectory = Join-Path $projectRoot "bin/$Configuration$Architecture"
$executable = Join-Path $buildDirectory $name
if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
    throw "Build the executable with TargetName=$($name -replace '\.exe$', '') before packaging. Renaming after linking can break plugin imports."
}

# PhLoadPlugins loads this default set, even when no plugin directory is present.
# Validate the whole set before creating a deliverable rather than suppress errors.
$plugins = @(
    'AgentTools', 'DotNetTools', 'ExtendedNotifications', 'ExtendedServices',
    'ExtendedTools', 'HardwareDevices', 'NetworkTools', 'OnlineChecks',
    'ToolStatus', 'Updater', 'UserNotes', 'WindowExplorer'
)
$importInspector = (Get-Command dumpbin.exe -ErrorAction Stop).Source
foreach ($plugin in $plugins) {
    $pluginPath = Join-Path $buildDirectory "plugins/$plugin.dll"
    if (-not (Test-Path -LiteralPath $pluginPath -PathType Leaf)) {
        throw "Required plugin missing: $plugin.dll"
    }
    $imports = (& $importInspector /nologo /imports $pluginPath | Out-String)
    if ($LASTEXITCODE -ne 0 -or $imports -notmatch "(?im)^\s*$([regex]::Escape($name))\s*$") {
        throw "$plugin.dll must be linked against $name before packaging."
    }
}

$bundle = Join-Path $projectRoot "bin/distribution/$($name -replace '\.exe$', '')"
$bundlePlugins = Join-Path $bundle 'plugins'
[System.IO.Directory]::CreateDirectory($bundlePlugins) | Out-Null
$files = @(@{ Source = $executable; Destination = (Join-Path $bundle $name) })
$files += @{ Source = (Join-Path $buildDirectory 'peview.exe'); Destination = (Join-Path $bundle 'peview.exe') }
foreach ($plugin in $plugins) {
    $files += @{ Source = (Join-Path $buildDirectory "plugins/$plugin.dll"); Destination = (Join-Path $bundlePlugins "$plugin.dll") }
}
foreach ($license in @('LICENSE.txt', 'COPYRIGHT.txt')) {
    $files += @{ Source = (Join-Path $projectRoot $license); Destination = (Join-Path $bundle $license) }
}
foreach ($file in $files) {
    Copy-Item -LiteralPath $file.Source -Destination $file.Destination
    if ((Get-FileHash -LiteralPath $file.Source).Hash -ne (Get-FileHash -LiteralPath $file.Destination).Hash) {
        throw "Copy verification failed: $($file.Destination)"
    }
}

@"
System Informer - application process groups
Build: $Configuration $Architecture, branch $branch, commit $commit
Executable: $name
Includes all 12 default plugins. The optional kernel driver is not included.
Corresponding source: repository root, three directories above this bundle.

Application, plugin and PEview resources include 22 interface languages.
Choose Options > General > Language and restart to change the interface.
The default follows language.txt from an installation, or the Windows display
language when no installation language has been recorded.

Only same-executable children are grouped; Code and Zoom launched by Explorer
remain independent applications. Group rows keep their combined usage and sorting
value when expanded, so expanding/collapsing a group does not make it jump.
Disable View > Processes > Group processes by application for the previous view.
Also disable Sort child processes to use a completely flat sorted list.

同じ実行ファイルの子プロセスだけをまとめ、展開・折りたたみ時とも合計使用量を保ちます。
Explorer が起動した Code や Zoom などの別アプリは、独立した行に表示します。
View > Processes > Group processes by application をオフにすると従来の表示に戻せます。
完全な個別表示にする場合は Sort child processes もオフにしてください。

本体・プラグイン・PEview の表示は22言語に対応しています。
オプション > 全般 > 言語 で選択し、再起動すると反映されます。
"@ | Set-Content -LiteralPath (Join-Path $bundle 'BUILD-INFO.txt') -Encoding utf8

Write-Output $bundle
