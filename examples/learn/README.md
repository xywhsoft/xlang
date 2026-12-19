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

1. [语言特性](language/README.md)从第一行代码走到函数、容器、类、模块、异步与 C 混编。
2. [标准库](stdlib/README.md)从处理文字、JSON 和文件走到时间、字节编码与命令行工具。
3. [扩展库](extlibs/README.md)按任务选择配置、数据格式、本地化、图像或网络等主题。按课上的平台和版本说明安装对应包。
4. 综合练习把命令行、文件和文本处理用在同一个小工具里。可以[汇总库存](stdlib/12-inventory/README.md)、[统计开放工单](stdlib/16-jsonl-report/README.md)，再走进[综合应用路线](stdlib/22-applications/README.md)，从验证选项到保存待办状态。
5. [网络服务实战](../network/README.md)包含 24 个主题。从 TCP、HTTP、WebSocket 出发，用 xweb 实现带登录的 SQLite 应用，再运行多站点宿主、热重载和博客后台。首次使用请按课程首页安装配套依赖。

## 原版范例

Windows 发布目录的三个 `foundation` 脚本可按平台查询、内存诊断和对象生命周期三条路线预习。 [运行基础原版范例对照](stdlib/24-runtime-foundations/legacy-windows.md)

Linux 发布目录 `examples/` 顶层的三个脚本可以按短课顺序预习，再回到原版了解完整用法。 [Linux 根级原版范例](legacy-linux-root.md)
