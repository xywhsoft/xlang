# XML DOM 文档树

需要当前平台发布目录中的 XML DOM 1.0.0（ABI 1）和随包依赖。保存文件一课需要可写临时目录。当前两端发布包会拒绝显式的 `xml.dom.Node` 声明。课例用 `auto` 接收工厂与节点方法的返回值。 [启动命令](../../README.md#开始运行)

## 阅读节点及属性

对一份菜单，先确认根元素，再找商品、读取文字、查看属性。第 13 课和第 14 课用相同的输入，分别观察节点结构和修改后的正文。

- [从文档节点走到根元素和文本](13_document_root.xl)
- [从 XML 节点读取属性和文字](01_read_node.xl)
- [修改文本节点并从父元素读回正文](14_text_node.xl)
- [区分文本、注释和元素节点](03_distinguish_text_comments_and_elements.xl)
- [区分缺失的属性和空属性](05_tell_a_missing_attribute_from_an_empty_one.xl)
- [按名称读取两个属性再移除可选项](15_attribute_map.xl)
- [读取 XML 节点的前缀、本地名称和 URI](04_read_a_qualified_element_name.xl)

`child` 和 `children` 包含解析后保留的文本、注释等节点。只需要元素时，可以按 `typeName` 筛选。对于仅需顺序读取的输入，可从 [XML SAX 的逐事件课](../xml-sax/03_pull_events_until_end_of_input.xl) 开始。

## 生成与编辑

先改变已有属性，再从空文档创建内容。注释和处理指令也有自己的节点，可以分别查看它们的名称、值和写出形式。最后再移动元素，比较移动前后的父节点。

- [更新一个属性并输出 XML](02_update_attribute.xl)
- [生成 XML 并读回含特殊字符的正文](06_escape_text_when_building_a_document.xl)
- [给菜单添加注释并检查序列化结果](16_comment.xl)
- [创建处理指令并区分目标和内容](17_processing_instruction.xl)
- [取下节点后在原文档重新挂接](07_detach_and_reattach_a_node.xl)
- [在同一文档中移动节点](08_move_a_node_to_another_parent.xl)
- [在目标文档中重建节点](09_check_ownership_before_attaching_a_node.xl)

同一文档中的 `appendChild` 可移动现有节点。跨文档示例只重建元素与正文，完整的复制还需按使用场景处理其属性和子节点。

## 错误与文件

- [读取 XML 格式错误的行列](10_read_the_location_of_a_parse_error.xl)
- [比较中文标签内容后的列值和字节偏移](18_byte_location.xl)
- [限制 XML 的嵌套深度](11_limit_the_nesting_depth.xl)
- [保存并重新加载 XML 文档](12_save_and_reload_an_xml_document.xl)

第 18 课与 [SAX 的错误定位](../xml-sax/15_byte_location.xl) 使用相同输入。把“茶”换成“a”，列值保持不变，字节偏移减少 2。修复时先把 `item` 闭合，再结束 `menu`。

两端包内的 `extlibs/xml.dom/examples/move_nodes.xl` 组合演示挂接规则、原地移动和序列化。Windows 发布目录中的 `examples/extlibs/data_format/xml_dom.xl` 也可用来练习从空文档构建带缩进的 XML。
