# RSS/Atom 借用构建与包级验收

两个构建入口直读公开只读视图，不复制元数据、条目、分类等输入。
写完头部即结束头部借用，因此同一对象可同时是头部和条目；Atom 仍
支持作者继承。纯 C 构建用 `rss_build_wire.c` 替代 `rss_build.c`，
共用同一实现而不链接语言运行库。公开 API、ABI 和输出所有权不变。

同一 Windows 发布工具上，64 个条目在两个入口的分配预算分别从
829/830 降至 11/12。该数字来自 XRT 分配故障注入，不是吞吐量。
RSS/Atom 仍需写输出、做 XML 转义，不能据此称零分配。

两平台各通过 85 个阶段和 18 个独立程序。包含原字面量、C 同对象
别名、新嵌套失败恢复、三组双语范例、六生成原型、Atom 关系矩阵和
Linux ASan/UBSan/泄漏检查。旧快照在当前 Windows 也能运行原复现。

`release/` 不进 Git。`package.patch` 针对平台的 `extlibs/rss` 目录；
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
核对基线。压缩归档包含匹配的 XML 依赖和中央范例；归档与原始报告
定位见 `dev/release-materials/provenance/rss-extension-runtime-20261203.json`。
