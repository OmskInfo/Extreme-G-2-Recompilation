param(
    [string]$RuntimeDir = "$env:LOCALAPPDATA\OpenXG2\RtxRemixCaptureTestRuntime",
    [string]$OutputJson = ""
)

$ErrorActionPreference = 'Stop'

function Get-FullPath([string]$Path) {
    return [IO.Path]::GetFullPath($Path).TrimEnd('\')
}

function Assert-Under([string]$Parent, [string]$Candidate) {
    $parentPath = (Get-FullPath $Parent) + '\'
    $candidatePath = Get-FullPath $Candidate
    if (-not $candidatePath.StartsWith($parentPath, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to write outside the runtime root: $candidatePath"
    }
}

$runtimeRoot = Get-FullPath $RuntimeDir
$captureRoots = @(
    (Join-Path $runtimeRoot 'rtx-remix\captures'),
    (Join-Path $runtimeRoot 'captures')
)
$sceneExtensions = @('.usd', '.usda', '.usdc')
$textureExtensions = @('.dds')
$files = New-Object System.Collections.Generic.List[object]

foreach ($captureRoot in $captureRoots) {
    if (-not (Test-Path -LiteralPath $captureRoot -PathType Container)) {
        continue
    }
    foreach ($file in @(Get-ChildItem -LiteralPath $captureRoot -Recurse -File)) {
        $extension = $file.Extension.ToLowerInvariant()
        if ($extension -notin ($sceneExtensions + $textureExtensions)) {
            continue
        }
        $kind = if ($extension -in $sceneExtensions) { 'scene' } else { 'texture' }
        $files.Add([ordered]@{
            type = $kind
            path = [IO.Path]::GetFullPath($file.FullName)
            length = [int64]$file.Length
        })
    }
}

$orderedFiles = @($files | Sort-Object type, path)
$sceneFiles = @($orderedFiles | Where-Object { $_.type -eq 'scene' })
$textureFiles = @($orderedFiles | Where-Object { $_.type -eq 'texture' })
$sceneBytes = [int64]0
foreach ($record in $sceneFiles) {
    $sceneBytes += [int64]$record['length']
}
$textureBytes = [int64]0
foreach ($record in $textureFiles) {
    $textureBytes += [int64]$record['length']
}
$status = if ($sceneFiles.Count -gt 0 -and $textureFiles.Count -gt 0) {
    'complete'
} elseif ($sceneFiles.Count -gt 0 -or $textureFiles.Count -gt 0) {
    'partial'
} else {
    'none'
}

$report = [ordered]@{
    runtime = $runtimeRoot
    sceneFiles = $sceneFiles.Count
    textureFiles = $textureFiles.Count
    sceneBytes = [int64]$sceneBytes
    textureBytes = [int64]$textureBytes
    status = $status
    files = $orderedFiles
}

if ([string]::IsNullOrWhiteSpace($OutputJson)) {
    $OutputJson = Join-Path $runtimeRoot 'capture_validation.json'
} else {
    $OutputJson = Get-FullPath $OutputJson
    Assert-Under $runtimeRoot $OutputJson
}

$outputDirectory = Split-Path -Parent $OutputJson
New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $OutputJson -Encoding Ascii

Write-Host "Capture validation: $status"
Write-Host "  Scene files: $($sceneFiles.Count) ($sceneBytes bytes)"
Write-Host "  Texture files: $($textureFiles.Count) ($textureBytes bytes)"
Write-Host "  Report: $OutputJson"

switch ($status) {
    'complete' { exit 0 }
    'partial' { exit 2 }
    default { exit 3 }
}
