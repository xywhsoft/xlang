# iCalendar 借用构建与包级验收

`ical.build` 读取日历、组件列表和重复属性的公开只读视图，不复制整棵
对象。TEXT 转义、UTF-8 折行、时区参数、必填属性、输出限额和拥有型
字符串规则不变。纯 C 构建可用 `ical_build_wire.c`，它与语言包共用
同一个生成器，不需要再链接语言运行库。

同一 Windows 发布工具下，64 个事件的完整公开调用由分配预算 866
降至 14。这是 XRT 逻辑分配故障注入计数，不是吞吐量。包含原字典
最小源、类型化数据、重复属性、借用失败后重试和 C/XLang 范例。
Windows 81、Linux 78 个阶段均通过，各 19 个独立程序；Linux C 还
通过 ASan、UBSan 和泄漏检查。原字典用例在两端 JIT/AOT 均通过；
旧实现的整树快照在当前 Windows 也能运行原复现。

`release/` 不进 Git。`package.patch` 相对于平台 `extlibs/ical`。
用 `git -c core.autocrlf=false apply --check --unidiff-zero --directory=<包目录> <补丁>`
校验基线后再应用。归档、可执行文件身份和原始报告定位见
`dev/release-materials/provenance/ical-extension-runtime-20261202.json`。
