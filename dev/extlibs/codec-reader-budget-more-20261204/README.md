# Brotli、miniz、Snappy 与 Zstd 的 Reader 输入配额

编解码共用包内配额读取逻辑。耗尽 `maxInput` 后，用 XRT 的零字节
探测确认 EOF，不向 Writer 交付探测数据。首个超额字节仍可从原
Reader 取回。配额错误填入原有 C 错误快照，外层按原协议发布；
真实 Reader 错误对象不替换。失败不发送最终进度，先前写出的流
内容不能撤回；文件 API 的事务边界不变。

补丁只含四个 Windows 源码包的改动；共享回归和 Brotli 门禁在同一
提交。验收输出、保留的发布阻断和可恢复源码归档见
[交付收据](../../release-materials/provenance/codec-reader-budget-more-20261204.json)。

```powershell
$patch = 'dev/extlibs/codec-reader-budget-more-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

[顶层 AOT 析构](../../extlib_blockers/global_native_class_aot_fini.md)
及 Windows 关闭态回滚的原复现与预期均未调整。
