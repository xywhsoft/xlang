# 从范例学 xlang

先运行，再改一处输入，预测输出并验证。每课都给出可直接运行的命令、预期输出和练习。需要配套源码的课程会写明文件名。下面的顺序适合第一次学习。需要查某个用法时，可以直接跳到对应小节。

## 开始运行

以下命令从仓库根目录运行，使用支持 `currency` 的 xlang 0.6.2 编译器。

```powershell
./release/win_x64/xl.exe run examples/learn/language/01-start/01_hello.xl
```

```sh
./release/linux_x64/xl run examples/learn/language/01-start/01_hello.xl
```

你会看到 `hello, xlang`。从发布目录学习时，进入平台目录，将命令里的编译器路径换成 `./xl.exe`（Windows）或 `./xl`（Linux），源码路径仍为 `examples/learn/…`。扩展库课会注明所需版本。

## 学习路线

1. [语言特性](language/README.md)从第一行代码走到函数、容器、类、模块与 C 混编。
2. [标准库](stdlib/README.md)从处理一段文字走到 JSON、文件、时间和字节编码。
3. [扩展库](extlibs/README.md)从读取自己的配置走到电子名片和命令行选项。按课上的版本说明安装对应包。
4. [综合练习](stdlib/12-inventory/README.md)用命令行、文件、JSON 和模块组成一个小工具。
