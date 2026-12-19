# xlang 源码调试与 DAP

2026-12-18 开发版。命令行和适配器已在 Windows x64 与 Linux x86_64 验证。图形 IDE 在 Windows x64 验证。

## 第一次调试

把当前工具链目录放入 PATH。从仓库根目录启动[示例工程](../examples/debugger/demo.xlp)。

```sh
xl dbg examples/debugger/demo.xlp --break bill.xl:2
```

首次暂停后输入 `bt`，能看到 `discounted` 和 `<top-level>` 两帧。`vars` 显示 `price = 20`、`rebate = 5`，此时赋值语句还未执行。输入 `n`，再输入 `p result`，结果为 `15`。依次输入 `clear`、`c`，程序打印 `15`、`25`、`35` 并退出。

```sh
xl dbg examples/debugger/main.xl --jit -DSALE --break bill.xl:2
```

第二个命令使用即时编译，优惠改成 `12`。`TOTAL` 宏的调用方在 [main.xl 第 11 行](../examples/debugger/main.xl#L11)，被调用函数在 [bill.xl](../examples/debugger/bill.xl)。条件编译中未选中的行没有可执行位置，断点不会移到另一条分支。

| 命令 | 作用 |
|---|---|
| `bt`、`frame 1`、`vars` | 查看调用栈、切换栈帧、查看参数和变量 |
| `p price - rebate` | 对当前帧求值 |
| `n`、`s`、`o` | 逐过程、进入、跳出 |
| `break bill.xl:6`、`clear` | 加断点、清空断点 |
| `c`、`q` | 继续、结束本次调试 |

没有指定断点时，`xl dbg` 在首个可执行位置暂停。带断点时可加 `--stop-on-entry`。相对断点路径从程序工作目录解析。用 `--` 分隔程序参数。

## 在 IDE 中调试

在工具链设置中选择本次构建的 `xl.exe`。打开 `examples/debugger/demo.xlp` 或入口文件，单击行号旁的标记栏设置断点。**调试**菜单和底部面板使用同一会话。暂停时橙色箭头指向当前行。选中调用栈中的函数查看该帧，单击变量左侧的加号展开子项。

调试混编工程时，请打开 `.xlw` 或 `.xlp`，将执行目标设为项目。F6 和 JIT 调试会读取当前配置的 `includePaths`、`libraryPaths`、`linkLibraries`。前两项的相对路径从 `.xlp` 所在目录解析。以 Windows 为例，调用 `SystemParametersInfoW` 的项目可在配置中写 `"linkLibraries": ["user32"]`。

F6 在普通构建的输出目录生成独立的调试 EXE，便于加载同目录的动态库，并让 `path.appDir()` 指向项目的资源目录。结束会话后调试器删除临时 EXE，保留原有程序。选择“当前文件”会脱离工程配置。

| 快捷键 | 操作 |
|---|---|
| F5 | 保留原有的普通运行 |
| F6、Ctrl+Shift+F6 | 启动调试或继续、启动 JIT 调试 |
| Ctrl+F6、Shift+F6 | 请求暂停、结束调试或断开附加 |
| F9、Ctrl+Shift+F9 | 切换当前行断点、清空所有断点 |
| F10、F11、Shift+F11 | 逐过程、进入、跳出 |
| Ctrl+F10 | 运行到光标所在行 |

在调试控制台输入命令，回车执行。条件、命中规则和日志点作用于编辑器光标所在行，删除该断点会同时移除规则。行断点、函数断点、异常筛选和监视表达式随工作区会话保存。调试配置不保存令牌、变量值、控制台记录或内存脚本的内容。

| 示例 | 效果 |
|---|---|
| `watch price - rebate`、`unwatch` | 随所选栈帧求值、清空监视 |
| `result + 1`、`set result = result + 1` | 查看计算结果、将新值写回目标 |
| `if price >= 30`、`hit 2`、`hit %2` | 设置条件、第 2 次命中、每 2 次命中 |
| `func discounted` | 切换函数入口断点，再输入一次取消 |
| `catch raised`、`catch uncaught`、`catch all`、`catch off` | 分别选择抛出、未捕获、两者或关闭异常暂停 |
| `log price={price}` | 输出日志并自动继续，双写大括号表示字面量 |
| `input 你好`、`eof` | 给启动的目标发送一行 UTF-8 文本、关闭输入 |
| `attach 进程号 令牌` | 附加到已主动启用调试的本机进程 |

## DAP 客户端

以子进程启动 `xl dap`，通过标准输入输出传输带 `Content-Length` 的 UTF-8 JSON 消息。参阅 [DAP 协议说明](https://microsoft.github.io/debug-adapter-protocol/overview) 和 [请求与事件规范](https://microsoft.github.io/debug-adapter-protocol/specification)。[真实客户端测试](../tools/check_debugger.py) 包含完整的收发与断言。

1. 发送 `initialize`，读取能力标记。使用本机路径，行列默认从 1 开始。
2. 发送 `launch` 或 `attach`。收到 `initialized` 后配置断点，此时启动请求仍在等待。
3. 发送 `setBreakpoints`、`setFunctionBreakpoints`、`setExceptionBreakpoints`，再发 `configurationDone`。之后收到启动响应，目标才开始执行。每次设置行断点会替换该文件的所有断点，空数组表示清除。运行中也可以更新。
4. 收到 `stopped` 后依次查询 `threads`、`stackTrace`、`scopes`、`variables`。`next`、`stepIn`、`stepOut`、`continue` 使用暂停事件中的线程 ID。下一次暂停应重新获取帧和变量引用。
5. `disconnect` 结束适配器。启动的程序由适配器回收。附加的程序保留，暂停中的线程继续运行。一个适配器进程服务一次调试。

对于 `.xlp`，`launch.arguments.configurationId` 可指定本次配置。省略时与 `xl dbg` 一样，使用 `ide.activeConfiguration`，未设置则取首项。`outputDirectory` 可指定调试 EXE 的目录，省略时使用所选配置的 `output` 所在目录。两者均未指定时使用系统临时目录。

下面是 `launch.arguments` 的示例。`program` 支持 `.xl` 和 `.xlp`。省略 `cwd` 时使用入口所在目录，指定时相对入口路径从该目录解析。`buildArgs` 接受 `-D`、`-U`，`args` 传给目标。

```json
{
  "program": "D:/git/x-lang/examples/debugger/demo.xlp",
  "jit": false,
  "stopOnEntry": true,
  "buildArgs": ["-DSALE"],
  "args": [],
  "env": {}
}
```

| 请求或事件 | 约定 |
|---|---|
| `loadedSources`、`breakpointLocations`、`source` | 查询源文件、可执行行和内存脚本，按 `sourceReference` 取原文 |
| `setBreakpoints` | 可带 `condition`、`hitCondition`、`logMessage`。不可执行或绑定时校验失败返回 `verified=false` |
| `setExceptionBreakpoints`、`exceptionInfo` | `raised` 在抛出处停，`uncaught` 在异常即将离开顶层时停。IDE 默认选择后者 |
| `evaluate`、`setVariable` | 使用当前暂停的 `frameId` 或 `variablesReference` |
| `xlang/runToCursor` | 传 `source.path`、`line`，设置一次性断点并继续 |
| `xlang/input` | 传 `text`，单次最多 4096 字节，检查 `bytesWritten`。`eof=true` 关闭输入 |
| `xlang/build` | 提供预处理摘要。源文件可含 SHA-256 校验值 |
| `output`、`exited`、`terminated` | 程序输出、所启动进程的退出状态、会话结束 |

## 附加、嵌入与动态脚本

用 `xl build main.xl --debug -o app.exe` 构建，或用 `xl run main.xl --debug` 启动。启动目标前仅在它的进程环境中设置 `XLD_ATTACH`，值为每次随机生成的 32 位小写十六进制字符串。短脚本可设置 `XLD_WAIT=1` 在启动时等待，最长 60 秒。未设置等待时，运行中的目标在后续探针处检查连接。令牌只用于本次本机连接，避免共享或写入配置文件。

在 IDE 选“调试 → 附加到进程”，按控制台提示输入进程号和令牌。第三方客户端使用 `attach`，参数为 `processId`、`token`、`stopOnEntry`。附加时标准流仍归宿主管理。未显式启用调试的程序无法通过此入口附加。

嵌入式宿主链接 `xlc.dll` 或 `libxlc.so`。在创建上下文之后、运行脚本之前调用 `xlcSetDebugMode(ctx, 1)`，通过 `xlcAddSourceString` 提供逻辑名称和源码，最后调用 `xlcRun`。同样使用上述附加环境。IDE 使用只读标签显示内存脚本。可运行的宿主及会话见 [宿主示例](../tools/debugger_embedded_host.py) 和 [附加测试](../tools/check_debugger.py)。精简运行库 `xl.dll` 不导出这些编译器调试接口。

[C 宿主示例](../examples/debugger/xl_dll_debug_host.c) 使用同一份脚本展示两个接口。将 `release/win_x64` 加入 PATH 后，可从仓库根目录用 MinGW 编译。默认版本只链接精简库，定义宏后输出 `42`，清空宏后再次运行输出 `0`。带 `XLC_DEBUG_HOST` 的版本链接编译器库，支持上面的附加流程。

```sh
gcc -Irelease/win_x64/include examples/debugger/xl_dll_debug_host.c release/win_x64/xl.dll -o slim-host.exe
gcc -DXLC_DEBUG_HOST -Irelease/win_x64/include examples/debugger/xl_dll_debug_host.c release/win_x64/xlc.dll -o debug-host.exe
```

## 能力与边界

- 调试器在语句执行前暂停。调用栈来自实际激活记录。异步任务和生成器携带任务 ID、恢复次数、创建位置。`[async]` 标记的历史调用位置没有可写变量。其他线程可能仍在执行原生代码，只报告已知线程的名称，不读取其活动变量。
- 原生调用期间的暂停请求要等到下一处 xlang 探针生效。调试器可跨过 C 调用，不提供 C 内部单步、远程附加和任意地址读写。
- 表达式支持标识符、字段、下标、括号、算术、比较和短路逻辑。求值不会运行用户函数。写回只支持已初始化且可写的数值、布尔值和拥有所有权的局部字符串。常量、借用字符串、对象、捕获单元和不支持的 ABI 不允许写回。
- 快照最多 256 帧、2048 个值，集合按可读布局展开，最多 5 层。循环引用和截断有专门标记。不可读值和未初始化值不推测内容。源文件修改后应重新启动调试。
- Windows 使用本地命名管道，Linux 使用 Unix 域套接字。适配器核对目标 PID，Linux 也核对用户身份。控制通道和程序标准流分离。

## 代码与回归

| 阶段 | 实现 | 主要回归 |
|---|---|---|
| 1 | [XLIR](../src/ir/xl6_ir.h)、[插桩](../src/cgen/xl6_ir_cgen_debug.c)、[目标端](../src/runtime/xl6_debug_target.h) | 多文件、宏、源文件校验、递归、提前返回、导出全局量 |
| 2 | [共享会话](../src/debug/xld_session.inc)、[DAP](../src/debug/xld_dap.inc)、[命令行](../src/debug/xld_cli.inc) | 真实进程、动态断点、单步、异常、标准流、终止 |
| 3 | [IDE 面板](../ide/src/ui/debug_view.c)、[GUI 验证](../ide/tools/check_debugger.py) | 标记栏、工具栏、跨文件栈、变量、监视、脚本变量写回与断开 |
| 4 | [高级断点](../src/debug/xld_break.inc)、[表达式](../src/debug/xld_eval.inc)、[写回](../src/runtime/xl6_debug_write.h) | 命中次数、条件、日志点、修改、异步、生成器与异步生成器 |
| 5 | [平台通道](../src/debug/xld_platform.inc)、[嵌入接口](../src/api/xl_api.c) | Linux x86_64、已授权附加、JIT、内存源码 |

使用同一构建的工具链和 SDK。`python tools/check_debugger.py` 在 Windows 和 Linux 验证真实进程，`python ide/tools/check_debugger.py` 在 Windows 隐藏窗口中验证 AOT、工作区混编项目、JIT、动态脚本附加。GUI 用例通过 IDE 的正式操作入口驱动，带时间上限，临时会话与用户工作区分开。

## 架构决策

IDE 每次调试启动一个独立的 `xl dap` 进程。引擎以 `xld` 内部源码模块组织，供 `xl dap` 和 `xl dbg` 共用。`xlc` 只负责调试构建，目标程序单独运行。普通构建和精简版 `xl.dll` 不引入会话、监听或调试 UI 依赖。

```text
xlang IDE                         其他 DAP 客户端
    └───────── DAP / stdio ────────────┘
                   │
          xl dap 适配器进程
                   │
    xl dbg ── 共用 xld 调试核心代码
                   ├── 构建请求 ── xl 编译入口 / xlc ── 调试产物与元数据
                   └── 私有双向管道 ── 被调试程序内的探针与暂停控制
```

`xl dbg` 与 `xl dap` 是两个可选入口，每次会话只启动其中一个。调试核心只暴露会话、断点、执行控制、栈、变量和事件，不依赖 XUI、IDE 工程模型或 DAP JSON。

| 选项 | 适用条件 | 选择 |
|---|---|---|
| `xl dap` 独立进程 | IDE 可选择工具链，第三方客户端可指定命令和参数 | 推荐，能沿用当前 CLI 和版本管理 |
| 新增 `xld.exe` | 调试器要独立安装、升级，或客户端要求单独可执行文件 | 将来增加薄启动入口，复用同一核心 |
| 在 `xlc.dll` 内运行完整调试会话 | 宿主直接链接编译器 | 编译锁、工作目录、执行控制和长生命周期会话耦合，维护成本高 |
| 独立 `xld.dll` 或 `libxld.so` | 其他进程需要通过稳定 C ABI 自定义调试前端 | 等确有第二个原生宿主再公开 ABI |
