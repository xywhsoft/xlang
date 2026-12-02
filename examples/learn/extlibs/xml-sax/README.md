# XML SAX 流式读取

按事件读取 XML，从识别元素进到提取属性、处理命名空间和报告错误。需要 Windows 或 Linux 发布目录中的 XML SAX 1.0.0（ABI 1）。文件课还需要可写临时目录。[启动命令](../../README.md#开始运行)

## 逐个读取事件

1. [筛选元素开始事件](01_read_start_events.xl)
2. [用 `next` 读取直到文档末尾](03_pull_events_until_end_of_input.xl)
3. [从开始事件中取出属性](04_read_attributes_from_an_opening_tag.xl)
4. [读出命名空间 URI 和原始带前缀名称](05_read_namespace_uri_and_prefixed_name.xl)
5. [选择是否读取注释](06_choose_whether_comments_are_reported.xl)
6. [从回调拼合正文](07_collect_text_with_an_event_callback.xl)

事件按文档顺序交付。开始事件带有名字和属性，文本事件带有正文，结束事件标记元素闭合。按需保存感兴趣的结果即可。

用 `auto` 接收 `reader` 和 `open` 返回的读取器。当前两平台的发布包在检查显式 `xml.sax.Reader` 声明时报告该类型未导出。

## 文件、提前关闭和诊断

1. [在临时文件中统计指定元素](02_count_file_elements.xl)
2. [在读完整个文档之前关闭读取器](08_stop_reading_before_the_last_event.xl)
3. [取得格式错误所在的行](09_report_the_line_of_a_format_error.xl)
4. [按 UTF-8 字节数限制输入](10_limit_input_by_utf8_bytes.xl)

文本可以分成多次交付。诊断课使用 `parse` 管理读取器，捕获错误后立即读取行号。包内 `extlibs/xml.sax/examples/catalog_stream.xl` 组合了事件过滤、输入限额和失败后恢复。下一步可[从 XML 事件生成一份站点地图](../sitemap/12_build_a_sitemap_from_xml_events.xl)。
