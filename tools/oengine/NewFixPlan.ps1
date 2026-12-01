<#
.SYNOPSIS
    Creates a working plan file for one OEngine change.

.DESCRIPTION
    Makes .tools\oengine\fixes\<yyyyMMdd-HHmmss>-<slug>\PLAN.md from a template with the
    six workflow stages, the base commit and the artifact paths. The plan lives outside
    the git tree, so engine diffs stay about the engine.

    This file contains Cyrillic text and must stay UTF-8 WITH BOM: Windows PowerShell 5.1
    reads a BOM-less script as ANSI and mangles it.

.PARAMETER Task
    One-line statement of the requested change.

.PARAMETER Slug
    Directory suffix; derived from the task when omitted.

.EXAMPLE
    powershell -NoProfile -File E:\GOWE\Source\tools\oengine\NewFixPlan.ps1 -Task "Inspector: script row above filter"
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Task,
    [string]$Slug
)

$ErrorActionPreference = 'Stop'

$tools = $PSScriptRoot
. (Join-Path $tools 'Enter-GodotEnv.ps1')
$workspace = $OEngineWorkspace
$source = $OEngineSource

if (-not $Slug) {
    $Slug = ($Task.ToLowerInvariant() -replace '[^a-z0-9]+', '-').Trim('-')
    if ($Slug.Length -gt 48) { $Slug = $Slug.Substring(0, 48).Trim('-') }
    if (-not $Slug) { $Slug = 'fix' }
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dir = Join-Path (Join-Path (Join-Path $workspace '.tools\oengine') 'fixes') ("{0}-{1}" -f $stamp, $Slug)
New-Item -ItemType Directory -Force -Path $dir | Out-Null

$branch = (& git -C $source rev-parse --abbrev-ref HEAD 2>$null)
$head = (& git -C $source log -1 --format='%h %s' 2>$null)
$jobs = [Environment]::ProcessorCount
$plan = Join-Path $dir 'PLAN.md'

$body = @"
# OEngine fix: $Task

- Дата: $(Get-Date -Format 'yyyy-MM-dd HH:mm')
- Ветка: $branch
- База: $head
- Репозиторий: $source
- Сборка: ``powershell -NoProfile -File $tools\BuildDev.ps1 -Jobs $jobs``
- QA (только по просьбе): ``powershell -NoProfile -File $tools\QaCapture.ps1``

## Этап 1. Приём задачи (intake)
- [ ] Переформулировать запрос, ожидаемый результат
- [ ] Открытые вопросы к пользователю (только блокирующие)
- [ ] Принятые допущения

## Этап 2. Разведка (recon)
- [ ] Найти владеющий код, прочитать файлы до правки
- [ ] История: ``git log -n 20 -- <путь>``
- [ ] Соседние реализации и конвенции
- [ ] Затронутые файлы:
- [ ] Риски:

## Этап 3. План правки (plan)
- [ ] Пофайловый список изменений
- [ ] Краевые случаи
- [ ] Что не трогаем
- [ ] Как пользователь проверит руками

## Этап 4. Реализация (implement)
- [ ] Минимальный диф, стиль файла, английские комментарии
- [ ] Без попутных рефакторингов и переформатирования

## Этап 5. Сборка DEV (build)
- [ ] ``BuildDev.ps1`` завершился успешно (лог в ``.tools\oengine\logs``)
- [ ] Артефакт: ``Package\Gd\Dev\oengine.editor.dev.exe``
- [ ] Версия и время артефакта записаны

## Этап 6. Передача (hand-off)
- [ ] Отчёт: файлы и строки, артефакты, чек-лист ручной проверки
- [ ] Тесты не запускались, QA не запускался
- [ ] Пользователь получил просьбу проверить

## Заметки
"@

$body | Set-Content -LiteralPath $plan -Encoding UTF8
Write-Host ("PLAN {0}" -f $plan)
