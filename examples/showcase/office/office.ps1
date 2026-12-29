[CmdletBinding()]
param(
    [ValidateSet("Demo","Run","Check")]
    [string]$Mode = "Demo",
    [string]$Workbook,
    [string]$OutputFolder,
    [string]$Python = $env:OFFICE_PYTHON,
    [string]$Browser = $env:XCDP_BROWSER
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path
$xl = Join-Path $root "release\win_x64\xl.exe"
$entry = Join-Path $PSScriptRoot "office.xlp"
if (-not $Browser) {
    foreach ($candidate in "$env:ProgramFiles\Google\Chrome\Application\chrome.exe",
        "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe") {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $Browser = $candidate
            break
        }
    }
}
if (-not $Python) {
    $found = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($found) { $Python = $found.Source }
}
if (-not $Python -or -not $Browser) { throw "Specify -Python and -Browser with absolute executable paths." }
$Python = (Resolve-Path -LiteralPath $Python).Path
$Browser = (Resolve-Path -LiteralPath $Browser).Path
if ($Mode -eq "Run") {
    if (-not $Workbook) { throw "Specify -Workbook orders.xlsx." }
    $Workbook = (Resolve-Path -LiteralPath $Workbook).Path
}
if (-not $OutputFolder) {
    $base = Join-Path $root "build\showcase\office"
    New-Item -ItemType Directory -Force -Path $base | Out-Null
    $OutputFolder = Join-Path $base ("batch-" + [Guid]::NewGuid().ToString("N"))
}
$OutputFolder = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFolder)
if (Test-Path -LiteralPath $OutputFolder) { throw "Output folder already exists." }

function Invoke-OfficeCheck([string[]]$Arguments, [int]$Expected = 0) {
    & $xl @Arguments | Out-Host
    if ($LASTEXITCODE -ne $Expected) { throw "Office step exited with $LASTEXITCODE. Expected $Expected." }
}

$previous = $env:PATHEXT
$previousEncoding = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
    if (($env:PATHEXT -split ";") -notcontains ".EXE") { $env:PATHEXT = ".EXE;" + $env:PATHEXT }
    & $Python -I -c "import pypdf" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Install pypdf in the specified Python environment." }
    if ($Mode -eq "Run") {
        & $xl run $entry -- run $Workbook $OutputFolder $Python $Browser | Out-Host
        $code = $LASTEXITCODE
        $report = Join-Path $OutputFolder "report.html"
        if (Test-Path -LiteralPath $report -PathType Leaf) { Write-Output $report }
        exit $code
    }
    if ($Mode -eq "Check") {
        Invoke-OfficeCheck @("run","$PSScriptRoot\check_orders.xl")
        Invoke-OfficeCheck @("run","$PSScriptRoot\check_proofs.xl","--",$Python)
    }
    Invoke-OfficeCheck @("run",$entry,"--","demo",$OutputFolder,$Python,$Browser)
    Write-Output (Join-Path $OutputFolder "results\report.html")
    if ($Mode -eq "Check") {
        $offline = Join-Path $OutputFolder "unavailable"
        Invoke-OfficeCheck @("run",$entry,"--","run","$OutputFolder\orders.xlsx",$offline,$Python,"$OutputFolder\missing-browser.exe") 2
        $data = Get-Content -LiteralPath "$offline\report.json" -Encoding UTF8 -Raw | ConvertFrom-Json
        if ($data.accepted -ne 0 -or $data.held -ne 9 -or -not $data.issue) {
            throw "Unexpected browser failure report."
        }
        if ($data.registeredUnits -ne 0 -or $data.pendingUnits -ne 245 -or $data.uncounted -ne 1) {
            throw "Unexpected fallback quantities."
        }
        Write-Output "Office fallback OK"
    }
} finally {
    [Console]::OutputEncoding = $previousEncoding
    $env:PATHEXT = $previous
}
