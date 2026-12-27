# 终端输入与输出

按[启动说明](../../README.md#开始运行)运行。读输入的课程会等待键盘或重定向的数据，课首写明了输入内容。标为标准错误的文字可能与普通输出交错显示。

## 先把结果写出来

先对照有无换行，再将正常结果与诊断分开写入两条流。把标准输出保存为文件时，错误提示仍可以留在终端。

- [接着上一段文字输出并换行](03_write_parts.xl)
- [分别写入标准输出与标准错误](01_choose_output_stream.xl)
- [把诊断分段写到标准错误](04_write_diagnostic.xl)

## 一次读一行

运行后输入文字并按回车。输入结束时，`readLine` 返回 `null`，只输入回车会读到空字符串。在空行开头，Windows 控制台通常用 Ctrl+Z 再按回车结束输入，Linux 终端用 Ctrl+D。也可以直接使用管道来复现。

- [读一行文字并清理两端空白](05_read_line.xl)
- [从两行输入拼出一条库存记录](06_read_two_lines.xl)
- [区分空行与输入结束](07_blank_or_eof.xl)
- [输入一开始就结束时使用默认文字](08_default_at_eof.xl)

从仓库根目录运行第 6 课，预期输出 `tea=3`。Windows PowerShell 用两项数组提供两行输入。

```powershell
"tea", "3" | ./release/win_x64/xl.exe run examples/learn/stdlib/20-console/06_read_two_lines.xl
```

Linux 终端用 `printf` 产生相同的两行。

```sh
printf 'tea\n3\n' | ./release/linux_x64/xl run examples/learn/stdlib/20-console/06_read_two_lines.xl
```

## 改变读取单位

一次读取一个字符时要注意汉字和字节的区别。改成循环读多行时，需要同时考虑输入结束和用户主动输入的空行。

- [逐个读取两个不同字节长度的字符](09_read_character.xl)
- [循环读取多行直到遇到空行](10_stop_on_blank.xl)

## 尺寸、颜色与会话

终端可能不支持样式。把提示直接写进文字，让保存到文件的输出也容易阅读。最后一课在交互式终端使用短会话，自动验收检查重定向分支。

- [查看输出区域的列数和行数](11_terminal_size.xl)
- [在支持的终端中用命名常量设置样式](02_apply_named_style.xl)
- [选择前景色并在重定向时保留纯文字](12_color_and_text.xl)
- [在错误流上强调提示文字](13_style_error.xl)
- [按终端能力选择会话或普通文本输出](14_terminal_or_pipe.xl)

[返回标准库](../README.md#终端输出)
