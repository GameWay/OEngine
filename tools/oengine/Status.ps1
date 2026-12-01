<#
.SYNOPSIS
    Prints a compact state report for an OEngine change: tree, build artifacts, staleness.

.DESCRIPTION
    Read-only. Reports the git branch and HEAD, the uncommitted changes, the published
    editor artifacts with their timestamps, whether the raw editor binary is older than
    the newest changed compiled source (a stale build), and any running editor process
    that would keep the binary locked during a build.

.EXAMPLE
    powershell -NoProfile -File E:\GOWE\Source\tools\oengine\Status.ps1
#>
[CmdletBinding()]
param(
    [ValidateRange(5, 200)][int]$MaxFiles = 30
)

# git writes warnings (line endings, hints) to stderr; they must not abort a report.
$ErrorActionPreference = 'Continue'

$tools = $PSScriptRoot
. (Join-Path $tools 'Enter-GodotEnv.ps1')
$workspace = $OEngineWorkspace
$source = $OEngineSource
# Enter-GodotEnv.ps1 sets 'Stop'; native stderr from git must stay non-terminating here.
$ErrorActionPreference = 'Continue'

function Invoke-GitLines([string[]]$GitArguments) {
    $ErrorActionPreference = 'Continue'
    $lines = & git -C $source @GitArguments 2>$null
    if ($null -eq $lines) { return @() }
    return @($lines)
}

function Format-Size([long]$Bytes) {
    if ($Bytes -ge 1GB) { return ('{0:N1} GB' -f ($Bytes / 1GB)) }
    if ($Bytes -ge 1MB) { return ('{0:N1} MB' -f ($Bytes / 1MB)) }
    return ('{0:N0} KB' -f ($Bytes / 1KB))
}

Write-Host ("REPO     {0}" -f $source)
Write-Host ("WORKSPACE {0}" -f $workspace)

$branch = (Invoke-GitLines @('rev-parse', '--abbrev-ref', 'HEAD') | Select-Object -First 1)
$head = (Invoke-GitLines @('log', '-1', '--format=%h %s') | Select-Object -First 1)
if ($branch) { Write-Host ("BRANCH   {0}" -f $branch) }
if ($head) { Write-Host ("HEAD     {0}" -f $head) }

$status = Invoke-GitLines @('status', '--porcelain')
$diffStat = (Invoke-GitLines @('diff', '--stat') | Select-Object -Last 1)
if ($status.Count -eq 0) {
    Write-Host 'TREE     clean'
} else {
    Write-Host ("TREE     {0} changed path(s)" -f $status.Count)
    $status | Select-Object -First $MaxFiles | ForEach-Object { Write-Host ("  {0}" -f $_) }
    if ($status.Count -gt $MaxFiles) { Write-Host ("  ... {0} more" -f ($status.Count - $MaxFiles)) }
    if ($diffStat) { Write-Host ("DIFF     {0}" -f $diffStat.Trim()) }
}

$rawExe = Join-Path (Join-Path $source 'bin') 'oengine.editor.dev.exe'
$newest = $null
foreach ($line in $status) {
    $path = $line.Substring(3).Trim()
    if ($path.Contains('->')) { $path = ($path -split '->')[-1].Trim() }
    if ($path -match '^"(.+)"$') { $path = $Matches[1] }
    # Only compiled inputs can make the binary stale; tooling and docs cannot.
    if ($path -notmatch '\.(c|cc|cpp|h|hpp|inc|mm|m|asm|S)$' -and $path -notmatch '(^|[\\/])(SCsub|SConstruct)$') { continue }
    $full = Join-Path $source $path
    if (Test-Path -LiteralPath $full) {
        $item = Get-Item -LiteralPath $full
        if (-not $newest -or $item.LastWriteTime -gt $newest.LastWriteTime) { $newest = $item }
    }
}

$variants = Get-Content -LiteralPath (Join-Path $tools 'EngineConfigurations.json') -Raw | ConvertFrom-Json
foreach ($variant in $variants) {
    $exe = Join-Path (Join-Path $workspace ("Package\" + $variant.folder)) ($variant.binary + '.exe')
    if (Test-Path -LiteralPath $exe) {
        $item = Get-Item -LiteralPath $exe
        Write-Host ("BUILD    {0,-16} {1}  {2}  {3:yyyy-MM-dd HH:mm:ss}" -f $variant.name, (Format-Size $item.Length), $exe, $item.LastWriteTime)
    } else {
        Write-Host ("BUILD    {0,-16} missing: {1}" -f $variant.name, $exe)
    }
}

if (Test-Path -LiteralPath $rawExe) {
    $raw = Get-Item -LiteralPath $rawExe
    if ($newest -and $newest.LastWriteTime -gt $raw.LastWriteTime) {
        Write-Host ("STALE    newest change '{0}' ({1:yyyy-MM-dd HH:mm:ss}) is newer than Source\bin exe ({2:yyyy-MM-dd HH:mm:ss})" -f $newest.Name, $newest.LastWriteTime, $raw.LastWriteTime)
    } else {
        Write-Host 'STALE    no: Source\bin exe is at least as new as every changed compiled file'
    }
} else {
    Write-Host ("STALE    Source\bin exe missing: {0}" -f $rawExe)
}

$editors = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'oengine.editor*' })
if ($editors.Count -eq 0) {
    Write-Host 'EDITORS  none running'
} else {
    Write-Host ("EDITORS  {0} running (close before a publish step keeps the exe locked):" -f $editors.Count)
    $editors | ForEach-Object { Write-Host ("  pid {0}  {1}  '{2}'" -f $_.Id, $_.ProcessName, $_.MainWindowTitle) }
}
