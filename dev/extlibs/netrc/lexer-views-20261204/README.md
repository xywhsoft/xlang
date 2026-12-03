# netrc 词元借用

未转义词元直接引用读取缓冲；有转义时先验证并计长，再一次分配精确大小。
文档仍拥有自己的键、值和宏，C 与 XLang 调用方不需要延长原文的寿命。
保留空值、UTF-8、分隔符、转义和限额诊断位置，不改变公开接口及权限约定。

原词法器在零分配测试上失败；当前夹具覆盖五个借用词元、五个带转义词元的
逐点注入、七个错误位置、原始输入被复用和解析结果独立持有。双语
`escaped_credentials` 范例包括带引号的主机与无引号转义空格，不输出凭据。

对既有包使用 `git apply --check --unidiff-zero --directory=release/win_x64/extlibs/netrc <补丁>`
检查，再用同样参数应用。Linux 候选和 Windows 交付记录见
[归档与证明](../../../release-materials/provenance/netrc-lexer-views-20261204.json)。
`example.patch` 应用在 `release/win_x64/examples/extlibs/data_format`，修正中央
C 范例因目录移动而失效的相对引用；Linux 使用对应平台目录。
现有 M1 是语言构造字典的写出边界，不在词法优化中绕开或关闭。
