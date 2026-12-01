<#
.SYNOPSIS
    Launches a built OEngine editor on a QA project and captures the editor window as a PNG.

.DESCRIPTION
    Only for QA that the user explicitly asked for. Starts the editor with --editor --path
    on a throwaway project (the fixture under .tools\oengine\qa\project selects the scene
    root automatically, so the Inspector has an object), brings the window to the front,
    optionally clicks one window-relative point, captures the whole window, restores the
    z-order, and closes the editor unless -KeepOpen is given.

    Prints the PNG path, the window title, the editor log path, and the last log lines that
    contain ERROR, so the caller can read both the picture and the log.

.PARAMETER Exe
    Editor binary. Defaults to the published DEV editor.

.PARAMETER Project
    Project directory to open. Defaults to the QA fixture.

.PARAMETER Scene
    Scene file to open inside the project. Defaults to <project>\main.tscn.

.PARAMETER Out
    PNG path. Defaults to .tools\oengine\qa\shots\<timestamp>.png.

.PARAMETER ClickX
    Window-relative X to click after the window appears; -1 keeps the pointer untouched.

.EXAMPLE
    powershell -NoProfile -File E:\GOWE\Source\tools\oengine\QaCapture.ps1
#>
[CmdletBinding()]
param(
    [string]$Exe,
    [string]$Project,
    [string]$Scene,
    [string]$Out,
    [ValidateRange(5, 300)][int]$WaitSec = 45,
    [ValidateRange(2, 120)][int]$SettleSec = 8,
    [int]$Width = 1720,
    [int]$Height = 1330,
    [int]$ClickX = -1,
    [int]$ClickY = -1,
    [switch]$KeepOpen
)

$ErrorActionPreference = 'Stop'

$tools = $PSScriptRoot
. (Join-Path $tools 'Enter-GodotEnv.ps1')
$workspace = $OEngineWorkspace
if (-not $Exe) { $Exe = Join-Path $workspace 'Package\Gd\Dev\oengine.editor.dev.exe' }
if (-not $Project) { $Project = Join-Path (Join-Path $workspace '.tools\oengine\qa') 'project' }
if (-not $Scene) { $Scene = Join-Path $Project 'main.tscn' }
if (-not $Out) {
    $shots = Join-Path (Join-Path (Join-Path $workspace '.tools\oengine\qa') 'shots')
    New-Item -ItemType Directory -Force -Path $shots | Out-Null
    $Out = Join-Path $shots ((Get-Date -Format 'yyyyMMdd-HHmmss') + '.png')
}
if (-not (Test-Path -LiteralPath $Exe)) { throw "Missing editor binary: $Exe" }
if (-not (Test-Path -LiteralPath $Project)) { throw "Missing QA project: $Project" }
if (-not (Test-Path -LiteralPath $Scene)) { throw "Missing scene: $Scene" }

$outDir = Split-Path -Parent $Out
if ($outDir) { New-Item -ItemType Directory -Force -Path $outDir | Out-Null }
$stdout = [System.IO.Path]::ChangeExtension($Out, '.stdout.log')
$stderr = [System.IO.Path]::ChangeExtension($Out, '.stderr.log')

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class OeQa {
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
}
'@

$arguments = @('--editor', '--path', $Project, $Scene)
$process = Start-Process -FilePath $Exe -ArgumentList $arguments -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr

try {
    $deadline = (Get-Date).AddSeconds($WaitSec)
    do {
        Start-Sleep -Milliseconds 500
        $process.Refresh()
        if ($process.HasExited) { throw "editor exited during startup; see $stderr" }
    } while ($process.MainWindowHandle -eq [IntPtr]::Zero -and (Get-Date) -lt $deadline)

    if ($process.MainWindowHandle -eq [IntPtr]::Zero) { throw 'the editor window never appeared' }
    Start-Sleep -Seconds $SettleSec
    $process.Refresh()
    $hwnd = $process.MainWindowHandle

    $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $w = [Math]::Min($Width, $screen.Width - 40)
    $h = [Math]::Min($Height, $screen.Height - 60)

    [void][OeQa]::ShowWindow($hwnd, 9)
    [void][OeQa]::SetWindowPos($hwnd, [IntPtr](-1), 10, 10, $w, $h, 0x0040)
    Start-Sleep -Seconds 2
    [void][OeQa]::SetForegroundWindow($hwnd)
    Start-Sleep -Milliseconds 800

    $rect = New-Object OeQa+RECT
    [void][OeQa]::GetWindowRect($hwnd, [ref]$rect)

    if ($ClickX -ge 0 -and $ClickY -ge 0) {
        [void][OeQa]::SetCursorPos($rect.Left + $ClickX, $rect.Top + $ClickY)
        Start-Sleep -Milliseconds 300
        [OeQa]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 80
        [OeQa]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Seconds 2
    }

    $cw = $rect.Right - $rect.Left
    $ch = $rect.Bottom - $rect.Top
    $bitmap = New-Object System.Drawing.Bitmap $cw, $ch
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $bitmap.Size)
    $bitmap.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose()
    $bitmap.Dispose()

    [void][OeQa]::SetWindowPos($hwnd, [IntPtr](-2), $rect.Left, $rect.Top, $cw, $ch, 0x0040)

    Write-Host ("QA SHOT   {0}  {1}x{2}" -f $Out, $cw, $ch)
    Write-Host ("QA WINDOW {0}" -f $process.MainWindowTitle)
    Write-Host ("QA LOG    {0}" -f $stderr)
    $errors = @(Get-Content -LiteralPath $stderr -ErrorAction SilentlyContinue | Where-Object { $_ -match 'ERROR|Crash|Leaked' })
    if ($errors.Count -eq 0) {
        Write-Host 'QA ERRORS none in stderr'
    } else {
        Write-Host ("QA ERRORS {0} line(s), first 10:" -f $errors.Count)
        $errors | Select-Object -First 10 | ForEach-Object { Write-Host ("  {0}" -f $_) }
    }
} finally {
    if (-not $KeepOpen) {
        try { Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue } catch { }
    }
}
