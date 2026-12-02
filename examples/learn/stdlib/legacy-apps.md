# 原版综合应用对照

[返回综合应用路线](22-applications/README.md)

左列是 Windows 发行目录 `examples/apps/` 下的原版脚本。中列课程使用 xlang 0.6.2，在 Windows 和 Linux 都可运行。

| 原版应用 | 逐课入口 | 练习重点 |
| --- | --- | --- |
| `cli_args.xl` | [验证报告选项](22-applications/01_report_command.xl) | 检查缺失、未知、重复选项以及整数范围。 |
| `config_loader.xl` | [加载 JSON 设置](22-applications/02_load_settings.xl) | 缺失字段保留默认值，提供的字段检查类型。 |
| `csv_sales_report.xl` | [解码一行 CSV](22-applications/03_decode_sales_row.xl)、[汇总销售文件](22-applications/04_report_sales.xl) | 识别引号，再验证并汇总文件。 |
| `log_summary.xl` | [识别日志级别](22-applications/05_read_log_level.xl)、[汇总日志文件](22-applications/06_summarize_log.xl) | 从固定字段提取级别，统计无效行。 |
| `asset_manifest.xl` | [计算单个文件的摘要](22-applications/07_hash_asset.xl)、[生成资源清单](22-applications/08_build_asset_manifest.xl) | 对原始字节取哈希，写入并验证 JSON。 |
| `file_backup.xl` | [验证文件备份](22-applications/09_verify_file_backup.xl) | 逐字节核对副本后才写入元数据。 |
| `static_site_builder.xl` | [生成静态页面](22-applications/10_build_static_page.xl) | 对模板中插入的标题做 HTML 文本转义。 |
| `template_mail_merge.xl` | [生成每人的本地通知](22-applications/11_merge_notice_templates.xl) | 给每位接收者填入独立数据并读回文件。 |
| `todo_json_store.xl` | [保存和重新打开待办](22-applications/12_update_todo_store.xl) | 读回带类型的任务列表，更新并原子替换样本文件。 |
