param(
    [string]$Compiler,
    [string]$OutputDir = "$PSScriptRoot\bin"
)

$ErrorActionPreference = "Stop"
$root = [IO.Path]::GetFullPath($PSScriptRoot)
$csc = "C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe"
$source = Join-Path $root "ModInjector.cs"
$modSource = Join-Path $root "mod_test.c"
$ipcSource = Join-Path $root "net_ipc.c"
$netSource = Join-Path $root "net_client.c"
$clientHostSource = Join-Path $root "LanClientHost.c"
$serverSource = Join-Path $root "LanServer.cs"
$menuSyncSource = Join-Path $root "menu_sync.c"
$menuSyncHeader = Join-Path $root "menu_sync.h"
$menuSyncTestSource = Join-Path $root "MenuSyncSelfTest.c"
$outputRoot = [IO.Path]::GetFullPath($OutputDir)
$modDll = Join-Path $outputRoot "OpenXG2ModTest.dll"
$injector = Join-Path $outputRoot "ModInjector.exe"
$server = Join-Path $outputRoot "OpenXG2 LAN Server.exe"
$client = Join-Path $outputRoot "OpenXG2 LAN Client.exe"
$menuSyncTest = Join-Path $outputRoot "MenuSyncSelfTest.exe"

if (-not $Compiler) {
    $command = Get-Command i686-w64-mingw32-gcc -ErrorAction SilentlyContinue
    if ($command) {
        $Compiler = $command.Source
    }
}

if (-not $Compiler -or -not (Test-Path -LiteralPath $Compiler -PathType Leaf)) {
    throw "A 32-bit MinGW C compiler was not found. Install i686-w64-mingw32-gcc or pass its full path with -Compiler."
}

foreach ($required in @($csc, $source, $modSource, $ipcSource, $netSource,
        $clientHostSource, $serverSource, $menuSyncSource, $menuSyncHeader,
        $menuSyncTestSource)) {
    if (-not $required -or -not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required build file was not found: $required"
    }
}

New-Item -ItemType Directory -Force -Path $outputRoot | Out-Null

& $Compiler `
    -std=c11 `
    -O2 `
    -Wall `
    -Wextra `
    -Werror `
    -static-libgcc `
    -o $menuSyncTest `
    $menuSyncTestSource `
    $menuSyncSource
if ($LASTEXITCODE -ne 0) {
    throw "The menu synchronization self-test build failed with exit code $LASTEXITCODE."
}

& $menuSyncTest
if ($LASTEXITCODE -ne 0) {
    throw "The menu synchronization self-test failed with exit code $LASTEXITCODE."
}

& $Compiler `
    -std=c11 `
    -O2 `
    -Wall `
    -Wextra `
    -Werror `
    -shared `
    -static-libgcc `
    -o $modDll `
    $modSource `
    $ipcSource `
    $menuSyncSource `
    -luser32 `
    -lgdi32 `
    -lws2_32
if ($LASTEXITCODE -ne 0) {
    throw "The test mod DLL build failed with exit code $LASTEXITCODE."
}

& $Compiler `
    -std=c11 `
    -O2 `
    -Wall `
    -Wextra `
    -Werror `
    -static-libgcc `
    -mwindows `
    -o $client `
    $clientHostSource `
    $netSource `
    -lws2_32 `
    -luser32
if ($LASTEXITCODE -ne 0) {
    throw "The LAN client helper build failed with exit code $LASTEXITCODE."
}

& $csc `
    /nologo `
    /target:exe `
    /platform:x86 `
    /optimize+ `
    /warn:4 `
    /reference:System.dll `
    /reference:System.Core.dll `
    "/out:$injector" `
    $source
if ($LASTEXITCODE -ne 0) {
    throw "The x86 injector build failed with exit code $LASTEXITCODE."
}

& $csc `
    /nologo `
    /target:winexe `
    /platform:anycpu `
    /optimize+ `
    /warn:4 `
    /reference:System.dll `
    /reference:System.Core.dll `
    /reference:System.Drawing.dll `
    /reference:System.Windows.Forms.dll `
    "/out:$server" `
    $serverSource
if ($LASTEXITCODE -ne 0) {
    throw "The LAN coordinator build failed with exit code $LASTEXITCODE."
}

$serverTest = Start-Process -FilePath $server -ArgumentList "--self-test" -Wait -PassThru
if ($serverTest.ExitCode -ne 0) {
    throw "The LAN coordinator self-test failed with exit code $($serverTest.ExitCode)."
}

Write-Host "Built isolated mod DLL: $modDll"
Write-Host "Built x86 injector: $injector"
Write-Host "Built LAN coordinator: $server"
Write-Host "Built LAN client helper: $client"
