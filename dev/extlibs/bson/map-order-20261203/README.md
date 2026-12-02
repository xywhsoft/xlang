# BSON 线性文档编码

根文档和嵌套文档共用顺序迭代器，保持字段插入顺序和逐文档的
小端长度回填。4,096 项从旧索引对应的 8,390,656 次底层推进降到
4,096 次，完整报文字节一致，不外推耗时。共享子文档和六个分配
故障点也验收游标配对结束、原值不变和恢复后字节一致。内嵌 NUL 键
仍拒绝，C ABI 和 XLang 签名不变。

从仓库根目录执行包级测试：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File release/win_x64/extlibs/bson/test/check.ps1
```

```sh
bash release/linux_x64/extlibs/bson/test/check.sh
```

Linux 完整门禁通过。Windows 的已安装原包、候选包以及无 BSON 的
纯 GCC/XRT 对照均存在发布拒绝叠加 OOM 后的临时文件残留。
保留原门禁与原 Windows 发布包，只安装通过的 Linux 包。

`package.patch` 相对于本轮原 Windows 包，使用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>`
核对。完整候选及复验报告见
[交付证据](../../../release-materials/provenance/bson-map-runtime-20261203.json)。
