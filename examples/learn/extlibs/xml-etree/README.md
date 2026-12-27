# 用 xml.etree 读写菜单

在 Windows x64 发行目录使用 xml.etree 1.0.0（ABI 1）。按[课首命令](../../README.md#开始运行)运行。前几组只在内存中操作 XML，最后一课需要可写的临时目录。

本章在 `main` 内创建和读取元素，函数返回时结束局部对象的使用。当前 Windows 发行包中，把元素长期放在顶层变量里，独立程序可能在打印完成后报告退出错误。创建根元素请使用包导出的 `xml.etree.create`。

## 一个元素到一组元素

从 `<entry>tea</entry>` 开始。先读单个名称和文本，再用 `menu` 包住两项，逐项检查属性。把第 7 课的内层元素移到最外层，再比较两种路径的结果。

- [从一个 XML 元素读取名称和内容](03_root_element.xl)
- [按顺序访问菜单中的子元素](04_menu_items.xl)
- [为没有单位的菜单项目提供默认值](05_attribute_default.xl)
- [查找一个元素并处理没有找到的情形](06_find_one.xl)
- [比较直接子元素与全部后代的数量](07_direct_vs_nested.xl)
- [查询多层嵌套的 XML 后代元素](01_find_descendants.xl)

## 构造、修改和读回

先创建一个元素，给它设置单位，再生成整份菜单。留意字符串中的 & 符号在 XML 中怎样表示。第 10 课说明为什么一个元素中的文字可能分布在多处。

- [从零创建一项并设置属性](08_new_item.xl)
- [修改数量并移除不再需要的属性](09_update_attributes.xl)
- [构建 XML 树并读回含特殊字符的文本](02_build_tree_and_read_text.xl)
- [按相同格式写出两项并读回菜单](12_write_menu.xl)
- [区分标签前的文字、子元素正文和后续文字](10_mixed_text.xl)
- [拆分命名空间前缀和本地名称](11_qualified_tag.xl)

## 格式错误和文件往返

读错标签和写出超限需要分别处理。修正第 13 课的结束标签后，预期不会再打印错误位置。最后将同一份菜单保存到文件，再检查内容。

- [定位 XML 结束标签写错的位置](13_mismatched_tag.xl)
- [限制写出的字节数并保留原树](14_write_limit.xl)
- [在临时目录保存菜单并重新读取](15_file_round_trip.xl)

需要移动节点时可继续练习 [XML DOM](../xml-dom/README.md)，逐个处理事件可看 [XML SAX](../xml-sax/README.md)。

[返回扩展库](../README.md#xml订阅源与文档)
