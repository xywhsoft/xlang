# Brotli Reader 进度元数据

提交中的 `package.patch` 相对于更新前的 Windows 包目录。从仓库根目录
在相同字节基线上先核对、再重放：

```powershell
$patch = 'dev/extlibs/brotli/reader-metadata-20261203/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

直接运行 `tools/check_extlib_brotli.ps1`，或在有 Linux 候选的原生目录
中运行 `bash tools/check_extlib_brotli.sh`。各阶段与源码恢复材料见
[收据](../../../release-materials/provenance/brotli-reader-metadata-runtime-20261203.json)。
普通 C Reader 回调测试同时走压缩和解压；文件事务双语范例继续比较
固定输出。原顶层退出问题和关闭态事务检查不得作为预期成功跳过。
