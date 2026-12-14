param([string]$Runtime = (Join-Path $PSScriptRoot '../../../../release/win_x64'))
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../../../..')).Path
$runtime = (Resolve-Path $Runtime).Path
$xl = Join-Path $runtime 'xl.exe'
$test = Join-Path $PSScriptRoot 'real_inference.xl'
$work = Join-Path ([IO.Path]::GetTempPath()) ('xbot-ocr-' + [guid]::NewGuid().ToString('N'))
$oldPackage = $env:XLANG_PACKAGE_PATH
$oldImage = $env:XBOT_OCR_TEST_IMAGE
$oldBlank = $env:XBOT_OCR_TEST_BLANK
[void][IO.Directory]::CreateDirectory($work)
try {
    $env:XLANG_PACKAGE_PATH = (Join-Path $root 'lib/bindings') + ';' + (Join-Path $runtime 'extlibs')
    $env:XBOT_OCR_TEST_IMAGE = Join-Path $PSScriptRoot 'fixtures/hello.png'
    $env:XBOT_OCR_TEST_BLANK = Join-Path $PSScriptRoot 'fixtures/blank.png'
    $offline = Join-Path $PSScriptRoot 'offline.xl'
    & $xl check $offline
    if ($LASTEXITCODE -ne 0) { throw "offline check failed: $LASTEXITCODE" }
    & $xl run $offline
    if ($LASTEXITCODE -ne 0) { throw "offline JIT failed: $LASTEXITCODE" }
    $offlineExe = Join-Path $work 'offline_test.exe'
    & $xl build $offline -o $offlineExe
    if ($LASTEXITCODE -ne 0) { throw "offline build failed: $LASTEXITCODE" }
    & $offlineExe
    if ($LASTEXITCODE -ne 0) { throw "offline AOT failed: $LASTEXITCODE" }
    & $xl check $test
    if ($LASTEXITCODE -ne 0) { throw "check failed: $LASTEXITCODE" }
    & $xl run $test
    if ($LASTEXITCODE -ne 0) { throw "JIT failed: $LASTEXITCODE" }
    $exe = Join-Path $work 'ocr_test.exe'
    & $xl build $test -o $exe
    if ($LASTEXITCODE -ne 0) { throw "build failed: $LASTEXITCODE" }
    # RapidOCR searches for extlibs/rapidocr relative to the working directory.
    Push-Location $runtime
    try {
        & $exe
        if ($LASTEXITCODE -ne 0) { throw "AOT failed: $LASTEXITCODE" }
    } finally { Pop-Location }
} finally {
    $env:XLANG_PACKAGE_PATH = $oldPackage
    $env:XBOT_OCR_TEST_IMAGE = $oldImage
    $env:XBOT_OCR_TEST_BLANK = $oldBlank
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
