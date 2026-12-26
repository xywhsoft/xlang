param([string]$Root = '')
$ErrorActionPreference = 'Stop'
if (!$Root) { $Root = Split-Path -Parent $PSScriptRoot }
$Root = (Resolve-Path -LiteralPath $Root).Path
. (Join-Path $PSScriptRoot 'extlib_smoke_process.ps1')
$xl = Join-Path $Root 'release/win_x64/xl.exe'
$gcc = (Get-Command gcc -CommandType Application -ErrorAction Stop).Source
$work = Join-Path $Root 'build/test/murmur3_guard'
[IO.Directory]::CreateDirectory($work) | Out-Null
$utf8 = [Text.UTF8Encoding]::new($false)
$checks = [Collections.Generic.List[object]]::new()
$hashes = [ordered]@{}
$manifest = Get-Content (Join-Path $Root 'release/win_x64/extlibs/murmur3/xlang.package.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$sources = @($manifest.artifact.cSources | ForEach-Object { "release/win_x64/extlibs/murmur3/$_" })
$cases = @('extlib_murmur3','extlib_murmur3_progress')
function Inputs {
    @('.gitattributes','release/win_x64/xl.exe','release/win_x64/xl.dll','release/win_x64/xlc.dll','lib/xrt/xrt.h','lib/xruntime/xruntime.h',
      'release/win_x64/include/xrt_decl.h','release/win_x64/include/xruntime_decl.h','test/support/extlib_codec_runtime.c',
      'tools/check_extlib_murmur3.ps1','tools/check_extlib_murmur3.sh','tools/extlib_smoke_process.ps1',
      'tools/xlir_native_process.ps1','tools/run_extlib_c.ps1','test/featured_extlibs.json','test/suites/11_featured_extlibs_rc.bat',
      'release/win_x64/examples/extlibs/algo/murmur3.xl','release/win_x64/examples/extlibs/algo/murmur3_basic.xl','release/win_x64/examples/extlibs/algo/murmur3_basic.expected.txt','release/win_x64/examples/extlibs/algo/murmur3.expected.txt') +
      @($cases | ForEach-Object { "test/cases/$_.xl" }) +
      @(Get-ChildItem (Join-Path $Root 'release/win_x64/extlibs/murmur3') -Recurse -File |
        ForEach-Object { $_.FullName.Substring($Root.Length + 1).Replace('\','/') }) | Sort-Object -Unique
}
foreach ($path in @(Inputs)) { $hashes[$path] = (Get-FileHash -LiteralPath (Join-Path $Root $path)).Hash }
function Check([string]$Name, [string]$Program, [string[]]$Arguments, [int]$Seconds = 120) {
    $r = Invoke-ExtlibSmokeProcess $Program $Arguments $Root $Seconds
    $checks.Add([ordered]@{name=$Name;program=$Program;arguments=$Arguments;status=$r.status;exitCode=$r.exitCode;elapsedMs=$r.elapsedMs;stdout=$r.stdout;stderr=$r.stderr})
    if ($r.status -ne 'pass') { throw "$Name failed: $($r.stderr)`n$($r.stdout)" }
    Write-Host "[murmur3] ${Name}: PASS"
    return $r.stdout.Replace("`r`n","`n").TrimEnd("`n")
}
$flags = @('-std=c11','-O2','-Wall','-Wextra','-Werror','-Ilib/xrt','-Ilib/xruntime')
$baseFlags = $flags
$flags += @($manifest.artifact.xrtModules | ForEach-Object { "-D$_" })
$objects = @()
$runtime = Join-Path $work 'runtime.o'
$outcome = 'failed'
$decls = @()
try {
    $pkg = Join-Path $Root 'release/win_x64/extlibs/murmur3'
    $null = Check 'runtime' $gcc ($baseFlags + @('-DXRT_MODULE_THREAD','-DXRT_MODULE_ATOMIC','-DXRT_MODULE_CODEC_HEX','-DXRT_MODULE_BUFFER','-DXRT_MODULE_DIR','-DXRT_MODULE_FILE_WHOLE','-c','test/support/extlib_codec_runtime.c','-o',$runtime))
    for ($i=0; $i -lt $sources.Count; ++$i) {
        $obj = Join-Path $work "source-$i.o"
        $null = Check "native-$i" $gcc ($flags + @('-c',$sources[$i],'-o',$obj))
        $objects += $obj
    }
    $links = @($runtime,'-lWs2_32','-lAdvapi32','-lm')
    $standalone = Join-Path $work 'standalone.exe'
    $null = Check 'standalone-build' $gcc ($baseFlags + @('release/win_x64/extlibs/murmur3/test/test_murmur3_standalone.c',$objects[0],$objects[1],'-lWs2_32','-lAdvapi32','-lm','-o',$standalone))
    $null = Check 'standalone' $standalone @()
    foreach ($name in @('test_murmur3','test_murmur3_native')) {
        $selected = if ($name -eq 'test_murmur3') { @() } else { $objects }
        $binary = Join-Path $work "$name.exe"
        $null = Check "$name-build" $gcc ($flags + @("release/win_x64/extlibs/murmur3/test/$name.c") + $selected + $links + @('-o',$binary))
        $null = Check $name $binary @()
    }
    $core = 'release/win_x64/extlibs/murmur3/test/test_murmur3.c'
    $null = Check 'core-c-jit' $xl @('run',$core,'--inc-path','lib/xrt')
    $null = Check 'core-c-package-runner' (Get-Process -Id $PID).Path @('-NoProfile','-ExecutionPolicy','Bypass','-File','tools/run_extlib_c.ps1','-Package','murmur3','-Source',$core)
    foreach ($name in $cases) {
        $case = "test/cases/$name.xl"; $binary = Join-Path $work "$name.exe"; $module = Join-Path $work "$name.c"
        $null = Check "$name-jit" $xl @('run',$case)
        $null = Check "$name-build" $xl @('build',$case,'-o',$binary)
        $null = Check "$name-aot" $binary @()
        $null = Check "$name-cgen" $xl @('cgen',$case,'--emit',$module)
        $decls += @(Get-Content $module -Encoding UTF8 | Where-Object { $_ -match '^extern .*\bxmurmur3_[a-z0-9_]+\(' })
    }
    $decls = @($decls | Sort-Object -Unique)
    $source = Get-Content (Join-Path $pkg 'src/murmur3.xl') -Raw -Encoding UTF8
    $expected = @([regex]::Matches($source,'extern "(xmurmur3_[a-z0-9_]+)"') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
    $actual = @([regex]::Matches(($decls -join "`n"),'\bxmurmur3_[a-z0-9_]+(?=\()') | ForEach-Object Value | Sort-Object -Unique)
    if (@(Compare-Object $expected $actual).Count -or $decls.Count -ne $expected.Count) { throw 'Generated ABI coverage incomplete' }
    $abi = Join-Path $work 'abi.c'
    [IO.File]::WriteAllText($abi,"#define XRT_MODULE_VALUE`n#include <stdint.h>`n#include `"murmur3_native.h`"`n"+($decls -join "`n"),$utf8)
    $null = Check 'generated-prototypes' $gcc ($flags + @('-Irelease/win_x64/extlibs/murmur3/include','-fsyntax-only',$abi))

    foreach ($name in @('murmur3','murmur3_basic')) {
        $golden = [IO.File]::ReadAllText((Join-Path $Root "release/win_x64/examples/extlibs/algo/$name.expected.txt")).Replace("`r`n","`n").TrimEnd("`n")
        $case = "release/win_x64/examples/extlibs/algo/$name.xl"; $binary = Join-Path $work "$name-example.exe"
        $output = Check "$name-example-jit" $xl @('run',$case)
        $null = Check "$name-example-build" $xl @('build',$case,'-o',$binary)
        $aot = Check "$name-example-aot" $binary @()
        if ($output -cne $aot -or $output -cne $golden) { throw 'Language example output mismatch' }
    }
    foreach ($name in @('basic','files')) {
        $stem = if ($name -eq 'basic') { 'murmur3_basic' } else { 'murmur3' }
        $golden = [IO.File]::ReadAllText((Join-Path $Root "release/win_x64/examples/extlibs/algo/$stem.expected.txt")).Replace("`r`n","`n").TrimEnd("`n")
        $example = "release/win_x64/extlibs/murmur3/examples/$name.c"; $binary = Join-Path $work "c-$name.exe"
        $null = Check "c-$name-build" $gcc ($flags + @($example) + $objects + $links + @('-o',$binary))
        $c = Check "c-$name" $binary @()
        $jit = Check "c-$name-jit" $xl (@('run',$example) + $sources + @('--inc-path','lib/xrt','--inc-path','lib/xruntime'))
        $binary = Join-Path $work "c-$name-tcc.exe"
        $null = Check "c-$name-aot-build" $xl (@('build',$example) + $sources + @('--inc-path','lib/xrt','--inc-path','lib/xruntime','-o',$binary))
        $aot = Check "c-$name-aot" $binary @()
        if ($c -cne $golden -or $jit -cne $golden -or $aot -cne $golden) { throw 'C/XL golden output mismatch' }
    }
    if (@(Compare-Object @($hashes.Keys) @(Inputs)).Count) { throw 'Input file set changed' }
    foreach ($path in $hashes.Keys) {
        if ((Get-FileHash -LiteralPath (Join-Path $Root $path)).Hash -ne $hashes[$path]) { throw "Input changed: $path" }
    }
    $outcome = 'passed'
} finally {
    $report = [ordered]@{date=(Get-Date).ToString('o');outcome=$outcome;scope='MurmurHash3 x86_32/x64_128: 576 upstream known-answer vectors x 8 alignments, splits, unsigned seeds, UTF-8/Buffer, state/readers/callbacks, exact generated ABI, four independent threads, ordinary/temp allocation failures, paired C/XL JIT/AOT/GCC examples; not Linux XL, big-endian, 32-bit/ARM or performance certification';generatedPrototypes=$decls.Count;inputs=$hashes;checks=@($checks.ToArray())}
    [IO.File]::WriteAllText((Join-Path $work 'results.json'),($report | ConvertTo-Json -Depth 8),$utf8)
}
