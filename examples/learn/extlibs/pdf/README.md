# 用 PDF 扩展创建和检查页面

使用 xlang 0.6.2 和 Windows x64 或 Linux x64 发行目录中的 `pdf` 2.0.0（ABI 1）。例程在可写临时目录生成样本，再关闭文档并清理文件。每课只用扩展自带的单行 Helvetica 页面功能。文件名和标题可以含中文，页面正文示例均使用基本拉丁字符。

## 导出并读回

1. [写出一页文字并重新打开](01_write_and_reopen_one_text_page.xl)
2. [读取标题和 PDF 版本](02_read_the_title_and_pdf_version.xl)
3. [读取每页的宽度和高度](03_read_the_extent_of_each_page.xl)
4. [把读回的页面点数换算成毫米](04_convert_measured_page_points_to_millimeters.xl)

`pdf.create` 创建写入器，`close()` 完成写入并报告收尾错误。重新用 `pdf.open` 读取文档。页索引从零开始，`pageExtent` 读取媒体框的尺寸，单位是 PDF 点。将第二个参数设为 `true` 可取得高度。 [PDFio 读写手册](https://www.msweet.org/pdfio/pdfio.html)

## 失败恢复和页面清单

5. [处理超出范围的页索引](05_handle_an_out_of_range_page_index.xl)
6. [发现文件缺失后创建并打开文档](06_handle_a_missing_document_then_open_a_new_one.xl)
7. [区分读取器和写入器](07_distinguish_a_reader_from_a_writer.xl)
8. [修改无效尺寸后继续写入](08_retry_after_rejecting_an_invalid_page_size.xl)
9. [处理正文中的零字节](09_keep_writing_after_rejecting_nul_text.xl)
10. [读取文档并报告每页的方向](10_report_page_orientation_from_the_document.xl)

随包原版 `extlibs/pdf/examples/document.xl` 在两端都有，Windows 还提供 `examples/extlibs/graphics/pdf.xl`。运行原版时可用 `XLANG_PDF_FIXTURE` 指定新建 PDF 的路径。原版组合创建、写入、读回标题和核对页数，对应第 1、2 课。
