# Windows PowerShell 5.1 reads BOM-less scripts using the active code page.
# A trailing UTF-8 lead byte in a comment can swallow a newline under CP936.
[CmdletBinding()]
param(
    [string]$RuntimeDirectory,
    [string[]]$Package = @(),
    [switch]$AddBom
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../..')).Path
if (!$RuntimeDirectory) { $RuntimeDirectory = Join-Path $root 'release/win_x64' }
$runtime = (Resolve-Path -LiteralPath $RuntimeDirectory).Path
$scope = [IO.File]::ReadAllText((Join-Path $root 'docs/extlib-maintenance/maintenance-scope.md'))
$names = @([regex]::Matches($scope, '(?m)^\| \x60([a-zA-Z0-9._-]+)\x60 \|') |
    ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
if ($names.Count -ne 122) { throw 'Unexpected maintenance scope' }
foreach ($name in $Package) {
    if ($name -cnotin $names) { throw "Package outside maintenance scope: $name" }
}
$utf8 = [Text.UTF8Encoding]::new($false, $true)
$signature = [Text.UTF8Encoding]::new($true).GetPreamble()
$gbk = [Text.Encoding]::GetEncoding(936)

function Get-GuardTokens([string]$Source, [string]$Path, [switch]$FromFile) {
    $tokens = $errors = $null
    if ($FromFile) {
        $null = [Management.Automation.Language.Parser]::ParseFile($Path, [ref]$tokens, [ref]$errors)
    } else {
        $null = [Management.Automation.Language.Parser]::ParseInput($Source, [ref]$tokens, [ref]$errors)
    }
    # Comments can differ in display. Executable tokens and strings must be identical.
    $parts = foreach ($t in $tokens) {
        if ($t.Kind -notin 'Comment','NewLine') { "$($t.Kind) $($t.Text)" }
    }
    [pscustomobject]@{ Errors = $errors.Count; Code = $parts -join [char]0 }
}

function Test-GuardFile([string]$Path, [bool]$AllowFix) {
    $raw = [IO.File]::ReadAllBytes($Path)
    $bom = $raw.Length -ge 3 -and $raw[0] -eq 239 -and $raw[1] -eq 187 -and $raw[2] -eq 191
    $offset = if ($bom) { 3 } else { 0 }
    $source = $utf8.GetString($raw, $offset, $raw.Length - $offset)
    if ($bom -or $source -cmatch '[^\x00-\x7f]') {
        $expected = Get-GuardTokens $source $Path
        if ($expected.Errors) { throw "Invalid UTF-8 PowerShell source: $Path" }
        $native = Get-GuardTokens '' $Path -FromFile
        $legacy = if ($bom) { $expected } else { Get-GuardTokens ($gbk.GetString($raw)) $Path }
        foreach ($actual in $native,$legacy) {
            if (!$actual.Errors -and $actual.Code -ceq $expected.Code) { continue }
            if ($AllowFix -and !$bom) {
                if ((Get-Item -LiteralPath $Path).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                    throw "Refusing to rewrite link: $Path"
                }
                if ([IO.File]::ReadAllText($Path, $utf8) -cne $source) { throw "Changed input: $Path" }
                [IO.File]::WriteAllBytes($Path, [byte[]]($signature + $raw))
                Write-Host "Added UTF-8 BOM: $Path"
                return (Test-GuardFile $Path $false)
            }
            Write-Warning "PowerShell token mismatch: $Path"
            return $false
        }
    }
    return $true
}

$checked = $failed = 0
foreach ($name in $names) {
    if ($Package.Count -and $name -cnotin $Package) { continue }
    $dir = Join-Path $runtime "extlibs/$name"
    if (!(Test-Path -LiteralPath $dir -PathType Container)) { throw "Package missing: $name" }
    $test = Join-Path $dir 'test'
    if (Test-Path -LiteralPath $test -PathType Container) {
        foreach ($file in Get-ChildItem -LiteralPath $test -Filter '*.ps1' -File -Recurse) {
            ++$checked
            if (!(Test-GuardFile $file.FullName $AddBom.IsPresent)) { ++$failed }
        }
    }
    $central = Join-Path $root "tools/check_extlib_$name.ps1"
    if (Test-Path -LiteralPath $central -PathType Leaf) {
        ++$checked
        if (!(Test-GuardFile $central $false)) { ++$failed }
    }
}
if (!$checked) { throw 'No package guards found' }
Write-Host "Windows guards: checked=$checked failed=$failed"
if ($failed) { throw 'PowerShell decoded executable code differently' }
