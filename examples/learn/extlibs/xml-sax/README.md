# XML SAX 流式读取

按事件读取 XML，从识别元素进到提取属性、处理命名空间和报告错误。需要 Windows 或 Linux 发布目录中的 XML SAX 1.0.0（ABI 1）。文件课还需要可写临时目录。[启动命令](../../README.md#开始运行)

## 逐个读取事件

从空元素的一对开始和结束事件入手，给它加上正文，再逐步读出名称、属性和注释。

- [观察空元素的两个事件](11_empty_element.xl)
- [逐一个读取开始、正文和结束事件](03_pull_events_until_end_of_input.xl)
- [按顺序读取元素开始事件](01_read_start_events.xl)
- [从开始事件读取属性值](04_read_attributes_from_an_opening_tag.xl)
- [分别读取命名空间 URI 和原始带前缀名称](05_read_namespace_uri_and_prefixed_name.xl)
- [选择是否报告 XML 注释](06_choose_whether_comments_are_reported.xl)

事件按文档顺序交付。开始事件带有名字和属性，文本事件带有正文，结束事件标记元素闭合。按需保存感兴趣的结果即可。

用 `auto` 接收 `reader` 和 `open` 返回的读取器。当前两平台的发布包在检查显式 `xml.sax.Reader` 声明时报告该类型未导出。

## 用回调提取菜单内容

首先只统计开始事件。接着拼合一次或多次收到的文本片段，最后把二者合在一起，跳过标题并分别输出每件商品。试着在标题和商品之间加一段说明，检查输出是否仍然只含商品名。

- [在回调中只统计商品而跳过标题](12_collect_names.xl)
- [通过事件回调拼合正文](07_collect_text_with_an_event_callback.xl)
- [只拼合商品正文并跳过标题](13_selected_text.xl)

## 文件、提前关闭和诊断

同一份文件可以用 `open` 自己控制读取进度，也可以由 `parseFile` 把事件交给回调。读取不完整的文档时，之前的回调可能已经运行了。需要整份文件有效的统计结果应在解析成功后再使用。

- [从临时文件统计指定元素](02_count_file_elements.xl)
- [用文件回调累计数量属性](14_parse_file.xl)
- [提前关闭 XML 读取器](08_stop_reading_before_the_last_event.xl)
- [取得 XML 格式错误的行号](09_report_the_line_of_a_format_error.xl)
- [在流式解析中定位错误并与文档树对照](15_byte_location.xl)
- [按 UTF-8 字节数限制 XML 输入](10_limit_input_by_utf8_bytes.xl)

用同一份输入对照 [DOM 的错误定位](../xml-dom/18_byte_location.xl)。错误位置包含行、列和字节偏移，定位中文附近的错误时留意字节与字符的区别。

文本可以分成多次交付。诊断课使用 `parse` 管理读取器，捕获错误后立即读取行号。包内 `extlibs/xml.sax/examples/catalog_stream.xl` 组合了事件过滤、输入限额和失败后恢复。下一步可[从 XML 事件生成一份站点地图](../sitemap/12_build_a_sitemap_from_xml_events.xl)。
