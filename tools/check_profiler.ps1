param([string]$Root = "")
$ErrorActionPreference = "Stop"
if (!$Root) { $Root = Split-Path -Parent $PSScriptRoot }
$xl = Join-Path $Root "release\win_x64\xl.exe"
& python -X utf8 -B (Join-Path $Root 'tools\check_profiler.py') --xl $xl
if ($LASTEXITCODE) { throw "xlang profiler checks failed" }
