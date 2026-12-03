# Shellwords Windows 参数编码

补丁对同一基线适用，先选择 Windows 或 Linux 发布目录：

```powershell
$patch = 'dev/extlibs/shellwords/windows-argv-20261203/package.patch'
$runtime = 'release/win_x64'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=$runtime $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=$runtime $patch
```

Windows 使用包内 `test/check.ps1`；Linux 使用原生文件系统上的
`release/linux_x64/extlibs/shellwords/test/check.sh`。Linux 验证同一
字节编码，不替代 Windows 的真实宽字符 CRT 参数验证。
验收证据、基线和恢复归档见
[交付收据](../../../release-materials/provenance/shellwords-windows-argv-runtime-20261203.json)。
