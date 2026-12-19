# xlang 性能分析

用 `xl profile` 或 IDE 的“分析”菜单启动一次独立采集。普通构建不启用计时点、采集线程或报告。Windows x64 提供 IDE 和命令行，Linux x86_64 提供命令行及嵌入接口。

## 先试一次慢帧定位

在仓库根目录运行下列命令。Windows 可用 `release\win_x64\xl.exe` 代替 `xl`。输出文件名需要尚未被占用。

```sh
xl profile test/profile/frames.xl --preset test/profile/frames.xlprofile.json --range "布局=symbol:Layout.size" --out frames.xlprof
xl profile report frames.xlprof --top 10
xl profile report frames.xlprof --format html --out frames.html
```

用浏览器打开 `frames.html`。报告完全离线，可直接复制给同事。[示例程序](../test/profile/frames.xl) 的六次回调中，第 4 次主动休眠约 24 ms。点“定位最慢帧”，观察热点表中的原生休眠边界，再点“线程时间线”查看它发生的时间。切回“聚合火焰图”，宽度代表调用路径贡献，同层的左右位置不表示先后次序。

## 在 IDE 中使用

1. 选中工作区的启动项目和编译配置，或打开已保存的单文件。按 **Ctrl+Shift+F7** 或选择 **分析 → 分析整个项目**，默认进行函数计时。调试和性能分析互斥。
2. 要缩小范围，在编辑器将光标放在函数名上，右键加入分析组，也可以打开 **分析 → 分析指定函数** 输入匹配条件。选择“预览”检查符号，随后点“开始分析”。点击采集方式按钮可以在函数计时、短时追踪和 CPU 采样之间切换。
3. 预设为手动开始时，先启动分析进程，在需要的场景点击“开始采集”。“结束采集”只封存数据，目标程序继续运行。程序退出前，同一 IDE 会话不会再启动第二个分析目标。
4. 报告显示在编辑区域的“性能分析”页。点击热点行查看分布和上下游，双击或点击“转到源码”。报告有源码摘要时，IDE 校验磁盘文件，并拒绝跳到有未保存修改的版本。原生边界只显示符号。点击火焰图色块聚焦，重复点击返回上级，右键重置。图形按钮可切换聚合调用路径、时间线及帧回调。
5. “历史报告”打开已有文件。“选择基线”将另一次采集与当前报告比较。“离线报告”生成并打开自包含 HTML，支持拖动选区、挑选慢调用、查看异步任务、按线程筛选和反向调用路径。HTML 中过滤文字只隐藏行，保持占比分母不变。
6. IDE 默认将历史保存在用户主目录的 `.xlang/profiles`。用“保存组”主动保存分析条件。IDE 不会把分析条件添加到 `.xlw` 或 `.xlp`。在另一份检出中重开报告，先打开对应工程，以其清单目录解析相对源路径。

分析组输入框使用英文分号分隔多条规则。以下为可直接输入的示例。

| 输入 | 效果 |
| --- | --- |
| 空白 | 当前目标中可观测的全部函数 |
| `Layout.*;Texture.size;-*.debug` | 两个包含条件取并集，排除条件优先 |
| `file:scenes/title/**;module:layout` | 指定目录或源模块 |
| `tick;@tick;#durationMs=5000` | 追踪模式中用 tick 标记帧，录制五秒。开启“含子调用”后可追踪内部调用 |
| `@tick;+布局=symbol:Layout.size` | 自动为回调和布局调用标记区间 |
| `fetch;#followTasks=1` | 选择“含子调用”并跟随已关联的任务 |

“加入组”追加选中行的源码位置，“只分析此项”用该位置重新采集。修改范围只影响下次运行。

## 采集模式

| 参数 | 采集的内容 | 适用场景 |
| --- | --- | --- |
| `--method timing` | 线程、函数、调用路径、计数和耗时直方图。默认值 | 初次定位热点、检查调用次数、测量指定函数组 |
| `--method trace` | 上述汇总以及有限数量的真实调用区间 | 卡顿、帧尖峰、一次请求、生成器、异步恢复 |
| `--method sample` | 按线程 CPU 增量加权的栈样本，无单次计时 | 分析计算密集的热点或较长执行过程 |

```sh
xl profile main.xl --out run.xlprof
xl profile main.xl --jit --include "symbol:Layout.*" --scope subtree --follow-tasks --out group.xlprof
xl profile game/project.xlp --configuration development --method sample --interval 5ms --out cpu.xlprof
xl profile main.xl --method trace --frame tick --range "请求=serve" --delay 1s --duration 5s --out slow.xlprof
xl profile main.xl --manual --out manual.xlprof
```

