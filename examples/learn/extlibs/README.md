# 扩展库

[返回学习入口](../README.md)

## YAML 2.0.0

从配置路径开始，逐步处理序列、解析错误和文档输出。

- [用路径读取 YAML 标量](yaml/01_read_scalar.xl)
- [读取 YAML 序列的长度和元素](yaml/02_read_sequence.xl)
- [检查 YAML 解析失败](yaml/03_invalid_document.xl)
- [输出 YAML 文档并读回](yaml/04_emit_and_read.xl)
- [综合练习：从 YAML 配置生成库存报告](yaml/05_stock_report.xl)

## vCard 1.0.0

先读显示名，再处理折行和转义。

- [从电子名片读取显示名](vcard/01_read_name.xl)
- [读取写在两行上的名片值](vcard/02_unfold_name.xl)
- [恢复名片备注里的换行](vcard/03_unescape_note.xl)

## CLI 1.0.0

从一个有默认值的命令行选项开始。

- [读取命名命令行选项](cli/01_named_option.xl)
- [从参数解析结果中检测未知选项](cli/02_reject_option.xl)

## ANSI 1.0.0

从去除颜色样式开始，再计算文字实际占用的终端列数。

- [从终端样式文本提取纯文本](ansi/01_strip_style.xl)
- [计算有颜色的文字占几列](ansi/02_display_width.xl)
