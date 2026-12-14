# 邮件传输层的宿主符号复现

2026-12-14 在 Windows 和 Linux 使用同一批 xlang 0.6.2 隔离工具链复现。上游为 XRT `9d278380fa449e1a74f503bf25de74652bab9232`。[回执](../../../release-materials/provenance/xrt-xmail-transport-link-20261214.json)记录源文件、工具链、目标文件、独立程序及原始报告的哈希。

## 复跑

在 x-lang 根目录使用 Python 3.10 或更高版本、Git、GCC、nm 和 objdump。传入本机完整工具链中的 xl 路径、包含相应提交的 XRT 仓库和一个尚不存在的外部目录。例如在 PowerShell 中运行

```powershell
$xl = "E:/xlang-acceptance/xmail-compose-20261214/restore-win/xl.exe"
python dev/extlibs/xrt-integration/xmail-transport-link-20261214/check.py --xl $xl --xrt D:/GIT/xrt --out "$env:TEMP/mail-transport-repro"
```

Linux 使用相同参数，改用本机的 `python3`、`xl` 和路径。默认从指定 Git 提交直接读取六个头文件。可传 `--ref` 对照其他提交，要求 xmail 单头与仓库候选相同。脚本不收发邮件，也不修改发布树。

## 结果判读

1. 只引入公开 `xrt.h` 的完整 xmail 在 GCC 严格检查下出现三处隐式声明。见输出目录中的 `public.c` 和 `public.log`。
2. 加入同版上游 `include/xrt/detail/wait.h`，三份协议库另取同版 `xmail.h` 中的内部声明。四个目标文件都能编译。用 `gcc -r` 合并后还需 89 个 XRT 符号，其中 86 个已登记，以下三个缺失。三者均接受绝对截止时间 `double iDeadline`，不能用从调用时刻重新计时的相对超时替代。
3. 检查宿主动态库的导出，再用 [mailprobe](mailprobe/include/mail_probe.h) 从 JIT 和独立 AOT 查询 `xl6HostXrtResolveV1`。测试选中 TCP 同步连接和同步流模块。公开的三个相应函数及 `__xrtNetEngineSchedule` 均可查得，虚构符号查不到。

| 函数 | xl.dll 与 libxl.so 导出 | JIT 查询 | 独立 AOT 查询 |
| --- | --- | --- | --- |
| `__xrtNetConnect` | 有 | 无 | 无 |
| `__xrtNetStreamRecv` | 有 | 无 | 无 |
| `__xrtNetStreamWait` | 有 | 无 | 无 |

此脚本返回 0 表示重现既有缺口。若声明、宿主清单或查询结果改变，须重新核对并改用实际链接和网络收发测试验收。合并目标文件仅用于隔离跨库引用，不能证明四个包可独立装载。未修改宿主 ABI，未启用协议客户端。
