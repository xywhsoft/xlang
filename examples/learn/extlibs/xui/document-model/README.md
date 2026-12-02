# XUI 文档模型

XUI 的文档模型适合保存标题、段落、链接和文字样式。可以先用 Markdown 建立模型，再从快照读取内容，最后用事务修改文档。这里的程序无需打开编辑器窗口。若处理的是纯文本缓冲区、行列和代码折叠，请看[代码编辑器课程](../code-editor/README.md)。

需要 XUI 3.0.0（ABI 2）。从仓库根目录用对应平台的 `xl` 运行每个源码顶部的命令。课例使用固定文本，不读文件、加载系统字体或访问网络。共享的 `document_fixture.xl` 负责关闭创建的文档，源码中分别关闭自己取得的事务、快照和查询结果。

## 提交和读取

先比较事务的草稿、已提交的文档和已经取得的快照。

1. [从 Markdown 文档读取纯文本](01_read_words_from_markdown.xl)
2. [提交一段包含文字节点的文档](02_commit_a_paragraph_and_text_node.xl)
3. [中止草稿并读回正式文档](03_abort_a_draft_without_changing_the_document.xl)
4. [用快照保留文档的旧版本](04_retain_a_snapshot_of_an_earlier_revision.xl)

## 查询与导出

从快照查找文字、读链接和样式，再选择适合交付的数据格式。

1. [找到匹配范围并从快照取出文字](05_find_words_and_read_the_matching_ranges.xl)
2. [用源码位置读取链接地址与标题](06_read_a_markdown_links_address_and_title.xl)
3. [写入并读回文字节点的字号和语言](07_round_trip_text_node_attributes.xl)
4. [比较纯文本与 HTML 两种导出](08_compare_plain_text_and_html_exports.xl)
5. [序列化快照并恢复为独立文档](09_serialize_a_snapshot_and_restore_a_new_document.xl)

## 准备和发布 Markdown 修改

索引属于指定快照。修改属于候选源码，正式文档在发布之后才变化。

1. [取消源码索引构建并从同一快照重试](10_retry_a_cancelled_source_index.xl)
2. [用候选源码的字节位置连续改两处](11_prepare_two_source_patches_before_publishing.xl)
3. [将两段 Markdown 输入合并发布](12_publish_a_markdown_stream_as_one_document.xl)
4. [撤销并重做一次源码事务](13_undo_and_redo_one_source_edit.xl)

## 格式兼容性

[转换 CommonMark 前检查格式是否会丢失](14_check_formatting_before_commonmark_export.xl)。转换前先核对目标方言能否保留当前的格式。

[原版 XUI 范例对照](../legacy-topics.md#文档模型) · [Windows 图册中的文档模型](../control-states/legacy-windows-gallery.md#文档模型)
