[CmdletBinding()]
param(
    [ValidateSet("Build","Check","All")]
    [string] $Action = "All"
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$sdk = Join-Path $root "release\win_x64"
if ($env:XLANG_HOME) { $sdk = (Resolve-Path $env:XLANG_HOME).Path }
$xl = Join-Path $sdk "xl.exe"
$out = Join-Path $root "build\showcase\tidepost"
if ($env:XL_SHOWCASE_WORK) { $out = Join-Path $env:XL_SHOWCASE_WORK "tidepost" }
$desktop = Join-Path $out "desktop"
$exe = Join-Path $desktop "tidepost.exe"

function Invoke-TideProcess([string] $File, [string[]] $Parameters) {
    & $File @Parameters | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Exit $LASTEXITCODE from $File" }
}

function Get-TideFrameDigest([byte[]] $Bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        return [Convert]::ToBase64String($sha.ComputeHash($Bytes))
    } finally {
        $sha.Dispose()
    }
}

function Test-TideFrames([string] $Path) {
    $digests = [Collections.Generic.HashSet[string]]::new()
    foreach ($name in "start","mail","won","current","trust","loading","aurora","dry","hint") {
        $file = Join-Path $Path "$name.rgba"
        $bytes = [IO.File]::ReadAllBytes($file)
        if ($bytes.Length -ne 1200*784*4) { throw "Bad size for $name" }
        $sea = 4*(1200*186+54)
        if ($bytes[0] -gt 35 -or $bytes[$sea] -gt 110 -or $bytes[$sea+3] -ne 255) {
            throw "Missing sky or sea in $name"
        }
        if ($name -eq "start" -and ($bytes[$sea+1] -ne 79 -or $bytes[$sea+2] -ne 105)) {
            throw "First frame missing the harbor"
        }
        $null = $digests.Add((Get-TideFrameDigest $bytes))
    }
    if ($digests.Count -ne 9) { throw "Repeated frame" }
    Write-Output "Nine distinct sea views OK"
}

$previousExtensions = $env:PATHEXT
$encoding = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
    if (($env:PATHEXT -split ";") -notcontains ".EXE") { $env:PATHEXT = ".EXE;" + $env:PATHEXT }
    if ($Action -in "Build","All") {
        New-Item -ItemType Directory -Force -Path $desktop | Out-Null
        Invoke-TideProcess $xl @("build","$PSScriptRoot\tidepost.xlp","--cc","clang","-O0","-o",$exe)
        foreach ($part in "base","aurora") {
            $dest = Join-Path $desktop "assets\$part"
            New-Item -ItemType Directory -Force -Path $dest | Out-Null
            Get-ChildItem -LiteralPath "$PSScriptRoot\assets\$part" -File | Copy-Item -Destination $dest -Force
        }
        $fonts = Join-Path $desktop "assets\fonts"
        New-Item -ItemType Directory -Force -Path $fonts | Out-Null
        foreach ($name in "NotoSansMonoCJKsc-Regular.otf","LICENSE","COPYRIGHT.txt","source.json") {
            Copy-Item -LiteralPath "$sdk\data\fonts\$name" -Destination $fonts -Force
        }
        Write-Output $exe
    }
    if ($Action -in "Check","All") {
        Invoke-TideProcess $xl @("run","$PSScriptRoot\check.xl","--","$PSScriptRoot\assets",$xl)
        if (-not (Test-Path -LiteralPath $exe)) { throw "Run build.ps1 Build first" }
        $frames = Join-Path $out ("views-" + [Guid]::NewGuid().ToString("N"))
        Invoke-TideProcess $exe @("check-ui",$frames,$xl)
        Test-TideFrames $frames
        Write-Output $frames
    }
} finally {
    $env:PATHEXT = $previousExtensions
    [Console]::OutputEncoding = $encoding
}
