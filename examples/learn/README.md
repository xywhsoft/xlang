# 从范例学 xlang

先运行一课，对照课首给出的结果。然后只改一处输入，先预测，再运行。按下面的链接顺序学习，文件编号用来定位源码。需要配套文件的课程会标出文件名。

## 开始运行

在仓库根目录选择当前平台的命令。下面的入门练习只用标准库，Windows 示例使用 xlang 0.8.0 验证。

```powershell
./release/win_x64/xl.exe run examples/learn/language/01-start/01_hello.xl
```

```sh
./release/linux_x64/xl run examples/learn/language/01-start/01_hello.xl
```

你会看到 `hello, xlang`。从发布目录学习时，进入平台目录，将命令里的编译器路径换成 `./xl.exe`（Windows）或 `./xl`（Linux），源码路径仍为 `examples/learn/…`。扩展库课会注明所需版本。

## 第一次练习

先用两个数字算库存，再把它写成可读取文件的小工具。可以分几次完成，每次只增加一种写法。遇到新语法时先打开「准备」里的短例子。

| 这一步要做什么 | 准备 | 练习与自查 |
| --- | --- | --- |
| 记住一个数量 | [变量](language/01-start/02_variables.xl) | [两种商品相加](stdlib/12-inventory/02_add_two_counts.xl)，先算出 3 + 7 |
| 逐项累加 | [遍历数组](language/04-data/04_iterate_array.xl) | [观察每轮小计](stdlib/12-inventory/03_running_total.xl)，应先看到 3，再看到 10 |
| 复用同一段程序 | [返回计算结果](language/03-functions/01_return_value.xl) | [写成合计函数](stdlib/12-inventory/04_total_function.xl)，增加数量 4 后得到 14 |
| 给商品加上名称 | [按键读取字典](language/04-data/05_dict_keys.xl) | [读一条记录](stdlib/12-inventory/05_read_stock_row.xl)，再[遍历多条](stdlib/12-inventory/06_total_rows.xl)，总数仍是 10 |
| 换用 JSON | [读取字段](stdlib/02-json/01_read_field.xl) | [解析库存文本](stdlib/12-inventory/07_parse_stock.xl)，核对结果与上一行相同 |
| 检查输入 | [按条件选择](language/02-control/01_if_else.xl)与[处理错误](language/05-errors/01_catch_value_error.xl) | [检查库存记录](stdlib/12-inventory/README.md#给输入加上检查)，观察少了数量字段时的提示 |
| 读入一个文件 | [命令行参数](language/01-start/06_command_line.xl) | [运行完整程序](stdlib/12-inventory/README.md#完整程序)，核对 `Total units: 10` |

完成后可以试试[开放工单报告](stdlib/16-jsonl-report/README.md)。保留逐行计数的思路，这次只统计状态为 `open` 的记录，再算它占总数的百分比。

## 学习路线

1. [语言特性](language/README.md)从第一行代码走到函数、容器、类、模块、异步与 C 混编。
2. [标准库](stdlib/README.md)从处理文字、JSON 和文件走到时间、字节编码与命令行工具。
3. [扩展库](extlibs/README.md)按任务选择配置、数据格式、本地化、图像或网络等主题。按课上的平台和版本说明安装对应包。
4. 综合练习把命令行、文件和文本处理用在同一个小工具里。可以[汇总库存](stdlib/12-inventory/README.md)、[统计开放工单](stdlib/16-jsonl-report/README.md)，再走进[综合应用路线](stdlib/22-applications/README.md)，从验证选项到保存待办状态。
5. [网络服务实战](../network/README.md)包含 24 个主题。从 TCP、HTTP、WebSocket 出发，用 xweb 实现带登录的 SQLite 应用，再运行多站点宿主、热重载和博客后台。首次使用请按课程首页安装配套依赖。

## 按 API 查范例

已经知道函数名时，可以在仓库根目录为一组课程生成可点击的索引。例如查找字符串或缓冲区的用法，可以运行下面的命令，然后打开 `build/learning-examples/text-api.md` 搜索 `string.format` 或 `Buffer.append`。生成过程需要 Python 及本机的 xlang 发行目录。

```sh
python -X utf8 tools/learning_api_index.py --chapter stdlib/01-text stdlib/05-bytes --report build/learning-examples/text-index.json --markdown build/learning-examples/text-api.md
```

每个名称最多推荐三课。上方的用法表只包含成功分析的课程。遇到索引超限或平台不符时，可在导览末尾的“按章节补查范例”中搜索目录和课名，打开源码查看。JSON 报告保留具体诊断。

## 原版范例

Windows 发布目录的三个 `foundation` 脚本可按平台查询、内存诊断和对象生命周期三条路线预习。 [运行基础原版范例对照](stdlib/24-runtime-foundations/legacy-windows.md)

Linux 发布目录 `examples/` 顶层的三个脚本可以按短课顺序预习，再回到原版了解完整用法。 [Linux 根级原版范例](legacy-linux-root.md)
