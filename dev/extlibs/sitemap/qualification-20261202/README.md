# Sitemap 借用输入与包级验收

`build`、`buildIndex` 和 `robotsAllows` 直接读取公开只读视图，不再
复制整棵输入树。XML 字段校验、代理组优先级、匹配算法和 C ABI 不动。
构建输出有自己的缓冲；较长的通配符片段仍可能分配匹配工作区，不把
不复制输入等同于所有调用零分配。纯 C 通过 `sitemap_wire.c` 构建同一
实现，XML SAX 与 Expat 保持为独立依赖。

Windows 对同一组 64 条输入逐点注入，三个接口的首个成功分配预算分别
从 371、370、1368 降到 12、11、2。计的是 XRT 分配点，不是吞吐量。
原数组最小源、混合值、嵌套失败恢复、双语黄金输出与独立 XML 检查
均通过。两平台各通过 74 个阶段和 15 个独立程序；Linux C 通过 ASan/UBSan
和泄漏检查。旧快照在当前 Windows 也能通过原复现。

`release/` 不进 Git。`package.patch` 相对于平台的 `extlibs/sitemap`。
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
验证基线后再应用。源包、匹配的 XML SAX/Expat、中央范例和报告定位见
`dev/release-materials/provenance/sitemap-extension-runtime-20261202.json`。
