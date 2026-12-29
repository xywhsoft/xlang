[CmdletBinding()]
param(
    [ValidateSet("Run","Check","Build","Verify")]
    [string]$Mode = "Run"
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path
$sdk = Join-Path $root "release\win_x64"
$xl = Join-Path $sdk "xl.exe"
$out = Join-Path $root "build\showcase\assistant"
if ($env:XL_SHOWCASE_WORK) { $out = Join-Path $env:XL_SHOWCASE_WORK "assistant" }
$counter = Join-Path $out "counter.exe"
$entry = Join-Path $PSScriptRoot "ink.xlp"

function Invoke-InkStep([string]$File, [string[]]$Arguments) {
    # xl.exe and XGE applications may use the Windows GUI subsystem.
    & $File @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Ink step failed ($LASTEXITCODE) $File $Arguments" }
}

function Copy-InkPackages([string]$Folder, [bool]$Static) {
    $source = Join-Path $sdk "extlibs"
    $graphics = $source
    if ($Static) { $graphics = Join-Path $sdk "toolchains\targets\win_x64\extlibs" }
    New-Item -ItemType Directory -Force -Path $Folder | Out-Null
    foreach ($name in "xge","xui","_xge_native") {
        Copy-Item -LiteralPath (Join-Path $graphics $name) -Destination $Folder -Recurse -Force
    }
    foreach ($name in "_common","xlang_extlib_runtime.h","xlang_extlib_error.h") {
        Copy-Item -LiteralPath (Join-Path $source $name) -Destination $Folder -Recurse -Force
    }
    Copy-Item -LiteralPath (Join-Path $root "lib\bindings\xllm") -Destination $Folder -Recurse -Force
}

Push-Location $root
$oldExtensions = $env:PATHEXT
try {
    if (($env:PATHEXT -split ";") -notcontains ".EXE") { $env:PATHEXT = ".EXE;" + $env:PATHEXT }
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    Invoke-InkStep $xl @("build","$PSScriptRoot\counter.xl","-o",$counter)

    if ($Mode -ne "Build") {
        $live = Join-Path $out "jitlibs"
        Copy-InkPackages $live $false
        if ($Mode -eq "Run") {
            Invoke-InkStep $xl @("run",$entry,"--extlibs",$live)
            return
        }
        Invoke-InkStep $xl @("run","$PSScriptRoot\check_library.xl")
        foreach ($name in "check_mcp","check_session","check_stream") {
            Invoke-InkStep $xl @("run","$PSScriptRoot\$name.xl","--extlibs",$live,"--",$counter)
        }
        Invoke-InkStep $xl @("run",$entry,"--extlibs",$live,"--","check")
    }

    if ($Mode -in "Build","Verify") {
        $native = Join-Path $out "extlibs"
        Copy-InkPackages $native $true
        $flags = @("--extlibs",$native,"--cc","clang","-O0")
        $ink = Join-Path $out "ink.exe"
        Invoke-InkStep $xl (@("build",$entry) + $flags + @("-o",$ink))
        Invoke-InkStep $ink @("check")
        if ($Mode -eq "Verify") {
            $stream = Join-Path $out "check_stream.exe"
            Invoke-InkStep $xl (@("build","$PSScriptRoot\check_stream.xl") + $flags + @("-o",$stream))
            Invoke-InkStep $stream @($counter)
        }
    }
} finally {
    $env:PATHEXT = $oldExtensions
    Pop-Location
}
