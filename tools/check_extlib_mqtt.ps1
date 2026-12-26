param([string]$Root = "")
$ErrorActionPreference = "Stop"
if ($Root -eq "") { $Root = Split-Path -Parent $PSScriptRoot }

# Retain the Phase 1 entry point for callers using the previous package name.
& python -X utf8 (Join-Path $PSScriptRoot "check_extlib_protocols.py") --root $Root
if ($LASTEXITCODE -ne 0) { throw "MQTT/Redis package migration checks failed" }
