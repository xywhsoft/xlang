# HCL 单次块遍历

去掉整块预扫描和未使用的块体范围。解析器进入子块时传递同一个游标，由该层消费自己的闭合括号。保持 64 层检查、块前序索引、首个匹配的属性、有效 UTF-8 与完整文档验证。多处非法语法并存时，可能先报告现在更早遇到的错误。

固定 C 夹具为 64 层嵌套、最内层 4 MiB 注释。旧、新二进制都接受该输入，GCC 覆盖率分别记录 65 次和 1 次注释扫描。这是指定工作负载的调用次数，不是通用时延比；正文长度和 UTF-8 验证仍需扫描。C 与 XLang 范例同步展示内外同名块的标签顺序，保持黄金输出。

在与收据所列基线一致的 `release/<平台>/extlibs/hcl` 应用 `package.patch`。先运行 `git -c core.autocrlf=false apply --check --unidiff-zero <补丁绝对路径>`，再移除 `--check`。公开签名、ABI、依赖和包清单均不变。

[验收收据](../../../release-materials/provenance/hcl-single-walk-20261204.json)