手动模式下，在另一个终端运行 `xl profile start manual.xlprof`，随后用 `xl profile stop manual.xlprof` 结束。控制文件只在驱动进程运行期间有效。控制轮询约 25 ms，适合选择一段场景。帧和请求应使用函数区间。时间参数接受整数毫秒或带 `ms`、`s` 的整数。延迟相对程序启动，开始请求和延迟条件均成立后才录制。到达时长自动封存，命令行驱动继续等待目标退出。

### 目标、范围和预设

- `xl profile` 接受 `.xl` 或 `.xlp`。工作区由 IDE 选择启动目标。使用项目的活动配置，或用 `--configuration` 指定配置。与调试器共用项目启动解析，保留头文件、库目录、链接库、工作目录、运行环境和参数。可额外传 `-DNAME=1`、`-UNAME`、`--inc-path`、`--lib-path`、`--link`、`--gc-sections`。用 `--` 后面的参数覆盖该次启动参数。
- AOT 使用独立的临时程序。项目配置有输出位置时，临时程序和产品在同一目录，保持资源定位。可以显式选择 `--output-dir` 和 `--cwd`。目标自身的存档、联网和其他副作用照常发生。JIT 使用 `xl` 宿主，程序目录与独立 EXE 可不同。
- 不指定 `--out` 时，命令行在当前目录生成唯一报告并将路径写到标准错误。显式文件和导出文件都要求新路径。保留目标程序的标准输出和退出状态。默认不会在报告里保存源代码全文、参数值、局部变量、环境变量或原始命令行。报告仍会显示文件名、函数名、配置、摘要和时间数据。
- 包含条件 `--include` 和排除条件 `--exclude` 可以重复。支持 `symbol:类.方法`、`symbol:模块.函数`、`file:目录/**`、`module:文件主名`、`native:C符号` 以及 `site:相对路径:行号:限定名称`。不带前缀按符号名匹配。通配符 `*` 可跨目录，`?` 匹配一个字节。单独使用方法名可匹配多个类。对匿名或重名函数优先使用报告中的位置。源根之外的绝对路径仅保留文件名。
- `--scope selected` 只给选中函数生成探针。`--scope subtree` 在候选调用点保留入口检查，仅在动态根范围内记录子调用。默认按线程跟随同步路径。`--follow-tasks` 允许显式跟随带任务标识的异步恢复。`--preview` 列出匹配项和潜在子调用，程序入口提前返回。空匹配报错，不会退回全量。
- `--frame` 和可重复的 `--range 名称=选择器` 仅用于追踪。自动在命中函数的进入和退出标记区间，排除条件优先。每个函数最多关联一个命名区间。建议选唯一的主帧回调，避免把嵌套回调计作多帧。默认预算为 16.67 ms，可在 HTML 修改。帧回调时间不代表显示帧率或 GPU 时间。

可复制[分析组示例](../test/profile/frames.xlprofile.json)，使用 `--preset 文件.xlprofile.json` 加载。命令行的单值选项覆盖预设，包含、排除和命名区间列表追加。

```json
{
  "version": 1,
  "name": "布局追踪",
  "method": "trace",
  "include": ["symbol:tick"],
  "exclude": ["symbol:*.debug"],
  "scope": "subtree",
  "followTasks": 1,
  "start": "auto",
  "delayMs": 0,
  "durationMs": 5000,
  "frame": "symbol:tick",
  "ranges": ["布局=symbol:Layout.size"],
  "maxEvents": 250000
}
```

## 指标和数据质量

- **自身耗时** 从每段经过时间扣除同步可见子区间，包含未观测调用、同步阻塞、锁等待和调度延迟。占比以选中线程内所有可归属自身时间之和为分母。多线程之和可能超过录制时长。
- **累计耗时** 在同线程同一符号的递归中只计算最外层区间。树中保留各层。均值使用所有完整调用的含子耗时之和除以完整次数。异常退出另计。跨录制边界的调用只计可见时长和截断次数。
- **P50、P95、P99** 使用 256 桶近似直方图。至少需要 2、20、100 个完整样本。小样本请看实际最大值。纳秒是存储单位，分辨率取决于平台时钟。极短调用可显示为零。
- **异步函数和生成器** 按恢复执行段统计次数，任务 ID、父任务、创建时间和产出记录可在追踪中关联。端到端视图使用创建到可见末段的时间。挂起间隔不计入恢复段，段内同步等待仍计入。不同线程间不互相扣除耗时。
- **CPU 采样** 由编译器维护可观测的调用栈。采集线程定期检查各线程的 CPU 进度，以区间末端的稳定栈归属增量。Windows 使用线程周期数，Linux 使用线程 CPU 纳秒。默认间隔 5 ms，支持 1 到 1000 ms。报告显示实测轮询频率、直接命中数和未知权重。短函数可能漏采或被归到邻近调用。休眠本身不增加 CPU 权重。采样模式没有精确调用次数和单次分布。
- **原生代码** 识别编译器可见的 extern C 边界，显示 C 符号。原生回调进入 xlang 时重新加入可见栈。优化合并的边界、第三方动态库内部栈、内核代码和 GPU 指令没有独立计量。无法读取线程 CPU 时标记不可用，不以经过时间代替。
- **容量** 每次会话至多注册 128 个线程，每个线程最多 512 层、16384 条路径，追踪环形缓冲每线程 4096 条。后台分批写入。`--max-events` 默认 250000，上限 5000000。查看 `dropped`、`unavailable`、`rejected` 和 `complete`。明细丢失时汇总仍可用，路径或深度超限可能让时间留在上级。异常中止时只读取完整落盘的记录。读取器的原始文件限制为 512 MiB。

