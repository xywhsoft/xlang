[CmdletBinding()]
param(
    [ValidateSet("Run","Check","Windows","Android","Clipboard","All")]
    [string]$Mode = "Run"
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path
$sdk = Join-Path $root "release\win_x64"
$xl = Join-Path $sdk "xl.exe"
$out = Join-Path $root "build\showcase\ledger"
if ($env:XL_SHOWCASE_WORK) { $out = Join-Path $env:XL_SHOWCASE_WORK "ledger" }
$project = Join-Path $PSScriptRoot "ledger.xlp"
$tools = Join-Path $sdk "toolchains\apk"

function Invoke-LedgerStep([string]$File, [string[]]$Arguments) {
    & $File @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Ledger step failed ($LASTEXITCODE) $File $Arguments" }
}

function Copy-LedgerFonts([string]$Folder) {
    New-Item -ItemType Directory -Force -Path $Folder | Out-Null
    foreach ($name in "NotoSansMonoCJKsc-Regular.otf","COPYRIGHT.txt","LICENSE","source.json") {
        Copy-Item -LiteralPath "$sdk\data\fonts\$name" -Destination $Folder -Force
    }
}

$previous = $env:PATHEXT
$encoding = [Console]::OutputEncoding
Push-Location $root
try {
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
    if (($env:PATHEXT -split ";") -notcontains ".EXE") { $env:PATHEXT = ".EXE;" + $env:PATHEXT }
    New-Item -ItemType Directory -Force -Path $out | Out-Null
    if ($Mode -eq "Run") {
        Invoke-LedgerStep $xl @("run",$project)
    }
    if ($Mode -in "Check","All") {
        Invoke-LedgerStep $xl @("run","$PSScriptRoot\check.xl")
        Invoke-LedgerStep $xl @("run",$project,"--","check")
    }
    if ($Mode -in "Windows","All") {
        $desktop = Join-Path $out "desktop"
        Copy-LedgerFonts $desktop
        Invoke-LedgerStep $xl @("build",$project,"--cc","clang","-O0","-o","$desktop\ledger.exe")
        Invoke-LedgerStep "$desktop\ledger.exe" @("check")
        Write-Output "$desktop\ledger.exe"
    }
    if ($Mode -in "Android","All") {
        $tag = [Guid]::NewGuid().ToString("N")
        $assets = Join-Path $out ("android-" + $tag)
        Copy-LedgerFonts $assets
        $file = Join-Path $out ("Yuejian-" + $tag + ".apk")
        $label = [string][char]0x6708 + [char]0x7B3A
        $builder = Join-Path $root "tools\build_android_apk.py"
        $options = @("--compile-timeout","1800")
        if (-not (Test-Path -LiteralPath $builder -PathType Leaf)) {
            $builder = Join-Path $tools "build_android_apk.py"
            $options = @()
        }
        Invoke-LedgerStep "$tools\python\python.exe" (@("-I",$builder,$project,
            "--application-id","org.xlang.showcase.ledger","--label",$label,"--graphics",
            "--assets",$assets,"--debug-keystore","$out\debug.jks","-o",$file) + $options)
        Write-Output $file
    }
    if ($Mode -eq "Clipboard") {
        $runner = Join-Path $out "station.exe"
        $fixture = Join-Path $PSScriptRoot "check_transfer.xl"
        $program = Join-Path $out "check_transfer.exe"
        Invoke-LedgerStep "gcc.exe" @("-std=c11","-O2","$sdk\extlibs\clipboard\test\isolated_runner.c","-o",$runner,"-luser32")
        Invoke-LedgerStep $xl @("build",$fixture,"-o",$program)
        $old = $env:XL_APP_ISOLATED_STATION
        try {
            $env:XL_APP_ISOLATED_STATION = "1"
            Invoke-LedgerStep $runner @($program,$fixture,$out,"--binary","--stdout")
        } finally {
            $env:XL_APP_ISOLATED_STATION = $old
        }
    }
} finally {
    Pop-Location
    $env:PATHEXT = $previous
    [Console]::OutputEncoding = $encoding
}
