# XML：漂亮打印保留显式空白语义

DOM 和 ElementTree 在写出栈中继承 `xml:space`。保留区不插入缩进；
`default` 只重置其所在的子树。直接序列化挂接的子树时先读取祖先，
不修改树或输出属性。紧凑输出不增加属性查找，也不切换序列化逻辑。
继承和重置遵循 [XML 1.0 空白处理规则](https://www.w3.org/TR/xml/#sec-white-space)。

`xml.dom.patch` 和 `xml.etree.patch` 分别相对对应包目录，可用
`git apply --check --unidiff-zero` 核对。两包各有完整 C/XLang 对照
范例及深树回归，`check.py` 可用独立 XML 解析器验收范例输出。
交付状态与双平台记录见[发布收据](../../../release-materials/provenance/xml-preserve-space-20261204.json)。
