# progress：前缀与渲染内存

创建只分配句柄；默认前缀使用只读文本。相同内容、空前缀及恢复默认不再
分配前缀，新内容仍独立复制，分配失败保留旧内容。渲染仍返回拥有型字符串，
只申请文本和 NUL 所需的字节。为计算精确大小，固定统计后缀先在 64 字节
栈缓冲格式化，再复制到结果。没有新增公开符号或语言桥接。

固定 C 夹具中，创建分配由 2 到 1，重复、清空和恢复前缀均由 1 到 0。
10 格普通结果申请 118→34 字节；100 格、`int64` 最大值完成状态申请
208→159 字节。只衡量 XRT 分配请求，不包含编译器调用约定或底层分配粒度。

`package.patch` 相对 `release/win_x64/extlibs/progress`，`examples.patch`
相对 `release/win_x64/examples/extlibs/system`；应用前用
`git apply --check --unidiff-zero --directory=<目录> <补丁>`。
源码归档与门禁见[交付记录](../../../release-materials/provenance/progress-output-20261204.json)。
模块级 AOT 正例与局部对照都保留，优化不关闭主线 M2。
