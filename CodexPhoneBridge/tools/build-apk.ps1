$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..\android')

$jdk = Get-ChildItem 'C:\Program Files\Microsoft' -Directory -ErrorAction SilentlyContinue |
    Where-Object Name -like 'jdk-17*' | Select-Object -First 1
if (-not $jdk) {
    throw 'Microsoft OpenJDK 17 was not found. Install Microsoft.OpenJDK.17 first.'
}

$env:JAVA_HOME = $jdk.FullName
$env:ANDROID_HOME = Join-Path $env:LOCALAPPDATA 'Android\Sdk'
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:Path = "$env:JAVA_HOME\bin;$env:ANDROID_HOME\platform-tools;$env:Path"

& .\gradlew.bat assembleDebug
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$apk = Join-Path $PWD 'app\build\outputs\apk\debug\app-debug.apk'
Write-Host "APK ready: $apk" -ForegroundColor Green
