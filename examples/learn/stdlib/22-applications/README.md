# 综合应用

[返回标准库路线](../README.md)

这条路线使用 Windows 或 Linux 的 xlang 0.6.2，课程均可离线运行。先学[命令行参数](../../language/01-start/06_command_line.xl)、[相对导入](../../language/07-modules/01_import_function.xl)、[读取 JSON](../02-json/01_read_field.xl)和[临时文件](../03-files/02_temporary_text.xl)。带配套数据的几课从本目录读取输入，生成文件的课程会清理自己的临时目录。

## 运行

从仓库根目录进入本课目录，先验证一组报告选项。

```powershell
Set-Location examples/learn/stdlib/22-applications
../../../../release/win_x64/xl.exe run 01_report_command.xl -- report --name tea --limit 3
```

```sh
cd examples/learn/stdlib/22-applications
../../../../release/linux_x64/xl run 01_report_command.xl -- report --name tea --limit 3
```

从发行目录进入本课目录时，编译器路径用 `../../../../xl.exe` 或 `../../../../xl`。后续在本目录换用表中的文件名和参数。配套输入留在同一目录，做练习时先复制数据文件。

## 验证输入

| 课程 | 参数 | 预期和练习 |
| --- | --- | --- |
| [01 验证命令行选项](01_report_command.xl) | `-- report --name tea --limit 3` | 输出 `report:tea:3`。交换选项顺序，结果保持一致。把上限改成 `3x`，应显示上限提示并以状态 2 退出。 |
| [02 加载 JSON 设置](02_load_settings.xl) | `-- settings.json` | 输出 `localhost:8080` 和 `Debug: true`。在数据副本中填入数值端口 `9000`，第一行应使用新端口。把值换成字符串 `"9000"`，应显示端口提示并以状态 1 退出。 |

## 从一条记录到报告

| 课程 | 参数 | 预期和练习 |
| --- | --- | --- |
| [03 解码带引号的 CSV 字段](03_decode_sales_row.xl) | 省略 | 逐行显示 `North, East`、`Book "Guide"` 和 `120`。在记录末尾加一个逗号，最后多出一个空字段。 |
| [04 汇总各地区销售额](04_report_sales.xl) | `-- sales.csv` | 地区金额为 150、80，总额为 230。在数据副本中新增一行 `South,Tea,20`，South 的小计变成 100，总额变成 250。把金额换成 `oops`，程序报告出错行并以状态 1 退出。 |
| [05 读取日志级别](05_read_log_level.xl) | 省略 | 显示 `INFO` 和 `invalid`。修改级别字段，消息里保留其他级别字样，比较第一行。 |
| [06 统计整个日志文件](06_summarize_log.xl) | `-- sample-log.txt` | 按 INFO、WARN、ERROR 和无效记录的顺序输出 2、1、1、1。把 WARN 记录改成 INFO 后，前两项变成 3、0。 |

CSV 课按行读取教学数据，支持引号字段内的逗号和成对双引号。每条记录占一行，金额是最多六位的非负整数。日志课使用由日期、级别和消息组成的固定样本，关心级别字段和记录位置。

## 生成并读回结果

| 课程 | 预期和练习 |
| --- | --- |
| [07 计算资源摘要](07_hash_asset.xl) | 输出文件名、3 字节和由 64 个十六进制字符组成的 SHA-256 摘要。改动一个字节后，长度保持 3，摘要随内容而变。 |
| [08 构建资源清单](08_build_asset_manifest.xl) | 从生成的 JSON 读回两个文件及其长度。增大样式文件，比较两条记录的长度和摘要。 |
| [09 验证文件备份](09_verify_file_backup.xl) | 输出 `Verified: app.bin.bak, 3 bytes`。在复制后改写备份试验失败分支，程序报告 `Verification failed` 并检查元数据文件尚未生成。 |
| [10 生成静态页面](10_build_static_page.xl) | 从生成的 HTML 读回 `<h1>Tea &amp; cake &lt;today&gt;</h1>`。将标题改为 `<b>Tea</b>`，比较页面源码中的标题正文。 |
| [11 合并本地通知](11_merge_notice_templates.xl) | 显示 Lin 和 Mina 各自的取货时段。只修改 Mina 的时段，检查读回的两份通知。 |
| [12 保存待办状态](12_update_todo_store.xl) | 重新打开 JSON 后还有 `review docs` 待办，完成数为 1。把修改下标换成 1，待办变为 `write examples`。 |

[查找 Windows 原版应用的对应课程](../legacy-apps.md)
