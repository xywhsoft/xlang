# sharedmem 二进制快照的精确分配

读取前已确定正文长度，直接分配并由 `xrtBufferSetTake` 接管。
不走通用缓冲的几何扩容，不增加正文复制；空读取不分配正文。
只在分配成功后复制正文，故障退出保留分配器的错误与原有数据。
公开 API、ABI、共享布局、生命周期和使用方式均不变。

在 8 MiB + 1 字节用例中，正文容量由 10,236,237 降到 8,388,609
字节，XRT 活跃堆占用差值为 1,847,628 字节；不把此结果外推为吞吐量。
测试核对覆盖映射和关闭后快照仍然有效、实际分配故障及预置错误首因。
保留原有 C/XLang 快照范例和跨进程对照，离线生成详情页。

从上版包根目录回放，保留原始行尾：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[验收回执](../../../release-materials/provenance/extlib-sharedmem-exact-snapshot-20261204.json)
记录输入、结果、归档和双平台执行证据。Windows 57/61、Linux 56/60
符合预期；三个顶层 AOT 的 M2 和私有构造器 M3 仍为发布阻断。
