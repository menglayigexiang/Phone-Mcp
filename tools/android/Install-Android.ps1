[CmdletBinding(SupportsShouldProcess)]
param(
    [string]$ApkPath,
    [string]$Serial,
    [string]$AdbPath,
    [switch]$Reinstall,
    [ValidateRange(10, 600)]
    [int]$ConfirmationTimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
$package = 'com.phonemcp.app'

if (-not $ApkPath) {
    $ApkPath = Join-Path $PSScriptRoot '../../build/PhoneMcp.apk'
    if (-not (Test-Path -LiteralPath $ApkPath -PathType Leaf)) {
        throw 'build/PhoneMcp.apk not found. Build Android first or pass -ApkPath.'
    }
}
$apk = Get-Item -LiteralPath $ApkPath
if ($apk.PSIsContainer -or $apk.Extension -ne '.apk') { throw 'Pass the path to an APK file.' }

if (-not $AdbPath) {
    $sdkRoots = @($env:ANDROID_HOME, $env:ANDROID_SDK_ROOT, 'D:\Android\Sdk', "$env:LOCALAPPDATA\Android\Sdk")
    foreach ($root in ($sdkRoots | Where-Object { $_ })) {
        $candidate = Join-Path $root 'platform-tools/adb.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $AdbPath = $candidate
            break
        }
    }
    if (-not $AdbPath) { $AdbPath = (Get-Command adb -CommandType Application).Source }
}
$adb = (Resolve-Path -LiteralPath $AdbPath).Path
$sdk = Split-Path (Split-Path $adb)
$buildTools = Join-Path $sdk 'build-tools'
$aapt = Get-ChildItem -LiteralPath $buildTools -Filter aapt.exe -File -Recurse -ErrorAction SilentlyContinue |
    Select-Object -First 1
if (-not $aapt) { throw 'Android SDK build-tools (aapt.exe) are required to verify the APK package.' }
$badging = & $aapt.FullName dump badging $apk.FullName
if ($LASTEXITCODE -ne 0 -or -not ($badging -match "^package: name='com\.phonemcp\.app'")) {
    throw 'The APK is not a valid Phone MCP package.'
}

if (-not $Serial) {
    $devices = & $adb devices
    if ($LASTEXITCODE -ne 0) { throw 'Could not list ADB devices.' }
    $connected = @($devices | ForEach-Object { if ($_ -match '^(\S+)\s+device\s*$') { $Matches[1] } })
    if ($connected.Count -ne 1) { throw 'Connect and authorize one ADB device, or pass -Serial.' }
    $Serial = $connected[0]
}

function Invoke-DeviceAdb {
    param([string[]]$Arguments)
    $ErrorActionPreference = 'Continue'
    $lines = & $adb -s $Serial @Arguments 2>&1
    [pscustomobject]@{ Code = $LASTEXITCODE; Text = ($lines -join [Environment]::NewLine) }
}

$state = Invoke-DeviceAdb @('get-state')
if ($state.Code -ne 0 -or $state.Text.Trim() -ne 'device') { throw "ADB device unavailable: $Serial" }
$installed = Invoke-DeviceAdb @('shell', 'pm', 'path', $package)
$oldPath = $null
if ($installed.Code -eq 0 -and $installed.Text -match '(?m)^package:.*') {
    $oldPath = $installed.Text.Trim()
}

$action = "Install $($apk.Name)"
if ($Reinstall -and $oldPath) { $action = "Uninstall $package and erase its app data, then $action" }
if (-not $PSCmdlet.ShouldProcess($Serial, $action)) { return }

if ($Reinstall -and $oldPath) {
    $removed = Invoke-DeviceAdb @('uninstall', $package)
    if ($removed.Code -ne 0 -or $removed.Text -notmatch '(?m)^Success\s*$') {
        throw "Uninstall failed: $($removed.Text)"
    }
    $oldPath = $null
}

$install = Invoke-DeviceAdb @('install', '-r', $apk.FullName)
if ($install.Code -ne 0 -or $install.Text -notmatch '(?m)^Success\s*$') {
    if ($install.Text -match 'INSTALL_FAILED_UPDATE_INCOMPATIBLE') {
        throw 'APK signature differs from the installed app. Use a matching APK, or use -Reinstall to erase the app and its data.'
    }
    if ($install.Text -notmatch 'INSTALL_FAILED_USER_RESTRICTED') { throw "Install failed: $($install.Text)" }

    $remote = "/sdcard/Download/PhoneMcp-$([guid]::NewGuid().ToString('N').Substring(0, 8)).apk"
    $copied = Invoke-DeviceAdb @('push', $apk.FullName, $remote)
    if ($copied.Code -ne 0) { throw "APK copy failed: $($copied.Text)" }
    $opened = Invoke-DeviceAdb @('shell', 'am', 'start', '-a', 'android.intent.action.VIEW',
        '-d', "file://$remote", '-t', 'application/vnd.android.package-archive')
    if ($opened.Code -ne 0 -or $opened.Text -match '(?m)^Error') {
        throw "Could not open the installer. Open $remote on the phone."
    }
    Write-Host "Confirm installation on the phone. Waiting up to $ConfirmationTimeoutSeconds seconds."
    $deadline = [DateTime]::UtcNow.AddSeconds($ConfirmationTimeoutSeconds)
    do {
        Start-Sleep -Seconds 2
        $current = Invoke-DeviceAdb @('shell', 'pm', 'path', $package)
        if ($current.Code -eq 0 -and $current.Text -match '(?m)^package:' -and $current.Text.Trim() -ne $oldPath) {
            Write-Host "Installed $package on $Serial."
            return
        }
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "Installation was not confirmed. The APK is on the phone at $remote."
}

$current = Invoke-DeviceAdb @('shell', 'pm', 'path', $package)
if ($current.Code -ne 0 -or $current.Text -notmatch '(?m)^package:') { throw 'Could not verify the installed package.' }
Write-Host "Installed $package on $Serial."
