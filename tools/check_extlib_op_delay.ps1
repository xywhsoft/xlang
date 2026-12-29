param([string]$WorkRoot = [IO.Path]::GetTempPath())

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot 'extlib_smoke_process.ps1')
$xl = Join-Path $root 'release/win_x64/xl.exe'
$source = 'release/win_x64/extlibs/op/test/delay.xl'
$native = 'release/win_x64/extlibs/op/test/delay_native.c'
$shell = Join-Path $env:WINDIR 'System32/WindowsPowerShell/v1.0/powershell.exe'

# A regression can make the overflow case sleep for years. Bound the whole process tree.
function Test-DelayStep([string]$label, [string]$program, [string[]]$arguments, [bool]$checkOutput) {
    $result = Invoke-ExtlibSmokeProcess $program $arguments $root 90
    if ($result.status -ne 'pass') {
        throw "$label $($result.status) exit=$($result.exitCode) $($result.stderr)"
    }
    if ($checkOutput -and $result.stdout.TrimEnd([char[]]"`r`n") -cne 'op delay: PASS') {
        throw "$label unexpected output $($result.stdout)"
    }
    Write-Host "[op] $label passed"
}

$parent = [IO.Path]::GetFullPath($WorkRoot).TrimEnd([char[]]'\/') + [IO.Path]::DirectorySeparatorChar
$name = 'op_delay_' + [guid]::NewGuid().ToString('N')
$work = Join-Path $parent $name
$program = Join-Path $work 'delay.exe'
[IO.Directory]::CreateDirectory($work) | Out-Null
try {
    Test-DelayStep 'C' $shell @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
        (Join-Path $PSScriptRoot 'run_extlib_c.ps1'), 'op', $native) $true
    Test-DelayStep 'JIT' $xl @('run', $source) $true
    Test-DelayStep 'build' $xl @('build', $source, '-o', $program) $false
    Test-DelayStep 'standalone' $program @() $true
} finally {
    $item = Get-Item -LiteralPath $work -Force
    if (![string]::Equals($item.FullName, ($parent + $name), [StringComparison]::OrdinalIgnoreCase) -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unsafe op delay cleanup path: $work"
    }
    Remove-Item -LiteralPath $item.FullName -Recurse -Force
}
