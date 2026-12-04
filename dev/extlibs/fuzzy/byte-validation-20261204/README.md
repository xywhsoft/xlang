# fuzzy 借用式字节校验

XLang 在调用原有 C 字符串接口前，用 `cstring` 借用完整字节视图并
直接调用 `xrtStrFindByte`。检查包含字符串实际长度，不使用 C 的
终止符来推断，也不构造搜索针串。C 实现、评分算法、公开接口与
正常未匹配返回拥有型空串的合同不变。

同一发布版上，四种 `best` 成功场景由三次 XRT 分配降到一次；
已构造输入的三个评分/匹配用例无需分配。五个公开入口仍拒绝
四个位置/形态的内嵌 NUL，两个参数总计 40 项。输入扫描、外部
调用和字符串长度处理仍存在，不把这项校验称为全链路零开销。

在原包根目录用下列命令检查和回放：

```text
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero /absolute/path/to/package.patch
git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --unidiff-zero /absolute/path/to/package.patch
```

[验收回执](../../../release-materials/provenance/extlib-fuzzy-byte-validation-20261204.json)
记录红/绿测试、双平台门禁、逐字节回放与可恢复的源码归档。
