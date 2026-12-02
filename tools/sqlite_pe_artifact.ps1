# 只验证磁盘上的 PE64 文件头和区段边界，不代替执行验收。
function Get-SqlitePeArtifact([string]$Path) {
    $result = [ordered]@{path=$Path; bytes=0; sha256=''; headers=0; sectionTableEnd=0;
        sections=@(); complete=$false; error=''}
    $file = $null
    $reader = $null
    $sha = $null
    try {
        $file = [IO.File]::OpenRead($Path)
        $result.bytes = $file.Length
        $sha = [Security.Cryptography.SHA256]::Create()
        $result.sha256 = [BitConverter]::ToString($sha.ComputeHash($file)).Replace('-','')
        $reader = [IO.BinaryReader]::new($file)
        $file.Position = 0
        if ($file.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5a4d) { throw 'missing or truncated DOS header' }
        $file.Position = 0x3c
        $pe = [long]$reader.ReadUInt32()
        if ($pe -lt 64 -or $pe + 24 -gt $file.Length) { throw 'PE header outside file' }
        $file.Position = $pe
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) { throw 'not an x64 PE image' }
        $count = $reader.ReadUInt16()
        $file.Position = $pe + 20
        $optionalSize = $reader.ReadUInt16()
        $optional = $pe + 24
        if ($optionalSize -lt 112 -or $optional + $optionalSize -gt $file.Length) {
            throw 'PE optional header outside file'
        }
        $file.Position = $optional
        if ($reader.ReadUInt16() -ne 0x20b) { throw 'invalid PE32+ optional header' }
        $file.Position = $optional + 60
        $result.headers = $reader.ReadUInt32()
        $table = $optional + $optionalSize
        $result.sectionTableEnd = $table + 40L * $count
        if (!$count -or $result.sectionTableEnd -gt $result.headers -or $result.headers -gt $file.Length) {
            throw 'PE section table or headers outside file'
        }
        for ($i = 0; $i -lt $count; ++$i) {
            $file.Position = $table + 40L * $i
            $name = [Text.Encoding]::ASCII.GetString($reader.ReadBytes(8)).TrimEnd([char]0)
            $file.Position = $file.Position + 8
            $size = [long]$reader.ReadUInt32()
            $offset = [long]$reader.ReadUInt32()
            $result.sections += [ordered]@{name=$name; offset=$offset; size=$size}
            if ($size -ne 0 -and ($offset -lt $result.headers -or $offset + $size -gt $file.Length)) {
                throw "PE section ${name} outside file: offset=$offset size=$size bytes=$($file.Length)"
            }
        }
        $result.complete = $true
    } catch {
        $result.error = $_.Exception.Message
    } finally {
        if ($sha) { $sha.Dispose() }
        if ($reader) { $reader.Dispose() }
        elseif ($file) { $file.Dispose() }
    }
    return $result
}

function Test-SqlitePeGuard([System.Collections.IDictionary]$Artifact, [string]$Work) {
    $bytes = [IO.File]::ReadAllBytes($Artifact.path)
    $controls = @(
        @{name='dos'; length=63; expect='truncated DOS header'},
        @{name='table'; length=$Artifact.sectionTableEnd-1; expect='section table or headers outside file'},
        @{name='section'; length=$Artifact.headers; expect='section .* outside file'}
    )
    foreach ($control in $controls) {
        $path = Join-Path $Work "pe-short-$($control.name).exe"
        $file = [IO.File]::Open($path,[IO.FileMode]::CreateNew)
        try { $file.Write($bytes,0,$control.length) } finally { $file.Dispose() }
        $result = Get-SqlitePeArtifact $path
        if ($result.complete -or $result.error -notmatch $control.expect -or
            $result.bytes -ne $control.length -or !$result.sha256) {
            throw "SQLite PE guard missed truncated $($control.name) control: $($result.error)"
        }
        $result
    }
}
