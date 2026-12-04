# bz2 与 lz4 的 Reader 输入配额

压缩和解压按剩余 `maxInput` 读取。限额用完后借用原 Writer 做零字节
XRT 探测，不向它交付任何探测数据。首个超限字节仍可从原 Reader 取回。
真实探测失败保留 Reader 的错误对象；本包的超限仍返回其原有错误码。
失败不发 FINAL 通知；先前已经写出的流内容不能撤回。

补丁只包含两个 Windows 源码包的改动；共用测试与包级门禁在同一提交。
[交付收据](../../release-materials/provenance/codec-reader-budget-20261204.json)
记录双平台的门禁和可恢复源码归档。

```powershell
$patch = 'dev/extlibs/codec-reader-budget-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

发布级阻断继续跟踪：[顶层 AOT 析构](../../extlib_blockers/global_native_class_aot_fini.md)、
Windows [bz2](../../extlib_blockers/bz2_closed_transaction_oom_cleanup.md) 和
[lz4](../../extlib_blockers/lz4_closed_transaction_oom_cleanup.md) 的关闭态回滚。
原有复现和预期未改。
