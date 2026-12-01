<#
.SYNOPSIS
    Builds an OEngine editor configuration and reports the result.

.DESCRIPTION
    Wraps the canonical tools\oengine\Godot.ps1 (it owns the SCons flags, dependency
    paths and the Package publish step), keeps the full log under .tools\oengine\logs,
    and prints one compact summary block with the artifacts, their timestamps, the
    engine version and a log tail on failure. Safe to re-run: an unchanged tree only
    relinks.

.PARAMETER Configuration
    Engine (default, dev editor) or 'Engine Shipping'.

.PARAMETER Jobs
    Parallel compile jobs. Defaults to the logical CPU count.

.PARAMETER DryRun
    Ask SCons to print the plan instead of compiling.

.PARAMETER KeepLogs
    Number of build logs to keep in .tools\oengine\logs (default 20).

.EXAMPLE
    powershell -NoProfile -File E:\GOWE\Source\tools\oengine\BuildDev.ps1 -Jobs 32

.EXAMPLE
    powershell -NoProfile -File E:\GOWE\Source\tools\oengine\BuildDev.ps1 -Configuration 'Engine Shipping'
#>
[CmdletBinding()]
param(
    [ValidateSet('Engine', 'Engine Shipping', 'Engine Mono', 'Engine Mono Shipping')]
    [string]$Configuration = 'Engine',
    [ValidateRange(1, 128)][int]$Jobs = [Environment]::ProcessorCount,
    [switch]$DryRun,
    [ValidateRange(1, 500)][int]$KeepLogs = 20
)

$ErrorActionPreference = 'Stop'

$tools = $PSScriptRoot
. (Join-Path $tools 'Enter-GodotEnv.ps1')
$workspace = $OEngineWorkspace
$source = $OEngineSource
$godot = Join-Path $tools 'Godot.ps1'
$variantsFile = Join-Path $tools 'EngineConfigurations.json'
if (-not (Test-Path -LiteralPath $godot)) { throw "Missing build script: $godot" }
if (-not (Test-Path -LiteralPath $variantsFile)) { throw "Missing configuration list: $variantsFile" }

$variant = (Get-Content -LiteralPath $variantsFile -Raw | ConvertFrom-Json) | Where-Object { $_.name -eq $Configuration }
if (-not $variant) { throw "Unknown engine configuration: $Configuration" }

$logDir = Join-Path (Join-Path $workspace '.tools\oengine') 'logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$action = if ($DryRun) { 'DryRun' } else { 'Build' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$log = Join-Path $logDir ("build-{0}-{1}.log" -f ($Configuration -replace '[^A-Za-z0-9]+', '-'), $stamp)

$started = Get-Date
$output = @()
$failure = $null
Write-Host ("OEngine build: configuration={0} jobs={1} action={2}" -f $Configuration, $Jobs, $action)
try {
    $output = & $godot -Action $action -Configuration $Configuration -Jobs $Jobs *>&1
} catch {
    $failure = $_.Exception.Message
}
$elapsed = (Get-Date) - $started
$output | Set-Content -LiteralPath $log -Encoding UTF8

# Keep the log directory bounded.
Get-ChildItem -LiteralPath $logDir -Filter 'build-*.log' |
    Sort-Object LastWriteTime -Descending |
    Select-Object -Skip $KeepLogs |
    Remove-Item -Force -ErrorAction SilentlyContinue

$packageDir = Join-Path $workspace ("Package\" + $variant.folder)
$exe = Join-Path $packageDir ($variant.binary + '.exe')
$builtExe = Join-Path (Join-Path $source 'bin') ($variant.binary + '.exe')

function Format-Size([long]$Bytes) {
    if ($Bytes -ge 1GB) { return ('{0:N1} GB' -f ($Bytes / 1GB)) }
    if ($Bytes -ge 1MB) { return ('{0:N1} MB' -f ($Bytes / 1MB)) }
    return ('{0:N0} KB' -f ($Bytes / 1KB))
}

function Write-Artifact([string]$Label, [string]$Path) {
    if (Test-Path -LiteralPath $Path) {
        $item = Get-Item -LiteralPath $Path
        Write-Host ("  {0,-8} {1}  {2}  {3:yyyy-MM-dd HH:mm:ss}" -f $Label, (Format-Size $item.Length), $item.FullName, $item.LastWriteTime)
    }
}

if ($failure) {
    Write-Host ''
    Write-Host ("BUILD FAILED  configuration={0}  elapsed={1:hh\:mm\:ss}" -f $Configuration, $elapsed)
    Write-Host ("  reason   {0}" -f $failure)
    Write-Host ("  log      {0}" -f $log)
    Write-Host '  --- last 30 log lines ---'
    $output | Select-Object -Last 30 | ForEach-Object { Write-Host ("  {0}" -f $_) }
    exit 1
}

$problems = @($output | Select-String -Pattern 'error C\d{4}|error LNK\d{4}|SCons failed' -AllMatches)
if ($problems.Count -gt 0) {
    Write-Host ''
    Write-Host ("BUILD FAILED  configuration={0}  elapsed={1:hh\:mm\:ss}  (compiler errors in log)" -f $Configuration, $elapsed)
    $problems | Select-Object -First 10 | ForEach-Object { Write-Host ("  {0}" -f $_.Line) }
    Write-Host ("  log      {0}" -f $log)
    exit 1
}

$version = ''
if ((Test-Path -LiteralPath $exe) -and -not $DryRun) {
    try { $version = (& $exe --version 2>&1 | Out-String).Trim() } catch { $version = '' }
}

$warnings = @($output | Select-String -Pattern 'warning C\d{4}').Count
Write-Host ''
if ($DryRun) {
    Write-Host ("BUILD PLAN  configuration={0}  elapsed={1:hh\:mm\:ss}" -f $Configuration, $elapsed)
} else {
    Write-Host ("BUILD OK  configuration={0}  elapsed={1:hh\:mm\:ss}  warnings={2}" -f $Configuration, $elapsed, $warnings)
}
Write-Artifact 'exe' $exe
Write-Artifact 'pdb' ($exe -replace '\.exe$', '.pdb')
Write-Artifact 'console' (Join-Path $packageDir ($variant.binary + '.console.exe'))
Write-Artifact 'raw exe' $builtExe
if ($version) { Write-Host ("  version  {0}" -f $version) }
Write-Host ("  log      {0}" -f $log)
exit 0