## 对比和导出

```sh
xl profile report run.xlprof --sort total --top 20 --thread 1
xl profile report run.xlprof --format json --out summary.json
xl profile report run.xlprof --format csv --out summary.csv
xl profile report cpu.xlprof --format speedscope --out stacks.speedscope.json
xl profile report slow.xlprof --format perfetto --out timeline.json
xl profile diff before.xlprof after.xlprof --per frame --format html --out compare.html
xl profile diff before.xlprof after.xlprof --per call --fail-percent 20
```

线程编号从 1 开始。排序可选 `self`、`total`、`calls`、`samples`、`mean`、`max`、`p95`，对比支持 `delta`。JSON、CSV 使用报告的原始单位。Speedscope 输出聚合路径权重，不能还原顺序。Perfetto 输出带时间戳的真实追踪区间。

对比先按相对文件和名称匹配。唯一的同名函数允许行号移动，重名时还需要位置。文件改名、重载和匿名函数需人工核对。全程比较自身开销，`--per frame` 比较每帧自身开销，`--per call` 比较含子调用的单次均值。无基线值不算百分比。跨计量单位拒绝对比，配置、范围或平台不同会提示。任一正基线项超过指定百分比时返回 3，参数或报告错误返回 2。建议多轮复测，只有可重复、同配置、同输入的运行才适合设置阈值。

## 嵌入和验证

在编译器上下文上调用 `xlcSetProfile(ctx, settingsJson)`。沿用预设字段，另外传绝对路径 `out`，可指定源目录 `root` 和 `configuration`。返回非零表示配置成功。传 NULL 关闭并刷新上下文缓存。可用于 `xlcEmitExe`、`xlcEmitC`、`xlcRun` 和 `xlcRelocateModule`。每个模块实例应分配独立文件，嵌入接口会重新写入指定文件。宿主应先排空活动调用，再释放模块以封存报告。CLI 和 IDE 的录制控制文件由驱动创建。直接嵌入建议使用自动开始和限定时长。

- [端到端测试](../tools/check_profiler.py) 可以用 `python tools/check_profiler.py` 运行。含受控时钟、真实编译、JIT、混编项目、模块卸载、异常、递归、异步、生成器、容量、起停及导出。
- [IDE 测试](../ide/tools/check_profiler.py) 使用隐藏窗口验证单文件和工作区。运行 `python ide/tools/check_profiler.py`。
- [开销测试](../tools/profile_benchmark.py) 使用独立 AOT 进程，先预热，再交错运行五轮，输出中位数。运行 `python tools/profile_benchmark.py --runs 5`。

本机 Windows x64 示例，计时范围只含目标程序中的工作负载。第一列循环执行 100 万次很短的函数调用，第二列在单个函数中完成 1000 万次同类计算。定制组只测两个外层函数，追踪限制为 50000 条事件。

| 模式 | 密集短调用 | 单函数计算 | 进程峰值工作集 | 报告大小 |
| --- | ---: | ---: | ---: | ---: |
| 普通构建 | 21 ms | 138 ms | 3.01 MiB | 无 |
| 指定外层函数 | 21 ms | 130 ms | 3.17 MiB | 662 B |
| CPU 采样 | 41 ms | 137 ms | 3.21 MiB | 921 B |
| 全量计时 | 157 ms | 132 ms | 3.18 MiB | 1,128 B |
| 追踪 | 180 ms | 130 ms | 3.51 MiB | 2,272,278 B |

工作集取目标进程的峰值，包含程序、运行库和采集器。报告大小为两段负载合并后的文件大小。基准脚本以 `peakBytes` 和 `fileBytes` 输出对应的字节数。

单次机器上的微小差异可能来自调度或频率波动。对频繁短调用，优先测量外层，再缩小范围查原因。优化结果需要用普通构建、相同工作量重新验证。
