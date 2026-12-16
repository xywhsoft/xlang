[CmdletBinding()]
param(
    [ValidateSet('Debug','Release')][string]$Configuration='Release',
    [switch]$Tests,
    [switch]$EnableCLsp,
    [string]$CppLsArchive='',
    [string]$ToolchainDirectory='',
    [string]$FrontendRoot=''
)
$ErrorActionPreference='Stop'
$python = (Get-Command python -ErrorAction Stop).Source
$arguments = @('-X','utf8',(Join-Path $PSScriptRoot 'build_current.py'),'--configuration',$Configuration)
if ($Tests) { $arguments += '--tests' }
if ($EnableCLsp) { $arguments += '--enable-c-lsp' }
if ($CppLsArchive) { $arguments += @('--cpp-ls-archive',$CppLsArchive) }
if ($ToolchainDirectory) { $arguments += @('--toolchain-directory',$ToolchainDirectory) }
if ($FrontendRoot) { $arguments += @('--frontend-root',$FrontendRoot) }
& $python @arguments
exit $LASTEXITCODE
