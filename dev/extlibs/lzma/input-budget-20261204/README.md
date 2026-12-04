# LZMA Reader 输入配额

编码和解码共用配额读取。SDK 的零长度请求不触发探测；正长度请求耗尽
配额时才调用 XRT 的零字节限额探测，既不写 Writer，也不丢失 Reader 上
的第一个额外字节。编码保留长度提示，实际仍读到 EOF；标准 XZ 的
padding 也计入输入配额。真实读取故障的原始对象及错误快照均保留。

C 和 XLang 文件事务范例展示：压缩、解压输入超限时保留旧目标，在正确
的配额下可以立即重试。包级测试与双语输出随补丁更新。

```powershell
$patch = 'dev/extlibs/lzma/input-budget-20261204/package.patch'
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero --directory=release/win_x64 $patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero --directory=release/win_x64 $patch
```

见[交付收据](../../../release-materials/provenance/lzma-input-budget-20261204.json)。
原[顶层 AOT 析构](../../../extlib_blockers/global_native_class_aot_fini.md)和
[Windows 关闭态回滚](../../../extlib_blockers/lzma_closed_transaction_oom_cleanup.md)
的复现和验收预期不变。
