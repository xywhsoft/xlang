# XUI 3 recording tests

Use a working xlang compiler, its matching XRT and an XGE host build from
the same source tree. The normal package remains usable for real XGE tests.
The following PowerShell commands run from the xlang repository. Choose
unused destinations outside the release tree for each run.

~~~powershell
$native = (Resolve-Path ../xge).Path
$build = Join-Path $native 'build/xui-lang'
$xl = (Resolve-Path release/win_x64/xl.exe).Path
$work = Join-Path $env:TEMP ([guid]::NewGuid().ToString())
New-Item -ItemType Directory $work | Out-Null
python tools/stage_xge3_packages.py --root . --engine-root $native --engine-build $build --out "$work/packages" --report "$work/stage.json"
python tools/prepare_xui_recording.py --native-root $native --engine-build $build --packages "$work/packages" --out "$work/recording"
python tools/run_xui3_recording_tests.py --compiler $xl --native-root $native --packages "$work/recording" --out "$work/results" --webview
~~~

Omit `--webview` for builds without the WebView control. These tests use
native close events and allocation limits without opening a browser. The
runner clears the private-display opt-in for the clipboard fixture. It
records each exit status in `results.jsonl` and writes one log per case.
It runs the managed recording fixtures and the native sequence, shape
factory and clipboard batch cases. Use the normal host package to exercise
actual device rendering, pixel readback and OS input.

The preparation step verifies the original host and relinks the XGE
objects in scratch space. Only recorder-owned handles enter the test hooks.
The test package contains additional private exports and a hash marker.
Keep it isolated from deployed SDKs and release packages.

## Provider retirement

The last xlang source tree before the binding migration is `438831b92`.
The 17 XUI 2 provider programs and the resident-plan tests for cycles
through the provider's captured callback table belong to that tree. Use
the matching historical native SDK to replay them. XUI 3 resource groups
do not contain user-supplied rendering callbacks.

Current coverage includes recorder-owned font and surface lifetimes,
shared context shutdown, draw scope, text shaping, clipboard batches,
widget callbacks and release during callbacks. Native group affinity,
font, draw and document renderer policy fixtures also check the ownership
integration with the compiler's resident planner.
