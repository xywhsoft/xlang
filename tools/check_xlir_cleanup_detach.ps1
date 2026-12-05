param([string]$Root = '')
$ErrorActionPreference = 'Stop'
if ($Root -eq '') { $Root = Split-Path -Parent $PSScriptRoot }
Push-Location $Root
try {
    $source = 'test/cases/xlir_cleanup_detach_reentry.xl'
    $prefix = 'build/test/xlir_cleanup_detach_reentry'
    & release/win_x64/xl.exe ir $source --lowered --format json --emit "$prefix.json"
    if ($LASTEXITCODE -ne 0) { throw 'Cleanup reentry lowering failed' }
    $ir = [IO.File]::ReadAllText("$prefix.json") | ConvertFrom-Json
    if (@($ir.instructions | Where-Object { $_.kindName -eq 'release' }).Count -lt 2) {
        throw 'Cleanup reentry fixture lost its explicit RELEASE instructions'
    }
    foreach ($suffix in @('', '.repeat')) {
        & release/win_x64/xl.exe cgen $source --backend xlir --emit "$prefix$suffix.c"
        if ($LASTEXITCODE -ne 0) { throw 'Cleanup reentry Cgen failed' }
    }
    $c = [IO.File]::ReadAllText("$prefix.c")
    if ($c -cne [IO.File]::ReadAllText("$prefix.repeat.c")) {
        throw 'Cleanup reentry C is not deterministic'
    }
    $fini = [regex]::Match($c, '(?ms)^static xlir_result_void xlir_module_fini_body\(void\)\r?\n\{.*?^\}')
    $detach = [regex]::Match($fini.Value,
        'xvalue\* xlir_released;\s*xvalue\* const xlir_empty = \{0\};\s*' +
        '\{ const XL6_SlotWrite xlir_writes\[\] = \{\s*' +
        '\{ &\(xlir_released\), &\((?<slot>s[0-9]+)\), sizeof\(xlir_released\) \},\s*' +
        '\{ &\(\k<slot>\), &\(xlir_empty\), sizeof\(\k<slot>\) \},\s*' +
        '\}; \(xl6SlotRuntimeV1Get\(\)->Apply\)\([^;]+; \}\s*xrtValueRelease\(xlir_released\);')
    if (!$detach.Success -or !$c.Contains("static xvalue* $($detach.Groups['slot'].Value);")) {
        throw 'Module cleanup must detach the global owner before invoking its destructor'
    }
    if ($c -notmatch '\{ xvalue\* detached = (?<slot>s[0-9]+); \k<slot> = NULL; xrtValueRelease\(detached\); \}') {
        throw 'Private xvalue cleanup must clear the stack slot before dropping its owner'
    }
    if (!(Test-Path -LiteralPath build/test/xl.dll) -or
        (Get-FileHash release/win_x64/xl.dll).Hash -ne (Get-FileHash build/test/xl.dll).Hash) {
        Copy-Item -LiteralPath release/win_x64/xl.dll -Destination build/test/xl.dll -Force
    }
    & gcc -std=c11 -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-label -Wno-unused-variable -Wno-unused-parameter -Wno-unused-const-variable -Wno-missing-field-initializers -Ibuild/test -Irelease/win_x64/include test/cases/xlir_cleanup_detach_reentry_host.c release/win_x64/xl.dll -o "$prefix.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Cleanup reentry strict C compile failed' }
    & "$prefix.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Destructor reentry observed an attached owner' }
} finally { Pop-Location }
Write-Output 'XLIR RELEASE passed: global destructor reentry, private stack cleanup, three init/fini cycles and deterministic strict C.'
exit 0
