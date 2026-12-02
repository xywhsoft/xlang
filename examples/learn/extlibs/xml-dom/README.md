# XML DOM 文档树

需要当前平台发布目录中的 XML DOM 1.0.0（ABI 1）和随包依赖。保存文件一课需要可写临时目录。当前两端发布包会拒绝显式的 `xml.dom.Node` 声明。课例用 `auto` 接收工厂与节点方法的返回值。 [启动命令](../../README.md#开始运行)

## 阅读节点及属性

1. [从第一个节点读取属性和文字](01_read_node.xl)
2. [区分文本、注释与元素节点](03_distinguish_text_comments_and_elements.xl)
3. [读取带前缀的名称、本地名称和 URI](04_read_a_qualified_element_name.xl)
4. [区分空属性与缺失属性](05_tell_a_missing_attribute_from_an_empty_one.xl)

`child` 和 `children` 包含解析后保留的文本、注释等节点。只需要元素时，可以按 `typeName` 筛选。对于仅需顺序读取的输入，可从 [XML SAX 的逐事件课](../xml-sax/03_pull_events_until_end_of_input.xl) 开始。

## 生成与编辑

1. [更新属性并写出 XML](02_update_attribute.xl)
2. [构造文档并观察文本转义](06_escape_text_when_building_a_document.xl)
3. [取下节点再挂回原文档](07_detach_and_reattach_a_node.xl)
4. [把同一个节点移到另一处](08_move_a_node_to_another_parent.xl)
5. [跨文档时在目标中创建新节点](09_check_ownership_before_attaching_a_node.xl)

同一文档中的 `appendChild` 可移动现有节点。跨文档示例只重建元素与正文，完整的复制还需按使用场景处理其属性和子节点。

## 错误与文件

1. [读取格式错误的行与列](10_read_the_location_of_a_parse_error.xl)
2. [限制 XML 的嵌套深度](11_limit_the_nesting_depth.xl)
3. [保存并重新加载 XML 文档](12_save_and_reload_an_xml_document.xl)

两端包内的 `extlibs/xml.dom/examples/move_nodes.xl` 组合演示挂接规则、原地移动和序列化。Windows 发布目录中的 `examples/extlibs/data_format/xml_dom.xl` 也可用来练习从空文档构建带缩进的 XML。
