param([string]$Root = '')
$ErrorActionPreference = 'Stop'
if ($Root -eq '') { $Root = Split-Path -Parent $PSScriptRoot }
Push-Location $Root
$priorPath = $env:PATH
try {
    $env:PATH = (Resolve-Path 'release/win_x64').Path + ';' + $priorPath
    $prefix = 'build/test/xlir_future_payload'
    $inputs = @('test/cases/xlir_future_payload_contract.c','src/runtime/xl6_future_payload.c')
    foreach ($mode in 'resident','typed') {
        $flags = @('-std=c11','-Wall','-Wextra','-Werror','-O2','-I.','-Irelease/win_x64','-Irelease/win_x64/include')
        $binary = "$prefix.exe"
        if ($mode -eq 'typed') {
            $flags += '-DXL6_TYPED_ASYNC'
            $binary = "$prefix.typed.exe"
        }
        & gcc @flags @inputs release/win_x64/xl.dll -o $binary
        if ($LASTEXITCODE -ne 0) { throw "Future payload $mode build failed" }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw "Future payload $mode ownership failed" }
    }
    & release/win_x64/xl.exe run @inputs --inc-path . -- --smoke
    if ($LASTEXITCODE -ne 0) { throw 'Future payload C-host JIT failed' }
    # The resident payload policy now includes generator ownership and calls
    # the compiler runtime vtable exported by xl.dll. JIT already resolves that
    # loaded module; a persisted AOT host must declare the same link explicitly.
    & release/win_x64/xl.exe build @inputs --inc-path . --lib-path release/win_x64 --link xl -o "$prefix.aot.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Future payload C-host AOT build failed' }
    & "$prefix.aot.exe" --smoke
    if ($LASTEXITCODE -ne 0) { throw 'Future payload C-host AOT failed' }
} finally { $env:PATH = $priorPath; Pop-Location }
Write-Output 'Resident box ownership passed; contained closure/class/native code lifetimes require independent verification.'
