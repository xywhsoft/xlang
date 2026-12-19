param([string]$Root = "")
$ErrorActionPreference = "Stop"
if (!$Root) { $Root = Split-Path -Parent $PSScriptRoot }
$xl = Join-Path $Root "release\win_x64\xl.exe"
if (!(Test-Path -LiteralPath $xl -PathType Leaf)) { throw "xl.exe missing at $xl" }
# Validate the installed pair as well as the declarations in the static gate.
$verify = @'
import ctypes, pathlib, sys
sdk = pathlib.Path(sys.argv[1]).resolve()
for name, compiler in (("xl.dll", False), ("xlc.dll", True)):
    dll = ctypes.CDLL(str(sdk / name))
    for entry in ("xlcSetDebugMode", "xlcEmitDebugC", "xlcEmitDebugExe"):
        if hasattr(dll, entry) != compiler:
            raise SystemExit(f"{name}: incorrect debugger export {entry}")
'@
$verify | python -X utf8 -B - (Split-Path -Parent $xl)
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& python -X utf8 -B (Join-Path $Root 'tools\check_debugger.py') --xl $xl
exit $LASTEXITCODE
