param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$XrtInclude
)
$ErrorActionPreference = 'Stop'
if (!$XrtInclude) { $XrtInclude = Join-Path $PSScriptRoot '../../../../../lib/xrt' }
$package = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$extensions = Split-Path -Parent $package
$cc = (Get-Command gcc -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$target = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if ([IO.Path]::GetExtension($target) -ne '.dll') { throw 'Choose a DLL output path' }
$dir = Split-Path -Parent $target
[void][IO.Directory]::CreateDirectory($dir)
$tmp = Join-Path $dir ("rapidocr_" + [guid]::NewGuid().ToString('N') + '.dll')
$flags = @('-std=c11','-O2','-Wall','-Wextra','-Werror','-shared',
    '-DXRT_MODULE_VALUE_CONTAINER','-DXRT_MODULE_JSON','-DXRT_MODULE_BUFFER',
    '-DXRT_MODULE_FILE_WHOLE','-DXRT_MODULE_PATH_SYSTEM','-DXRT_MODULE_ENVIRONMENT',
    '-DXRT_MODULE_ONCE','-DXRT_MODULE_THREAD_KEY','-DXRT_MODULE_CHARSET',
    '-DXRT_MODULE_STRING','-DXRT_MODULE_DIR',
    "-I$XrtInclude","-I$package/include","-I$package/src",
    "-I$extensions/opencv/include","-I$extensions/onnxruntime/include")
$sources = @("$PSScriptRoot/provider.c","$PSScriptRoot/runtime.c",
    "$package/src/rapidocr_artifact.c","$package/src/rapidocr_json.c",
    "$extensions/opencv/opencv_artifact.c","$extensions/onnxruntime/src/onnxruntime_artifact.c")
try {
    & $cc @flags @sources -lws2_32 -ladvapi32 -liphlpapi -lm -o $tmp
    if ($LASTEXITCODE -ne 0) { throw "RapidOCR provider build failed ($LASTEXITCODE)" }
    if ([IO.File]::Exists($target)) {
        [IO.File]::Replace($tmp, $target, [NullString]::Value)
    } else {
        [IO.File]::Move($tmp, $target)
    }
    Write-Output $target
} finally {
    if (Test-Path -LiteralPath $tmp -PathType Leaf) { Remove-Item -LiteralPath $tmp -Force }
}
