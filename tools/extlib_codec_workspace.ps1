# 独立运行目录只存放本轮编译文件。报告在目录旁创建，已有路径始终保留。
function New-CodecWorkspace([string]$Root, [string]$Package, [string]$WorkDirectory) {
    if ($WorkDirectory) {
        $path = if ([IO.Path]::IsPathRooted($WorkDirectory)) { $WorkDirectory } else { Join-Path $Root $WorkDirectory }
        $path = [IO.Path]::GetFullPath($path).TrimEnd('\','/')
    } else {
        $path = Join-Path ([IO.Path]::GetTempPath()) ("xlang-$Package-" + [guid]::NewGuid().ToString('N'))
    }
    if (!(Test-Path -LiteralPath (Split-Path -Parent $path) -PathType Container)) {
        throw "Codec work parent does not exist: $path"
    }
    if ((Test-Path -LiteralPath $path) -or (Test-Path -LiteralPath "$path.json")) {
        throw "Codec work directory or report already exists: $path"
    }
    $owned = New-Item -ItemType Directory -Path $path -ErrorAction Stop
    try {
        $token = [Guid]::NewGuid().ToString('N')
        [IO.File]::WriteAllText((Join-Path $owned.FullName '.owned'), $token)
        [pscustomobject]@{FullName=$owned.FullName; Token=$token}
    } catch {
        [IO.Directory]::Delete($owned.FullName, $false)
        throw
    }
}

function Write-CodecReport([string]$Work, $Report) {
    $bytes = [Text.Encoding]::UTF8.GetBytes(($Report | ConvertTo-Json -Depth 8))
    $file = [IO.File]::Open("$Work.json", [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
    try { $file.Write($bytes, 0, $bytes.Length) }
    finally { $file.Dispose() }
    Write-Host "[codec] report: $Work.json"
}

function Remove-CodecWorkspace($Owned) {
    $item = Get-Item -LiteralPath $Owned.FullName -Force -ErrorAction Stop
    if (!$item.PSIsContainer -or $item.FullName -ne $Owned.FullName -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        [IO.File]::ReadAllText((Join-Path $item.FullName '.owned')) -cne $Owned.Token) {
        throw "Unexpected codec work directory: $($Owned.FullName)"
    }
    Remove-Item -LiteralPath $item.FullName -Recurse -Force -ErrorAction Stop
}
