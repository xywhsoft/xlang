# 扩展库核心能力建设

本维护线按原始清单逐名登记。标题写了 60 个，明细有 59 个不同包名。第 60 个待补名。2026-12-26 在本机 Windows x64 运行目录找到全部 59 份 1.0.0 清单。下表记录的是入口抽查和后续验收目标，不能据此判定某个包的实现已经可用。

[本轮进度](#本轮进度) · [临时试用当前候选包](#临时试用当前候选包) · [复核 Linux x64 运行记录](#复核-linux-x64-运行记录)

## 范围

| 方向 | 包名与使用说明 | 初次抽查的入口 | 需要验证的用户任务 |
| --- | --- | --- | --- |
| AI 推理 | [`clip`](../lib/bindings/clip/README.md)、[`embeddings`](../lib/bindings/embeddings/README.md)、[`ggml`](../lib/bindings/ggml/README.md)、[`libsvm`](../lib/bindings/libsvm/README.md)、[`llama`](../lib/bindings/llama/README.md)、[`mnn`](../lib/bindings/mnn/README.md)、[`ncnn`](../lib/bindings/ncnn/README.md)、[`openvino`](../lib/bindings/openvino/README.md)、[`whisper`](../lib/bindings/whisper/README.md) | 模型元数据、核函数、激活函数 | 载入真实模型或权重，执行推理，对照已知输出和错误输入 |
| 向量检索 | [`faiss`](../lib/bindings/faiss/README.md)、[`hnswlib`](../lib/bindings/hnswlib/README.md)、[`vectordb`](../lib/bindings/vectordb/README.md) | 距离、索引参数、预算估计 | 建索引、增删改、查询近邻，核对召回和重新加载 |
| 分词 | [`sentencepiece`](../lib/bindings/sentencepiece/README.md)、[`tokenizers`](../lib/bindings/tokenizers/README.md) | 词数、模型名 | 载入词表及规则，与上游核对多语言文本的 ID 和解码 |
| 数据库与存储 | [`clickhouse`](../lib/bindings/clickhouse/README.md)、[`etcd`](../lib/bindings/etcd/README.md)、[`influxdb`](../lib/bindings/influxdb/README.md)、[`lmdb`](../lib/bindings/lmdb/README.md)、[`minio`](../lib/bindings/minio/README.md)、[`neo4j`](../lib/bindings/neo4j/README.md)、[`tdengine`](../lib/bindings/tdengine/README.md) | 编解码、命令、URI | 真实读写、查询、失败恢复及资源释放 |
| 数据分析 | [`dataframe`](../lib/bindings/dataframe/README.md)、[`flatbuffers`](../lib/bindings/flatbuffers/README.md) | 聚合函数、对齐计算 | 表的选取、分组与连接，或按 schema 构造并读取兼容数据 |
| 云原生与运维 | [`docker`](../lib/bindings/docker/README.md)、[`kubernetes`](../lib/bindings/kubernetes/README.md)、[`opentelemetry`](../lib/bindings/opentelemetry/README.md)、[`prometheus`](../lib/bindings/prometheus/README.md)、[`vault`](../lib/bindings/vault/README.md) | 状态、路径、格式辅助 | 连接本地测试服务管理资源、导出遥测或读写测试数据 |
| 网络协议 | [`coap`](../lib/bindings/coap/README.md)、[`enet`](../lib/bindings/enet/README.md)、[`ftp`](../lib/bindings/ftp/README.md)、[`ldap`](../lib/bindings/ldap/README.md)、[`mdns`](../lib/bindings/mdns/README.md)、[`ntp`](../lib/bindings/ntp/README.md)、[`pcap`](../lib/bindings/pcap/README.md)、[`rtmp`](../lib/bindings/rtmp/README.md)、[`snmp`](../lib/bindings/snmp/README.md)、[`socks`](../lib/bindings/socks/README.md)、[`upnp`](../lib/bindings/upnp/README.md) | 报文和字段处理 | 与本地对端完成一次协议会话，或读写离线抓包文件，验证截断、超时和清理 |
| 消息通信 | [`nanomsg`](../lib/bindings/nanomsg/README.md)、[`nsq`](../lib/bindings/nsq/README.md)、[`zeromq`](../lib/bindings/zeromq/README.md) | 帧处理、主题校验 | 两端实际收发，检查多帧、超时、断开和重连 |
| 音频处理 | [`libsndfile`](../lib/bindings/libsndfile/README.md)、[`opus`](../lib/bindings/opus/README.md)、[`portaudio`](../lib/bindings/portaudio/README.md)、[`sox`](../lib/bindings/sox/README.md)、[`taglib`](../lib/bindings/taglib/README.md) | 格式、采样参数 | 音频样本读写、编解码、设备流、效果处理或标签往返 |
| 文档与网页 | [`html5`](../lib/bindings/html5/README.md)、[`pdfium`](../lib/bindings/pdfium/README.md)、[`pptx`](../lib/bindings/pptx/README.md) | 枚举、转义、单位换算 | 解析 DOM、渲染真实 PDF 或生成能被独立阅读器打开的演示文档 |
| 文字与国际化 | [`harfbuzz`](../lib/bindings/harfbuzz/README.md)、[`icu`](../lib/bindings/icu/README.md) | 方向、文字系统、格式名称 | 实际字形排布、分段、正规化和区域格式化 |
| 开发工具 | [`git`](../lib/bindings/git/README.md)、[`treesitter`](../lib/bindings/treesitter/README.md) | 对象、节点和语言名称 | 在临时仓库读写历史，或对真实源码增量解析和查询 |
| 硬件设备 | [`canbus`](../lib/bindings/canbus/README.md)、[`gpio`](../lib/bindings/gpio/README.md) | 帧字段、初始化 | 虚拟设备回归后单独记录真机收发、读写和关闭 |
| 其他 | [`passkey`](../lib/bindings/passkey/README.md)、[`pkg.math`](../lib/bindings/pkg.math/README.md)、[`ratatui`](../lib/bindings/ratatui/README.md) | 参数、运算、界面辅助 | 使用标准实现完成测试注册和验证、检查数值边界或渲染可交互终端 |

## 进度与验收

每包先说明可完成的任务和限制。源码放在 `lib/bindings/<包名>/`，与已安装的包分开测试。保留原有接口，新增能独立运行的范例和断言。既有占位函数的兼容测试不计作核心功能验收。涉及上游库的包应记录所用版本、许可和实际调用路径。

按包记录静态检查、即时运行、独立编译运行及所用平台。依赖模型、外部服务、硬件或跨平台验证的部分分别标明。仅在安装和验收完成后更新交付记录。运行目录、模型、第三方构建树和二进制产物不入库。

验证特定错误时使用 `catch IOError caught` 这样的类型和变量组合。单个变量名会捕获任意错误，可能吞掉失败断言。共用验收脚本在编译前检查解包后的源码、测试、范例和联测脚本，拒绝单独以错误类型名称作为变量的写法。运行 `python -B tools/test_check_ml_extlibs.py` 可复查这项检查和打包隔离。

### 复核 Linux x64 运行记录

执行 `python -B tools/check_core_linux_progress.py --json`，可查看 Linux x64 虚拟机运行记录与当前源码匹配的包名、入口数和证据文件。命令在临时目录重建测试清单与动态生成的测试文件，核对源码、依赖、测试路径、内容和预期输出的摘要，检查记录中是否包含 ELF 和串口日志摘要。同包的多份匹配记录只计一次。已关联记录但没有任何匹配项时，包名列在 `stale`，命令返回非零状态。尚无虚拟机记录的包列在 `unreported`。

此操作不重新编译和执行程序，也不要求保留之前的可执行文件。统计覆盖 `check_core_linux_aot.py` 选取的入口，以及 `check_gpio_extlib.py` 记录的 Linux 设备与模拟器入口，不能推断 Linux 本机 JIT、外部服务、图形界面或硬件已通过实测。回归测试见 [test_check_core_linux_progress.py](../tools/test_check_core_linux_progress.py)。

### 临时试用当前候选包

本机 Windows x64 上可以直接运行[文章检索](../tools/fixtures/core_articles.xl)和[饮品分类](../tools/fixtures/core_workflow.xl)两个范例，不需要安装预览或修改终端环境。在仓库根目录执行以下命令。

```powershell
python -B tools/run_core_extlibs.py --store D:/xlang-dev-materials/core-extlibs/packages --packages dataframe,embeddings,vectordb,html5 tools/fixtures/core_articles.xl
python -B tools/run_core_extlibs.py --store D:/xlang-dev-materials/core-extlibs/packages --packages sentencepiece,embeddings,vectordb,faiss,hnswlib,libsvm,dataframe tools/fixtures/core_workflow.xl
```

[试用工具](../tools/run_core_extlibs.py)根据当前源码选择匹配的验收记录，按摘要核对 ZIP，只解包指定候选和它们声明的候选依赖，其他声明的依赖从同机 SDK 加载。运行前检查编译器实际选中的清单。源码已改变、归档缺失、指定的包没有导入或意外选中了旧包时，停止执行并报告原因。其他机器需要先准备对应的 ZIP 和匹配的运行目录。

`--packages` 后列出脚本会导入的候选包，用英文逗号分隔。脚本路径后可用 `--` 传递参数。脚本沿用调用者的工作目录和标准输入输出，退出码原样返回。请只运行可信脚本，脚本在工作目录写入的数据会保留。试用工具只在子进程设置包搜索路径和临时目录，正常返回、脚本报错或中断时清理本次解包目录。可用 `python -B tools/test_run_core_extlibs.py` 复查选择、错误处理和清理。

### 在独立目录试用旧预览

[此前导出的 Windows x64 预览](../dev/release-materials/provenance/core-local-preview-audio-win-x64-20261229.json)列出预览时 59 个包的版本、归档摘要和本机路径。分 12 组导入，核对编译器实际选中的 59 份清单。另有 `csv`、`zip`、`_libzip`、`_zlib`、`xml.etree`、`xml.sax`、`_expat` 来自同机运行目录。该目录已包含 libsndfile 2.1.0 和 opus 2.1.0。这里复查了 503 个原有测试入口的记录，分组导入只核对解析结果。

在本机仓库根目录打开新的 PowerShell 终端，执行下面的命令即可试用旧预览中的三个范例。关闭该终端即可恢复原有环境。其他机器需先取得对应候选包和运行依赖。

```powershell
$record = Get-Content -Raw -Encoding UTF8 dev/release-materials/provenance/core-local-preview-audio-win-x64-20261229.json | ConvertFrom-Json
$env:XLANG_PACKAGE_PATH = $record.preview
.\release\win_x64\xl.exe run .\tools\fixtures\core_workflow.xl
.\release\win_x64\xl.exe run .\tools\fixtures\core_measurements.xl
.\release\win_x64\xl.exe run .\tools\fixtures\core_articles.xl
```

[联调范例](../tools/fixtures/core_workflow.xl)用 SentencePiece 训练 BPE 分词器，调用 embeddings 查询词向量，由 libsvm 判断类别，用 vectordb、Faiss 和 hnswlib 交叉核对最近的饮品，最后用 dataframe 从 CSV 读入订单并汇总。JIT 与独立 EXE 都输出 `奶茶 2 22.50`。

[传感器范例](../tools/fixtures/core_measurements.xl)在本地重放 CoAP Block2 下载。Tree-sitter 筛选温度、湿度并排除序号，dataframe 统计样本数和均值。把汇总表转为 CSV 并重放 Block1 上传，接收端收齐再解析。LMDB 在一次事务中写入原始消息和汇总，重新以只读方式打开后核对。JIT 与独立 EXE 均输出 `温度 2 21.5` 和 `湿度 2 48`。

[文章检索范例](../tools/fixtures/core_articles.xl)从 CSV 读入段落，用 embeddings 生成词向量、vectordb 按文章分组检索，再用 html5 编辑列表，序列化后回读。JIT 与独立 EXE 均输出 `茶 & 水 绿茶、茶叶` 和 `茶 <入门> 红茶`。

[音频范例](../tools/fixtures/core_audio.xl)使用 sox 扩展在内存中封装 WAV，无需启动外部 SoX。libsndfile 分块读取后，opus 编码并将六个包合并到 1024 字节。接收端分两段解码，libsndfile 写入 FLAC，taglib 在内存中修改标题并写入艺术家。用 libsndfile 分别打开原始和修改后的字节串，核对标签及逐包解码所得的 5760 帧 PCM。JIT 与独立 EXE 均输出 `校准片段 5760 1024`。

[上一版分块收发预览](../dev/release-materials/provenance/core-local-preview-relay-win-x64-20261228.json)保留了前三个范例和旧版音频包。

[文章检索预览](../dev/release-materials/provenance/core-local-preview-articles-win-x64-20261228.json)中的 coap 为 2.1.0，可运行饮品和文章检索。新版传感器范例需 coap 2.2.0。

[双范例预览](../dev/release-materials/provenance/core-local-preview-storage-win-x64-20261228.json)保留了先前的包版本和运行结果。

[此前的机器学习预览](../dev/release-materials/provenance/core-local-preview-ml-win-x64-20261228.json)还运行了 [JSON 查询筛选](../lib/bindings/treesitter/examples/filter.xl) 与 [MiniLM 句向量检索](../lib/bindings/embeddings/integration/sentences.xl)。前者依次选出茶和 id 两个字段，后者在启用 `XL_EMBEDDINGS_ONNX` 并提供外部模型时命中 `dog`。参见 [embeddings 的依赖与启动命令](../lib/bindings/embeddings/README.md)。

[首版预览](../dev/release-materials/provenance/core-local-preview-win-x64-20261228.json)的[单程序导入测试](../dev/release-materials/provenance/core-preview-imports-win-x64-20261228.json)另用一个程序依次导入全部 59 个候选并输出 `combined`。第一次在 480 秒时停止，延长时限后 JIT 运行成功，用时 1,224.56 秒。该数字包含编译与加载，并受并行任务影响。此项只核实导入和启动，日常项目建议按需导入。

运行预览脚本和测试需在 Python 环境安装 reportlab、pypdf 和 lxml，用于生成并独立检查交接清单样本。保留本地成对归档后，可用 `python -B tools/stage_core_extlibs.py --work E:/xlang-dev-materials/core-extlibs` 从匹配当前源码的报告创建新预览。成功后将当前终端的 `XLANG_PACKAGE_PATH` 指向最后打印的 `extlibs` 路径即可。脚本每次创建新目录，保留旧预览和 `release`。用 `python -B tools/test_stage_core_extlibs.py` 复查文件范围、依赖版本与路径验证。

### 验证目录和成品归档

[时间窗口、向量筛选、联合字段与遥测批次联测](../dev/release-materials/provenance/core-stored-packages-interval-win-x64-20261231.json)核对 59 份 Windows x64 候选包、613 个既有测试入口的记录和 7 个 SDK 依赖。更新 dataframe、faiss、flatbuffers、opentelemetry 四份归档后，分 12 组检查导入来源，重新运行九个跨库范例。JIT 和独立程序的输出均符合预期。

[CAN 总线、GPIO 和 Git 更新后的联测](../dev/release-materials/provenance/core-stored-packages-hardware-win-x64-20261230.json)复核 Windows x64 的 59 份候选归档、604 个既有测试入口的记录和 7 个 SDK 依赖。本次替换 canbus、gpio 和 git 三份归档，分 12 组核对导入来源，九个跨库范例均重新通过 JIT 和独立程序验证。Linux 设备测试另见[硬件设备候选](#硬件设备候选)。

[磁盘检索、分类概率、分块转写和区域查找更新后的联测](../dev/release-materials/provenance/core-stored-packages-vectors-win-x64-20261230.json)复核 Windows x64 的 59 份候选归档、600 个既有测试入口的记录和 7 个 SDK 依赖。四份归档发生变化，embeddings 归档相同，联测记录已更新。分 12 组核对导入来源后，九个跨库范例均通过 JIT 和独立程序复跑。[饮品分类](../tools/fixtures/core_workflow.xl)增加模拟训练样本，核对普通分类及每类概率，再由三个索引检索、汇总订单。[文章检索](../tools/fixtures/core_articles.xl)将段落向量分行写入快照，两个查询共用一次扫描，然后从同一快照加载索引并生成推荐网页。两项范例的输出保持不变。本次还核对 CLIP 和句向量联测使用的 tokenizers 归档、ICU 联测使用的 HarfBuzz 归档，拒绝过期的依赖记录。

[句向量与传感器时间校准更新后的联测](../dev/release-materials/provenance/core-stored-packages-calibration-win-x64-20261230.json)复核 Windows x64 的 59 份候选归档、591 个既有测试入口的记录和 7 个 SDK 依赖。本轮更新 embeddings、dataframe、ntp 和 influxdb。按组核对导入来源后，用 JIT 与独立程序重跑九个跨库范例。[设备时间校准](../tools/fixtures/core_calibration.xl)重放三个时间源的应答，剔除偏差过大的来源。使用估计偏差修正设备时间，以站点和生效时间关联校准记录，核对两条仅相隔一纳秒的读数分别使用新旧校准值，最后比较三行 InfluxDB 行协议。范例离线执行，真实数据库读写见 influxdb 单包记录。

[云原生与运维更新后的联测](../dev/release-materials/provenance/core-stored-packages-ops-win-x64-20261230.json)核对 59 个 Windows x64 候选、7 个 SDK 依赖和 581 个既有测试入口的记录。相较上一次更新了 Docker、Kubernetes、OpenTelemetry、Prometheus、Vault 五个归档。分组检查导入来源后，八个跨库范例的 JIT 和独立程序均已通过。[订单耗时范例](../tools/fixtures/core_observability.xl)将同一批数据分别写入 OTLP 和 OpenMetrics，逐桶比较累计数量，并将两条耗时超过半秒的预警关联回对应请求。使用 `--verify-only`，验证后已回收解包目录。

[备份、多表写入和书签更新后的联测](../dev/release-materials/provenance/core-stored-packages-backups-win-x64-20261230.json)复核 59 个 Windows x64 候选归档、571 个既有测试入口的记录以及 7 个 SDK 依赖。与上次联测相比，更新了 `lmdb`、`tdengine` 和 `neo4j`。分 12 组导入并核对来源，再用 JIT 和独立程序运行七个跨库范例。传感器范例通过新版 LMDB 写入原始数据和汇总表，重新打开数据库后核对两张表。其他数据库的真实读写见各自的单包记录。本次使用 `--verify-only`，结束后删除解包目录。

[存储包更新后的联测](../dev/release-materials/provenance/core-stored-packages-storage-win-x64-20261230.json)重新核对 59 个 Windows x64 候选及 7 个 SDK 依赖。与上次相比，变更的是 `etcd`、`minio`、`influxdb`、`clickhouse` 四个归档。分 12 组核对编译器导入来源，再运行七个跨库范例，JIT 和独立程序的输出均与上次一致。这些范例不连接上述四种服务，各服务的读写结果见下方单包记录。568 个既有测试入口按记录复核。本次使用 `--verify-only`，没有保留解包目录。

[文档跨库联测](../dev/release-materials/provenance/core-stored-packages-documents-win-x64-20261229.json)核对 59 个 Windows x64 候选、560 个既有测试入口的记录和 7 个 SDK 依赖。分组检查全部候选，并分别用 JIT 和独立程序运行七个跨库范例。[生成交接清单](../tools/fixtures/core_reading_pack.xl)用 dataframe 读取清单、pdfium 在两份 PDF 共五页中按完整批次号抽取三页、html5 复用行模板生成带页码链接的目录。独立读取目录与 PDF，对照每一行的中文、链接、页序和文字，排除 B020 对 B02 的干扰。[偏差诊断](../tools/fixtures/core_diagnostics.xl)把偏差最大的批次写入演讲者备注，单独检查表格及备注。七组输出均通过，未安装候选，临时目录已回收。

[标签筛选和词表阈值联测](../dev/release-materials/provenance/core-stored-packages-filtered-win-x64-20261229.json)核对 59 个 Windows x64 候选包、551 个既有测试入口的记录和 7 个 SDK 依赖。分组解析包含 git 2.2.0 的全部候选，并重新执行六个跨库范例的检查、JIT 和独立程序。[偏差诊断](../tools/fixtures/core_diagnostics.xl)把 ncnn 计算的三组残差交给 hnswlib 2.2.0 批量检索，排除距离更近的停用图样和其他设备图样，核对写入 PPTX 的三行结果。[文章检索](../tools/fixtures/core_articles.xl)在余弦阈值为 1 时，用 embeddings 1.7.1 和 vectordb 1.5.1 同时核对完全同向的词和近似同向的词。[传感器汇总](../tools/fixtures/core_measurements.xl)用 dataframe 1.9.0 合并列序不同的缓存和本次上报，根据序号和指标保留最新值。复查更正、重复上报和 LMDB 写入后的统计结果。六个范例的输出与前次一致，临时目录已回收。

[组合查询与余弦阈值验证](../dev/release-materials/provenance/core-stored-packages-cosine-win-x64-20261229.json)核对 59 个 Windows x64 候选包、542 个既有测试入口的记录和 7 个 SDK 依赖。以 vectordb 1.5.1、dataframe 1.8.0、embeddings 1.6.0 重跑六个跨库范例的检查、JIT 和独立程序。[文章检索](../tools/fixtures/core_articles.xl)从 CSV 读取段落，对“茶”和“咖啡”的词向量取均值，在余弦阈值 1 下命中同方向的“茶咖”。用 html5 写入网页后读回匹配项，核对原有的文章推荐和转义结果。临时验证目录已回收。

[订单排名与分流组合验证](../dev/release-materials/provenance/core-stored-packages-order-ranks-win-x64-20261229.json)在 Windows x64 核对 59 个候选包、540 个既有测试入口的记录和 7 个 SDK 依赖。使用 dataframe 1.8.0 重跑六个跨库范例的检查、JIT 和独立程序，完成后回收验证目录。

[订单范例](../tools/fixtures/core_queues.xl)从 ZeroMQ 接收订单，经 FlatBuffers 校验、nanomsg 分流后，分块回读 4 笔有效订单，另隔离 1 条损坏消息。按客户计算相邻订单数量变化并排名，核对田的最大单是 2 件，林的两笔 10 件订单并列第一。

[采样偏差与演示文稿组合验证](../dev/release-materials/provenance/core-stored-packages-diagnostics-win-x64-20261229.json)在 Windows x64 核对了 59 个候选包归档、537 个既有测试入口的记录和 7 个 SDK 依赖，重新运行了六个跨库范例的检查、JIT 和独立程序。验证目录已回收。

[采样偏差范例](../tools/fixtures/core_diagnostics.xl)用 ncnn 同时输入观测值和基线，读取残差和平方值，再由 hnswlib 查找最相近的参考图样，pkg.math 计算均方偏差，pptx 生成可编辑表格。验证器分别读回两份演示文稿中的数据，确认平稳、整体偏高、单点突增三行的均方偏差为 0、4、16。示例图样只用于测试。

[文章推荐与测量报表组合验证](../dev/release-materials/provenance/core-stored-packages-articles-reshape-win-x64-20261229.json)在 Windows x64 核对了 59 个候选包的归档、528 个既有测试入口的记录和 7 个 SDK 依赖。重新运行五个跨库范例的检查、JIT 和独立程序，完成后回收验证目录。这次组合使用 embeddings 1.6.0、vectordb 1.5.0、dataframe 1.7.0 和 pkg.math 2.1.0。

[文章检索](../tools/fixtures/core_articles.xl)从查询词找相似词，按段落 ID 找近邻，结合正负阅读样本推荐红茶文章，再核对 HTML 转义和回读的标题。[传感器测量](../tools/fixtures/core_measurements.xl)将温湿度的计数和均值转成宽表，用 CoAP 分块传送 CSV，接收端恢复按指标排列的结果并交给 LMDB 保存。

[订单分流和数量变化的组合验证](../dev/release-materials/provenance/core-stored-packages-order-window-win-x64-20261229.json)在 Windows x64 核对 59 个成品包、519 条既有测试入口记录和 7 个 SDK 依赖。重新运行五个跨库范例的检查、JIT 及独立程序，均通过。验证完成后已回收临时目录。

[订单范例](../tools/fixtures/core_queues.xl)用 ZeroMQ 接收多帧消息，FlatBuffers 检查带长度前缀的记录，nanomsg 分开转发有效订单和损坏的原始数据。三条有效记录进入日志，回放时先读取三字节，再分段输入 `StreamReader`，验证长度前缀跨段。dataframe 按客户分组计算相邻订单的数量变化。输出 `接单 3 隔离 1` 和 `林 数量变化 3`。运行本例需要 dataframe 1.6.0 及 flatbuffers、nanomsg、zeromq 2.1.0，按下方命令移除 `--verify-only` 后导出并使用最新组合。

[消息库升级后的组合验证](../dev/release-materials/provenance/core-stored-packages-queues-win-x64-20261229.json)核对 59 个成品包和 513 条既有测试入口记录。五个跨库范例均通过检查、JIT 和独立程序运行。该次验证仅保存记录，未安装扩展。

上述消息库升级时的旧版分流范例在同一进程中监听两个 ZeroMQ 队列。FlatBuffers 按订单 schema 检查多帧消息的二进制正文，借助 nanomsg 将正常和损坏的消息送入不同队列。接收方核对中文客户名、数量和原始字节。两种执行方式均输出 `接单 1 隔离 1`。本例使用 zeromq 和 nanomsg 2.1.0，不能使用上方旧预览。

[包含 TagLib 的组合验证](../dev/release-materials/provenance/core-stored-packages-taglib-win-x64-20261229.json)从成品目录核对 59 个包和 507 条测试入口记录，并重新运行上述四个跨库范例的 JIT 及独立程序。音频五包均为 2.1.0。上方旧预览的 taglib 版本较早，执行当前音频范例需要用下方命令去掉 `--verify-only` 后导出，设置 `XLANG_PACKAGE_PATH` 指向新导出的 `extlibs`。

单包验证和组合预览都用独立临时目录。新验证建议按以下方式运行，目录放在仓库外。以下命令在 Windows x64 的仓库根目录执行。

```powershell
$store = "D:/xlang-dev-materials/core-extlibs/packages"
python -B tools/core_package_store.py --store $store --check sox --input D:/xlang-dev-materials/core-extlibs/downloads/sox-14.4.2-win32.zip
python -B tools/check_core_progress.py --store $store
python -B tools/stage_core_extlibs.py --work D:/xlang-dev-materials/core-extlibs --store $store --verify-only
```

- 三库联合复查用 `python -B tools/check_core_extlibs.py --work $store`。在独立临时目录重复构建并解包，验证后只留每个摘要对应的一份 ZIP 和小型 JSON。失败或中断时同样清理本次目录。[Windows x64 联合复查](../dev/release-materials/provenance/core-data-combined-cleanup-win-x64-20261229.json)覆盖 dataframe、embeddings、vectordb 的全部包内测试和范例、兼容入口、教学课程及独立对照，共 44 个入口。三份成品与单包验证的摘要一致。
- 对支持 `--work`、`--verify-rebuild` 和单包报告的 Windows 检查脚本，`--check` 在临时目录运行验证，核对两个独立构建的 ZIP 后，按 SHA-256 保留一份成品及小型 JSON。用 `--input` 传入校验所需的缓存文件，或在对应脚本支持时传 `--fetch`。单包报告须按原流程复核并登记到本页，组合检查才会选用它。
- 共享脚本中的 `hnswlib`、`libsvm`、`faiss`、`sentencepiece`、`nanomsg` 和 `zeromq` 也按单包名运行，例如 `python -B tools/core_package_store.py --store $store --check hnswlib --input D:/xlang-dev-materials/core-extlibs/downloads/hnswlib-v0.8.0.tar.gz`。用 `python -B tools/test_core_package_store.py` 检查清单中的脚本路径及失败清理。
- `--input-root` 指向下载缓存根目录。给出的 `--input` 路径按该目录解析，保留相对层级，仅复制列出的文件。例如 `--input-root E:/xlang-dev-materials/core-extlibs/downloads --input gensim-4.3.3/test_glove.txt` 只选择一份词表。省略根目录时仍按文件名平铺。
- 复查 MiniLM 时用 `python -B tools/core_package_store.py --store $store --check embeddings --transformer --fetch`，环境要求见 [embeddings 说明](../lib/bindings/embeddings/README.md)。该模式与 clip 优先使用成品目录里与固定报告相符的 tokenizers ZIP。若该 ZIP 不存在才回到历史报告给出的路径，摘要不符会报错。
- `--store` 按登记的摘要验证现存成品及包内源码和动态库。原 `--archives` 仍要求两份原始 ZIP 都在记录的位置。历史报告中的构建路径保留作为当时的记录。使用 `--collect` 可以从报告收集已有 ZIP。原件缺失时可带 `--preview` 指向有 verification.json 和 extlibs 的已验证预览根目录，仅接受重新封装后与原 ZIP 哈希完全一致的包。
- `--verify-only` 仅保存验收记录。需要导出实际可用的扩展目录时去掉该选项，保留 extlibs 与记录。两种模式退出时都回收编译和验证目录。其他底层脚本仍须在独立临时目录运行并在结束时清理。
- Linux 交叉验收入口 `tools/check_core_linux_aot.py` 在独立目录生成 ELF、对象缓存和虚拟机镜像。退出时自动回收该目录，成功时在 `--work` 指定的根目录另存一份 JSON 记录。运行 `python -B tools/test_check_core_linux_aot.py` 检查成功、异常和中断后的清理行为。
- [2026-12-29 组合验证](../dev/release-materials/provenance/core-stored-packages-win-x64-20261229.json)从成品目录核对 59 个包，复查 503 个既有入口的记录并运行四个跨库范例。原 C 盘的 hnswlib、libsvm、openvino、sentencepiece 和 treesitter ZIP 已缺失，本次使用音频预览中按原始摘要还原的成品。这五个包本次没有重新编译。

### 首批设计

1. `vectordb` 提供定长向量的本地精确检索。按字符串 ID 批量写入、删除、分页和查询，支持余弦相似度、内积、欧氏距离和曼哈顿距离。可用字符串标签筛选并限定分数范围。按得分和 ID 确定结果次序。保存后可重建索引。原有召回估计仅作兼容。
2. `embeddings` 流式读取带表头或无表头的词向量文本，支持按词筛选、查词、均值与加权均值池化和单位化。用教学词表与真实词向量样本联测文本检索。1.4.0 起可另外启用 Transformer 句向量推理。
3. `dataframe` 接收有列名的矩形文本表，复制输入，按列投影、筛选、连接、处理独立的缺失值，对指定列做严格数值解析并分组统计。验收覆盖订单分类汇总和库存全外连接。CSV 方言交给专门的文件解析库。

运行 `python -B tools/check_core_progress.py` 核对清单、候选数量、当前源码、测试哈希和执行方式。已恢复外部材料时，加 `--archives` 逐包核对两份归档、包内源码和动态库。日常复查可加 `--store D:/xlang-dev-materials/core-extlibs/packages`，逐包比对保留的成品 ZIP、包内源码和动态库，无需保留编译目录。工具根据源码哈希选择 Windows x64 报告，联测还核对 vectordb 源码、tokenizers 或 HarfBuzz 归档摘要。依赖变化后需重跑相关联测，同一份联合复测报告只统计一次。这个检查复核已有证据，不重新运行各库或修改安装状态。用 `python -B tools/test_check_core_progress.py` 可运行检查工具自身的回归测试。

### 本轮进度

2026-12-31 已有 59 个 Windows x64 候选，其中 31 个为纯源码包，28 个携带上游原生库。清单已全部覆盖。各包的适用环境、外部依赖与未验证功能仍需逐项核对。候选包未安装到正式运行目录。

- Windows x64 已核对全部候选的归档和导入来源。饮品检索、传感器汇总、文章检索、音频处理、订单分流、采样偏差、文档交接、订单耗时和设备时间校准九个跨库范例均通过 JIT 与独立程序验证。
- Linux x64 的隔离虚拟机已验证 `canbus`、`dataframe`、`embeddings`、`gpio`、`nsq`、`ntp`、`pcap`、`pkg.math`、`pptx`、`prometheus` 和 `vectordb` 共 135 个入口。另有 48 个包没有这项虚拟机验收记录。Windows 客户端连接 Linux 测试服务的记录单独列在各包下。
- 本批可运行范例涵盖 [dataframe 按时间分组统计](../lib/bindings/dataframe/examples/interval.xl)、[faiss 按配送条件筛选门店](../lib/bindings/faiss/examples/delivery.xl)、[flatbuffers 混合事件](../lib/bindings/flatbuffers/examples/events.xl)和 [opentelemetry 分批导出](../lib/bindings/opentelemetry/examples/batches.xl)。
- [数据库与存储候选](#数据库与存储候选)的最新范例如下。访问服务的范例可能会读写数据，请按各包说明使用独立测试环境。

| 包 | 可运行范例 |
| --- | --- |
| etcd | [按同一修订号逐页读取键值](../lib/bindings/etcd/examples/scan.xl) |
| minio | [分段下载同一版本的对象](../lib/bindings/minio/examples/download.xl) |
| influxdb | [读写 64 位无符号计数](../lib/bindings/influxdb/examples/counter.xl) |
| clickhouse | [按行数分批提交读数](../lib/bindings/clickhouse/examples/load.xl) |
| neo4j | [用事务书签跨客户端交接包裹](../lib/bindings/neo4j/examples/handoff.xl) |
| tdengine | [在一个请求中为两张设备表分别选列](../lib/bindings/tdengine/examples/meters.xl) |
| lmdb | [压缩备份后核对原始值](../lib/bindings/lmdb/examples/backup.xl) |

云原生与运维的五个范例覆盖流式读取、遥测和条件更新。访问真实服务前请查看相应包的环境与权限要求。

| 包 | 可运行范例 |
| --- | --- |
| kubernetes | [从资源版本开始监听变更](../lib/bindings/kubernetes/examples/watch.xl) |
| docker | [逐段读取容器日志](../lib/bindings/docker/examples/stream.xl) |
| opentelemetry | [通过 HTTPS 发送跨度、日志和指标](../lib/bindings/opentelemetry/examples/secure.xl) |
| prometheus | [将计数器和直方图写入 OpenMetrics 文件](../lib/bindings/prometheus/examples/openmetrics.xl) |
| vault | [按版本更新测试配置中的主题颜色](../lib/bindings/vault/examples/patch.xl) |

<details>
<summary>截至 2026-12-29 的各批次进展</summary>

20 个曾有异常捕获歧义的包已按错误类型复验。首批三个包已增加标签索引、二进制词向量及多列排序，三者均已在 Linux x64 上运行。`hnswlib` 和 `libsvm` 已验证上游文件双向互操作。已用独立穷举验证向量近似检索的召回和 hnswlib 的标签筛选。`sentencepiece` 已验证 Unigram、BPE 训练和候选切分。59 个候选均已在同一扩展目录分组解析，饮品检索、传感器汇总、文章检索、音频处理、订单分流和采样偏差六个跨库范例通过。`embeddings` 的可选 MiniLM 推理已在 Windows x64 上验证。`treesitter` 已验证六种文本谓词。

已在 Linux x64 复测 `embeddings` 的默认配置。`openvino` 已验证加载时指定动态轴尺寸。`pkg.math` 在 Linux x64 上通过独立数值复核。`dataframe` 已在 Windows 和 Linux x64 验证多列分组和全表汇总。`coap` 已双向验证 Block2。LMDB 已验证跨子库事务和跨进程快照。MinIO 已验证分片上传、合并和撤销。etcd 已验证多键条件事务。pcap 已用相同样本核对 Windows 与 Linux x64 的写出结果。tokenizers 已验证批量单句、句对和动态填充，clip 已使用新分词包复验。embeddings 已在 Windows x64 验证联合句对向量和分批推理。1.5.0 的默认静态词表在 Linux x64 复验通过。

dataframe 已在 Windows 和 Linux x64 验证 CSV 和 TSV 读写。html5 已验证元素编辑和分离后的引用。vectordb 已核对按文档分组的检索，并修复大数相消和余弦端点误差引起的排序与阈值问题。gpio 在 Linux 模拟线路中已验证事件时间戳、序号和队列溢出。CoAP 已在本地与 aiocoap 双向验证 Block1 上传。pdfium 已验证中文、英文和跨行匹配位置。FTP 已验证断点下载和失败保留。vectordb 1.4.0 分组检索已在 Linux x64 复验。独立预览已复查分块收发和 CSV 汇总。

opus 已验证压缩帧重组和定长填充。libsndfile 已验证内存读写及输出限额。已在组合预览中复验四个跨库范例。Linux x64 的 embeddings 已搭配 vectordb 1.4.0 复验。SoX 已校验混音矩阵和五种渐变曲线。PortAudio 已验证回调输出队列。TagLib 已验证内存标签编辑。已验证四个音频库协作。ZeroMQ 和 nanomsg 已验证多套接字读写等待。NSQ 已验证多条在途和乱序确认。已在组合预览中复验订单分流。

FlatBuffers 已验证增量读取带长度前缀的记录。dataframe 已验证十种全表和分组窗口计算。vectordb 已验证按 ID 查近邻和按正负样本推荐。pkg.math 已验证配对统计和一元线性拟合。embeddings 已验证相似词、词类比和按重叠窗口检索长文。dataframe 已验证长宽表互转、分组排名、按列名合并和按复合键去重。

llama 已验证流式续写和提前关闭。pptx 已验证可编辑表格和独立读写。pkg.math 已修复与 pptx 同时导入时的 JIT 符号冲突。git 已验证历史目录树和按文件比较两个提交。ncnn 已验证多输入、多输出与紧凑 F32 回传。whisper 已验证双声道转写与 11 种采样率转换。prometheus 已验证按样本数滚动的摘要分位数。

</details>

### 原生机器学习包设计

[tokenizers 2.1.0](../lib/bindings/tokenizers/README.md) 支持批量编码单句和句对，按批内最大长度左填充或右填充，可向上对齐到指定倍数。Windows x64 的[12 个入口](../dev/release-materials/provenance/core-ml-tokenizers-batch-win-x64-20261228.json)通过检查、JIT、AOT 和重复归档比对。BERT、GPT-2、WordLevel 和 Unigram 分别对照官方 Python 绑定。每种执行方式另核对 107 条批量输入的词片、编号、掩码、偏移、窗口与解码结果。导出的 8 个模型均可在 Python 中重新加载，填充和截断配置一致。

[clip 2.0.1](../lib/bindings/clip/README.md) 同步依赖 tokenizers 2.1.0。Windows x64 的[7 个入口](../dev/release-materials/provenance/core-ml-clip-tokenizers-win-x64-20261228.json)已重新验证两份量化 ONNX 编码器、3 张图像、3 条文本与双向检索，JIT 与 AOT 的输出一致。归档中保留匹配的分词器版本要求。

[clip 2.0.0](../lib/bindings/clip/README.md) 配合 tokenizers 2.0.0 使用 ONNX Runtime 1.24.1 在 CPU 上运行 CLIP ViT-B/32，支持图像和文本编码、余弦相似度与双向检索。使用安装了 NumPy、Pillow 的 Python 3.12 执行 `python -B tools/check_clip_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。模型、分词配置、测试照片均保留在外部目录。

[7 个入口](../dev/release-materials/provenance/core-ml-clip-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。三张照片与三段文字双向首选均正确，核对 3072 个特征分量。相对 Python 参考实现，文本和 PNG 余弦相似度均高于 0.99999，JPEG 高于 0.995。另测 RGB8、模型端口不匹配、无效图像、文本截断和资源释放。两次归档一致。当前仅验证上述模型和平台。

[llama 2.1.0](../lib/bindings/llama/README.md) 新增 `stream`，分块读取时复用提示和采样器，可随时停止。已覆盖结束标记落在分块边界、取消、占用冲突、关闭模型后继续读流和上下文复用。NumPy 独立核对 1536 个分数和 48 个贪心词元，另在 Q4_0 模型上比对 16 个词元。[Windows x64 验证](../dev/release-materials/provenance/core-ml-llama-stream-win-x64-20261229.json)覆盖静态检查、JIT、独立程序和两份字节一致的构建归档。模型和编译目录不进入仓库。

[llama 2.0.0](../lib/bindings/llama/README.md) 使用 llama.cpp b7551 加载 GGUF 自回归模型并执行 CPU 分词、还原、分数读取与采样续写。使用安装了 NumPy 的 Python 执行 `python -B tools/check_llama_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。两份测试权重均保留在外部目录。

[8 个入口](../dev/release-materials/provenance/core-ml-llama-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。独立用 NumPy 对 stories260K 执行完整前向计算，核对 3 组提示的 1536 个分数，最大绝对误差低于 0.0081，48 个贪心词元均吻合。另测 stories15M Q4_0、长提示分批、固定种子、中文路径、截断权重、非法参数和关闭后调用。两次归档一致。Linux、GPU、聊天模板和流式输出待验证或开发。

[mnn 2.0.0](../lib/bindings/mnn/README.md) 使用 MNN 3.6.2 单线程 CPU 会话执行内嵌权重的固定形状 float32 模型，按名称排列输入和输出。运行 `python -B tools/check_mnn_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-ml-mnn-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。用上游 schema 生成分类、双输入双输出、图像等模型，分别核对 32 批 192 个分类概率，最大绝对误差低于 8.35×10⁻⁸。覆盖 NCHW 与 NHWC 转换、输入错误后重用、截断文件和模型关闭后的独立结果。两次构建归档一致。Linux、GPU、动态形状与整数端口待验证或开发。

[whisper 2.2.0](../lib/bindings/whisper/README.md) 可按完整帧读取裸 PCM16LE 文件，逐块推理并按文件起点合并字幕。每块最多 32 MiB，尾块不足 100 毫秒时平分最后两块。模型和 WAV 文件在读入前检查长度。[Windows x64 的 9 个入口](../dev/release-materials/provenance/core-ml-whisper-blocks-win-x64-20261230.json)覆盖两次独立构建、静态检查、JIT 和独立程序。用上游 11 秒英语样本重复两次，核对 44 个单词和四段字幕，第二组时间精确偏移 11,000 毫秒。另核对 11,025 Hz 双声道帧边界和短尾块。分块不重叠，跨块连续说话可能切断词句。

[whisper 2.1.0](../lib/bindings/whisper/README.md) 可直接接收单声道或双声道 PCM16，支持 11 种采样率。用 18 组信号检查重采样长度、相位和高频抑制，用原始 16 kHz 单声道及派生的 48 kHz 双声道英文语音核对 WAV、裸 PCM、转写文字和字幕时序。[Windows x64 验证](../dev/release-materials/provenance/core-ml-whisper-stereo-win-x64-20261229.json)覆盖静态检查、JIT、独立程序和两份字节一致的构建归档。模型和编译目录不进入仓库。

[whisper 2.0.0](../lib/bindings/whisper/README.md) 使用 whisper.cpp 1.9.6 在 CPU 上进行离线语音识别。支持 WAV、原始 PCM16 输入、毫秒分段和 SRT 导出。运行 `python -B tools/check_whisper_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。模型不进入包内。

[6 个入口](../dev/release-materials/provenance/core-ml-whisper-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。使用 tiny.en Q5_1 权重和 11 秒英文样本，分别核对 22 个单词、分段时间和 SRT 文本。覆盖 WAV 与原始 PCM 复用模型、截断模型、无张量的测试模型、非法音频和关闭后访问。两份独立归档相同。Linux、多语模型、翻译与 GPU 待验证或开发。

[openvino 2.0.0](../lib/bindings/openvino/README.md) 随包保留 OpenVINO 2025.4.1 CPU 插件、IR 和 ONNX 前端及许可。支持固定形状 F32 输入输出、模型编译复用、端口查询、多输入推理和独立结果。运行 `python -B tools/check_openvino_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[6 个入口](../dev/release-materials/provenance/core-ml-openvino-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。每种执行方式核对 IR 分类器 32 批、共 192 个概率。ONNX 用例同时验证双输入加减、两个结果、字节与数组输入。覆盖权重截断、错误精度、动态形状、非有限输入、失败后重试和关闭。两次独立构建的归档相同。Linux、GPU、NPU 和动态形状待验证或开发。

[ncnn 2.1.0](../lib/bindings/ncnn/README.md) 通过 `inferMany` 按名称绑定输入，用一个提取器同时取多个输出。独立核对 32 批双输入的 384 个加减结果和 24 幅图像的 504 个卷积与分类数值，还用旧接口逐字节复查双输出。[Windows x64 验证](../dev/release-materials/provenance/core-ml-ncnn-multi-win-x64-20261229.json)覆盖静态检查、JIT、独立程序和两份字节一致的构建归档。模型和编译目录不进入仓库。

[ncnn 2.0.0](../lib/bindings/ncnn/README.md) 使用上游 20261020 加载文本参数和二进制权重。支持单输入 CPU F32 推理、按名称获取多个输出、CHW 通道对齐处理和独立结果对象。保留 5 个原辅助接口。运行 `python -B tools/check_ncnn_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[5 个入口](../dev/release-materials/provenance/core-ml-ncnn-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。Python 独立生成卷积和全连接权重，对每种执行方式核对 24 份输入的 504 个卷积特征与分类概率。覆盖截断文件、非法形状、错误输出名、重复调用和关闭后访问。两次独立构建的归档相同。Linux、Vulkan、多输入和二进制参数文件待验证或开发。

[ggml 2.0.0](../lib/bindings/ggml/README.md) 使用上游 ggml 1.3.0 执行 CPU F32 二维计算图，支持 F16/F32 权重读取、矩阵乘法、线性层、行广播、激活、归一化、变形和重复推理，保留原有 6 个辅助接口。运行 `python -B tools/check_ggml_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[6 个入口](../dev/release-materials/provenance/core-ml-ggml-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。Python 独立写出 GGUF v3 两层分类器的混合精度权重。每种执行方式重用图运行 32 批、共 128 个样本，核对 256 个概率和上下文内存用量。覆盖维度错误、跨图混用、容量耗尽、非法权重和关闭后访问。两次独立构建的归档相同。Linux、量化计算、更多维度和 GPU 待验证或开发。

- `libsvm` 使用 LIBSVM 3.36，接受定长浮点数组，支持 C-SVC 分类和 ε-SVR 回归、线性和径向基核。模型拥有训练数据，训练成功后只允许预测和导出。用独立编译的上游预测程序读取导出文件并对照输出。
- `hnswlib` 使用 hnswlib 0.8.0 的图索引，支持整数标签、向量写入和近邻检索。距离与上游一致，L2 返回平方距离。用暴力检索结果校验小型数据集，另测删除和更新。
- `faiss` 接入 Faiss 1.10.0 CPU 库。面向带非负整数 ID 的定长向量，提供 Flat 精确检索和训练后可用的 IVFFlat 倒排检索。支持平方 L2 与内积、批量查询、删除和本地索引文件往返。用上游独立程序与穷举排序交叉验收。只允许加载可信来源的原生索引。
- `sentencepiece` 通过 SentencePiece 0.2.1 从文件或内存字节加载模型。支持文本规范化、词表和特殊 ID 查询、按 ID 或词片编解码、原文 UTF-8 字节范围。用两份真实模型与独立的上游命令行程序对照。
- `tokenizers` 使用 Hugging Face Tokenizers 0.22.2 的 Rust 库，加载与保存 tokenizer.json，支持单句、句对、特殊符号、截断与填充。返回模型输入数组、原文 UTF-8 字节位置和额外窗口。库内关闭并行迭代，避免 JIT 卸载时工作线程仍在运行。
- 依赖源码归档按 SHA-256 锁定，工作树和动态库放在外部目录。测试通过候选包路径加载，分开验证检查、JIT 和携带动态库的 AOT。已安装包保留不动。

### 原生包验收

[openvino 2.1.0](../lib/bindings/openvino/README.md) 支持在加载时为动态输入指定形状。静态轴、维度区间和总元素数在编译前检查。一个模型实例复用一组尺寸，切换批量需要重新加载。Windows x64 CPU 的[7 个入口](../dev/release-materials/provenance/core-ml-openvino-dynamic-win-x64-20261228.json)通过检查、JIT、AOT 和重复归档比对。每种执行方式分别复算固定输入的 192 个、动态输入的 264 个分类概率，覆盖批量 1、4、8、2、7。ONNX 另测双输入、同时指定两条动态轴、标量和错误尺寸。尚未验证 Linux、GPU 和 NPU。

[sentencepiece 2.1.0](../lib/bindings/sentencepiece/README.md) 新增内存语料训练、模型类型、Unigram 候选切分和随机采样、BPE 丢弃采样。[10 个 Windows x64 入口](../dev/release-materials/provenance/core-ml-sentencepiece-training-win-x64-20261228.json)通过静态检查、JIT、AOT 和重复构建。上游 `spm_encode`、`spm_decode` 读取两种模式分别训练的 Unigram 和 BPE 模型，对照 4 句中英文输入。两份上游模型还核对前 4 个切分的 ID 和词片。完整语料载入内存，未核实大语料性能和 Linux。

[faiss 2.1.0](../lib/bindings/faiss/examples/delivery.xl) 在 Flat 和 IVFFlat 搜索时按业务 ID 筛选。单次和批量查询均支持 `allow`、`exclude`，排除优先，IVFFlat 保留探测分区数。[Windows x64 的 11 个入口](../dev/release-materials/provenance/core-ml-faiss-subset-win-x64-20261231.json)通过检查、JIT 和独立程序测试。删除一项后，分别用平方 L2 和内积核对不筛选、仅允许、仅排除及两者组合。每种执行模式对照 Python 穷举 384 次查询的前五名，共 1,920 对 ID 与分数。另测 64 位 ID 上界、索引保存与重载、删除后重新添加，以及与上游索引文件的双向交换。

[Faiss 与 HNSW 的词表筛选对照](../dev/release-materials/provenance/core-ml-vector-recall-faiss-filtered-win-x64-20261231.json)使用 embeddings 1.8.0 读取 2,747 个词向量。保留 64 条查询，删除一个词，按允许和排除条件从 2,682 项中选出 125 项。43 条查询的全局前十名没有合格项。扫描全部 32 个分区的 IVFFlat 和 ef 为 100 的 HNSW 在该词表各命中 640/640 个参考结果。JIT 和独立程序分别核对七组参数下的 4,480 对 ID 与分数，返回顺序一致。

[固定向量的存盘与召回复查](../dev/release-materials/provenance/core-ml-vector-recall-faiss-persisted-win-x64-20261231.json)使用 8,192 个 16 维向量。删除一项、保存并重载索引后，独立穷举 128 个查询的前十名。IVFFlat 探测 1、4、16、64 个分区时分别命中 346、799、1,205、1,280 项。HNSW 的 ef 取 10、32、100、256 时分别命中 1,053、1,250、1,278、1,280 项。以上数字仅描述这组输入。

[真实词表的标签筛选](../dev/release-materials/provenance/core-ml-vector-recall-filtered-win-x64-20261229.json)用 [64 条批量查询](../tools/fixtures/vector_words.xl)比较 embeddings 1.7.1、Faiss 和 hnswlib 2.2.0。在 2,682 个在用向量中允许编号为 17 的倍数，排除 5 的倍数，余下 125 个。43 条查询的全局前十名没有任何合格标签。HNSW 在搜索中应用条件，ef 为 100 时命中 Python 独立穷举的 640/640 项。JIT 和独立程序各核对 3,840 个标签和分数，次序一致。未筛选时，ef 为 10 和 100 分别命中 606 和 640 项。仅对固定样本统计召回，临时目录已回收。

[真实词向量召回评测](../dev/release-materials/provenance/core-ml-vector-recall-words-win-x64-20261229.json)使用 Gensim 4.3.3 的 `euclidean_vectors.bin`。从 2,747 个词中每隔 43 个取一条，得到 64 次查询，再排除第 799 号词，搜索其余 2,682 个向量。Python 独立解码并穷举余弦分数。前十名共 640 个参考位置，embeddings 直查命中 640 个。Faiss IVFFlat 在 32 个分区中扫描 4 个时命中 577 个，全扫命中 640 个。hnswlib 在 ef 为 10 和 100 时分别命中 606 和 640 个。JIT 和独立程序各核对 3,200 个标签及分数，返回次序一致。这只衡量对该词表穷举结果的召回，不评价词义或其他语料。

[联测程序](../tools/fixtures/vector_words.xl)将所有向量单位化，Faiss 使用内积，hnswlib 将余弦距离转为相似度。运行下方评测命令时增加 `--words E:/xlang-dev-materials/core-extlibs/downloads/gensim-4.3.3/euclidean_vectors.bin` 即可切换到此输入，脚本先核对文件摘要。

[向量索引的固定数据评测](../dev/release-materials/provenance/core-ml-vector-recall-win-x64-20261228.json)使用 8,192 行 16 维整数向量、64 位标签，删除一条后保存并重新加载。对 128 次查询的前 10 名，用独立 Python 穷举结果核对召回，逐个检查有效标签和平方距离。JIT 和 AOT 各核对 10,240 个返回项，顺序一致。

| 索引 | 参数 | 找回的目标近邻数（每档共 1,280 个） |
| --- | --- | --- |
| Faiss IVFFlat，64 个分区 | probes 为 1、4、16、64 | 346、799、1,205、1,280 |
| hnswlib，M 为 12，构建 ef 为 100 | 搜索 ef 为 10、32、100、256 | 1,053、1,250、1,278、1,280 |

[固定数据复验](../dev/release-materials/provenance/core-ml-vector-recall-stored-win-x64-20261229.json)改从成品目录读取两个候选 ZIP。运行 `python -B tools/check_vector_recall.py --work D:/xlang-dev-materials/core-extlibs --store D:/xlang-dev-materials/core-extlibs/packages` 复查。两种模式在成功或失败后都清理临时目录，成功时仅保存小型 JSON。记录保留预热后五轮时间及中位数。Faiss 使用批量接口，hnswlib 按条调用，计时包含结果构造和主机负载影响。其他数据集需按实际输入复测。

[libsvm 2.2.0](../lib/bindings/libsvm/examples/probability.xl) 可选用 `train(probability=true)` 训练带校准参数的分类器，也可从上游模型获得有序的类别概率。保留原投票预测，普通分类器和回归器不会给出类别概率。[Windows x64 的 12 个入口](../dev/release-materials/provenance/core-ml-libsvm-probability-win-x64-20261230.json)通过检查、JIT、独立程序及归档重复构建。上游 `svm-predict -b 1` 复核两个导入模型和一个 xlang 训练模型，两种运行方式各对照 96 个最大概率标签和 288 个有序概率，绝对误差不超过 1e-6。另核对 128 个普通分类和回归预测，以及重存前后的上游输出。

[libsvm 2.1.0](../lib/bindings/libsvm/README.md) 新增 `libsvm.load`，保存改用同目录临时文件和完整双精度特征。[10 个 Windows x64 入口](../dev/release-materials/provenance/core-ml-libsvm-load-win-x64-20261228.json)通过静态检查、JIT、AOT 和两次独立归档比对。上游 `svm-train` 在 128 条样本上训练 4 个启用概率参数的模型。每种运行方式各对照 128 条预测，三分类标签一致，回归绝对误差小于 1e-10。重存后 `svm-predict` 输出逐字节一致。仅覆盖 C-SVC、ε-SVR 的线性核和 RBF，需另记特征数。

[hnswlib 2.2.0](../lib/bindings/hnswlib/examples/catalog.xl) 增加批量查询，单条和整批均可按允许、排除标签在搜索中筛选。排除优先，结果脱离索引后仍可读取。[11 个 Windows x64 入口](../dev/release-materials/provenance/core-ml-hnswlib-filtered-win-x64-20261229.json)通过。96 点图删除一项后，三种度量各做 4 次查询，恢复快照后按 5 种条件再做共 60 次查询。JIT 和独立程序各与 Python 穷举核对 324 个标签，其中重载后的 264 项也核对了距离。另复验上游 0.8.0 的 257 点图双向读写。两次归档字节一致，已回收临时目录。小图使用高 ef，其他数据仍可能漏召回。

[hnswlib 2.1.0](../lib/bindings/hnswlib/README.md) 新增 `Index.save` 和 `hnswlib.load`。[9 个 Windows x64 入口](../dev/release-materials/provenance/core-ml-hnswlib-persistence-win-x64-20261228.json)通过静态检查、JIT、AOT 和两次独立归档比对。未修改的上游 0.8.0 程序创建 257 点多层图，xlang 重存的字节一致。恢复标签、逻辑删除、扩容和插入后再由上游读取查询。另测三种度量、中文路径、空图、写入失败、容量预算和损坏文件。仅打开来源可信的本地快照，需另记维度和度量。

在 Windows x64 上使用 xlang 0.8.0。前四个 C++ 包用 g++ 15.2.0 和 `python -B tools/check_ml_extlibs.py 包名 --work D:/xlang-dev-materials/core-extlibs --fetch` 重建。`tokenizers` 使用 Rust 1.88.0 的 Windows GNU 工具链和 `python -B tools/check_tokenizers_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`。归档解包后核对文件并运行检查、JIT 和 AOT。记录中的路径指向本地文件，未安装或发布。

| 包 | Windows x64 验收 | 后续工作 |
| --- | --- | --- |
| [libsvm 2.0.0](../lib/bindings/libsvm/README.md) | [7 个入口](../dev/release-materials/provenance/core-ml-libsvm-typed-win-x64-20261227.json)通过。用上游 svm-predict 复核 JIT 和 AOT 导出的非线性模型 | 模型加载见 2.1.0，更多训练选项、Linux 实跑待补 |
| [hnswlib 2.0.0](../lib/bindings/hnswlib/README.md) | [6 个入口](../dev/release-materials/provenance/core-ml-hnswlib-typed-win-x64-20261227.json)通过。检查更新、逻辑删除、扩容和标签恢复。96 个点中删去 1 个，三种度量的 12 次高 ef 查询均与独立穷举的前 5 个标签一致 | 索引持久化见 2.1.0，已补固定数据集评测，真实业务数据和 Linux 实跑待补 |
| [faiss 2.0.0](../lib/bindings/faiss/README.md) | [9 个入口](../dev/release-materials/provenance/core-ml-faiss-typed-win-x64-20261227.json)通过。与原生 Faiss 双向交换索引，核对中文路径和覆盖保存。Flat 和扫描全部分区的 IVFFlat 各用平方 L2 与内积，在删除 1 条记录后共 96 次查询的前 5 个 ID 和分数均与独立穷举一致 | 已补部分分区评测，真实业务数据和 Linux 实跑待补 |
| [sentencepiece 2.0.0](../lib/bindings/sentencepiece/README.md) | [7 个入口](../dev/release-materials/provenance/core-ml-sentencepiece-typed-win-x64-20261227.json)通过。两份上游模型各用 8 条输入，与 spm_encode 和 spm_decode 核对 ID、词片及两种解码方式。另测原文位置、长文本、中文路径、空字符和错误输入 | 训练与采样见 2.1.0，其他模型类型及 Linux 实跑待补 |
| [tokenizers 2.0.0](../lib/bindings/tokenizers/README.md) | [10 个入口](../dev/release-materials/provenance/core-ml-tokenizers-typed-win-x64-20261227.json)通过。使用 BERT、GPT-2 和两个小词表，核对 4 种模型各 10 组输入及重叠窗口。官方 Python 包读回 8 个导出文件并复查词表、编码与解码。共享依赖缓存的双目录重建归档一致 | 训练与动态扩词、批量编码、Linux 实跑 |

### 原生包重复构建

2026-12-27 在同一 Windows x64 主机、相同工具链和已校验的依赖缓存下，将每个包的源码重新解到第二个目录，再编译绑定并打包。两次生成的 ZIP 按包逐字节一致。早期候选路径和归档摘要见[四包复查记录](../dev/release-materials/provenance/core-ml-rebuild-win-x64-20261227.json)。上表链接指向异常测试收紧后的五份复验报告，均在不同目录重复构建并核对哈希。Faiss 还验证了保存到已有目录时抛出 FileError、原内容完整且不遗留临时文件。此结果仅覆盖本机环境，仍需单独验证冷缓存和跨平台构建。

构建命令增加 `--verify-rebuild` 可重复此检查。脚本固定 ZIP 内文件时间和权限，使用相对 DLL 输出路径，并去掉编译时文件名中的临时目录。Faiss 独立对照程序曾有一次写出文件后超时，现将这个仅处理两条记录的程序限制为单线程，包本身的测试仍使用原环境。

### 音频处理候选

[taglib 2.1.0](../lib/bindings/taglib/README.md) 新增用完整文件字节串打开和保存标签。内存方式与路径方式共用字段和图片回读校验，失败后可修改并重试。[Windows x64 记录](../dev/release-materials/provenance/core-audio-taglib-memory-win-x64-20261229.json)覆盖 MP3、FLAC、Ogg Vorbis、Ogg Opus 和 M4A。Mutagen 独立核对标签、删除结果、多值艺术家以及 MP3 和 FLAC 的封面。两种执行方式生成的 28 份文件均用 FFmpeg 解码，PCM 与原文件一致。基于相同的静态 SDK 两次构建 ZIP 相同，已保留一份成品并回收临时目录。

[portaudio 2.1.0](../lib/bindings/portaudio/README.md) 在现有阻塞流之外提供预分配的回调输出队列。支持启动前预填、非阻塞整块写入、队列剩余量、欠载补零计数、排空和中止。[Windows x64 记录](../dev/release-materials/provenance/core-audio-portaudio-queue-win-x64-20261229.json)覆盖检查、JIT 和 AOT。原生队列与 FIFO 比较 4096 轮，另用两个线程核对 100003 帧立体声样本。默认 MME 端点在 44.1 kHz 下消费了 2563 帧并补零 1533 帧，另在 48 kHz WASAPI 端点写入 16384 帧。实际设备仅传静音，未使用麦克风。归档重复构建一致。输入回调和 Linux 尚待验证。

[sox 2.1.0](../lib/bindings/sox/README.md) 增加 1 到 8 声道的自定义混音矩阵和五种按帧淡入淡出曲线，并在滤波步骤检查实际采样率。[Windows x64 的 7 个入口](../dev/release-materials/provenance/core-audio-sox-remix-win-x64-20261229.json)通过检查、JIT 和 AOT。8192 帧双声道样本先混为四声道，逐帧核对左右和差、反相、静音及还原结果，另测重采样后的增益与五种渐变曲线。运行时仍需本机 SoX。两次构建的 ZIP 一致，成品只保留一份，验证目录已回收。

[libsndfile 2.1.0](../lib/bindings/libsndfile/README.md) 新增内存输入、限制输出大小的内存写入和完成编码后取回字节串。保留路径读写和原子保存。[Windows x64 的 10 个入口](../dev/release-materials/provenance/core-audio-libsndfile-memory-win-x64-20261229.json)通过检查、JIT 和 AOT。WAV、FLAC、AIFF、AU、CAF、Ogg Vorbis、Ogg Opus 和 MP3 均与 FFmpeg 双向交换。文件与内存两条路径的解码 PCM 逐字节一致，前五种格式还原了原始 48,000 帧双声道样本。覆盖标签、分块读写、定位、取消、原始 PCM、写入超限和 FLAC 收尾时差 1 字节。两份重建归档相同。Linux 尚待验证。

[opus 2.1.0](../lib/bindings/opus/README.md) 支持压缩帧合并、分段提取和定长填充。保留此前的编解码接口。[Windows x64 的 10 个入口](../dev/release-materials/provenance/core-audio-opus-repacketize-win-x64-20261228.json)通过检查、JIT 和 AOT。两份重建归档相同。上游 opus_demo 产生的 12 帧双声道样本逐帧拆回后字节一致。扩展解码两个 120 ms 包，opus_demo 解码四个 60 ms 包，均与原顺序解码的 46,080 字节 PCM 一致。覆盖 48 帧、变长帧、跨批复用和不兼容输入。仅支持单流原始包和全零填充，带非零扩展数据的包会被拒绝。

[sox 2.0.0](../lib/bindings/sox/README.md) 调用本机 SoX 解码、混音、裁剪、归一化、重采样和滤波，支持内存 PCM 与原子写入 WAV。运行 `python -B tools/check_sox_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。运行时需另备 SoX 程序。

[6 个入口](../dev/release-materials/provenance/core-audio-sox-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。用 SoX 14.4.2 检查 WAV、AU、AIFF、FLAC 解码，对 8192 帧立体声逐帧比较增益和混音，核对反转裁剪、首尾补零、采样率转换、滤波和 WAV 往返。两种方式的输出文件一致，两份独立归档相同。Linux、OGG 和更多效果待验证或开发。

[portaudio 2.0.0](../lib/bindings/portaudio/README.md) 使用上游 19.7.0 枚举设备，查询支持的格式，打开阻塞式 PCM16 流并管理启停。运行 `python -B tools/check_portaudio_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。设备测试只输出静音。

[7 个入口](../dev/release-materials/provenance/core-audio-portaudio-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。分别用 MME 和 WASAPI 写入 16384 帧静音数据，核对流时钟、关闭上下文后继续输出、停止排空、重启中止、方向错误和重复关闭。两份独立归档相同。已提供输入接口，未开启麦克风，真实输入、全双工和 Linux 仍待验证或开发。

[opus 2.0.0](../lib/bindings/opus/README.md) 使用 libopus 1.5.2。提供 PCM16LE 单声道与双声道的有状态编解码、码率与帧参数设置、包信息、带内纠错和丢包补偿。输入输出为原始包，容器读写和多声道仍待建设。Windows x64 使用 GCC 15.2.0 和 `python -B tools/check_opus_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 验收。Linux 待实跑。

[8 个入口](../dev/release-materials/provenance/core-audio-opus-typed-win-x64-20261227.json)通过检查、JIT 和 AOT。覆盖 5 种采样率、2 种声道布局与 6 种帧长，检测到带内冗余后比较了恢复和丢包补偿。使用同版上游 opus_demo 双向交换 12 帧双声道扫频信号，编码包、最终区间值和解码 PCM 均一致。补偿 312 个采样点的延迟后，两声道信噪比分别为 33.449 和 32.391 dB。共享依赖缓存的两次归档逐字节相同。候选未安装或发布。

[libsndfile 2.0.0](../lib/bindings/libsndfile/README.md) 使用 libsndfile 1.2.2，支持音频文件分块读写、帧定位、浮点与 PCM16LE 样本、常用标签及取消写入。新接口使用上游格式名称，保留旧版数字表。运行 `python -B tools/check_libsndfile_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[8 个入口](../dev/release-materials/provenance/core-audio-libsndfile-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT，两次归档逐字节一致。使用 Python wave 和 FFmpeg 对照，WAV、FLAC、AIFF、AU、CAF 双向测试的 PCM 完全一致。Ogg Vorbis、Ogg Opus、MP3 的双声道信号均为 48000 帧。针对上游 1.2.2 双声道 MP3 短整数路径的采样丢失，改用 32 位整数路径，测试信号的两声道写入信噪比分别为 41.037 和 41.211 dB。后续验证 Linux、更多声道布局及长文件。

[taglib 2.0.0](../lib/bindings/taglib/README.md) 使用 TagLib 2.3.2，支持音频属性、文本标签、多值字段和封面。先在目标目录临时副本上编辑，重新打开核对属性和图片后替换目标。运行 `python -B tools/check_taglib_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[6 个入口](../dev/release-materials/provenance/core-audio-taglib-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。Mutagen 核对 MP3、FLAC、Ogg Vorbis、Ogg Opus 和 M4A 标签，以及 MP3 与 FLAC 封面增删。FFmpeg 解码的 14 个输出与各自原文件的 PCM 逐字节一致。验证了保存失败后重试、源文件变更和放弃编辑。复用同一静态 SDK 的两次归档相同。未覆盖压缩 ID3v2 帧、私有帧保真和 Linux 实机。

### 数据库与存储候选

[etcd 2.2.0](../lib/bindings/etcd/examples/scan.xl) 新增 `scanPrefix` 与 `scanRange`，逐页读取同一修订号下的键值。用另一个客户端在分页间隔插入、更新和删除，核对旧值、零字节后缀、全 0xff 前缀、显式历史版本及空结果。[Windows x64 客户端验证](../dev/release-materials/provenance/core-storage-etcd-snapshot-scan-win-x64-20261229.json)连接隔离的 Linux x64 单节点 etcd 3.6.7，11 个入口通过检查、JIT 与独立程序测试，两次归档一致。etcdctl 独立核对最终的 10 个键。每种执行方式另检查 34 次受控请求，含返回空页却标记有后续、乱序、越界、计数或版本不符等情况。错误后重试仍使用原起点和快照。`core_package_store.py --linux-server D:/linux` 可将隔离服务选项传给 etcd 或 minio 的验证器。

[etcd 2.1.0](../lib/bindings/etcd/README.md) 支持一次比较多个修订号，并原子提交写入和删除。Windows x64 客户端的[9 个入口](../dev/release-materials/provenance/core-storage-etcd-transactions-win-x64-20261228.json)通过静态检查、JIT、AOT 和重复归档比对。本机 Windows 服务启动超时，改用隔离的 Linux x64 单节点 etcd 3.6.7。两客户端验证冲突、删除不存在的键、过期修订号、历史快照和已撤销租约。etcdctl 独立复查 10 个键的版本、修订号和字节内容。每种执行方式还检查 23 次受控请求，包括事务响应丢失、条数或类型错误和超过 2⁵³ 的修订号。复查命令为 `python -B tools/check_etcd_extlib.py --work E:/xlang-dev-materials/core-extlibs --linux-server D:/linux --verify-rebuild`。

[minio 2.2.0](../lib/bindings/minio/examples/download.xl) 新增 `downloadFile`，分段读取到目标目录中的临时文件，写完关闭后再移动到指定路径。默认不覆盖，可限制总大小和分段长度。每次读取都携带同一 `If-Match` 条件，核对 ETag、范围和总长度。[Windows x64 客户端验证](../dev/release-materials/provenance/core-storage-minio-download-win-x64-20261229.json)连接两个隔离的 Linux x64 MinIO 实例，11 个入口通过检查、JIT 和独立程序测试。分别用 HTTP 与 HTTPS 读回空文件和 17,825,797 字节的对象，四份大文件的 SHA-256 与原件一致。每种执行方式新增 26 次受控请求，验证强标签、对象变化、长度不符、传输中断、旧文件保留及失败后清理。两次候选归档一致。

[minio 2.1.0](../lib/bindings/minio/README.md) 增加分片上传、手动合并与撤销，小文件和空文件沿用单次写入。Windows x64 客户端的[9 个入口](../dev/release-materials/provenance/core-storage-minio-multipart-win-x64-20261228.json)通过静态检查、JIT、AOT 和重复归档比对。Windows 本机服务启动超时，本次用隔离的 Linux x64 MinIO 分别验证 HTTP 和 HTTPS。每次都将 17,825,797 字节分四片上传，用 Python 逐字节读回、检查对象列表和未完成上传。每种执行方式另测 19 次受控请求，覆盖长上传 ID、HTTP 200 内嵌错误、分片失败和撤销失败。复查命令为 `python -B tools/check_minio_extlib.py --work E:/xlang-dev-materials/core-extlibs --linux-server D:/linux --verify-rebuild`。

[lmdb 2.2.0](../lib/bindings/lmdb/examples/backup.xl) 新增 `Environment.copyTo`，通过 LMDB 0.9.35 原生接口备份整个环境，支持压缩空闲页和只读源库。[Windows x64 验证](../dev/release-materials/provenance/core-storage-lmdb-backups-win-x64-20261230.json)包含 12 个入口，均通过检查、JIT 和独立程序测试。两轮各用 `mdb_dump` 核对 4 份副本的两个子库。写入前为 258 条库存和 1 条销售，更新后分别为 259 条和 2 条。旧读事务依然能读取更新前的快照，压缩副本和普通副本的键值一致。另复查非空目录、活动写事务、只读源库和关闭后调用。未验证 Linux 和复制时磁盘写满的情况。

[lmdb 2.1.0](../lib/bindings/lmdb/README.md) 支持命名子库、跨库提交和回滚。Windows x64 的[11 个入口](../dev/release-materials/provenance/core-storage-lmdb-named-win-x64-20261228.json)通过检查、JIT、AOT 和重复归档比对。持有读快照时由独立的 mdb_load 进程提交变更，核对新旧视图。跨库写入后通过 mdb_dump 分别核对库存 259 条、销售 2 条，另覆盖中文库名、创建失败回滚、游标切换和默认库兼容。尚未验证 Linux、在线扩容与多值排序。

[tdengine 2.1.0](../lib/bindings/tdengine/examples/meters.xl) 新增 `TableRows` 和 `Client.insertMany`，可对各表分别选列，在一个请求中写入多张表。`insert` 也支持指定列顺序。[Windows x64 验证](../dev/release-materials/provenance/core-storage-tdengine-multi-win-x64-20261230.json)使用隔离的 Linux TDengine 3.3.6.13，8 个入口通过检查、JIT 和独立程序测试。Python 独立读回 8 条双表采样和原有的 8 条时序记录，核对毫秒时间戳、缺省列、中文和空值。另核对完整请求，确认第二张表含错误时不发送、丢失回执时不重试。未验证多节点故障下的部分写入。

[tdengine 2.0.0](../lib/bindings/tdengine/README.md) 通过 taosAdapter REST 接口提供超级表与子表、批量写入、半开区间查询和时间窗口聚合。运行 `python -B tools/check_tdengine_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。QEMU 在内存中运行 Ubuntu 22.04.5 用户空间、taosd 与 taosAdapter。

[7 个入口](../dev/release-materials/provenance/core-storage-tdengine-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。真实 TDengine 3.3.6.13 验证两组时序数据、标签分组和跨子表窗口求和，Python 独立检查 8 行的时间戳、数值、大整数、布尔、中文及空值。另测 HTTP 成功状态中的 SQL 错误、无效回执及丢失应答后不重发。两次归档一致。其他客户端平台、远程 TLS、WebSocket 预处理和订阅待验证或开发。

[clickhouse 2.1.0](../lib/bindings/clickhouse/examples/load.xl) 新增 `Client.batch`，按行数和实际请求字节数切分 JSONEachRow 批次。提交失败时保留原批次并暂停写入，调用方核实后可显式重发或丢弃。[Windows x64 验证](../dev/release-materials/provenance/core-storage-clickhouse-batches-win-x64-20261229.json)在隔离的 Linux ClickHouse 25.8.9.20 上运行，9 个入口通过检查、JIT 和独立程序测试。两种执行方式各分三批写入 11 行，Python 对照全部 22 行及原有 6 行。另用本机对端验证中文字节边界、回执丢失、禁止隐式重发和两次显式重发内容一致。两次构建所得归档一致。

[clickhouse 2.0.0](../lib/bindings/clickhouse/README.md) 支持带类型参数的 SQL 查询、JSONEachRow 批量写入、按列名与序号取值。运行 `python -B tools/check_clickhouse_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。QEMU 在内存中启动临时 Linux 服务，仅向本机转发 HTTP 端口。

[7 个入口](../dev/release-materials/provenance/core-storage-clickhouse-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。真实 ClickHouse 25.8.9.20 LTS 使用 MergeTree 验证建表、筛选、聚合、写入失败后恢复与空结果，Python 独立回读 6 行，覆盖 UInt64 最大值、Decimal、中文及转义、数组与 null。另测响应截断、隐含异常及丢失应答后不重发。两次归档一致。远程 TLS、其他客户端平台、原生 TCP 与流式读取待验证或开发。

[neo4j 2.1.0](../lib/bindings/neo4j/examples/handoff.xl) 新增 `Client.lastBookmarks()`，可将自动提交或显式提交得到的书签传给另一客户端的 `query` 或 `begin`。[Windows x64 验证](../dev/release-materials/provenance/core-storage-neo4j-bookmarks-win-x64-20261230.json)使用本机 Neo4j Community 5.26.21，8 个入口通过检查、JIT 和独立程序测试。两轮分别用两个客户端创建、签收、回读包裹，Python 核对最终状态。每轮另用 20 步本地交互核对多书签原文、错误应答、回滚和提交中断。未验证跨实例复制延迟和集群路由。

[neo4j 2.0.0](../lib/bindings/neo4j/README.md) 使用 Query API v2 执行参数化 Cypher 查询、读写图数据、读取更新统计及管理显式事务。使用安装了 cryptography 的 Python 执行 `python -B tools/check_neo4j_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-storage-neo4j-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。以启用身份验证的 Neo4j Community 5.26.21 和 Temurin JRE 21.0.11+10 实测 HTTP、HTTPS 与事务。Python 核对 4 个站点、2 条路线与 64 位属性，回滚及关闭的事务均无残留节点。另测 HTTP 202 中的错误、应答丢失和事务编号变化。两次归档一致。集群、原生 Bolt、其他平台待验证或开发。

[minio 2.0.0](../lib/bindings/minio/README.md) 用标准库的 HTTP/1、TLS 与 HMAC 接口访问 MinIO，借助 xml.etree 1.0.0 解析 ListObjectsV2。读取、范围下载、元数据、创建与删除、覆盖及续页均通过真实服务验证。使用安装了 cryptography 的 Python 执行 `python -B tools/check_minio_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-storage-minio-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。在两个独立的本机 MinIO 实例上验证 HTTP、HTTPS、临时信任根与 2,097,408 字节往返。Python 独立写入一个示例对象并复读两种协议下共 8 个对象。另测错误 XML、令牌、范围、截断响应和写入失去应答时不重试。两次打包归档一致。单次传输上限 16 MiB，分片上传、临时会话令牌与其他平台待验证或开发。

[influxdb 2.2.0](../lib/bindings/influxdb/examples/clock.xl) 新增 `FluxTable.timeNs`、`parseTimeNs` 和 `formatTimeNs`，读取带时区的时间并以整数保留纳秒。支持负时间、跨日偏移与有符号 64 位边界，拒绝越界或精度超过九位小数的输入。[Windows x64 的 13 个入口](../dev/release-materials/provenance/core-storage-influxdb-timestamps-win-x64-20261230.json)通过检查、JIT 与独立程序验证。对照 Python 生成的 1,024 行带时区数据，用本地 InfluxDB OSS 2.7.12 复查相邻纳秒、负时间、Unix 纪元及查询起止时间。

[influxdb 2.1.0](../lib/bindings/influxdb/examples/counter.xl) 新增 `Point.uintField` 和 `FluxTable.uintValue`，支持完整的 64 位无符号计数。[Windows x64 验证](../dev/release-materials/provenance/core-storage-influxdb-unsigned-win-x64-20261229.json)使用隔离的 InfluxDB OSS 2.7.12，10 个入口通过检查、JIT 和独立程序测试。Python 写入最大值，两种执行方式分别读回并写入 0、2⁵³+1、2⁶³、2⁶⁴−1，Python 逐条核对 10 行的十进制文本和纳秒时间。另复查 12 个原有字段、聚合、删除和错误恢复，两次候选归档一致。

[influxdb 2.0.0](../lib/bindings/influxdb/README.md) 支持带令牌的 InfluxDB 2.x 单点和批量写入、Flux 查询、按条件删除与注释 CSV 多表解析，兼容原有的 14 个辅助接口。运行 `python -B tools/check_influxdb_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[8 个入口](../dev/release-materials/provenance/core-storage-influxdb-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。在独立 InfluxDB OSS 2.7.12 实例中双向核对数据，Python 独立回读 12 个字段值和删除后保留的 2 个参考点。覆盖 Unicode、整数精度、纪元前及零时间、纳秒与毫秒、聚合、无效令牌和错误查询。每种执行方式另验证 9 个请求，覆盖错误流、截断、应答丢失不重发和后续恢复。两次归档一致。目前限可信环境明文 HTTP 和有界的全量响应，Linux、TLS 和流式读取待验证或开发。

[etcd 2.0.0](../lib/bindings/etcd/README.md) 通过 v3 JSON 网关进行二进制键值读写、前缀查询和删除、历史版本分页、条件写入、租约申请和撤销。保留原有的 11 个辅助函数。运行 `python -B tools/check_etcd_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-storage-etcd-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。在独立 etcd 3.6.7 单节点上，由 etcdctl 写入和回读，分别核对两种执行方式下的键集合、二进制值、版本和修订号。覆盖空值、并发变更期间的分页、过期修订号写入冲突、租约撤销和失效租约拒写。独立 HTTP 对端在每种执行方式下核对 14 次请求，涵盖错误响应、截断、写入应答丢失不重发及恢复。两份源码归档相同。当前仅支持可信环境的明文连接，Linux、TLS、认证、Watch、续租和多节点切换待验证或开发。

[lmdb 2.0.0](../lib/bindings/lmdb/README.md) 绑定 LMDB 0.9.35，支持默认数据库的二进制键值、读写事务、快照、游标定位与正反向遍历。保留 16 个旧接口，移除记录编解码的固定长度缓冲区，增加异常长度检查。运行 `python -B tools/check_lmdb_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[8 个入口](../dev/release-materials/provenance/core-storage-lmdb-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。用 mdb_load 写入 1026 条记录，分别经 JIT 和 AOT 修改后，mdb_dump 导出的 686 条记录均与预期逐项一致。覆盖空值、零字节、511 字节键、溢出页、只读重开、事务回滚、写锁冲突与映射空间耗尽后的重试。两次从源码重建的归档相同。后续验证命名子库、多进程并发和 Linux。

### 数值计算候选

[pkg.math 2.1.1](../lib/bindings/pkg.math/README.md) 用 `ilogb` 读取正有限偏差的二进制指数，解决与 pptx 的 ZIP 依赖同用时 `frexp` 重复定义导致的 JIT 失败。补测六个指数边界，包括最小正非正规数。[Windows x64](../dev/release-materials/provenance/core-math-scaled-exponents-win-x64-20261229.json) 和 [Linux x64](../dev/release-materials/provenance/core-math-scaled-exponents-linux-x64-20261229.json)各验证 9 个入口，按相同的 70 组输入逐项复查 1252 个数值。覆盖本库的配对计算，未修改编译器的 `math.frexp` 实现。

[pkg.math 2.1.0 的 Linux x64 验证](../dev/release-materials/provenance/core-numeric-pkg-math-paired-linux-x64-20261229.json)在隔离的 QEMU 客户机内运行 9 个 ELF 程序，从串口回收 70 组数据的 1,252 项结果并对照 Python。包含常量列、异常值和相邻大数拟合。逐一检查退出状态和标准输出。已回收编译目录及临时客户机文件。

同一批输入在两端对照 Python 的最大相对误差均为 3.92×10⁻¹⁵，低于 3×10⁻¹³ 的相对误差上限。跨平台 CSV 摘要不同。单独复跑 [comparison.xl](../lib/bindings/pkg.math/test/comparison.xl)，先核对各自输出与对应平台报告的 SHA-256，再按行列比较 17 位有效数字文本。1,221 项相同，17 个截距和 14 个预测值相差至多一个浮点间隔，最大相对差约 2.17×10⁻¹⁶。该结果适用于本次样本。

[pkg.math 2.1.0](../lib/bindings/pkg.math/examples/trend.xl) 增加总体和样本协方差、皮尔逊相关系数、带截距的一元最小二乘及预测。分别缩放两列偏差，修正样本均值的舍入误差。[Windows x64 验证](../dev/release-materials/provenance/core-numeric-pkg-math-paired-win-x64-20261229.json)包含 9 个入口。JIT 和独立程序各核对 70 组数据的 1,252 个数值，新增的 412 项用 Python 分数运算作参考。另测相邻大数、极小量、常量列、长度不符和非有限值。两次 ZIP 一致，临时目录已回收。

[pkg.math 2.0.0 的 7 个 Linux x64 入口](../dev/release-materials/provenance/core-math-pkg-math-linux-x64-20261228.json)在隔离虚拟机中执行。回传 70 组数据的 840 个数值，逐项用 Python 的 statistics、math.fsum、hypot 和 dist 核对，相对容差 3×10⁻¹³，参考值为零时要求精确相等。运行 `python -B tools/check_core_linux_aot.py pkg.math --work E:/xlang-dev-materials/core-extlibs` 复查交叉编译和执行。`python -B tools/test_check_core_linux_aot.py` 检查串口换行、缺失或重复标记、数据截断和非有限值。

[pkg.math 2.0.0](../lib/bindings/pkg.math/README.md) 增加补偿求和、均值、总体和样本方差及标准差、分位数、中位数、点积、范数、距离、等距网格、二分求根与复合 Simpson 积分。保留原有带点包名、默认参数和导出名。运行 `python -B tools/check_pkg_math_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-numeric-pkg-math-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。每种执行方式分别用 70 组数据与 Python 参考结果做 840 次比较。另测大数相消、极小标准差、非法参数、回调返回非有限值和求根不收敛。两次扩展归档相同。仅支持有限浮点输入，Linux 和更大规模的性能验证待补。

### 文档与网页候选

[pdfium 2.2.0](../lib/bindings/pdfium/examples/pages.xl) 支持新建文档、抽页、跨文件合并、移动、插入空白页、旋转、删除和限长保存。已导入的页面不依赖源文档继续打开。受口令保护的文档只读。[Windows x64 验证](../dev/release-materials/provenance/core-documents-pdfium-page-edit-win-x64-20261229.json)通过 10 个入口。JIT 和独立程序各对照 4 份输出共 14 页，用 pypdf 核对文字、尺寸和角度，用 Poppler 逐像素对照独立生成的预期文件。另复测原有搜索与渲染、错误保存保留已有文件，以及两次独立归档字节一致。临时目录已回收。尚未支持段落内改字与交互表单。

[pdfium 2.1.0](../lib/bindings/pdfium/README.md) 增加页内搜索、原文、字符范围和页面矩形。支持大小写及全词选项、结果数量限制，关闭文档后仍可使用已返回的结果。[Windows x64 记录](../dev/release-materials/provenance/core-documents-pdfium-search-win-x64-20261228.json)在 JIT 和 AOT 各核对 13 个匹配的文字、原文位置和 pdfplumber 矩形。另核对跨行匹配、空白页、超限、旧版文本提取和 Poppler 渲染对照。两个独立目录构建的归档一致。

[html5 2.2.0](../lib/bindings/html5/examples/catalog.xl) 新增按父元素解析片段、四个相邻位置插入 HTML、克隆和跨文档复制子树。替换后旧引用仍可用，复制件可在源文档关闭后修改。仅对可信模板使用 HTML 接口，外部文本用 `setText`。[Windows x64 验证](../dev/release-materials/provenance/core-document-html5-fragments-win-x64-20261229.json)覆盖 14 项检查、JIT 和独立程序运行，两次从源码构建的包字节一致。20 组片段在 14 种容器中生成的 61 个元素与 html5lib 一致，另保留完整文档和移动操作对照。暂不支持深复制含 `template` 的子树。

[html5 2.1.0](../lib/bindings/html5/README.md) 支持创建、移动和移除元素，替换或追加文本。原引用可在脱离父节点后读取和挂回，关闭文档后统一失效。跨文档移动或形成环时保留原树。[Windows x64 检查、JIT 和 AOT 记录](../dev/release-materials/provenance/core-document-html5-editing-win-x64-20261228.json)包含 20 份输入的 123 个元素对照。另创建 257 项、移除 52 项并跨列表移动 103 项，html5lib 复查了两个列表中每项的顺序、属性、文本及嵌套。两个执行模式输出一致，两次独立构建的归档也一致。

[pdfium 2.0.0](../lib/bindings/pdfium/README.md) 使用 PDFium 162.0.8230.0，从文件或内存读取文档、查询页数和尺寸、提取文字、按分辨率渲染彩色或灰度页面，提供独立的 BGRA 数据和 BMP 文件。运行 `python -B tools/check_pdfium_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[5 个入口](../dev/release-materials/provenance/core-doc-pdfium-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。使用 pypdf 对照中文文字，使用 Poppler 分别对照 144 DPI 彩色页和 108 DPI 灰度页，并核对 BMP 与 BGRA 的方向和颜色。覆盖空白页、受口令保护的文档、非法页码、超限尺寸和资源释放。两份独立归档相同。Linux、编辑和交互式表单待验证或开发。

[pptx 2.2.0 的 Linux x64 验证](../dev/release-materials/provenance/core-pptx-speaker-notes-linux-x64-20261230.json)在 Windows 上将 8 个入口与 `zip`、`_libzip`、`_zlib` 的 SDK 源码交叉编译为 ELF，全部在无外部网卡的 Linux 虚拟机内运行。通过串口传回 5 份演示文档和 1 份清空备注的中间文件，主机校验 XML 结构、关系和内容，并用 python-pptx 编辑表格与备注后读回。运行 `python -B tools/check_core_linux_aot.py pptx --work D:/xlang-dev-materials/core-extlibs --fetch` 可复查。需要 Linux x64 交叉工具链、QEMU、7-Zip、CorePure64-16.2.iso、lxml 与 python-pptx。未覆盖 Linux 本机 JIT 和桌面渲染。

[pptx 2.2.0](../lib/bindings/pptx/examples/briefing.xl) 新增 `Slide.setNotes` 和 `notes()`。可写入、替换和清除演讲者备注，保留空段，全部清除后不生成备注母版。[Windows x64 验证](../dev/release-materials/provenance/core-pptx-speaker-notes-win-x64-20261229.json)包含 8 个检查、JIT 和独立程序入口。ECMA-376 模式校验与 python-pptx 编辑回读覆盖横竖版、跳页添加、双图同页和清空后的文件结构。输入错误或超限后保留旧备注，两次候选归档字节一致。未验证桌面放映或打印效果。

[pptx 2.1.0](../lib/bindings/pptx/README.md) 新增 `Slide.addTable`，可以指定列宽、对齐方式和表头。ECMA-376 模式验证通过，python-pptx 读取两张原生表格、检查 12 个单元格与行列尺寸，修改一格后重新保存并读回。未验证桌面 PowerPoint 渲染。[Windows x64 验证](../dev/release-materials/provenance/core-pptx-tables-win-x64-20261229.json)覆盖静态检查、JIT、独立程序和两份字节一致的构建归档。编译和测试目录已回收。

[pptx 2.0.0](../lib/bindings/pptx/README.md) 生成多页演示文档，支持可编辑文本、预设形状、PNG 嵌入、自定义页面尺寸和原子保存。保留原有 8 个辅助接口。运行 `python -B tools/check_pptx_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[5 个入口](../dev/release-materials/provenance/core-documents-pptx-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。分别生成单页和三页文件，检查 ZIP、关系、部件可达性和 ECMA-376 XML 架构，再用 python-pptx 读取页序、尺寸、文本、样式、形状和原始图片字节。覆盖越界、非法输入和覆盖保护。两份扩展源码归档相同。依赖运行目录的 `zip`、`_libzip` 和 `_zlib`。Linux、桌面阅读器渲染、导入已有文档和图表编辑待验证或开发。

[html5 2.0.0](../lib/bindings/html5/README.md) 使用 Lexbor 3.0.0 解析 HTML、查找 CSS 选择器匹配的元素、遍历 DOM、提取文本和属性、修改属性并序列化。保留原有 7 个接口，去掉转义结果约 500 字节的截断。运行 `python -B tools/check_html5_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-documents-html5-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。用 html5lib 1.1 对照 20 份文档中 123 个元素的顺序、父标签、文本和属性。覆盖错误嵌套、补齐表格结构、实体、注释、属性回读、非法查询、元素持有文档与显式关闭后的访问。两次构建的归档相同。当前支持内存内 UTF-8 文档，Linux、片段解析和流式加载待验证或开发。

### 开发工具候选

[treesitter 2.1.0](../lib/bindings/treesitter/README.md) 增加六种查询谓词，能按源码文本选择键值对、比较两个捕获、检查重复捕获。带谓词时按完整匹配筛选，再按源码位置输出，限制只计入通过筛选的捕获。Windows x64 的[10 个入口](../dev/release-materials/provenance/core-tools-treesitter-predicates-win-x64-20261228.json)通过检查、JIT 和 AOT。对照 42 版 C 与 JSON 源码的完整解析结果，并用 Python 从 257 条 JSON 记录独立计算 254 个捕获的文本、顺序与 UTF-8 字节区间。两次构建归档一致。暂未支持正则谓词和指令。

[git 2.3.0](../lib/bindings/git/examples/annotate.xl) 新增 `Repository.blame`，可按提交和行范围查询文本来源、原路径、原行号、作者和提交标题，支持忽略空白变化。[13 个 Windows x64 入口](../dev/release-materials/provenance/core-git-line-origins-win-x64-20261230.json)完成检查、JIT 和独立程序验证。隔离仓库覆盖 SHA-1 和 SHA-256 对象 ID、改名、插行、未提交编辑、特殊文件名、空文件与越界请求。示例结果按行对照已知提交和文件内容。

[git 2.2.0](../lib/bindings/git/examples/revisions.xl) 支持对提交历史分页，按字面路径筛选、跟随文件重命名和只走第一父链。跟随改名时先读取到当前页末尾再取页，避免跳过改名后漏掉旧路径的提交。新增 `divergence` 统计两侧独有的提交，列出所有最佳共同祖先。[11 个 Windows x64 入口](../dev/release-materials/provenance/core-git-history-graph-win-x64-20261229.json)完成检查、JIT 和独立程序验证。通过临时仓库中的 7 个提交对象核对相同、线性、分叉、不相交和交叉合并的历史，检查原工作树、HEAD 和索引隔离。两次归档字节一致，临时目录已回收。

[git 2.1.0](../lib/bindings/git/README.md) 新增 `tree` 和 `diffStats`，支持只读浏览指定版本的目录和按字面路径汇总文本、二进制及重命名变更。在隔离的 SHA-1、SHA-256 仓库中检查嵌套目录、可执行位、制表符与换行路径，读取后复核工作树和 HEAD。[Windows x64 验证](../dev/release-materials/provenance/core-git-tree-stat-win-x64-20261229.json)覆盖静态检查、JIT、独立程序和两份字节一致的构建归档。临时仓库和编译目录已回收。

[git 2.0.0](../lib/bindings/git/README.md) 通过本地 Git 直接执行参数数组，支持初始化、状态、暂存、差异、提交、创建分支、历史查询和读取版本文件。保留枚举和 `hashObject` 调用方式，原演示指纹已改为实际的 Git SHA-1 blob ID。运行 `python -B tools/check_git_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-tools-git-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。读取由 Git 创建的 SHA-256 仓库，向独立 SHA-1 仓库写入两次提交，验证中文路径重命名、二进制文件、分支和失败重试。使用 `git fsck --strict` 及 Python 解压逐项核对提交、目录树与 blob。分别复核 1.0 和 2.0 课程输出，归档重复构建相同。Linux、远程操作及合并待验证或开发。

[treesitter 2.0.0](../lib/bindings/treesitter/README.md) 通过 Tree-sitter 0.25.10 解析 C 和 JSON，支持字节范围定位、结构查询、增量编辑、结构变化范围和错误恢复。原有 7 个名称或计数接口保留。运行 `python -B tools/check_treesitter_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-tools-treesitter-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。每种执行方式下，两套语法各对照 21 版输入，独立 C 程序从零解析后遍历语法树，与扩展增量查询的节点文本、字节范围、行列及错误状态逐项核对。覆盖中文、多行编辑、缺失节点、无效边界、捕获上限和关闭后的节点快照。两份含动态库和许可的归档相同。Linux、更多语法、查询谓词和指令待验证或开发。

### 数据序列化候选

[flatbuffers 2.2.0](../lib/bindings/flatbuffers/examples/events.xl) 支持联合字段和联合向量，可以在同一条消息中携带表、结构体和字符串。[Windows x64 的 11 个入口](../dev/release-materials/provenance/core-data-flatbuffers-unions-win-x64-20261230.json)通过检查、JIT 和独立程序验证。用上游 Python Builder 与 Table 双向交换普通和带长度前缀的消息，分别检查 13 种错误输入，包括标签缺失、类型数组长度不符和无效成员。当前联合编号必须从 0 连续排列，向量中的每项须有实际内容。

[flatbuffers 2.1.0](../lib/bindings/flatbuffers/examples/stream.xl) 提供 `StreamReader`，把任意大小的输入片段按小端长度前缀还原成完整消息。可按条取回原始字节串或 JSON，分别限制单条和缓冲区大小。[Windows x64 验证](../dev/release-materials/provenance/core-data-flatbuffers-stream-win-x64-20261229.json)共 9 个入口通过检查、JIT 和独立程序测试。覆盖所有拆分位置、单字节输入、多条连续记录、截断、超限和恢复。上游 Python Builder 生成的记录和 xlang 记录串联后分别核对 JSON 与原始字节，由上游 Table 读回结果。两次独立构建 ZIP 相同，临时目录已回收。

[flatbuffers 2.0.0](../lib/bindings/flatbuffers/README.md) 使用 FlatBuffers 25.12.19，按自包含 .fbs 文本编解码普通和带长度前缀的消息，检查结构并导出 BFBS。运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check flatbuffers --fetch` 可复查。

[7 个入口](../dev/release-materials/provenance/core-data-flatbuffers-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。上游 Python Builder 和 Table 与 xlang 双向交换嵌套表、结构体、向量、枚举、64 位整数及含零字节的中文字符串。核对 BFBS 根表和文件标识，拒绝两种布局下共 16 条损坏消息，验证错误后重试、默认值和新增字段兼容。两次从源码重建的归档相同。后续验证联合类型、64 位偏移、跨文件 schema 和 Linux。

### 网络协议候选

[ftp 2.1.0](../lib/bindings/ftp/README.md) 增加远端字节数查询和断点下载。先复制本地前缀，再续传剩余内容，检查实际长度和可选的完整 SHA-256 后原子替换目标。[Windows x64 记录](../dev/release-materials/provenance/core-network-ftp-resume-win-x64-20261228.json)在 JIT 和 AOT 下分别连接本机 pyftpdlib 的 EPSV 和 PASV 服务，核对偏移、整文件摘要及新建文件。另复查 13 种异常会话，包括非法大小、拒绝或忽略偏移、短传输和结束应答丢失。

[coap 2.2.0](../lib/bindings/coap/README.md) 增加 Block1 分块上传和按请求组装正文。支持 POST、PUT、缩小块大小、重复确认和上限检查。服务端收到完整正文后由应用提交并生成应答。[Windows x64 验证记录](../dev/release-materials/provenance/core-network-coap-upload-win-x64-20261228.json)中，JIT 和 AOT 各向本地 aiocoap 发送 70,013 字节 PUT 与 32 字节 POST，反向接收并逐字节核对 4,097 字节。独立 IPv6 对端将块从 32 字节调到 16 字节，核实编号 0、2、3、延迟应答、14 种异常确认、拒绝、超时及恢复。

[pcap 2.0.1](../lib/bindings/pcap/README.md) 另通过 [Linux x64 的 9 个入口](../dev/release-materials/provenance/core-network-pcap-linux-x64-20261228.json)。在 Windows 上交叉编译 ELF，用隔离的 Linux 虚拟机执行离线测试。dpkt 构造六种布局共 6,144 条记录，逐份比对写出字节，样本摘要也与 Windows 记录一致。另验证混合字节序、多个接口、截短数据和取消写入。可用 `python -B tools/check_core_linux_aot.py pcap --work E:/xlang-dev-materials/core-extlibs --fetch` 复查。Linux 本机 JIT 和大文件性能待验证。

[coap 2.1.0](../lib/bindings/coap/README.md) 支持 GET 分块读取和服务端按块应答，同一次下载保持端口并限制总时间与正文大小。Windows x64 的[14 个入口](../dev/release-materials/provenance/core-network-coap-block2-win-x64-20261228.json)通过检查、JIT、AOT 和重复归档比对。两种执行方式各从 aiocoap 读取 69 块共 70,013 字节，反向提供 33 块共 4,097 字节，均逐字节一致。IPv6 回环另验块大小协商、重复 CON、ETag 或格式变化、错序、超时恢复和单报文兼容性。尚未支持 Block1 上传和 DTLS。

[upnp 2.0.0](../lib/bindings/upnp/README.md) 支持从指定 HTTP 端点读取设备描述、嵌入式服务与 SCPD，按声明顺序发出 SOAP 动作并解析结果和错误。运行 `python -B tools/check_upnp_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查，依赖 xml.etree 1.0.0。

[7 个入口](../dev/release-materials/provenance/core-net-upnp-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。Python HTTPServer 与 ElementTree 虚拟灯具核对开关状态读回、分块描述、缓存刷新、中文和 XML 特殊字符、错误 402、丢失应答不重发及拒绝重定向。两次归档一致。未向真实设备发送动作，事件订阅、不同厂商和平台待验证或开发。

[socks 2.0.0](../lib/bindings/socks/README.md) 复用标准库的 SOCKS5 CONNECT 拨号，增加连接管理、二进制收发和 IPv6 帧，保留原有方法列表和帧接口。运行 `python -B tools/check_socks_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查。

[10 个入口](../dev/release-materials/provenance/core-net-socks-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。固定回环对端仅连接本次创建的 TCP 回显服务，核对 IPv4 和域名请求、拆分应答与首段数据合并到达、64 KiB 二进制回显、协商拒绝和截断。两次归档一致。独立代理实现、IPv6 实际连接及其他平台仍待验证。

[snmp 2.0.0](../lib/bindings/snmp/README.md) 增加只读 SNMPv2c GET、批量读取、应答生成和 BER 边界处理。运行 `python -B tools/check_snmp_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-net-snmp-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。PySNMP 7.1.22 和 pyasn1 0.6.2 在回环地址核对双向请求，分别验证 11 项指标读取和 4 项应答，覆盖最大 Counter64、负整数、二进制、缺失对象、请求号不匹配、丢包重发和超时。两次归档一致。其他平台、设备互通、SNMPv3 和通知待验证或开发。

[mdns 2.0.0](../lib/bindings/mdns/README.md) 支持通过指定 IPv4 接口解析已知的本地主机和 DNS-SD 服务实例，校验单播应答并解析压缩名称。运行 `python -B tools/check_mdns_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-net-mdns-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。Python Zeroconf 0.148.0 在回环接口注册随机中文实例，核对 SRV、TXT 和 A 查询、二进制属性及超时。另测 PTR、零 TTL、错误事务号、循环指针及数据截断。两次归档一致。IPv6、常驻服务发布、物理网络与其他平台仍待开发或验证。

[rtmp 2.0.0](../lib/bindings/rtmp/README.md) 增加 RTMP v3 直播会话、分块、AMF0 命令、心跳确认和 FLV 标签读写。运行 `python -B tools/check_rtmp_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[9 个入口](../dev/release-materials/provenance/core-net-rtmp-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。MediaMTX 1.16.1 仅监听回环地址，每种模式分别用 FFmpeg 7.1 核对 RTMPS 拉取的 10 帧、RTMP 发布后读回的 6 帧 H.264 无声色条。另以 7 个脚本会话验证交错分块、扩展时间戳、握手与命令错误等。两次归档一致。真实音视频同步、长连接、其他服务端与平台待验证。

[ldap 2.0.0](../lib/bindings/ldap/README.md) 支持 LDAPS 绑定、按 DN 读取、属性等值查询、添加、替换属性、删除和 Unbind。运行 `python -B tools/check_ldap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。UnboundID LDAP SDK 7.0.7 在回环地址启动隔离的内存目录服务。

[7 个入口](../dev/release-materials/provenance/core-net-ldap-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。由服务端直接核对两组已保存的中文、二进制和多值属性及删除结果，客户端核对跨帧长文本。另测条数超限、重复条目、TLS 分段、过大消息、错误消息编号、截断和丢失写入应答。两次归档一致。其他平台、OpenLDAP、Active Directory、SASL、StartTLS 及分页控件待验证或开发。

[ftp 2.0.0](../lib/bindings/ftp/README.md) 用纯 xlang 连接被动模式 FTP 服务。保留六个辅助接口，增加登录、目录操作、列表、重命名、删除和二进制收发。优先使用 EPSV，IPv4 回退 PASV 时仍连接控制通道对端。运行 `python -B tools/check_ftp_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可在本机复查。

[8 个入口](../dev/release-materials/provenance/core-network-ftp-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。通过 pyftpdlib 2.2.0 分别用 EPSV、PASV 完成 1048579 字节的上传和下载，两种执行方式共校验 4 次服务端写入和 4 次本地下载哈希。另测空文件、登录失败、限额、超时、错误应答、传输中断及下载失败保留原文件。两次独立构建的归档相同。仅支持明文 FTP 和 UTF-8 路径，Linux 与 IPv6 传输待实跑。

[pcap 2.0.1](../lib/bindings/pcap/README.md) 用纯 xlang 逐条读写离线 PCAP 2.4 和 PCAPNG 1.0，保留旧版 23 个辅助接口。支持两种字节序、微秒与纳秒写入、跨节读取、多接口及截短记录。运行 `python -B tools/check_pcap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[9 个入口](../dev/release-materials/provenance/core-network-pcap-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。使用 dpkt 构造并回读 6 份各 1024 条记录的文件，JIT 和 AOT 各自写出的文件均与原样本逐字节相同。另测混合字节序分节、十进制和二进制时间分辨率、负偏移、三种包块、文件损坏、写入取消和解析失败后旧字段的清理。两次源码归档相同。后续验证较大文件性能和更多 PCAPNG 选项的保留。

[ntp 2.1.0 的 Linux x64 验证](../dev/release-materials/provenance/core-protocol-ntp-consensus-linux-x64-20261230.json)在隔离虚拟机运行 11 个静态程序，复用经摘要校验的 Debian 内核以支持 IPv6。三个 UDP 回环端点核对 11 种收发情况，包括超时恢复、拒绝应答与异常源筛选。另与 Windows 使用同一组 512 条时间向量和 256 组多源报文。使用 `python -B tools/check_core_linux_aot.py ntp --work D:/xlang-dev-materials/core-extlibs --fetch` 可复查，已缓存内核时可省略 `--fetch`。

[ntp 2.1.0](../lib/bindings/ntp/examples/consensus.xl) 支持用多源时间区间核对一轮时钟偏差，返回参与及排除的来源。没有严格多数或最大交集不唯一时拒绝估计。[Windows x64 验证](../dev/release-materials/provenance/core-protocol-ntp-consensus-win-x64-20261230.json)通过 11 个入口，JIT 和独立程序各与 Python 穷举的 256 组报文对照，161 组得出估计、15 组交集并列、80 组支持不足。三个回环 UDP 端点实测排除快 120 秒的来源，并复核 IPv4、IPv6、超时恢复及原有的 512 组时间向量。没有访问公网时间服务或设置系统时钟。

[ntp 2.0.0](../lib/bindings/ntp/README.md) 用纯 xlang 实现 NTP v3/v4 单播查询，支持 IPv4、IPv6、对端和原始时间戳匹配、跨纪元时间还原、往返延迟和时钟偏差估算。保留 3 个旧接口。运行 `python -B tools/check_ntp_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查。

[8 个入口](../dev/release-materials/provenance/core-network-ntp-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。两种执行方式各核对 512 组独立时间向量和 8 个 UDP 回环场景，覆盖错误来源、过期应答、RATE 拒绝、未同步、超时及后续恢复。固定报文覆盖 2036 年回绕和负 Unix 时间。修正 README 中的异常处理示例后，已从解包目录单独编译检查该示例，两份重建归档相同。当前只处理未认证的 48 字节基本报文，按毫秒采集本机时间，不调整系统时钟。后续验证 Linux、独立时间服务和多源筛选。

[coap 2.0.1](../lib/bindings/coap/README.md) 用纯 xlang 实现单播报文编解码、URI 路径与查询选项、四种基本方法、捎带响应、独立应答和超时重传。保留 12 个旧接口，修复路径选项增量和长度编码。运行 `python -B tools/check_coap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[10 个入口](../dev/release-materials/provenance/core-network-coap-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。两种执行方式各由 aiocoap 0.4.18 独立比对 4 个旧接口报文，访问 IPv4 资源 6 次并反向验证二进制 PUT。独立 IPv6 对端丢弃首包，核实重传字节、消息编号、令牌和来源匹配，检查空确认后的独立响应、最终 ACK、非法 ETag 的复位报文、超时及恢复。两份源码归档相同。目前只处理明文单播和单报文交换，后续验证 Linux、分块、Observe 和长期服务端去重。

[enet 2.0.0](../lib/bindings/enet/README.md) 基于 ENet 1.3.18，支持 IPv4 主机、连接事件、按通道可靠或不可靠收发、分片、广播、队列限制、压缩、CRC32、断开和重连。保留 15 个旧接口。运行 `python -B tools/check_enet_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[8 个入口](../dev/release-materials/provenance/core-network-enet-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。两种运行方式均由回环中继丢弃首个指定数据报，观察到重传。独立 C 对端核对 128 KiB 二进制分片往返、128 条有序消息和断开数据。另测压缩下的空包、单槽位重连、旧连接失效、队列上限、无响应超时和多客户端广播。两次完整构建的 DLL 与归档逐字节一致。后续验证 Linux、跨机负载和长期丢包恢复。

### 文字与国际化候选

[harfbuzz 2.0.0](../lib/bindings/harfbuzz/README.md) 使用 HarfBuzz 12.3.2 进行单个文本段的 OpenType 排版，提供字形编号、UTF-8 字节簇位置、推进量、偏移、边界、断行标志和可变字体设置。运行 `python -B tools/check_harfbuzz_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[6 个入口](../dev/release-materials/provenance/core-text-harfbuzz-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。使用同版 hb-shape 对照 10 组共 66 个字形，每个字形核对 11 项数据。覆盖拉丁连字与字距、组合附标、阿拉伯语、日文横竖排、非均匀缩放和可变字重，另测字体集合和错误恢复。复用同一上游对象的两份归档相同。后续验证 Linux、长文本性能和分段排版联测。

[icu 2.1.0](../lib/bindings/icu/examples/find.xl) 支持按区域和比较强度查找子串，保留原文与 UTF-8 字节位置。重叠搜索按 Unicode 标量推进，避免重复返回由两个 UTF-16 代码单元编码的字符。[Windows x64 的 9 个入口](../dev/release-materials/provenance/core-text-icu-search-win-x64-20261230.json)覆盖土耳其语大小写、规范等价的重音、表情符号、结果限制、Node.js Intl 和 Python Unicode 对照。`core_package_store.py --check icu --harfbuzz` 可复用保留的 HarfBuzz 归档联测双向文字排版，不再依赖旧的编译目录。

[icu 2.0.0](../lib/bindings/icu/README.md) 使用 ICU 77.1，支持正规化、大小写折叠、字素和词句分段、段落双向分析、排序键及区域日期数字格式。运行 `python -B tools/check_icu_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild --harfbuzz-report dev/release-materials/provenance/core-text-harfbuzz-typed-win-x64-20261227.json` 可复查本机完整联测。独立验证可省略最后一项及路径。

[7 个入口](../dev/release-materials/provenance/core-text-icu-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。23 组样本与 Node.js Intl 对照，另有 35 组与 Python Unicode 正规化和大小写折叠对照。联测将双向文本段交给 HarfBuzz，验证连字、阿拉伯语和数字的视觉顺序与原文 UTF-8 字节位置。两次归档一致。后续验证 Linux、更多区域及跨脚本自动分段。

### 消息通信候选

[nsq 2.1.0 的 Linux x64 验证](../dev/release-materials/provenance/core-message-nsq-window-linux-x64-20261229.json)在 Windows 上交叉编译 9 个 ELF，全部在没有外部网卡的 Linux 虚拟机内执行。只启用本地回环，运行 nsqd 1.3.0。5 个主题共发布 15 条，主动重新入队 2 次，断线后超时重投 3 次，结束时积压、在途、延迟均为零。需要独立 Python 对端的 `wire.xl` 仍在 Windows 复查。运行 `python -B tools/check_core_linux_aot.py nsq --work D:/xlang-dev-materials/core-extlibs --fetch` 可复核。验证结束后删除临时编译目录、虚拟机镜像和测试服务，仅保留 JSON 记录及已有的依赖缓存。

[nsq 2.1.0](../lib/bindings/nsq/examples/jobs.xl) 新增可配置的在途上限和当前消息计数，默认一次一条。允许按任务完成顺序确认、延长处理时间和重新入队。重投时核对原始 ID 与对象身份，重连或断线使原有句柄失效。[Windows x64 验证](../dev/release-materials/provenance/core-message-nsq-window-win-x64-20261229.json)共 10 个入口通过检查、JIT 和独立程序测试。真实 nsqd 1.3.0 的 10 个主题共发布 30 条，主动重新入队 4 次，断线后超时重投 6 次，最终积压、在途、延迟均为零。独立 TCP 对端复查额度调整、同 ID 替换及另有在途任务时的断线。保留一份两次构建一致的 ZIP 并回收验证目录。

[zeromq 2.1.0](../lib/bindings/zeromq/examples/queues.xl) 和 [nanomsg 2.1.0](../lib/bindings/nanomsg/examples/queues.xl) 增加 `Socket.poll`，多个队列共用一次超时，按原顺序返回每个套接字的读写状态。Windows x64 各 10 个入口通过检查、JIT 和独立程序验证。[ZeroMQ 对照](../dev/release-materials/provenance/core-messages-zeromq-poll-win-x64-20261229.json)使用 PyZMQ 的 ROUTER 回复多帧消息。[nanomsg 对照](../dev/release-materials/provenance/core-messages-nanomsg-poll-win-x64-20261229.json)由独立 TCP 对端断开再重连，两者都检查首个队列空闲、第二个队列就绪。另测双向就绪、无消息、关闭、重复、容量边界和非法掩码。ZeroMQ 最多 64 个套接字，nanomsg 最多 64 个方向。两包各复用固定静态库重复构建，ZIP 字节一致。

[nanomsg 2.0.1](../lib/bindings/nanomsg/README.md) 绑定 nanomsg 1.2.1，支持二进制消息、端点管理、订阅过滤、轮询、超时、重发与重连设置。保留 10 个辅助入口并兼容旧的问卷协议编号。运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check nanomsg --fetch` 可复查。

[8 个入口](../dev/release-materials/provenance/core-message-nanomsg-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。进程内验证请求回复、管道、订阅和问卷收发。独立 Python TCP 对端检查 PAIR 握手、空消息、128 KiB 二进制正文和掉线后自动重连。另测超限消息及状态错误。复用同一份上游静态库的两次归档相同。后续验证 Linux、IPC、WebSocket 和 BUS 多节点通信。

[zeromq 2.0.1](../lib/bindings/zeromq/README.md) 绑定 libzmq 4.3.5，支持上下文、二进制单帧与多帧、路由标识、订阅、端点和超时管理。保留 12 个辅助接口，按 UTF-8 字节长度处理 ZMTP 数据帧。运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check zeromq --fetch` 可复查。

[8 个入口](../dev/release-materials/provenance/core-message-zeromq-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。与 PyZMQ 26.4.0 在回环 TCP 上交换带路由标识的多帧消息，包含空帧、中文、内嵌零字节与 128 KiB 二进制数据。另测请求回复、XPUB 订阅事件、管道断开重连、超时、超限后读取下一条及资源释放。复用同一份上游静态库的两次归档相同。Windows MinGW 未启用 IPC，后续验证 Linux、跨机负载和代理场景。

[nsq 2.0.1](../lib/bindings/nsq/README.md) 用纯 xlang 实现 NSQ V2 TCP 直连，保留 8 个辅助接口，支持单条、批量和延迟发布，订阅后逐条消费、续期、确认、重新入队以及显式重连。运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check nsq --fetch` 可复查。

[8 个入口](../dev/release-materials/provenance/core-message-nsq-eof-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。与 nsqd 1.3.0 交换 1 MiB 二进制消息，核对六个主题的 16 条发布记录。两种运行方式各观察到一次主动重新入队、一次断线后超时重投，最终无积压、在途或延迟消息。独立 TCP 对端检查心跳、发布应答丢失和 9 类错误输入。收到帧的前 13 字节后，真实超时允许续读。对端关闭则抛出 IOError，拒绝复用旧会话，显式重连后可收取并确认完整消息。两份源码归档相同。后续验证 Linux、并发消费和服务发现，当前仅适用于可信环境中的明文连接。

### 云原生与运维候选

[kubernetes 2.1.0](../lib/bindings/kubernetes/examples/watch.xl) 新增 `Client.watch`，按资源版本接收变化，支持选择器、书签、主动断开和版本过期提示。[Windows x64 验证](../dev/release-materials/provenance/core-ops-kubernetes-watch-win-x64-20261230.json)在隔离的 Linux kube-apiserver 1.36.2 与 etcd 上完成 9 个入口的检查、JIT 和独立程序运行。两轮分别监听新增的 ConfigMap，从列表版本读到首次修改后断开，按已处理的版本续读第二次修改和删除。每轮另用 19 个本地请求核对跨块中文、书签、两种 410、异常和提前结束。未验证其他客户端平台、实际调度或跨节点故障转移。

[kubernetes 2.0.0](../lib/bindings/kubernetes/README.md) 提供命名空间对象的读取、创建、条件替换、合并补丁、按 UID 删除、标签与字段筛选、分页。运行 `python -B tools/check_kubernetes_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。使用隔离的 Linux envtest 1.36.2 API 服务器和 etcd，测试账户仅有 xl-test 命名空间内两类资源的权限。

[7 个入口](../dev/release-materials/provenance/core-ops-kubernetes-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。验证分页快照、过期版本与错误 UID 返回 409、越权访问返回 403、删除后读取和异常应答。Python 独立核对 2 个 ConfigMap 的内容和 2 个 Deployment 的期望副本数及代次。两次归档一致。环境没有调度器和 kubelet，未验证实际副本运行。其他平台、watch 和更多资源的实测待推进。

[docker 2.1.0](../lib/bindings/docker/examples/stream.xl) 新增 `Client.streamLogs`，逐帧接收非终端容器的标准输出和错误输出，终端容器按原始字节交付。可限制帧长并主动停止跟随。[Windows x64 验证](../dev/release-materials/provenance/core-ops-docker-stream-win-x64-20261230.json)使用隔离的 Docker Engine 28.5.2，8 个入口通过检查、JIT 和独立程序测试。两轮都在容器运行时经 HTTPS 代理取得第一帧日志，回调断开后确认容器仍在运行。另核对终端输出和两条通道的累计字节数，每轮 13 个本地日志请求覆盖跨块帧头、跨帧中文、损坏帧及回调异常。未验证其他客户端平台和直连双向 TLS。

[docker 2.0.0](../lib/bindings/docker/README.md) 支持 Engine API v1.48，涵盖本地镜像列表、容器创建、启停、检查、等待、日志和移除。运行 `python -B tools/check_docker_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。使用 QEMU 内存 Linux、自建 BusyBox 镜像和临时 HTTPS 代理。代理与 Docker 28.5.2 之间使用双向 TLS。

[6 个入口](../dev/release-materials/provenance/core-ops-docker-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。共创建 6 个真实容器，验证重名、重复启停、删除后查询、终端和分通道日志。Python 直连引擎复查 2 个退出码及各自的标准输出和错误流。另测无效帧、跨帧中文、重定向及失去回执后不重试。两次归档一致。其他平台、命名管道、Unix 套接字、客户端直连双向 TLS 和持续日志流待验证或开发。

[vault 2.1.0](../lib/bindings/vault/examples/patch.xl) 由 KV v2 服务端合并配置，支持版本前置条件。用隔离的 Vault 1.21.4 TLS 实例核对嵌套字段保留、数组替换、删除字段、历史版本和写入冲突。JIT 与独立程序各由 Python 回读三个版本，另核对丢失回执时不自动重发。TLS 握手按请求的剩余时间计时，独立回环端点将握手延迟 11 秒后，两种模式都成功读取测试数据。[Windows x64 验证](../dev/release-materials/provenance/core-ops-vault-patch-win-x64-20261230.json)。

[vault 2.0.0](../lib/bindings/vault/README.md) 通过 KV v2 API 提供带版本读写、条件写入、目录枚举、元数据、软删除与恢复。运行 `python -B tools/check_vault_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。使用临时 TLS 开发实例，无需现有 Vault 令牌。

[8 个入口](../dev/release-materials/provenance/core-ops-vault-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。在本地 Vault 1.21.4 上验证只允许创建与旧版本写入冲突，Python 独立复查 4 个恢复版本的状态与数据。另测编码路径、嵌套字段、权限拒绝、无效响应、重定向、截断及写入失去应答后不重试。两次归档一致。Linux、生产集群、自动续租和其他认证流程待验证或开发。

[Prometheus 3.13.7 服务端复验](../dev/release-materials/provenance/core-ops-prometheus-promql-win-x64-20261230.json)使用下方 2.2.0 的同一份归档。JIT 和独立程序分别提供两种格式，服务端每次读到 17 条业务样本和 `up`。更新前后共核对 24 个 PromQL 结果，计数器之和从 7 增为 11，摘要中位数从 3 变为 5.5，直方图估算中位数从 0.25 变为 0.2125。默认文本还通过 `promtool check metrics`。

[prometheus 2.2.0 的 Linux x64 验证](../dev/release-materials/provenance/core-ops-prometheus-openmetrics-linux-x64-20261230.json)在无外部网卡的虚拟机中运行 13 个 ELF 程序。通过回环 HTTP 读取默认文本和 OpenMetrics，更新前后分别与 Python 生成的 17 条样本逐字节比较。另核对响应超限时的 503、中文输出、1,285 个分位数和一万组标签。运行 `python -B tools/check_core_linux_aot.py prometheus --work D:/xlang-dev-materials/core-extlibs` 可复查。本次 Linux 测试使用虚拟机内的 wget 抓取，不运行 PromQL。

[prometheus 2.2.0](../lib/bindings/prometheus/examples/openmetrics.xl) 增加 OpenMetrics 1.0 文本和 HTTP 导出，默认保留原来的文本 0.0.4 格式。Prometheus Python 客户端 0.22.1 的两种解析器分别抓取 JIT 和独立程序的 17 条样本，更新后窗口中位数均由 3 变为 5.5。另核对中文文件、1,285 个分位数及一万组标签。[Windows x64 客户端验证](../dev/release-materials/provenance/core-ops-prometheus-openmetrics-win-x64-20261230.json)。此记录不包含 PromQL。

[prometheus 2.1.0](../lib/bindings/prometheus/README.md) 可按标签保留最近 N 个观测值，导出多档分位数。总和与计数独立累计。用 Python 核对 257 次更新后共 1285 个分位数，通过 Prometheus Python 客户端 0.22.1 抓取实际 HTTP 响应，核对更新前后各 17 条指标。Prometheus 3.13.7 在本机两次启动超时，本版未取得 PromQL 或 promtool 复验结果。[Windows x64 验证](../dev/release-materials/provenance/core-ops-prometheus-quantiles-win-x64-20261229.json)覆盖静态检查、JIT、独立程序和两份字节一致的构建归档。临时服务已停止，验证目录已回收。

[prometheus 2.0.1](../lib/bindings/prometheus/README.md) 用纯 xlang 提供指标注册表、计数器、仪表、经典直方图和只含总和与计数的摘要，保留 7 个辅助接口。支持标签转义、派生名称冲突检测、序列容量管理、文本格式 0.0.4 和本机 HTTP 抓取。运行 `python -B tools/check_prometheus_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[9 个入口](../dev/release-materials/provenance/core-ops-prometheus-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。已验证空闲超时返回 0，HTTP 解析失败抛出 IOError，下一次正常抓取成功。使用 promtool 检查 HTTP 响应，Prometheus 3.13.7 实际抓取两次，各核对 11 条应用序列和 up。PromQL 查询确认任务总数从 7 变为 11，按直方图计算的中位数从 0.25 秒变为 0.2125 秒。另用独立脚本核对每种执行方式下 10000 条序列的 30000 次更新结果。两份源码归档相同。后续验证 Linux、多线程采集和 OpenMetrics。

[opentelemetry 2.2.0](../lib/bindings/opentelemetry/examples/batches.xl) 新增 `previewBatch` 和 `flushBatch`，按条数和完整 JSON 正文的 UTF-8 字节数拆分各信号队列。每次最多发送一批，保留未发送的记录，支持补入新记录和显式重试。[Windows x64 的 14 个入口](../dev/release-materials/provenance/core-cloud-opentelemetry-batches-win-x64-20261230.json)通过检查、JIT 和独立程序验证。Collector 0.141.0 在两种模式下各核对 7 条日志、5 个跨度和 5 个指标的批次与顺序，另各检查 15 次受控 HTTPS 请求，覆盖限流、重试正文、部分成功、永久拒收和异常回执。

[opentelemetry 2.1.1](../lib/bindings/opentelemetry/README.md) 修复 HTTPS 握手未使用调用者指定的较长超时。首次握手故意等待 11 秒，JIT 与独立程序均通过 12 次受控 HTTPS 请求，另用 Collector 0.141.0 复验 HTTP 与 HTTPS 的三种信号。[Windows x64 验证](../dev/release-materials/provenance/core-ops-opentelemetry-timeout-win-x64-20261230.json)。

[opentelemetry 2.1.0](../lib/bindings/opentelemetry/examples/secure.xl) 增加使用自定义受信任根证书的 HTTPS 导出。用同一个 Collector 0.141.0 的两个独立接收端核对 HTTP 与 HTTPS 的跨度、关联日志和指标。证书不受信任时保留原队列，换用正确根证书后仅收到一条重发日志。JIT 和独立程序还分别核对 12 次受控请求，覆盖重复字段、零字节、部分拒收与分块回执。[Windows x64 验证](../dev/release-materials/provenance/core-ops-opentelemetry-https-win-x64-20261230.json)。

[opentelemetry 2.0.0](../lib/bindings/opentelemetry/README.md) 用纯 xlang 实现 W3C 上下文传递、父级采样、跨度生命周期、事件、异常、链接和关联日志。支持仪表、累计计数器和显式分桶直方图，通过 OTLP HTTP JSON 分信号导出。保留 8 个辅助接口。运行 `python -B tools/check_opentelemetry_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[10 个入口](../dev/release-materials/provenance/core-ops-opentelemetry-typed-win-x64-20261227.json)通过 Windows x64 检查、JIT 和 AOT。两种执行方式分别由官方 Collector 0.141.0 接收并写出跨进程的 3 个跨度、1 个链接、2 个事件、1 条日志和 3 项指标，逐字段核对父子关系、64 位整数、二进制属性和桶计数。独立 HTTP 对端各收到 10 次请求，覆盖重试、拒收和畸形响应。两份源码归档相同。目前限单线程显式导出、可信网络中的明文 HTTP，后续验证 Linux、TLS 和并发采集。

### 硬件设备候选

[gpio 2.2.0](../lib/bindings/gpio/README.md) 新增 `inputs`、`outputs` 和 `LineGroup`，同一芯片的 1 至 64 条线可以一次申请、整组读取、按掩码更新或监听边沿。[Windows x64 的 7 个入口和 Linux x64 的 9 个入口](../dev/release-materials/provenance/core-hardware-gpio-groups-win-x64-20261230.json)覆盖模拟器、错误路径、单线和多线。虚拟机使用 gpio-sim，由独立脚本核对低有效输出、非连续偏移、局部更新和第 64 位，另检查排他冲突回滚和多线边沿序号。未接入物理板卡。

[gpio 2.1.0](../lib/bindings/gpio/README.md) 保留 `waitEdge`，新增读取边沿、时间戳、线路偏移、事件序号及缺失计数的 `waitEvent`。[Windows 与 Linux 验证记录](../dev/release-materials/provenance/core-hardware-gpio-events-win-x64-20261228.json)覆盖 Windows x64 的模拟器、错误路径及 Linux x64 的 3 个 AOT 程序。在不联网的 Linux 虚拟机中，由独立脚本驱动 gpio-sim，核对低有效输入、两个接口交替等待、超时和再次申请。暂缓读取并触发 32 个边沿后，首条留存事件正确报告 16 条缺口，后续事件按序读完。尚未验证物理板卡。

[gpio 2.0.0](../lib/bindings/gpio/README.md) 提供 Linux GPIO 字符设备 v2 接口，支持独占申请、输入输出、初始值、低有效、偏置和边沿等待。保留 1.x 模拟器，设备不可用时明确报错。运行 `python -B tools/check_gpio_extlib.py --work C:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[6 个入口](../dev/release-materials/provenance/core-hardware-gpio-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT，覆盖原有模拟器、非法参数和不支持的平台。另用 Linux x64 AOT 在 Fedora 内核 gpio-sim 虚拟芯片上验证设备接口，独立脚本观测低有效输出、改变上拉和下拉并触发双边沿，检查超时、线路冲突和释放重用。两次源码归档一致。真实板卡、Linux 本机 JIT 和其他架构仍待验证。

[canbus 2.1.0](../lib/bindings/canbus/README.md) 新增 Linux 原生 SocketCAN，可直接收发经典 CAN 和 CAN FD，支持按标识符宽度和掩码过滤、内核接收时间戳、非阻塞轮询和超时。保留 socketcand 客户端和原有帧接口。[Windows x64 的 8 个入口](../dev/release-materials/provenance/core-hardware-canbus-socketcan-win-x64-20261230.json)覆盖网关、流式收发及错误路径。[Linux x64 的 9 个入口](../dev/release-materials/provenance/core-hardware-canbus-socketcan-linux-x64-20261230.json)使用两条隔离的虚拟 CAN 总线，由独立工具核对 17 帧直连流量和 8 帧网关流量。尚未验证物理收发器和实车总线。

[canbus 2.0.0](../lib/bindings/canbus/README.md) 通过 socketcand 收发经典 CAN 和 CAN FD 数据帧，保留 1.x 十六进制帧接口。运行 `python -B tools/check_canbus_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-hardware-canbus-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。隔离虚拟机中使用 Linux vcan0、candump、cansend 实测双向数据，覆盖 11 位和 29 位 ID、空帧、8 字节和 64 字节帧、BRS 和时间戳。另验拆包、连续帧、超时恢复、非法输入和断开。两次归档一致。物理总线、其他宿主平台及高负载仍待验证。

### 身份认证候选

[passkey 2.0.0](../lib/bindings/passkey/README.md) 通过 go-webauthn v0.18.2 实现 WebAuthn 服务端注册和指定账户登录。提供单次挑战、ES256 签名验证、用户验证和凭据记录更新。运行 `python -B tools/check_passkey_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-other-passkey-win-x64-20261228.json)通过 Windows x64 静态检查、JIT 和 AOT。独立的 python-fido2 软件认证器完成注册及两次登录，计数依次为 1、2、3。另验错误来源、未验证用户、密钥不符、计数回退或重复及单次会话释放。两次归档一致。尚需真实浏览器与硬件认证器互通、生产安全评审、无用户名登录及跨平台验证。

### 终端交互候选

[ratatui 2.0.0](../lib/bindings/ratatui/README.md) 通过 Ratatui 0.29.0 和 Crossterm 0.28.1 渲染边框、段落、列表、表格、进度条和选项卡。支持离屏快照、交互式终端绘制、键盘和尺寸变化事件。运行 `python -B tools/check_ratatui_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[7 个入口](../dev/release-materials/provenance/core-ui-ratatui-win-x64-20261227.json)通过 Windows x64 静态检查、JIT 和 AOT。核对组合字符、中文宽度、非法内容和重定向。在伪终端启动范例、发送选择键与回车、核对进度变化和光标恢复。锁定 Rust 依赖并保留声明，两份独立归档相同。Linux、动态调整尺寸回归和鼠标支持待验证或开发。

### 已验证的源码候选

Linux x64 精度复验在离线 QEMU 客户机内运行 [embeddings 1.7.1 的 14 个程序](../dev/release-materials/provenance/core-data-embeddings-precision-linux-x64-20261229.json)和 [vectordb 1.5.1 的 16 个程序](../dev/release-materials/provenance/core-data-vectordb-precision-linux-x64-20261229.json)。与 Windows 使用同一份生成用例，分别核对静态词表的 132 个余弦分数，以及索引的 72 个内积和 96 个余弦分数。逐项比对退出状态和输出。未测 Linux 版可选 ONNX 推理。客机、可执行文件和缓存均已回收，编译中断后若出现 Windows 短暂占用目录的情况，清理最多重试 5 秒。

[embeddings 1.8.0 与 vectordb 1.6.0 联测](../dev/release-materials/provenance/core-data-embeddings-snapshot-win-x64-20261230.json)重跑 Windows x64 的 25 个入口，包括真实 MiniLM。JIT 与独立程序各核对 56 条句向量、27 个长文窗口和两种句向量输出。embeddings 归档哈希没有变化，联测使用的 vectordb 源码已变化。进度核验、归档选择、运行、预览及向量召回工具均要求两份源码匹配，缺少依赖记录或存在多条匹配记录时会报错。

[embeddings 1.8.0](../lib/bindings/embeddings/integration/model_output.xl) 可以按名称读取模型已经池化的句向量，保留原来的逐词输出和三种池化方式。[Windows x64 的 25 个入口](../dev/release-materials/provenance/core-data-embeddings-model-output-win-x64-20261230.json)含真实 MiniLM 推理。另在该模型上添加输出层，对照原始隐藏层与 NumPy 计算结果，JIT 和独立程序各核对 18 条 384 维和 8 条 128 维向量，最大绝对误差小于 8.57×10⁻⁸。覆盖批处理、文本对、长文窗口、归一化、输出名、类型与维度错误。[Linux x64 的 14 个静态程序](../dev/release-materials/provenance/core-data-embeddings-model-output-linux-x64-20261230.json)覆盖词向量和检索，未运行 ONNX。

[embeddings 1.7.1](../lib/bindings/embeddings/test/neighbors.xl) 修复正负项抵消导致的近邻排名错误和极小夹角处的阈值误判。查询仍逐行扫描，接近同向或反向时用单位向量的平方距离核对相似度。[24 个 Windows x64 入口](../dev/release-materials/provenance/core-data-embeddings-precision-win-x64-20261229.json)通过，JIT 和独立程序各用 200 位十进制计算核对 36 组正负相消和 96 组接近端点的分数。另复查三个真实词表、10 万行加载与查询、56 个句向量和 27 个重叠窗口。两次归档字节一致，临时目录已回收。

[embeddings 1.7.0](../lib/bindings/embeddings/integration/documents.xl) 新增 `SentenceEncoder.encodeWindows`，按分词器窗口分批推理，保留原文、正文词元数和 UTF-8 字节区间。使用 MiniLM 在文件末尾命中相关片段。[Windows x64 验证](../dev/release-materials/provenance/core-data-embeddings-document-windows-win-x64-20261229.json)含 23 个入口，JIT 与独立程序分别核对 27 个多语言窗口的原文、位置和 10,368 个向量分量，另复查 56 条句向量、句对、10 万行静态词表及 vectordb 1.5.1 联测。两个构建归档字节一致，临时目录已回收。可选模型依赖未随包分发，窗口分词及输出仍占用内存。

[embeddings 1.6.0](../lib/bindings/embeddings/examples/analogy.xl) 可在文本或二进制词表上直接按向量、词或类比查询近邻。使用有界堆，跳过零向量和指定排除词。[Windows x64 验证](../dev/release-materials/provenance/core-data-embeddings-neighbors-win-x64-20261229.json)包含 21 个入口。三份词表共 4,585 个词条，JIT 和独立程序各核对 120 项直查结果，另以 10 万行词表检查同分次序。用 vectordb 1.5.0 复验跨包检索和 MiniLM，单句与句对等 56 条输出分别对照 Python。两次 ZIP 一致，已回收临时目录。

[embeddings 1.5.0](../lib/bindings/embeddings/README.md) 搭配 vectordb 1.4.0 重新在 Linux x64 运行了 [11 个入口](../dev/release-materials/provenance/core-data-embeddings-vectordb14-linux-x64-20261229.json)。覆盖默认静态词表、流式和二进制读入、加权向量、向量检索及错误处理。Windows 上交叉编译，Tiny Core 虚拟机内逐个检查退出状态和输出。未覆盖 Linux JIT 或 ONNX 后端。

Linux x64 隔离虚拟机已重跑 [vectordb 1.6.0 的 18 个入口](../dev/release-materials/provenance/core-data-vectordb-snapshot-linux-x64-20261230.json)和 [embeddings 1.8.0 的 14 个入口](../dev/release-materials/provenance/core-data-embeddings-snapshot-linux-x64-20261230.json)，两次使用相同的向量库源码。覆盖新快照读写、批量检索、异常数据、词向量和检索联动，未在虚拟机中运行 ONNX 推理。

[vectordb 1.6.0](../lib/bindings/vectordb/examples/snapshot.xl) 可逐行生成版本 2 快照，多个查询共用一次磁盘扫描。写入时检查重复 ID 和行数，成功后才替换原文件。读取会校验被筛除的行和文件末尾，仍需保存 ID 集合。[Windows x64 的 22 个入口](../dev/release-materials/provenance/core-data-vectordb-snapshot-win-x64-20261230.json)通过检查、JIT 与独立程序验证，另用 25,000 条记录复核四种度量。对同一份 8,193 行、256 维的快照，用独立进程分别写入、直接扫描和完整加载检索，峰值工作集依次为 7.7、7.3、47.2 MiB。Python 逐行核对数据，两种检索的 3 组前 20 名和分数均与整数计算一致。峰值只反映本机这次测量。

[vectordb 1.5.1](../lib/bindings/vectordb/test/precision.xl) 为点积累加补偿舍入误差，接近同向或反向的单位向量用平方距离重算余弦。修复同向向量在阈值为 1 时漏检，以及大数抵消后内积排名错误。[Windows x64 验证](../dev/release-materials/provenance/core-data-vectordb-precision-win-x64-20261229.json)覆盖 19 个入口。JIT 和独立程序分别用 Python `math.fsum` 核对 72 组内积，用 80 位十进制计算核对 96 组余弦。另对四种度量各复测 25,000 条向量的快照和精确检索。两次归档字节一致，临时编译目录已回收。Linux 仍为上一版的记录。

[vectordb 1.5.0 的 Linux x64 验证](../dev/release-materials/provenance/core-data-vectordb-recommend-linux-x64-20261229.json)在隔离的 QEMU 客户机内运行 14 个 ELF 程序，包含正负例推荐、按 ID 检索、非法输入和极端数值、标签索引、快照与已有的精确排序对照。逐一检查退出状态和标准输出。已回收编译目录及临时客户机文件。

[vectordb 1.5.0](../lib/bindings/vectordb/examples/recommend.xl) 支持 `searchById` 与 `recommend`。按已有 ID 找近邻，也可给出多条正负样本，按调整后的中心查询。打分前排除所有示例，沿用标签索引、阈值与同分次序。[Windows x64 验证](../dev/release-materials/provenance/core-data-vectordb-recommend-win-x64-20261229.json)包含 17 个入口。四种度量分别在 4,097 行的 JIT 和独立程序、25,000 行的独立程序中与 Python 全排序对照，每轮新增 12 次查询、240 项结果。两次 ZIP 一致，临时编译目录已回收。

[vectordb 1.4.0](../lib/bindings/vectordb/README.md) 的 [12 个 Linux x64 入口](../dev/release-materials/provenance/core-data-vectordb-groups-linux-x64-20261228.json)由 Windows 交叉编译，在无网络的 Tiny Core 虚拟机逐一运行。覆盖按文档分组检索、同分顺序、空标签、筛选和修改标签，对照已索引与未索引的结果，复查快照及基础排序。25,000 条记录的负载测试只在 Windows x64 运行，Linux 本机 JIT 尚未复验。

[dataframe 1.9.0 的 Linux x64 验证](../dev/release-materials/provenance/core-data-dataframe-concat-linux-x64-20261229.json)在 QEMU 离线客户机运行 21 个独立程序。与 Windows 共用 SQLite 对照输入及预期输出，逐字节核对所有结果和 CSV 转 TSV 文件。覆盖按列对齐合并、重复标记和去重顺序，临时目录已回收。

[dataframe 1.11.0](../lib/bindings/dataframe/examples/interval.xl) 新增 `timeWindow`，支持按组计算不等间隔数据的合计、均值、标准差、计数、最小值和最大值。时间列保留 64 位整数精度，同一时刻的记录共享窗口，输出保持输入顺序。按行窗口也支持计数和极值。[Windows x64 的 37 个入口](../dev/release-materials/provenance/core-data-dataframe-interval-win-x64-20261230.json)通过检查、JIT 与独立程序测试。每种执行模式分别用 Python 穷举核对 5,652 个按行结果和 7,336 个时间窗口结果，覆盖四种开闭边界、乱序时间、重复时刻、缺失值和复合分组。

[Linux x64 的 26 个入口](../dev/release-materials/provenance/core-data-dataframe-interval-linux-x64-20261231.json)在离线虚拟机中执行，逐项核对退出状态与标准输出。Windows 与 Linux 使用相同的窗口参考程序，另测时间列的有符号整数上下界和 4,097 行逆序输入。复查可运行 `python -B tools/check_core_linux_aot.py dataframe --work D:/xlang-dev-materials/core-extlibs`。

[dataframe 1.10.0 的 Linux x64 验证](../dev/release-materials/provenance/core-data-dataframe-asof-linux-x64-20261230.json)在离线虚拟机中运行 23 个静态程序。包括时间校准范例、64 位时间上下界和大组查询，SQLite 对照涵盖 1,440 行时间连接结果。用 `python -B tools/check_core_linux_aot.py dataframe --work D:/xlang-dev-materials/core-extlibs` 复查。

[dataframe 1.10.0](../lib/bindings/dataframe/examples/calibration.xl) 新增 `asOfJoin`。按同组中已经生效的、即将生效的或时间上最近的一行匹配，保留左表行序。支持重复时刻、严格先后关系、最大时间差和完整的 64 位整数时间范围。[Windows x64 的 34 个入口](../dev/release-materials/provenance/core-data-dataframe-asof-win-x64-20261230.json)通过检查、JIT 与独立程序测试。SQLite 对照遍历 18 种参数组合，每种执行模式核对 1,440 行时间连接结果，另测 2,050 行逆序记录、缺失值、整数边界与非法输入。

[dataframe 1.9.0](../lib/bindings/dataframe/README.md) 新增 `concat`、`duplicated` 和 `dropDuplicates`，按列名对齐后追加记录，按原始行序保留每组的首行、末行或只保留无重复项。缺失值和空字符串分别匹配。[31 个 Windows x64 入口](../dev/release-materials/provenance/core-data-dataframe-concat-win-x64-20261229.json)通过检查、JIT 和独立程序。SQLite 对照新增 252 行合并结果、756 个重复标记和 76 行保留结果，覆盖列重排、复合键、零字节及三种保留方式。复测八段文档示例、窗口、长宽表和 CSV 往返。两次构建归档字节一致，临时目录已回收。

[dataframe 1.8.0](../lib/bindings/dataframe/examples/leaderboard.xl) 新增 `rankBy`。按多列排序计算名次、连续名次、行号、百分比排名和累积分布，保留原始行序。用 SQLite 对照全表、单列和复合分组的 2,265 个排名值，覆盖并列、缺失、数值等价和单行分组。[Windows x64 验证](../dev/release-materials/provenance/core-data-dataframe-ranks-win-x64-20261229.json)覆盖 29 个入口的检查、JIT 与独立程序，含七段文档范例。两次构建的 ZIP 字节相同。[Linux x64 验证](../dev/release-materials/provenance/core-data-dataframe-ranks-linux-x64-20261229.json)在 QEMU 中运行 20 个独立程序，逐字节核对 SQLite 测试输出及 TSV 文件。两端的临时目录均已回收。

[dataframe 1.7.0](../lib/bindings/dataframe/examples/weekly.xl) 新增 `pivot` 和 `melt`，按复合键将行转成列或将指定列展开成行。保留空字符串和缺失值的区别，拒绝重复单元格，可限制输出规模。[Windows x64 验证](../dev/release-materials/provenance/core-data-dataframe-reshape-win-x64-20261229.json)包含 26 个入口，JIT 和独立程序分别对照 Python，从 907 条输入生成并核对 126 行宽表及 1,134 行长表，排除缺失值后保留 793 行。另复查 SQLite、窗口计算及 CSV。两次 ZIP 一致，临时编译目录已回收。

[dataframe 1.6.0](../lib/bindings/dataframe/examples/stations.xl) 新增 `Frame.window`，按输入顺序在全表或复合分组中计算滚动和、均值和标准差，累计和、积和极值，以及位移、差分和相对变化率。输出保留行顺序和原列，缺失值占据窗口位置。[Windows x64 验证](../dev/release-materials/provenance/core-data-dataframe-window-win-x64-20261229.json)包含 23 个入口。Python 用 157 行、30 种配置逐窗重算，JIT 与独立程序各核对 4,710 个单元格，并复验 3,799 行 SQLite 对照与 2,051 行 CSV 输入。两次 ZIP 一致，已回收临时目录。

[dataframe 1.5.0](../lib/bindings/dataframe/README.md) 的 [14 个 Linux x64 入口](../dev/release-materials/provenance/core-data-dataframe-csv-linux-x64-20261228.json)由 Windows 交叉编译，在隔离的 Tiny Core 虚拟机中执行。使用独立复制的 SDK csv 源码。2,051 行输入转换后的 TSV 在虚拟机内和 Python 参考文件逐字节比较，另复查 SQLite 对照、表连接、聚合、缺失值和错误路径。未测 Linux 本机 JIT。

[vectordb 1.4.0](../lib/bindings/vectordb/README.md) 按指定标签分组，限制每组的命中数。可配合标签索引、多字段筛选和分数阈值。以文档片段为例，返回多篇文档，每篇按相关性选取若干片段。四种度量均按最佳命中排序，同分按 ID 升序。[Windows x64 记录](../dev/release-materials/provenance/core-data-vectordb-groups-win-x64-20261228.json)中 JIT 和 AOT 各自从每种度量 4,097 条的快照恢复，独立进程另外测每种度量 25,000 条。每轮对照 Python 全量排序的 60 组、240 条分组命中及 480 条普通命中，另核对分页、批量写入、修改标签、删除与重建索引。

[dataframe 1.5.0](../lib/bindings/dataframe/README.md) 增加 CSV、TSV 文件和内存读写，依赖 SDK 的 csv 1.0.0。支持无表头输入、自定义缺失标记、列数检查和写出失败保留原文件。[Windows x64 记录](../dev/release-materials/provenance/core-data-dataframe-csv-win-x64-20261228.json)核对 2,051 行、4 列和 293 个缺失值。JIT 与 AOT 分别读取 Python 生成的 CSV，调整列顺序、转换缺失标记后，写出的 TSV 与 Python 逐字节一致，重新读取的各字段也一致。SQLite 的 3,799 行结果对照和两次独立打包复查通过。

[embeddings 1.5.0](../lib/bindings/embeddings/README.md) 默认静态词表在 Linux x64 复查了 [11 个入口](../dev/release-materials/provenance/core-data-embeddings-batch-default-linux-x64-20261228.json)。Windows 交叉编译的 ELF 在 Tiny Core Linux 虚拟机运行，覆盖二进制与文本词表、流式读入、加权向量、错误处理和向量检索。本轮没有在 Linux 验证 JIT 或可选 ONNX 推理。

[embeddings 1.5.0](../lib/bindings/embeddings/README.md) 在可选的 ONNX 模式中改用 tokenizers 2.1.0。可将一对文本联合编码为一条向量。单句和句对批量输入均可指定每次推理的条数。Windows x64 的[19 个入口](../dev/release-materials/provenance/core-data-embeddings-pairs-win-x64-20261228.json)通过检查、JIT、AOT 和重复归档比对。对照 Python 分词、MiniLM CPU 推理和三种池化。每种执行方式检查 56 条 384 维向量的 21,504 个分量，含 18 条句对结果及按 3 条分批的 7 条结果。最大绝对误差小于 4.45 × 10⁻¹⁶。另测不等长句对、空批次、参数越界和关闭后使用。用 `python -B tools/check_embeddings_extlib.py --work E:/xlang-dev-materials/core-extlibs --verify-rebuild --transformer` 复查。

[dataframe 1.4.0 的 11 个 Linux x64 入口](../dev/release-materials/provenance/core-data-dataframe-aggregate-linux-x64-20261228.json)在无网络虚拟机中运行通过，包含分组、连接、排序、缺失值及错误处理。SQLite 对照脚本与同版 Windows 验证使用相同输入和预期结果。运行 `python -B tools/check_core_linux_aot.py dataframe --work E:/xlang-dev-materials/core-extlibs` 可复查。

[dataframe 1.4.0](../lib/bindings/dataframe/README.md) 支持多列分组和全表汇总。一次扫描可计算计数、文本去重、首尾非空值、合计、均值和数值极值。结果为可排序和连接的新表。Windows x64 的[15 个入口](../dev/release-materials/provenance/core-data-dataframe-aggregate-win-x64-20261228.json)通过检查、JIT、AOT 与重复归档比对。两种执行方式各对照 SQLite 3,799 行，含 21 行汇总结果。另测缺失键与空字符串、嵌入 NUL、空表、求和抵消与溢出。用 `python -B tools/check_dataframe_extlib.py --work E:/xlang-dev-materials/core-extlibs --verify-rebuild` 复查。

[embeddings 1.4.0 的 11 个 Linux x64 入口](../dev/release-materials/provenance/core-data-embeddings-default-linux-x64-20261228.json)在无网络的虚拟机内按默认配置运行通过，覆盖二进制词向量与 vectordb 查询。未启用可选的 ONNX 模型和分词后端。运行 `python -B tools/check_core_linux_aot.py embeddings --work C:/xlang-dev-materials/core-extlibs` 复查。

[embeddings 1.4.0](../lib/bindings/embeddings/README.md) 可用 `-DXL_EMBEDDINGS_ONNX` 启用 `SentenceEncoder`，需 tokenizers 2.0.0 及配套的 ONNX Runtime。原有静态词表默认不引入推理依赖。[19 个 Windows x64 入口](../dev/release-materials/provenance/core-data-embeddings-minilm-win-x64-20261228.json)通过静态检查、JIT、AOT 和重复归档比对。使用固定版本 all-MiniLM-L6-v2 分别在 JIT 和 AOT 对照 Python ONNX Runtime、tokenizers 和 NumPy。每种方式核对 31 条 384 维向量共 11,904 个分量，包括掩码均值、首词元、最大值、批量填充、32 和 256 词元截断、原始和归一化结果。另验与 vectordb 的语义检索、端口不匹配和关闭后调用。用 `python -B tools/check_embeddings_extlib.py --work C:/xlang-dev-materials/core-extlibs --transformer --fetch --verify-rebuild` 复测。

[dataframe 1.3.0 的 10 个 Linux x64 入口](../dev/release-materials/provenance/core-data-dataframe-linux-x64-20261228.json)在无网络的虚拟机内运行通过，包括排序、分页、连接和 SQLite 生成的对照结果。运行 `python -B tools/check_core_linux_aot.py dataframe --work C:/xlang-dev-materials/core-extlibs` 复查。

[embeddings 1.3.0 的 11 个 Linux x64 入口](../dev/release-materials/provenance/core-data-embeddings-linux-x64-20261228.json)在无网络的虚拟机内运行通过，覆盖文本词表、二进制边界、池化和配套 vectordb 查询，未在 Linux 重跑外部预训练词表和内存对照。运行 `python -B tools/check_core_linux_aot.py embeddings --work C:/xlang-dev-materials/core-extlibs` 复查。

[dataframe 1.3.0](../lib/bindings/dataframe/README.md) 增加稳定的单列、多列排序和分页。按列指定文本或数值、升序或降序以及缺失值的位置。用 `python -B tools/check_dataframe_extlib.py --work C:/xlang-dev-materials/core-extlibs --verify-rebuild` 复查。

[13 个入口](../dev/release-materials/provenance/core-data-dataframe-sort-win-x64-20261228.json)通过 Windows x64 检查、JIT 和 AOT。每种执行方式均与 SQLite 逐行核对 3,778 行，其中 490 行覆盖排序和分页。另验 2,053 行等值键的原始次序、空表、无效数值、负边界和大偏移量。两次归档一致。

[embeddings 1.3.0](../lib/bindings/embeddings/README.md) 可按条、按词或完整载入 word2vec 二进制词表。支持无分隔和 LF、CRLF 分隔的记录。运行 `python -B tools/check_embeddings_extlib.py --work C:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查。

[17 个入口](../dev/release-materials/provenance/core-data-embeddings-binary-win-x64-20261228.json)通过 Windows x64 检查、JIT 和 AOT。用 Python struct 独立解码 Gensim 4.3.3 二进制样本，逐项核对 2,747 个词的 27,470 个 float32 分量及加权池化。另测 UTF-8、浮点数跨块、非正规数、损坏数据、缺词和关闭。原有两份文本词表和 10 万行内存测试仍通过。两次归档一致，可选 Transformer 句向量推理见 1.4.0。

[vectordb 1.3.0 的 10 个入口](../dev/release-materials/provenance/core-data-vectordb-linux-x64-20261228.json)在 Windows 主机交叉编译为 Linux x64 ELF，在不联网的 Tiny Core 虚拟机内逐一运行。覆盖旧用例、范例、标签索引、快照、异常和独立的四种度量对照。核对返回码及输出字节。复查命令为 `python -B tools/check_core_linux_aot.py vectordb --work C:/xlang-dev-materials/core-extlibs`。需要配套的 Linux x64 Clang 工具链、CorePure64-16.2.iso、QEMU 和 7-Zip，可用 `--vm` 和 `--seven` 指定路径。此项为 Linux AOT 证据，Windows 统计单列。Linux 本机 JIT 未测。

[vectordb 1.3.0](../lib/bindings/vectordb/README.md) 增加可选标签索引。写入、修改标签和删除时同步维护，筛选、批量检索和分页从最小的匹配组开始。快照仍兼容旧格式，重新打开后按需建索引。用 `python -B tools/check_vectordb_extlib.py --work C:/xlang-dev-materials/core-extlibs --verify-rebuild` 复查。

[12 个入口](../dev/release-materials/provenance/core-data-vectordb-tags-win-x64-20261228.json)通过 Windows x64 检查、JIT 和 AOT。针对 4,097 条记录、101 个标签值，在同一 AOT 进程内执行 96 次筛选，扫描耗时 14,144 ms，建索引 88 ms，索引查询 305 ms。两条路径各 480 个命中均与 Python 相符。单次测量只代表本环境。另按四种度量分别写入、保存、加载和查询 25,000 条 16 维记录，逐条核对快照、480 个命中及分值和 184 个分页 ID。两次归档一致。

2026-12-27 复查了 dataframe、embeddings 和 vectordb 的错误用例。xlang 中单独写 `catch ValueError` 会把 ValueError 当作接收任意异常的变量名，可能掩盖失败断言。三个包的 65 处测试已使用带变量的类型捕获。运行 `python -B tools/check_core_extlibs.py --work D:/xlang-dev-materials/core-extlibs` 可检查该模式并分别解包复测。[28 个入口](../dev/release-materials/provenance/core-data-typed-errors-win-x64-20261227.json)通过静态检查、JIT 和 AOT，三份归档分别重复构建一致。本次只更新测试和验证工具。下表的单包报告保留原始包和专项测试记录，最新测试文件哈希以本次报告为准。

在仓库根目录运行 `python -B tools/check_core_extlibs.py`，脚本将子进程的包路径指向 `lib/bindings`，使用根运行目录的编译器。验证期间不替换已安装包。可加 `--suite vectors` 或 `--suite dataframe` 单独验证。

| 包 | Windows x64，xlang 0.8.0 | 后续工作 |
| --- | --- | --- |
| [vectordb 1.2.0](../lib/bindings/vectordb/README.md) | [11 个入口](../dev/release-materials/provenance/core-data-vectordb-win-x64-20261227.json)通过检查、JIT 及 AOT。覆盖标签、批量更新与检索、阈值、分页、旧版 JSON 和逐行快照。按四种度量分别写入和重载 4097 条 16 维记录。两种执行方式均与 Python 独立核对所有快照记录、480 个命中及分值、184 个分页 ID | 历史版本。标签索引见 1.3.0，仍需优化快照读写 |
| [embeddings 1.2.0](../lib/bindings/embeddings/README.md) | [14 个入口](../dev/release-materials/provenance/core-data-embeddings-win-x64-20261227.json)通过检查、JIT 及 AOT。逐项核对 fastText 和 GloVe 样本的 1838 个向量，两种执行方式各对照 8 个查询的 64 个近邻与得分。另测空行、UTF-8、跨缓冲区长行、异常关闭和权重精度 | 历史版本。二进制词表见 1.3.0，仍需神经网络后端 |
| [dataframe 1.2.0](../lib/bindings/dataframe/README.md) | [11 个入口](../dev/release-materials/provenance/core-data-dataframe-win-x64-20261227.json)通过检查、JIT 及 AOT。支持可空文本、五种填补策略和七种连接，两种执行方式各与 SQLite 逐行核对 3288 行，涵盖单键、复合键、重复键、空值和空字符串。两次独立构建的源码归档相同 | 历史版本。排序见 1.3.0，仍需类型化数值列和大表性能测试 |

运行 `python -B tools/check_vectordb_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查解包后的 vectordb。单独 AOT 进程按四种度量各处理 25000 条 16 维向量。四轮批量写入、保存、重载、分页与检索合计约 339 秒，峰值工作集约 65.0 MiB。该数据来自本机并行负载下的一次实测。两次独立构建的归档相同。

运行 `python -B tools/check_dataframe_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild` 可复查解包后的 dataframe，包括 README 示例与 SQLite 对照。该版本延续首批候选的包名，未重复计数。

运行 `python -B tools/check_embeddings_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild` 可复查解包后的 embeddings。分别用独立 AOT 进程校验 10 万行 16 维词表，保留 3 个词时峰值工作集约 6.4 MiB，完整加载约 92.7 MiB。两种方式均解析整个文件，此处只比较内存。两次独立构建的源码归档相同。
