param([string]$Root = '', [string]$XrtInclude = '', [string]$WorkDirectory = '', [string]$RuntimeDirectory = '')

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
if (!$Root) { $Root = Split-Path -Parent $PSScriptRoot }
$Root = (Resolve-Path -LiteralPath $Root).Path
. (Join-Path $PSScriptRoot 'extlib_smoke_process.ps1')
if (!$RuntimeDirectory) { $RuntimeDirectory = Join-Path $Root 'release/win_x64' }
$RuntimeDirectory = (Resolve-Path -LiteralPath $RuntimeDirectory).Path
$xl = Join-Path $RuntimeDirectory 'xl.exe'
$environment = @{XLANG_PACKAGE_PATH = Join-Path $Root 'release/win_x64/extlibs';PYTHONDONTWRITEBYTECODE='1'}
$gcc = (Get-Command gcc -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$python = (Get-Command python -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
. (Join-Path $PSScriptRoot 'extlib_codec_workspace.ps1')
$utf8 = [Text.UTF8Encoding]::new($false)
$checks = [Collections.Generic.List[object]]::new()
$hashes = [ordered]@{}
$manifest = Get-Content (Join-Path $Root 'release/win_x64/extlibs/gzip/xlang.package.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$sources = @($manifest.artifact.cSources | ForEach-Object { "release/win_x64/extlibs/gzip/$_" })
$paths = @('lib/xrt/xrt.h','lib/xruntime/xruntime.h',
    'release/win_x64/include/xrt_decl.h','release/win_x64/include/xruntime_decl.h',
    'test/support/extlib_codec_runtime.c','test/support/extlib_codec_io_errors.h',
    'test/support/extlib_native_codec_file_rollback.h','test/support/extlib_codec_rollback_cleanup.h',
    'tools/extlib_codec_workspace.ps1','test/support/extlib_codec_reader_metadata.h',
    'test/cases/extlib_codec_file_allocation.c','tools/check_extlib_gzip.ps1','tools/check_extlib_gzip_interop.py',
    'tools/extlib_smoke_process.ps1','tools/xlir_native_process.ps1','tools/run_extlib_c.ps1',
    'tools/check_extlib_native_globals.ps1','tools/check_extlib_native_globals.sh',
    'test/phase1_extlibs.json','test/suites/12_phase1_extlibs.bat','tools/check_extlib_gzip.sh',
    'test/cases/extlib_gzip.xl','test/cases/extlib_gzip_progress.xl','release/win_x64/examples/extlibs/compression/gzip.xl',
    'release/win_x64/examples/extlibs/compression/gzip_basic.xl','release/win_x64/examples/extlibs/compression/gzip_basic.expected.txt',
    'release/win_x64/examples/extlibs/compression/gzip_c.c',
    'release/win_x64/extlibs/gzip/README.md','release/win_x64/extlibs/gzip/docs/site.html')
$paths += Get-ChildItem (Join-Path $Root 'release/win_x64/extlibs/gzip') -Recurse -File |
    ForEach-Object { $_.FullName.Substring($Root.Length + 1).Replace('\','/') }
$paths = @($paths | ForEach-Object { Join-Path $Root $_ })
$paths += @('xl.exe','xl.dll','xlc.dll') | ForEach-Object { Join-Path $RuntimeDirectory $_ }
$paths += Get-ChildItem (Join-Path $RuntimeDirectory 'include') -Recurse -File | ForEach-Object FullName
$paths += @($gcc,$python,(Get-Process -Id $PID).Path)
$includes = @('-Ilib/xrt','-Ilib/xruntime')
if ($XrtInclude) {
    $XrtInclude = (Resolve-Path -LiteralPath $XrtInclude).Path
    $includes = @("-I$XrtInclude")
    $paths += Join-Path $XrtInclude 'xrt.h'
    $paths += Join-Path $XrtInclude 'xruntime.h'
}
foreach ($path in @($paths | Sort-Object -Unique)) {
    $hashes[$path] = (Get-FileHash -LiteralPath $path).Hash
}

function Check([string]$Name, [string]$Program, [string[]]$Arguments, [int]$Seconds = 120, [int]$ExpectedExit = 0) {
    if ($null -eq $Arguments) {$Arguments=@()}
    $r = Invoke-ExtlibSmokeProcess $Program $Arguments $Root $Seconds $environment
    $checks.Add([ordered]@{name=$Name;program=$Program;arguments=$Arguments;expectedExit=$ExpectedExit;status=$r.status;exitCode=$r.exitCode;elapsedMs=$r.elapsedMs;stdout=$r.stdout;stderr=$r.stderr})
    $checks | ConvertTo-Json -Depth 8 | Set-Content (Join-Path $work 'checks.json') -Encoding UTF8
    if ($r.status -notin @('pass','fail') -or $r.exitCode -ne $ExpectedExit) { throw "$Name failed: $($r.status) exit=$($r.exitCode)`n$($r.stderr)`n$($r.stdout)" }
    Write-Host "[gzip] ${Name}: PASS"
    return $r.stdout.Replace("`r`n","`n").TrimEnd("`n")
}

$flags = @('-std=c11','-O2','-Wall','-Wextra','-Werror','-DXRT_MODULE_DIR_TEMP') + $includes
$packageFlags = $flags + @($manifest.artifact.xrtModules | ForEach-Object { "-D$_" })
$objects = @()
$outcome = 'failed'
$failure = ''
$owned = New-CodecWorkspace -Root $Root -Package gzip -WorkDirectory $WorkDirectory
try {
    $work = $owned.FullName
    $environment.TEMP = $environment.TMP = $environment.TMPDIR = $work
    $runtime = Join-Path $work 'runtime.o'
    $null = Check 'compiler-version' $gcc @('--version')
    $cc1 = Check 'compiler-cc1' $gcc @('-print-prog-name=cc1')
    $hashes[$cc1]=(Get-FileHash -LiteralPath $cc1).Hash
    $null = Check 'python-version' $python @('--version')
    foreach ($order in @('ALONE','CORE_FIRST','NATIVE_FIRST','XRT_FIRST')) {
        $null = Check "native-header-$order" $gcc ($flags + @("-DGZIP_$order",'-fsyntax-only',
            'release/win_x64/extlibs/gzip/test/native_header.c'))
    }
    foreach ($kind in @('compressor','decompressor')) {
        $name = "private_${kind}_negative"
        $commandArgs = @('check',"release/win_x64/extlibs/gzip/test/$name.xl")
        $result = Invoke-ExtlibSmokeProcess $xl $commandArgs $Root 90 $environment
        $checks.Add([ordered]@{name=$name;program=$xl;arguments=$commandArgs;status=$result.status;exitCode=$result.exitCode;elapsedMs=$result.elapsedMs;stdout=$result.stdout;stderr=$result.stderr})
        if ($result.status -ne 'fail' -or $result.exitCode -ne 1 -or
            !$result.stderr.Contains('updateNative') -or
            !$result.stderr.Contains('access')) {
            throw "$name did not report private access"
        }
        Write-Host "[gzip] ${name}: rejected as expected"
    }
    $null = Check 'runtime' $gcc ($flags + @('-DXRT_MODULE_DEFLATE','-DXRT_MODULE_INFLATE','-DXRT_MODULE_DIR','-DXRT_MODULE_FILE_WHOLE','-c','test/support/extlib_codec_runtime.c','-o',$runtime))
    $index = 0
    foreach ($source in $sources) {
        $object = Join-Path $work "source-$index.o"
        $null = Check "native-$index" $gcc ($packageFlags + @('-c',$source,'-o',$object))
        $objects += $object
        ++$index
    }
    $links = @($runtime,'-lWs2_32','-lAdvapi32','-lm')
    $test = 'release/win_x64/extlibs/gzip/test/test_gzip.c'
    $exe = Join-Path $work 'gzip-c.exe'
    $null = Check 'c-build' $gcc ($packageFlags + @('-DNDEBUG',$test) + $objects + $links + @('-o',$exe))
    $null = Check 'c-boundaries' $exe @()
    $stream = Join-Path $work 'gzip-stream.exe'
    $streamTest = 'release/win_x64/extlibs/gzip/test/test_gzip_stream.c'
    $null = Check 'stream-build' $gcc ($packageFlags + @('-DNDEBUG',$streamTest) + $objects + $links + @('-o',$stream))
    $null = Check 'stream-boundaries' $stream @()
    $null = Check 'stream-jit' $xl (@('run',$streamTest) + $sources + @('--inc-path','lib/xrt','--inc-path','lib/xruntime'))
    $cargs = $sources + @('--inc-path','lib/xrt','--inc-path','lib/xruntime',
        '--inc-path','release/win_x64/extlibs/gzip/include')
    $streamAot = Join-Path $work 'gzip-stream.aot.exe'
    $null = Check 'stream-aot-build' $xl (@('build',$streamTest) + $cargs + @('-o',$streamAot))
    $null = Check 'stream-aot' $streamAot @()
    foreach ($name in @('io_errors_c','file_rollback_c')) {
        $source = "release/win_x64/extlibs/gzip/test/$name.c"
        $binary = Join-Path $work "$name.exe"
        $null = Check "$name-build" $gcc ($packageFlags + @($source) + $objects + $links + @('-o',$binary))
        $null = Check $name $binary @()
        [string[]]$extra=@()
        if ($name -ne 'io_errors_c') {$extra=$cargs}
        $null = Check "$name-jit" $xl (@('run',$source) + $extra)
        $aot = Join-Path $work "$name.aot.exe"
        $null = Check "$name-aot-build" $xl (@('build',$source) + $extra + @('-o',$aot))
        $null = Check "$name-aot" $aot @()
    }
    $interop = Join-Path $work 'gzip-interop.exe'
    $null = Check 'interop-build' $gcc ($packageFlags + @('release/win_x64/extlibs/gzip/test/gzip_interop.c') + $objects + $links + @('-o',$interop))
    $null = Check 'python-zlib-interop' $python @('tools/check_extlib_gzip_interop.py',$interop,(Join-Path $work 'interop'))
    $allocation = Join-Path $work 'gzip-alloc.exe'
    $null = Check 'allocation-build' $gcc ($packageFlags + @('-DNDEBUG','release/win_x64/extlibs/gzip/test/test_gzip_alloc.c') + $objects + $links + @('-o',$allocation))
    $null = Check 'allocation' $allocation @()
    $null = Check 'c-jit' $xl (@('run',$test) + $sources + @('--inc-path','lib/xrt','--inc-path','lib/xruntime'))
    $fileTest = Join-Path $work 'file-allocation.exe'
    $null = Check 'file-allocation-build' $gcc ($packageFlags + @('-DNDEBUG','-Itest/cases',
        '-Irelease/win_x64/extlibs/gzip/include','release/win_x64/extlibs/gzip/test/file_allocation_dll.c') +
        $objects + $links + @('-o',$fileTest))
    $null = Check 'file-allocation' $fileTest @((Join-Path $work ('files-'+[Guid]::NewGuid().ToString('N'))))
    $probe = Join-Path $work 'file-allocation.c'
    $fixture = (Join-Path $Root 'test/cases/extlib_codec_file_allocation.c').Replace('\','/')
    [IO.File]::WriteAllText($probe,"#define TEST_CODEC_GZIP`n#include `"$fixture`"`n",$utf8)
    $null = Check 'file-allocation-jit' $xl (@('run',$probe) + $cargs + @('--',(Join-Path $work ('jit-files-'+[Guid]::NewGuid().ToString('N')))))
    $null = Check 'file-ops-jit' $xl @('run','release/win_x64/extlibs/gzip/test/file_ops.xl')
    $fileOps = Join-Path $work 'file-ops.exe'
    $null = Check 'file-ops-build' $xl @('build','release/win_x64/extlibs/gzip/test/file_ops.xl','-o',$fileOps)
    $null = Check 'file-ops-aot' $fileOps @()
    $fileAot = Join-Path $work 'file-allocation-aot.exe'
    $null = Check 'file-allocation-aot-build' $xl (@('build',$probe) + $cargs + @('-o',$fileAot))
    $null = Check 'file-allocation-aot' $fileAot @((Join-Path $work ('aot-files-'+[Guid]::NewGuid().ToString('N'))))
    $central = 'release/win_x64/examples/extlibs/compression/gzip_c.c'
    $centralOutput = Check 'central-c-jit' $xl @('run',$central)
    $binary = Join-Path $work 'gzip-central-c.exe'
    $null = Check 'central-c-build' $xl @('build',$central,'-o',$binary)
    $centralAot = Check 'central-c-aot' $binary @()
    if ($centralOutput -cne 'gzip C example: PASS' -or $centralAot -cne $centralOutput) {
        throw 'central gzip C example output mismatch'
    }
    foreach ($name in @('extlib_gzip','extlib_gzip_progress')) {
        $case = "test/cases/$name.xl"
        $binary = Join-Path $work "$name.exe"
        $null = Check "$name-jit" $xl @('run',$case)
        $null = Check "$name-build" $xl @('build',$case,'-o',$binary)
        $null = Check "$name-aot" $binary @()
    }
    $errorCase = 'release/win_x64/extlibs/gzip/test/error_dispatch.xl'
    $errorBinary = Join-Path $work 'error-dispatch.exe'
    $null = Check 'error-dispatch-jit' $xl @('run',$errorCase)
    $null = Check 'error-dispatch-build' $xl @('build',$errorCase,'-o',$errorBinary)
    $null = Check 'error-dispatch-aot' $errorBinary @()
    $decls = @()
    foreach ($name in @('extlib_gzip','extlib_gzip_progress')) {
        $module = Join-Path $work "$name.c"
        $null = Check "$name-cgen" $xl @('cgen',"test/cases/$name.xl",'--emit',$module)
        $decls += @(Get-Content $module -Encoding UTF8 | Where-Object { $_ -match '^extern .*\bxgzip_[a-z_]+\(' })
    }
    $decls = @($decls | Sort-Object -Unique)
    $source = Get-Content (Join-Path $Root 'release/win_x64/extlibs/gzip/src/gzip.xl') -Raw -Encoding UTF8
    $expected = @([regex]::Matches($source,'extern "(xgzip_[a-z_]+)"') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
    $actual = @([regex]::Matches(($decls -join "`n"),'\bxgzip_[a-z_]+(?=\()') | ForEach-Object Value | Sort-Object -Unique)
    if (@(Compare-Object $expected $actual).Count -ne 0 -or $decls.Count -ne $expected.Count) {
        throw "Gzip generated ABI coverage incomplete: expected $($expected.Count), got $($decls.Count)"
    }
    $abi = Join-Path $work 'abi.c'
    [IO.File]::WriteAllText($abi,"#include <stdint.h>`n#include `"gzip_native.h`"`n" + ($decls -join "`n"),$utf8)
    $null = Check 'generated-prototypes' $gcc ($packageFlags + @('-Irelease/win_x64/extlibs/gzip/include','-fsyntax-only',$abi))
    $wrong = Join-Path $work 'wrong-abi.c'
    $abiText = [IO.File]::ReadAllText($abi)
    $wrongText = $abiText.Replace('void* xgzip_compress(', 'int xgzip_compress(')
    if ($wrongText -ceq $abiText) {throw 'Missing ABI negative anchor'}
    [IO.File]::WriteAllText($wrong,$wrongText,$utf8)
    $null = Check 'wrong-return-must-reject' $gcc ($packageFlags + @('-Irelease/win_x64/extlibs/gzip/include','-fsyntax-only',$wrong)) -ExpectedExit 1
    if ($checks[-1].stderr -notmatch 'conflicting types' -or $checks[-1].stderr -notmatch 'xgzip_compress') {throw 'Unrelated ABI rejection'}
    foreach ($name in @('gzip','gzip_basic')) {
        $case = "release/win_x64/examples/extlibs/compression/$name.xl"
        $text = Check "$name-example-jit" $xl @('run',$case)
        if ($name -eq 'gzip_basic') { $xlangOutput = $text }
        $binary = Join-Path $work "$name-example.exe"
        $null = Check "$name-example-build" $xl @('build',$case,'-o',$binary)
        $aot = Check "$name-example-aot" $binary @()
        if ($aot -cne $text) { throw "$name JIT/AOT example output differs" }
    }
    $example = 'release/win_x64/extlibs/gzip/examples/basic.c'
    $binary = Join-Path $work 'gzip-c-example.exe'
    $null = Check 'c-example-build' $gcc ($packageFlags + @($example) + $objects + $links + @('-o',$binary))
    $cOutput = Check 'c-example' $binary @()
    $jitOutput = Check 'c-example-jit' $xl @('run',$example)
    $binary = Join-Path $work 'gzip-c-example-tcc.exe'
    $null = Check 'c-example-aot-build' $xl @('build',$example,'-o',$binary)
    $cAot = Check 'c-example-aot' $binary @()
    $helperOutput = Check 'c-example-package-runner' (Get-Process -Id $PID).Path @('-NoProfile','-File','tools/run_extlib_c.ps1','-Package','gzip','-Source',$example,'-RuntimeDirectory',$RuntimeDirectory)
    $expectedOutput = [IO.File]::ReadAllText((Join-Path $Root 'release/win_x64/examples/extlibs/compression/gzip_basic.expected.txt')).Replace("`r`n","`n").TrimEnd("`n")
    if ($cOutput -cne $expectedOutput -or $jitOutput -cne $expectedOutput -or $xlangOutput -cne $expectedOutput -or
        $cAot -cne $expectedOutput -or $helperOutput -cne $expectedOutput) {
        throw 'C/xlang examples differ from the common golden output'
    }
    $golden = [IO.File]::ReadAllText((Join-Path $Root 'release/win_x64/extlibs/gzip/examples/file_transaction.expected.txt')).Replace("`r`n","`n").TrimEnd("`n")
    $binary = Join-Path $work 'transaction-gcc.exe'
    $null = Check 'transaction-c-build' $gcc ($packageFlags + @('release/win_x64/extlibs/gzip/examples/file_transaction_c.c') + $objects + $links + @('-o',$binary))
    if ((Check 'transaction-c' $binary @()) -cne $golden) {throw 'C transaction example differs'}
    foreach ($name in @('file_transaction.xl','file_transaction_c.c')) {
        $source = "release/win_x64/extlibs/gzip/examples/$name"
        if ((Check "$name-jit" $xl @('run',$source)) -cne $golden) {throw "$name differs"}
        $binary = Join-Path $work "$name.exe"
        $null = Check "$name-build" $xl @('build',$source,'-o',$binary)
        if ((Check "$name-aot" $binary @()) -cne $golden) {throw "$name AOT differs"}
    }
    Write-Host '[gzip] runtime/ABI and fourteen ordinary AOT paths: PASS'
    $boundaries = [Collections.Generic.List[string]]::new()
    try {$null = Check 'closed-rollback' (Join-Path $work 'file_rollback_c.exe') @('--closed')}
    catch {$boundaries.Add($_.Exception.Message)}
    try {$null = Check 'top-level-lifecycle' (Get-Process -Id $PID).Path @('-NoProfile','-ExecutionPolicy','Bypass',
        '-File','tools/check_extlib_native_globals.ps1','-Root',$Root,'-RuntimeDirectory',$RuntimeDirectory,
        '-Package','gzip') 360}
    catch {$boundaries.Add($_.Exception.Message)}
    if ($boundaries.Count) {throw ($boundaries -join "`n")}
    $outcome = 'passed'
} catch {
    $failure = $_.Exception.Message
    throw
} finally {
    try {
        $changed = @($hashes.Keys | Where-Object { !(Test-Path -LiteralPath $_) -or (Get-FileHash -LiteralPath $_).Hash -ne $hashes[$_] })
        $changed += @(Get-ChildItem (Join-Path $Root 'release/win_x64/extlibs/gzip') -Recurse -File | Where-Object { $_.Extension -in @('.c','.h','.xl','.json') -and !$hashes.Contains($_.FullName) } | ForEach-Object FullName)
        if ($changed.Count) { $outcome = 'invalid-input-change' }
        $report = [ordered]@{date=(Get-Date).ToString('o');outcome=$outcome;failure=$failure;scope='Windows C/zlib interop, allocation failures, xlang/C JIT/AOT, callbacks and transactional files, generated prototype coverage, tutorials and paired golden output';cRuntimeOverride=$XrtInclude;runtimeDirectory=$RuntimeDirectory;environment=$environment;runtimeNote='XrtInclude overrides independent GCC C only. XL JIT/AOT use RuntimeDirectory and its embedded runtime.';inputs=$hashes;changedInputs=$changed;checks=@($checks.ToArray())}
        Write-CodecReport -Work $work -Report $report
        if ($changed.Count) { throw 'Inputs changed during gzip gate' }
    } finally {
        Remove-CodecWorkspace $owned
    }
}
