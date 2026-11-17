param(
    [string]$Executable = 'bin/Debug64/SystemInformer.exe',
    [string]$Helper = 'build/obj/process-grouping/verify_live.exe',
    [string[]]$Languages = @(
        'ja','en','zh-CN','zh-TW','zh-HK','hi','es','fr','de','pt-BR','pt-PT',
        'ru','ar','id','ko','vi','tr','it','pl','cs','ms','ro'
    ),
    [switch]$KeepFixture,
    [switch]$Regression
)

$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) -Parent
$nativeOrder = @('ja','en','zh-CN','zh-TW','zh-HK','hi','es','fr','de','pt-BR','pt-PT','ru','ar','id','ko','vi','tr','it','pl','cs','ms','ro')
$source = (Resolve-Path -LiteralPath (Join-Path $root $Executable)).Path
$helperPath = (Resolve-Path -LiteralPath (Join-Path $root $Helper)).Path
$objRoot = Join-Path $root 'build/obj/localization'
[IO.Directory]::CreateDirectory($objRoot) | Out-Null
$fixture = Join-Path $objRoot ('live-' + [guid]::NewGuid().ToString('N'))
$pluginDirectory = Join-Path $fixture 'plugins'
[IO.Directory]::CreateDirectory($pluginDirectory) | Out-Null
$exe = Join-Path $fixture (Split-Path $source -Leaf)
$settings = "$exe.settings.xml"
$installLanguage = Join-Path $fixture 'language.txt'
Copy-Item -LiteralPath $source -Destination $exe
$plugins = @('AgentTools','DotNetTools','ExtendedNotifications','ExtendedServices','ExtendedTools',
    'HardwareDevices','NetworkTools','OnlineChecks','ToolStatus','Updater','UserNotes','WindowExplorer')
foreach ($plugin in $plugins) {
    Copy-Item -LiteralPath (Join-Path (Split-Path $source -Parent) "plugins/$plugin.dll") -Destination $pluginDirectory
}
@{ Path=$fixture; Executable=$exe; Settings=$settings } | ConvertTo-Json |
    Set-Content -LiteralPath (Join-Path $objRoot 'live-fixture.json') -Encoding utf8NoBOM

function Write-Profile([string]$Override, [string]$Installation = '') {
    if ($Override -and $Override -notin $nativeOrder) { throw 'Unsupported user locale' }
    if ($Installation -and $Installation -notin $nativeOrder) { throw 'Unsupported installation locale' }
    @"
<settings>
  <setting name="Language">$Override</setting>
  <setting name="AllowOnlyOneInstance">0</setting>
  <setting name="GroupProcesses">1</setting>
  <setting name="EnablePlugins">1</setting>
  <setting name="EnableDefaultSafePlugins">1</setting>
  <setting name="DisabledPlugins"></setting>
  <setting name="KsiEnable">0</setting>
  <setting name="IconMask">0</setting>
</settings>
"@ | Set-Content -LiteralPath $settings -Encoding utf8NoBOM
    if ($Installation) {
        [IO.File]::WriteAllText($installLanguage, $Installation + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
    } elseif (Test-Path -LiteralPath $installLanguage) {
        Remove-Item -LiteralPath $installLanguage
    }
}

function Invoke-Fixture([string]$Mode) {
    & $helperPath --launch-hidden $exe $settings $Mode
    if ($LASTEXITCODE -ne 0) { throw "Native fixture verification failed: $Mode ($LASTEXITCODE)" }
}

function Check-Language([string]$Locale, [string]$Override, [string]$Installation = '') {
    Write-Profile $Override $Installation
    $catalog = Get-Content -LiteralPath (Join-Path $root "localization/locales/$Locale.json") -Raw | ConvertFrom-Json -AsHashtable
    $selection = if ($Override) { [array]::IndexOf($nativeOrder, $Override) + 1 } else { 0 }
    $captions = @($Locale, $catalog.messages['RAM (WS)'], $catalog.messages['Commit'],
        $catalog.messages['Private RAM'], $catalog.messages['Options'], [string]$selection)
    if (@($captions | Where-Object { $_ -match '[|\r\n]' }).Count) { throw 'Invalid expected caption encoding' }
    Invoke-Fixture ('--language:' + ($captions -join '|'))
}

$passed = $false
try {
    foreach ($locale in $Languages) {
        if ($locale -notin $nativeOrder) { throw "Unsupported test locale: $locale" }
        Check-Language $locale $locale
    }
    # These deliberately differ from the usual Windows locale and each other.
    Check-Language 'fr' '' 'fr'
    Check-Language 'en' 'en' 'fr'
    # Exercise the actual selector, then restart without replacing its saved file.
    Invoke-Fixture '--language-set:1'
    [xml]$saved = Get-Content -LiteralPath $settings -Raw
    if ($saved.SelectSingleNode('/settings/setting[@name="Language"]').InnerText -ne 'ja') {
        throw 'Language selection was not saved as ja'
    }
    $japanese = Get-Content -LiteralPath (Join-Path $root 'localization/locales/ja.json') -Raw | ConvertFrom-Json -AsHashtable
    Invoke-Fixture ('--language:' + (@('ja', $japanese.messages['RAM (WS)'], $japanese.messages['Commit'],
        $japanese.messages['Private RAM'], $japanese.messages['Options'], '1') -join '|'))
    if ($Regression) {
        Write-Profile 'en'
        Invoke-Fixture '--columns-set'
        Invoke-Fixture '--columns-check'
        Invoke-Fixture '--memory'
        Invoke-Fixture '--tabs'
        Invoke-Fixture '--migrate-seed'
        [xml]$profile = Get-Content -LiteralPath $settings -Raw
        $profile.SelectSingleNode('/settings/setting[@name="ProcessTreeListRamColumnVersion"]').InnerText = '0'
        $profile.Save($settings)
        Invoke-Fixture '--migrate-check'
        Invoke-Fixture '--migrate-hide'
        Invoke-Fixture '--migrate-hidden-check'
    }
    $passed = $true
    Write-Output "PASS: $($Languages.Count) rendered locales; installation default and user override"
} finally {
    # Only terminate the exact unique executable copied for this test.
    foreach ($process in @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe })) {
        $process.Kill()
        $process.WaitForExit(5000) | Out-Null
    }
    if ($passed -and -not $KeepFixture) {
        $resolved = (Resolve-Path -LiteralPath $fixture).Path
        $expectedParent = (Resolve-Path -LiteralPath $objRoot).Path
        if ((Split-Path $resolved -Parent) -ne $expectedParent -or
            (Split-Path $resolved -Leaf) -notmatch '^live-[0-9a-f]{32}$' -or
            ((Get-Item -LiteralPath $resolved -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Refusing unexpected fixture cleanup target'
        }
        Remove-Item -LiteralPath $resolved -Recurse -Force
    } elseif (-not $passed) {
        Write-Output "Preserved failing task fixture: $fixture"
    }
}
