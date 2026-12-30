# 十五个扩展库的 API 补齐与验收

基线是两轮已交付包使用的 SDK。Windows 与 Linux 使用不同上游版本时，
分别记录平台可用的功能和证据。需要使用原有 C 接口无法覆盖的公开功能时，
优先复用上游的生成绑定、内联接口或原始实现，再考虑精确的 C ABI 适配。

每个包按上游声明或功能组列出映射，覆盖函数、参数、返回值、常量、记录字段、
回调以及资源的拥有和借用关系。逐项记录平台和验收状态。包的原生符号可见
和 xlang 可调用是两项证据。硬件、外部服务和 GUI 的验收需用相应的实际夹具。

## 2026-12-31 阶段收尾

[核验清单](../dev/release-materials/provenance/extlib-validation-closeout-20261231.json)记录了三组有重叠的结果，统计时应分别查看。

- [第 41 批本地候选包](../dev/release-materials/provenance/extlib-api-parity-candidates-20261230-41.json)包含 15 个库。Windows 有 1,195 项、Linux 有 1,193 项通过静态检查、JIT 和独立 AOT。两端各有 412 个范例。两次组装的同平台 ZIP、文件索引和验收清单一致。
- [Windows 第 203 轮合并目录](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-203.json)使用更新的单端版本。530 个范例完成两轮静态检查，334 个离线范例通过 JIT 和独立 AOT。12 月 30 日运行的跨库脚本误改了目录名中的年份。12 月 31 日修正路径后，预检、票据检索、发运卡和拣货单均通过。原失败日志和补测摘要已保留。
- 以下单库版本各自通过 Windows x64 验证。表中主程序数包含范例。它们尚未纳入第 203 轮合并目录。没有替换安装目录或对外发布。

| 单库验收记录 | 主程序 | 范例 | 运行示例 |
| --- | ---: | ---: | --- |
| [MySQL 2.41.0](../dev/release-materials/provenance/extlib-api-parity-windows-client-plugins-20261230.json) | 141 | 43 | [套接字驱动检查](../lib/bindings/mysql/examples/socket_driver.xl)，检查客户端插件的名称和版本 |
| [MySQL 2.42.0](../dev/release-materials/provenance/extlib-api-parity-windows-static-plugins-20261230.json) | 143 | 44 | [发货终端自检](../lib/bindings/mysql/examples/terminal_plugins.xl)，用内置传输验证客户端插件注册 |
| [GLAD 2.20.0](../dev/release-materials/provenance/extlib-api-parity-windows-shader-stages-20261230.json) | 63 | 23 | [周转箱计数](../lib/bindings/glad/examples/tote_totals.xl)，用计算着色器合计四个箱子的零件数 |
| [LevelDB 2.33.0](../dev/release-materials/provenance/extlib-api-parity-windows-database-slices-20261230.json) | 74 | 33 | [月台调度](../lib/bindings/kv_native/examples/decode_manifest.xl)，用切片读取二进制键 |
| [RocksDB 2.44.0](../dev/release-materials/provenance/extlib-api-parity-windows-database-columns-20261230.json) | 150 | 44 | [打印到货标签](../lib/bindings/kv_native/examples/inbound_labels.xl)，按运单号存取具名宽列 |
| [ImGui 2.44.0](../dev/release-materials/provenance/extlib-api-parity-windows-sort-directions-20261230.json) | 195 | 49 | [配货优先级](../lib/bindings/imgui/examples/backlog_order.xl)，限制表头排序方向并核对显示结果 |
| [Sciter 2.45.2](../dev/release-materials/provenance/extlib-api-parity-windows-gtk-preview-close-20261230.json) | 133 | 45 | [补货看板](../lib/bindings/sciter/examples/reorder_tile.xl)，检查普通窗口和 GTK 入口不可用时的行为 |
| [YAML 2.75.0](../dev/release-materials/provenance/extlib-api-parity-windows-value-comments-20261230.json) | 232 | 76 | [装箱规则](../lib/bindings/yaml/examples/packing_rules.xl)，为映射值添加多行注释，复读每箱限额并计算箱数 |

### Linux x64 补充核验

FreeType 2.28.0 的 74 个主程序、YAML 2.74.0 的 228 个主程序和独立 WebView 2.17.0 的 33 个主程序均通过三种检查，虚拟机分别返回 0。WebView 的 `test/two_owners.xl` 只在 Windows 核验。上述结果尚未重新组包。

以下两项虽通过主程序测试，专项进程却返回失败，不能标成整包通过。

- Sciter 2.45.2 的 133 个主程序通过。严格诊断下的 GTK 宿主、事件循环和控件测试通过，但 `examples/reorder_tile.xl` 仍触发 `gtk_window_get_size` 的窗口类型断言。日志在 `sc251a.tar` 的 `reorder_tile.log`。
- Jieba 2.21.0 的 59 个主程序通过。原生测试 `dictionary_native.cpp` 第 156 行的零长度输入断言失败。日志在 `jb221a.tar` 的 `dictionary.log`。

收尾时 MongoDB、MySQL 和 GLAD 的 Linux 验证仍在运行。ImGui、两版 RocksDB 和 LevelDB 已在原队列中。YAML 2.75.0 已生成 Linux 测试输入，尚未入队。这些结果不计入上面的双端统计。真实硬件、完整外部服务和图形后端的专项验收仍需分别核对。

## 2026-12-30 进度

### Windows x64 MongoDB OIDC 回调

[MongoDB 2.76.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-oidc-hooks-20261230.json)覆盖 268 个主程序，其中 78 个是范例。[发货台](../lib/bindings/mongodb/examples/dispatch_identity.xl)检查配置，确认只创建客户端时不会索取凭据。驱动只保留原生对象地址，xlang 提供方随指定操作退出而解除借用。

6 个专项程序和独立的合成请求测试均通过静态检查、JIT 和独立 AOT。原生测试在两档优化下各验证 14 组请求，涵盖超时、拒绝、重入、跨线程保护和副本生命周期。SDK 的 1,121 个名称中有 909 个直接声明或原生导入、85 个内联调用、127 个待核项。真实身份服务、刷新与缓存失效尚未验收。Linux 另验。

[第 203 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-203.json)完成两轮静态检查，共 530 个范例。15 个库的 334 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,589 项，含 522 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 202 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 块序列注释

[YAML 2.74.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-sequence-comments-20261230.json)包含 228 个主程序，其中 75 个是范例，另有 5 项绑定、常量和原生检查。[拣货单](../lib/bindings/yaml/examples/picking_steps.xl)给货位添加区域和包装说明，复核程序可直接读取货位编号。静态构建使用锁定源码生成的流式发射器副本，修复注释使后续值与短横线分行的问题。原始 SDK 保持不变。

首次全套验证只登记了范例的最后一行，漏掉完整清单。补齐预期输出后重新验证。8 个专项程序均通过静态检查、JIT 和独立 AOT，覆盖多行注释、回调分块、别名、嵌套、非法输入后的重试和输出中止。首项上方的注释需要按所在层级读取序列节点或标量令牌。流式样式和 JSON 仍不接受手动添加注释。Linux 待验。

[第 202 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-202.json)完成两轮静态检查，共 529 个范例。15 个库的 333 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,585 项，含 521 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 201 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 ImGui 装车看板的列布局

[ImGui 2.43.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-column-layout-20261230.json)覆盖 189 个主程序，其中 48 个是范例。[装车看板](../lib/bindings/imgui/examples/dispatch_columns.xl)将 3 份订单的 20 箱货物从分拣视图切换到装车视图，订单列保持不动。

6 个专项程序在独立桌面通过静态检查、JIT 和独立 AOT。两次表头拖动核对了原始列号和锁定行为。5 次帧缓冲取样确认列显隐到下一帧生效。布局和单元格回调异常均未提交部分修改。另核对了 744 个导出入口，原生回归在 O1、O2 下通过。其他驱动和 Linux 运行待验。

[第 201 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-201.json)完成两轮静态检查，共 528 个范例。15 个库的 332 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,581 项，含 520 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 200 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 按位置读取 BSON

[MongoDB 2.75.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-field-index-20261230.json)覆盖 264 个主程序，其中 77 个是范例。[装箱复核](../lib/bindings/mongodb/examples/reconcile_scans.xl)按原始顺序读取重复键，计入一次冲销后还差 3 件。索引使用独立的 BSON 副本，原文档关闭后仍能使用。

6 个专项程序均通过静态检查、JIT 和独立 AOT。原生测试在两档优化下各核对 2,560 个字段，覆盖重复键、嵌入零字节的值、负时间、超出 32 位秒数的日期、损坏输入和分配失败。SDK 的 1,121 个名称中有 891 个直接声明或原生导入、85 个内联调用、145 个待核项。Linux 另验。

[第 200 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-200.json)完成两轮静态检查，共 527 个范例。15 个库的 331 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,575 项，含 519 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 199 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 相对指针与位置快照

[YAML 2.73.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-relative-pointers-20261230.json)包含 224 个主程序，其中 74 个是范例，另有 5 项绑定、常量和原生检查。[交班空档](../lib/bindings/yaml/examples/shift_gap.xl)从班次表中找出 15 分钟的空档。相对指针可以按数组下标向前或向后移动，`relativeLocation` 可以单独取回键名或下标，原有节点查找仍只返回节点。

8 个专项程序均通过静态检查、JIT 和独立 AOT。测试覆盖重复内容、空键、内嵌零字节、越界及溢出保护、编辑后失效和关闭后的快照。两档优化均验证键名复制失败时的输出与重试。未改变上游的 `find` 语义，Linux 待验。

[第 199 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-199.json)完成两轮静态检查，共 526 个范例。15 个库的 330 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,571 项，含 518 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 198 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 批量 ObjectId 查找

[MongoDB 2.74.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-object-id-list-20261230.json)覆盖 260 个主程序，其中 76 个是范例。[标签续打](../lib/bindings/mongodb/examples/resume_labels.xl)在排序清单中定位第一条待打印记录。同一批货物的多个标签可以共用编号。无序清单支持精确查找，拒绝按顺序定位。

6 个专项程序均通过静态检查、JIT 和独立 AOT。原生测试在两档优化下分别比较 257 个编号和 256 个搜索前缀，覆盖空清单、重复编号、关闭后的副本、非法字符和分配失败。SDK 的 1,121 个名称中有 891 个直接声明或原生导入、72 个内联调用、158 个待核项。Linux 另验。

[第 198 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-198.json)完成两轮静态检查，共 525 个范例。15 个库的 329 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,567 项，含 517 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 197 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 LevelDB 缓存键值切片

[LevelDB 2.32.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-cache-slices-20261230.json)覆盖 72 个主程序，含 32 个范例。另测了 C++ 文件提供器、后台加载器和 8 项原生用例。[拣货位置查询](../lib/bindings/kv_native/examples/bin_lookup.xl)直接用一条扫描记录中的两个字段作为缓存键和值。范例删除缓存项后，用先前借出的句柄读取位置，并与数据库里的记录核对。

专项覆盖空切片、内嵌零字节、清空源数据、替换旧条目、回调重入和借用过期。原生用例验证无效范围不会占用缓存，最后一个句柄释放时只调用一次删除回调。上游缓存内部分配失败及 Linux 行为仍需验证。

[第 197 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-197.json)完成两轮静态检查，共 524 个范例。15 个库的 328 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,563 项，含 516 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 196 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 二进制字段

[MongoDB 2.73.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-binary-numbers-20261230.json)覆盖 256 个主程序，其中 75 个是范例。[冷链记录](../lib/bindings/mongodb/examples/sensor_packet.xl)在关闭文档后，从二进制字段中读出通道号、报文序号和温度。每次按指定偏移读取，偏移错误后可以更正再试。

6 个专项程序均通过静态检查、JIT 和独立 AOT。两档优化分别在两种字节序下遍历全部 16 位无符号值，另按位核对整数和浮点数边界。SDK 的 1,121 个名称中有 891 个直接声明或原生导入、66 个内联调用、164 个待核项。两种载荷字节序均在小端主机测试。Linux 和大端主机另验。

[第 196 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-196.json)完成两轮静态检查，共 523 个范例。15 个库的 327 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,561 项，含 515 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 195 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 ImGui 表格状态与背景色

[ImGui 2.42.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-table-colors-20261230.json)覆盖 183 个主程序，其中 47 个是范例。[收货核对](../lib/bindings/imgui/examples/receiving_grid.xl)先计算到货差额，再给数量不足的行和单元格分别着色。滚动表格不会漏算屏幕外的数据。

6 个专项程序在独立桌面通过静态检查、JIT 和独立 AOT。验证了十万行表格中的指定行、表头点击后的悬停与排序状态、跨上下文和异常恢复。4 个像素采样点核对了行底色、行叠加层和单元格颜色。另核对了 744 个导出入口，原生回归在 O1、O2 下通过。其他驱动和 Linux 运行待验。

[第 195 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-195.json)完成两轮静态检查，共 522 个范例。15 个库的 326 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,557 项，含 514 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 194 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 别名行尾注释

[YAML 2.72.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-alias-scanner-20261230.json)包含 220 个主程序，其中 73 个是范例，另有 5 项绑定、常量和原生检查。[站点通知](../lib/bindings/yaml/examples/route_exceptions.xl)从共用取件时间的两个站点中选出需要打电话确认的一站。启用注释解析后，别名可单独保留行尾说明，写出再读回也能取到。

8 个专项程序均通过静态检查、JIT 和独立 AOT。对锁定的 0.9.6 扫描器生成构建副本，归档与解压文件保持原样。O1、O2 两种优化级别下分别注入普通别名与逗号后注释的句柄分配失败，确认流返回错误、停止读取，新解析器可正常读回。Linux 运行待验。

[第 194 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-194.json)完成两轮静态检查，共 521 个范例。15 个库的 325 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,551 项，含 513 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 193 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 归档文件和轮转

[MySQL 2.40.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-binlog-archive-20261230.json)覆盖 137 个主程序，含 42 个范例。[归档检查器](../lib/bindings/mysql/examples/archive_commits.xl)每次读取一条事件，通过全文件校验后才输出 XID 数和最后一个 XID 的结束偏移。文件名与 64 位轮转位置作为独立数据返回。

7 个定向程序核对文件与内存读取结果、单条长度限制、校验失败后的偏移和资源释放。MariaDB 的工具对两个损坏样本均输出错误但退出码为零，验收同时检查诊断内容。另用临时实例关闭后留下的日志比对事务数与文件偏移。本次不计入 Connector/C 原生文件读取模式，Linux 另验。

[第 193 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261230-193.json)完成两轮静态检查，共 520 个范例。15 个库的 324 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,548 项，含 512 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 192 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 LevelDB 表文件字段切片

[LevelDB 2.31.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-table-slices-20261229.json)覆盖 70 个主程序，含 31 个范例。另测了 C++ 文件提供器、后台加载器和 8 项原生用例。[货架索引](../lib/bindings/kv_native/examples/shelf_index.xl)将每条记录的包裹号和货架号作为两个切片写入表文件。查找时会核实键是否完全匹配，避免读出下一件包裹的位置。

内存和磁盘测试覆盖空字段、嵌入零字节、重复和逆序键、清空源数据、表关闭后继续迭代及关闭后误用。原生检查确认无效范围不会写入数据或改变迭代器的当前位置。尚未注入 Add 过程中的分配故障。Linux 单独验收。

[第 192 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-192.json)完成两轮静态检查，共 519 个范例。15 个库的 323 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,544 项，含 511 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 191 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 GLAD 纹理局部读取

[GLAD 2.19.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-texture-regions-20261229.json)覆盖 59 个主程序，含 22 个范例。[货位检查](../lib/bindings/glad/examples/inspect_slot.xl)从 48 字节的状态图里读回 4 字节，确认 C1 已装箱。

独立桌面的同一上下文先通过直接入口读取，再用临时读取帧缓冲读取。两次都取到了预期的 8 个字节。读写帧缓冲、来源和打包参数在操作后保持原值。两套头文件分别用两个优化级别检查越界、申请失败和驱动错误。另核对 2,975 条命令和 5,636 个常量，尚未在硬件上逐一调用所有扩展。Linux 运行待验。

[第 191 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-191.json)完成两轮静态检查，共 518 个范例。15 个库的 322 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,542 项，含 510 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 190 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 游标指定服务器

[MongoDB 2.72.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-cursor-targets-20261229.json)覆盖 252 个主程序，含 74 个范例。[拣货查询计划](../lib/bindings/mongodb/examples/pick_routes.xl)演示如何复制查询，为两个服务器设置每批 12 项和 6 项。该范例不连接服务器。临时副本集另测原查询读取第一行后，指定服务器的副本从头开始读取，原位置保持不变。

旧包把查询选项中的服务器编号 4294967297 截成 1。新版拒绝溢出的编号，允许过滤条件中的同名字段保存完整数值。两档优化下各做了 32 轮克隆失败与引用计数检查。旧接口 `hint` 与 `setHint` 复用当前的服务器编号读写方法，未把旧名称计作新的导入。Linux 运行待验。

[第 190 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-190.json)完成两轮静态检查，共 517 个范例。15 个库的 322 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,538 项，含 509 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 189 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 分组内存用量

[YAML 2.71.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-allocator-usage-20261229.json)包含 217 个主程序，其中 72 个是范例。另有 4 项绑定、常量和原生检查。[批次内存预算](../lib/bindings/yaml/examples/batch_budget.xl)回收暂存区后，两张已接受的标签保留 6 个有效字节。用量快照同时给出存活块数和底层占用量。已经关闭但仍持有数据块的分组也计入总量。

7 个专项程序均通过静态检查、JIT 和独立 AOT。3 种内存后端在两个优化级别下各完成 32 轮分组复用，覆盖零长度块、分配失败、关闭后释放与重置。用量统计不含部分分配器开销，不能用于计算进程驻留内存。Linux 运行待验。

[第 189 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-189.json)完成两轮静态检查，共 516 个范例。15 个库的 321 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,535 项，含 508 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 188 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 RocksDB 事务宽列

[RocksDB 2.43.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-wide-rows-20261229.json)包含 146 个主程序，其中 43 个是范例。9 组原生检查另计。[包裹出库](../lib/bindings/kv_native/examples/parcel_record.xl)从事务中读取路线和重量，更新状态后仍支持普通读者通过空列名取得状态。

读操作使用事务迭代器核对完整键并复制每一列。由于 Windows 运行库缺少 `Cleanable` 的构造与析构符号，验收不计作直接调用 `GetEntity`。首次 JIT 发现输出声明不符合运行时的字节视图约定，修正后 6 个专项程序都通过静态检查、JIT 和独立 AOT。两个优化级别均检查了分配失败、内容复制和释放。两端源码的读取选项布局均已核对，Linux 运行仍需单独验证。

[第 188 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-188.json)完成两轮静态检查，共 515 个范例。15 个库的 320 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,532 项，含 507 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 187 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 客户端和连接池配置

[MongoDB 2.71.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-tls-clients-20261229.json)覆盖 249 个主程序，含 73 个范例。[发运配置](../lib/bindings/mongodb/examples/secure_dispatch.xl)用同一份 URI 配置独立客户端和最多四个连接，借用等待时间为 750 毫秒。

原生适配器导入了客户端和连接池的 TLS 配置接口。直接声明或适配器导入共 891 个，另有 61 个内联调用和 169 个待核名称。验证程序在首次借出之前设置 TLS，关闭池后检查借出连接的配置，并验证选项冲突和分配失败。范例不访问数据库。连接配置不能证明已验证服务器身份，受信任证书链、吊销与 Linux 文件设置仍需专项验证。

[第 187 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-187.json)完成两轮静态检查，共 514 个范例。15 个库的 319 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,528 项，含 506 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 186 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 客户端 TLS 流

[MongoDB 2.70.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-tls-handshake-20261229.json)覆盖 246 个主程序，含 72 个范例。[发运网关](../lib/bindings/mongodb/examples/dispatch_gate.xl)连接本机测试网关，收到明文维护通知后保留 D-17 运单，不重试明文发送。

分步与阻塞握手都检查了超时和所有权。程序单独收集本机驱动诊断，再核对 JIT 和 AOT 的输出。直接声明或适配器导入增加到 889 个，另有 61 个内联调用和 171 个待核名称。Windows 没有安装测试根证书。本轮没有验证受信任连接的成功收发。Linux 单独验收。

[第 186 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-186.json)完成两轮静态检查，共 513 个范例。15 个库的 318 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,525 项，含 505 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 185 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 Jieba 分块输入的行号

[Jieba 2.21.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-source-rows-20261229.json)覆盖 59 个主程序，含 20 个范例。[导入回执](../lib/bindings/jieba/examples/intake_report.xl)识别第 3 行超过 24 字节，跳过跨块的剩余内容，保留第 1 和第 4 行的有效词条。

文件、内存和回调输入共用物理行号，空行和过滤的注释都占一行。重试回调不会多算。原生测试在两个优化级别下覆盖数据块丢失、3 个无限长读取分配失败点和 7 个限长读取分配失败点。接口工具逐个编译、核对并删除程序，共核对 188 个声明。Linux 结果另计。

[第 185 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-185.json)完成两轮静态检查，共 512 个范例。15 个库的 317 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,521 项，含 504 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 184 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 ImGui 长文本换行与测量

[ImGui 2.41.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-wrap-text-20261229.json)覆盖 177 个主程序，含 46 个范例。[装卸说明卡](../lib/bindings/imgui/examples/handling_note.xl)先测量三行说明的宽高，再选择卡片尺寸。

测试将控件矩形、换行测量值和原始 SDK 返回值逐项比对。空间为 420 时 SDK 曾报告 421 像素。换行不能代替严格裁剪。隔离桌面实际读取多行绿色文字及右侧空白，并验证嵌套换行、跨上下文抛错和标签后缀。Linux 单独验收。

[第 184 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-184.json)完成两轮静态检查，共 511 个范例。15 个库的 316 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,518 项，含 503 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 183 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 缓冲区缩容

[MongoDB 2.69.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bson-trim-20261229.json)覆盖 242 个主程序，含 71 个范例。[装车交班](../lib/bindings/mongodb/examples/close_manifest.xl)在保留发运快照后，将预留空间从 4096 字节缩至 64 字节，供下一个装卸口复用。

独立原生程序在两个优化级别各注入 32 次绑定层分配失败，检查指针、容量、文档与快照。另用 4 个 SDK 内存函数核对合法大小的读写与释放流程。仅测试程序调用这些函数，未计入适配器导入。Linux 单独验收。

[第 183 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-183.json)完成两轮静态检查，共 510 个范例。15 个库的 315 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,512 项，含 502 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 182 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 LevelDB 批次字段切片

[LevelDB 2.30.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-batch-views-20261229.json)覆盖 68 个主程序，含 30 个范例。另测了 C++ 文件提供器、后台加载器和 8 项原生用例。[扫码清单](../lib/bindings/kv_native/examples/scan_manifest.xl)直接截取包裹号和库位，整帧解析成功后才提交。范例在内存和磁盘上均已验证。

批次在写入时复制切片内容。验证覆盖同一帧的多个字段、嵌入零字节、空字段、清空源数据、回调内修改、关闭后访问和原生边界检查。尚未注入 LevelDB 追加记录途中分配失败的故障。Linux 单独验收。

[第 182 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-182.json)完成两轮静态检查，共 509 个范例。15 个库的 314 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,509 项，含 501 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 181 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 分组尾页回收

[YAML 2.70.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-mapped-groups-20261229.json)覆盖 214 个主程序，含 71 个范例，另有 4 项原生与绑定检查。静态检查、JIT 和独立 AOT 均通过。[封存线路标签](../lib/bindings/yaml/examples/seal_routes.xl)交接前归还空闲尾页，扫码完成后重置分组。

首次检查把上游宏 `fy_atomic_load` 误判为公开函数，未生成通过记录。修正分类后重新执行完整套件，并将 23 个分配器函数的核对移到编译各用例之前。

两个优化级别的原生探针各执行 32 轮，检查 Windows 页面从已提交转为已保留，活跃地址和相邻分组不变。Windows 的虚拟地址空间在重置或销毁前仍保留。Linux 的上游收缩路径单独验收。验证器在每个用例结束或失败时清理独立程序和文件输出。

[第 181 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-181.json)完成两轮静态检查，共 508 个范例。15 个库的 313 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,507 项，含 500 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 180 轮逐文件相同。3 个跨库程序另行验证。

本轮合并目录使用预先保存的验证脚本，5 个文件均与 `014725bf0` 一致。YAML 2.70.0 包的原生检查另按 `5488b998b` 复核。

### Windows x64 ImGui 重复控件与布局

[ImGui 2.40.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-item-layout-20261229.json)覆盖 171 个主程序，含 45 个范例。静态检查、JIT 和独立 AOT 均通过。[装箱工作台](../lib/bindings/imgui/examples/packing_rows.xl)为同名按钮设置独立的订单标识。回放一次按下和释放后，仅第二份订单计入 9 件。

隔离桌面另行验证 6 个程序。分组、整数与字符串键、临时宽度支持嵌套。抛错和切换上下文后恢复原窗口栈。三行共取 6 个像素样本，验证临时加宽只作用于中间一行。原生绘图和分配失败回归覆盖两个优化级别。其他图形驱动及 Linux 运行结果另计。

[第 180 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-180.json)完成两轮静态检查，共 507 个范例。15 个库的 312 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,504 项，含 499 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 179 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 签收单归档

[MongoDB 2.68.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bson-archive-20261229.json)覆盖 239 个主程序，含 70 个范例。静态检查、JIT 和独立 AOT 均通过。[签收对账](../lib/bindings/mongodb/examples/count_receipts.xl)先核对清单，再逐条处理，得到 16 件可入库和 2 件破损。

归档预检要求文件保持不变。记录边界在打开时检查，字段在读取时验证。Windows ASCII 路径导入驱动文件构造器，中文路径保留宽字符受限读取。884 个公开函数名有直接声明或原生导入证据，61 项有内联路径，176 项待核。Linux 描述符路径单独验收。

[第 179 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-179.json)完成两轮静态检查，共 506 个范例。15 个库的 311 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,498 项，含 498 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 178 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 行变更

[MySQL 2.39.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-binlog-rows-20261229.json)覆盖 133 个主程序，含 41 个范例。静态检查、JIT 和独立 AOT 均通过。[发货台账](../lib/bindings/mysql/examples/shipment_changes.xl)处理插入、更新和删除，4 次变更后库存净增 4 件。

首次完整复测发现未指定表名时过滤器未显式初始化。修复后使用临时 MariaDB 复测全部 8 个复制程序。两个 SDK 的复制头文件各有 10 个函数通过签名检查。行提取要求完整的列镜像、非空列元数据和受支持的字段类型。原生文件路径、半同步和 Linux 运行结果另计。

[第 178 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-178.json)完成两轮静态检查，共 505 个范例。15 个库的 310 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,494 项，含 497 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 177 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 复制事件流

[MySQL 2.38.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-binlog-stream-20261229.json)覆盖 129 个主程序，含 40 个范例。静态检查、JIT 和独立 AOT 均通过。[订单提交统计](../lib/bindings/mysql/examples/watch_commits.xl)读取服务端事件头并统计 XID，达到 4,096 个事件后主动停止。

临时 MariaDB 实例启用行模式和 CRC32。专项检查覆盖未关闭的语句、未读结果、事务、错误日志名、正常结束和提前关闭。两个版本的 SDK 均核对了 9 个复制导出函数的签名。原生文件模式、行提取和 Linux 运行结果单独核算。

[第 177 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-177.json)完成两轮静态检查，共 504 个范例。15 个库的 310 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,490 项，含 496 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 176 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 GLAD 纹理绘制

[GLAD 2.18.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-texture-passes-20261229.json)覆盖 55 个主程序，含 21 个范例。静态检查、JIT 和独立 AOT 均通过。[通道预览](../lib/bindings/glad/examples/aisle_preview.xl)将三个通道的状态绘制到已有的 RGBA8 纹理，回读后确认两个开放、一个保留，原窗口内容保持不变。

独立桌面测试覆盖不同的读写帧缓冲、嵌套绘制、切换上下文和回调抛错。模拟驱动在核心和兼容头文件下分别通过 O1、O2 测试，包含分配失败、绑定失败、附件不完整和恢复失败。接口清单验证了 2,975 条命令的类型和调用方式。具体硬件扩展行为和 Linux 运行结果另计。

[第 176 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-176.json)完成两轮静态检查，共 503 个范例。15 个库的 310 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,486 项，含 495 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 175 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 ImGui 临时样式

[ImGui 2.39.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-style-scopes-20261229.json)覆盖 165 个主程序，含 44 个范例。静态检查、JIT 和独立 AOT 均通过。[冷库温度提示](../lib/bindings/imgui/examples/cold_storage.xl)给 2 个异常货位加上警示色，其余 3 个使用原来的文字颜色。

逐项验证 39 个样式变量、60 个颜色槽和 12 个二维变量的单轴设置。作用域测试检查回调抛错、切换上下文和遗漏结束窗口后的恢复。桌面测试读取三个按钮的中心像素，得到绿色、红色、绿色。其他图形驱动和 Linux 运行情况单独核算。

[第 175 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-175.json)完成两轮静态检查，共 502 个范例。15 个库的 310 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,482 项，含 494 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 174 轮逐文件相同。3 个跨库程序另行验证。

## 2026-12-29 进度

### Windows x64 MongoDB 自定义连接流

[MongoDB 2.67.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-stream-initiator-20261229.json)覆盖 235 个主程序，含 69 个范例。静态检查、JIT 和独立 AOT 均通过。[预留装车通道](../lib/bindings/mongodb/examples/shipment_channel.xl)在没有可用通道时将一张货单留在队列中。

临时副本集验证了套接字流交接、连接复用、重复移交拒绝和异常后恢复默认建连。两个优化级别的原生测试检查回调中断、驱动错误、引用计数和 TLS 拒绝。公开函数名中 883 项有直接或原生调用证据，61 项有内联路径，177 项仍待核对。该工厂不支持池、会话或 TLS 连接。

[第 174 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-174.json)完成两轮静态检查，共 501 个范例。15 个库的 309 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,476 项，含 493 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 173 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 Sciter 控件挂载检查

[Sciter 2.45.1 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-gtk-document-host-20261229.json)覆盖 133 个主程序，含 45 个范例。静态检查、JIT 和独立 AOT 均通过。[补货看板](../lib/bindings/sciter/examples/reorder_tile.xl)在 Windows 使用经典窗口，计算出 A17 应补 3 箱。

2.45.0 在 Linux 的主套件通过，但额外启用 GTK 严格诊断时，控件测试和补货范例在尚未挂载控件的情况下加载文档，引发窗口类型断言。新版本在加载前检查宿主。Windows 验证了不可用路径，另有 5 个 Linux 目标文件通过交叉编译。GTK 运行结果单独核算。

[第 173 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-173.json)完成两轮静态检查，共 500 个范例。15 个库的 308 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,472 项，含 492 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 172 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 日志校验

[MySQL 2.37.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-binlog-integrity-20261229.json)覆盖 125 个主程序，含 39 个范例。静态检查、JIT 和独立 AOT 均通过。[订单审计](../lib/bindings/mysql/examples/audit_orders.xl)读取提交和停止事件，确认最后一笔提交后的文件偏移为 157。

读取器遇到 CRC32 校验失败时保持原位置。用 MariaDB 命令行工具独立核对了 3 个正常样本和 2 个改动样本。两个优化级别各检查全部 181 个前缀和 180 次单字节改动。Linux 运行和真实复制仍待验收。

[第 172 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-172.json)完成两轮静态检查，共 500 个范例。15 个库的 308 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,472 项，含 492 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 171 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 ImGui 水平滑块和角度控制

[ImGui 2.38.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-horizontal-sliders-20261229.json)覆盖 159 个主程序，含 43 个范例。静态检查、JIT 和独立 AOT 均通过。[检查灯调节](../lib/bindings/imgui/examples/light_panel.xl)提高绿色通道，总驱动值升至 495，超过设定的 480，原预设保持不变。

十种原生数值类型均验证单值和数组分量。角度控件以度数显示和限定区间，读写弧度。桌面测试读取滑块两端的实际像素。两个优化级别各验证 96 轮分配失败和恢复。Linux 运行仍待验收。

[第 171 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-171.json)完成两轮静态检查，共 499 个范例。15 个库的 307 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,469 项，含 491 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 170 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 子进程重置

[MongoDB 2.66.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-reset-after-fork-20261229.json)覆盖 231 个主程序，含 68 个范例。静态检查、JIT 和独立 AOT 均通过。[按订单批次打印标签](../lib/bindings/mongodb/examples/worker_snapshot.xl)使用保存的响应重建游标，汇总出 11 张标签。

两个优化级别的原生测试比对失效游标的错误域和错误码。临时实例验证了旧会话及派生操作失效，并检查事务回调和连接池不会触发重置。Windows 直接或原生调用增至 882 项，内联 61 项，待核 178 项。实际进程分叉仍待 Linux 运行。

[第 170 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-170.json)完成两轮静态检查，共 498 个范例。15 个库的 306 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,463 项，含 490 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 169 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 管道描述符的所有权

[MongoDB 2.65.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-owned-pipes-20261229.json)覆盖 227 个主程序，含 67 个范例。静态检查、JIT 和独立 AOT 均通过。[发货单汇总](../lib/bindings/mongodb/examples/scan_dispatches.xl)接管标准输入，统计待发货的两件包裹共 1,250 克，另有一件暂缓。

两个优化级别的原生测试检查了构造失败时的所有权、未读即关闭，以及同一文件的 SDK 读取结果。另测负数、小数、累计溢出和 64 位整数上限。Windows 未将调用方的文件描述符直接传入驱动 DLL，Linux 运行待验证。

[第 169 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261229-169.json)完成两轮静态检查，共 497 个范例。15 个库的 305 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,459 项，含 489 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 168 轮逐文件相同。3 个跨库程序另行验证。

## 2026-12-28 进度

### Sciter 2.43.1 两套引擎的编译检查

[编译记录](../dev/release-materials/provenance/extlib-api-parity-sciter-compiler-references-20261228.json)将两个 Windows 适配器分开编译。各有 275 个表项提供地址，经典引擎中 272 个、标准引擎中 273 个可在编译结果中找到对应引用。检查包括函数指针的空值判断。Linux 复核沿用上次探针结果，未计入 Windows 数字。[分表说明和复测方法](extlib-sciter-api.md)列出两个旧脚本接口、位图消息和 GTK 控件的边界。

### Windows x64 GLAD 缓冲区范围读写

[GLAD 2.17.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-mapped-bytes-20261228.json)覆盖 51 个主程序，含 20 个范例。静态检查、JIT 和独立 AOT 均通过。[通道指示灯](../lib/bindings/glad/examples/lane_buffer.xl)只写入中间通道的 4 字节颜色，再次绘制后读回绿、红、绿三个像素。

隔离桌面中的共享上下文验证已有映射、复制目标绑定和快照生命周期。模拟驱动另测 8 GiB 偏移、分配失败和解除映射失败。2,975 个命令经过类型夹具核对，未逐个在硬件上执行。Linux 新版仍待运行。

[第 168 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-168.json)完成两轮静态检查，共 496 个范例。15 个库的 304 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,456 项，含 488 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 167 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 本地文件处理

[MySQL 2.36.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-file-policy-20261228.json)覆盖 122 个主程序，含 38 个范例。静态检查、JIT 和独立 AOT 均通过。[入库检查](../lib/bindings/mysql/examples/intake_gate.xl)禁止普通 SQL 读取本地文件后，显式传入两条记录并核对 17 件货物。

同步和异步连接在等待应答时都会拒绝切换。两个优化级别的原生测试各运行 32 轮，逐一核对默认处理函数和客户端上下文。Windows 和 Linux 的主头文件各有 188 个函数具备代码引用及运行库导出。Linux 新版仍待运行。

[第 167 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-167.json)完成两轮静态检查，共 495 个范例。15 个库的 304 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,453 项，含 487 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 166 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 分段内存与分组回收

[YAML 2.69.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-segmented-groups-20261228.json)覆盖 211 个主程序，其中有 70 个范例。静态检查、JIT 和独立 AOT 均通过，另有 4 项绑定、常量和原生检查。[包裹分拣](../lib/bindings/yaml/examples/sort_parcels.xl)在发车后回收整批车运单，自提单和回执仍可读。

原生检查运行了 128 个相同批次，核对了 4 KiB 和 64 KiB 对齐地址、分组隔离、句柄分配失败及各轮保留字节数。分段模式使用上游 mremap 分配器的 FYMRAT_MALLOC 配置，单独关闭块后空间留到整组重置或归还标签。Linux 新版仍待运行。

[第 166 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-166.json)完成两轮静态检查，共 494 个范例。15 个库的 304 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,450 项，含 486 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 165 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 数据库目录访问

[MongoDB 2.64.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-catalog-visits-20261228.json)覆盖 224 个主程序，含 66 个范例。静态检查、JIT 和独立 AOT 均通过。[容量检查](../lib/bindings/mongodb/examples/catalog_budget.xl)在磁盘占用超过 64 MiB 时停止访问，不输出数据库名。

首次运行时，验收脚本只接受固定标题，误拒了带剩余字节数的输出。修正后用原候选包重跑全套用例，分别核对两种运行方式的完整输出和数值范围，并比较是否超出预算。复测记录有两处源码摘要指向后续工作区。用 2.64.0 冻结源码重新编译的两个原生程序均与实际运行程序逐字节相同，报告保留了这次核对的证据。

临时本机实例验证了提前停止、保留快照、回调异常后重试和关闭连接后的读取。原生程序在两个优化级别下对照客户端、连接池、枚举及数组接口。6 个旧名称仍列入待核事项，直接导入与内联证据数未变。Linux 运行仍待验证。

[第 165 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-165.json)完成两轮静态检查，共 493 个范例。15 个库的 303 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,447 项，含 485 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 164 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 ImGui 拖动数值与区间

[ImGui 2.37.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-drag-components-20261228.json)覆盖 153 个主程序，含 42 个范例。静态检查、JIT 和独立 AOT 均通过。[纸箱称重](../lib/bindings/imgui/examples/weight_window.xl)拖动区间下限到 480 克，按 480 至 530 克复核 5 箱，3 箱合格。

十种原生数值宽度和数组均以多帧输入验证。双端拖动检查端点联动和桌面像素。两个优化级别各交替执行 64 轮输入和拖动分配故障测试。生成接口的声明与导出数量未变。Linux 运行仍待验证。

[第 164 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-164.json)完成两轮静态检查，共 492 个范例。15 个库的 303 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,444 项，含 484 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 163 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 Sciter 无窗口纹理

[Sciter 2.45.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bitmap-textures-20261228.json)覆盖 133 个主程序，含 45 个范例。静态检查、JIT 和独立 AOT 均通过。[冷库警示带](../lib/bindings/sciter/examples/cold_display.xl)在高温时只读取 41 × 5 个警示像素。标准版引擎用同一台 WARP 设备反复创建视图，纠正上下翻转后，区域和整帧均与内存位图逐字节相同。

经典版窗口和标准版无窗口两项原生测试均通过。绑定导出 303 个函数，xlang 声明 302 个。经典版的无窗口创建探针在十组参数下均被拒绝。WARP 是软件设备，硬件驱动和 Linux 新版运行仍需验证。

[第 163 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-163.json)完成两轮静态检查，共 491 个范例。15 个库的 302 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,438 项，含 483 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 162 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 分块导入

[MySQL 2.35.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-local-stream-20261228.json)覆盖 119 个主程序，含 37 个范例。静态检查、JIT 和独立 AOT 均通过。[分批收货](../lib/bindings/mysql/examples/crate_feed.xl)按需提供数据，在临时表中核对 3 个货箱共 21 件。

临时 MariaDB 10.11.18 实例验证了嵌入零字节、跨块记录、回调异常与重试。两种优化级别均验证原生回调恢复及分配失败后的连接状态。输入中断时可能已有部分数据写入。两端 SDK 的 22 个桥接签名已核对，Linux 新版仍待运行。

[第 162 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-162.json)完成两轮静态检查，共 490 个范例。15 个库的 302 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,435 项，含 482 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 161 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 同层字段成组追加

[MongoDB 2.63.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-staged-fields-20261228.json)覆盖 221 个主程序，含 65 个范例。静态检查、JIT 和独立 AOT 均通过。[冷链复检](../lib/bindings/mongodb/examples/inspection_fields.xl)丢弃第一次不合格的检查记录，复检通过后写入温度和重试次数。

原生测试在两个优化级别交替写入短字段和 8 KiB 的数据，验证回调取消、异常后的字节保留和重复字段顺序。1,121 个 SDK 名称中，881 个有直接声明或原生导入，61 个有编译确认的内联路径，179 个待复核。Linux 新版仍待运行。

[第 161 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-161.json)完成两轮静态检查，共 489 个范例。15 个库的 302 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,432 项，含 481 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 160 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 标量完整匹配

[YAML 2.68.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-scan-exact-20261228.json)覆盖 208 个主程序，含 69 个范例。静态检查、JIT 和独立 AOT 均通过，另有 4 项绑定、常量和原生检查。[托盘称重](../lib/bindings/yaml/examples/pallet_weights.xl)验收两条共 100 公斤的记录，另有三条需要复核。

原生测试对照了文档及节点的格式扫描，验证后缀不匹配时保留已赋的值，以及后缀分配失败时不返回部分数据。完整匹配还会拒绝内嵌零字节和尾随空格。每个路径限一次赋值。Linux 新版仍待运行。

[第 160 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-160.json)完成两轮静态检查，共 488 个范例。15 个库的 301 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,429 项，含 480 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 159 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 动态列与 SQL 互操作

[MySQL 2.34.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-dynamic-sql-20261228.json)覆盖 116 个主程序，其中包含 36 个范例。静态检查、JIT 和独立 AOT 均通过。[补货卡](../lib/bindings/mysql/examples/restock_card.xl)使用预处理语句读取并更新 B17 的库存，补货 7 件后共 21 件。

在临时 MariaDB 10.11.18 中验证了含零字节的二进制内容、命名和编号两类键、异步绑定及关闭后的结果读取。另用禁用动态列的 Windows 测试构建验证 SQL NULL 和整数参数回退。Linux 3.4.9 的头文件和导出已核对，运行仍待验收。

[第 159 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-159.json)完成两轮静态检查，共 487 个范例。15 个库的 300 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,426 项，含 479 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 158 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 LevelDB 分段追加和写入错误

[LevelDB 2.29.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-append-views-20261228.json)覆盖 66 个主程序，其中包含 29 个范例。静态检查、JIT 和独立 AOT 均通过。[运单日志](../lib/bindings/kv_native/examples/shipment_journal.xl)从扫码缓冲区和补录单视图各截取四个字节。JIT 和独立程序均写入 `B017B018`。

自定义 C++ 写入器每次只接受一字节便返回错误。两次追加后内存文件内容为 `AC`，没有自动重试。刷新、同步和关闭时的不同错误以及错误消息内的零字节均在关闭后保留。另有 8 项原生测试和后台加载检查。未模拟物理介质故障，Linux 新版仍待运行。

[第 158 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-158.json)完成两轮静态检查，共 486 个范例。15 个库的 300 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,423 项，含 478 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 157 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 WebView 临时绑定的状态和重试

[WebView 2.17.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-scoped-status-20261228.json)覆盖 34 个常规程序和 4 个宿主程序，其中有 14 个范例。静态检查、JIT 和独立 AOT 均通过。[退货核对](../lib/bindings/webview/examples/return_count.xl)遇到重名时通过 `runWithStatus` 切换到备用函数，保留宿主发货量查询，核对 32 件中的 3 件退货。

原生测试覆盖了注册失败、运行与解绑同时失败和迟到的回调。4 个重点程序各额外运行两轮。首次并行运行时宿主窗口创建失败，原因未确认，本次记录只计入单独复测通过的完整结果。17 个公开 C 函数的映射保持不变。Linux 新版仍需运行。

[第 157 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-157.json)完成两轮静态检查，共 485 个范例。15 个库的 299 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,421 项，含 477 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 156 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 固定去重索引

[YAML 2.67.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-fixed-index-20261228.json)覆盖 205 个主程序，其中 68 个是范例。静态检查、JIT 和独立 AOT 均通过，另有 4 项绑定、常量和原生检查。[到货复核](../lib/bindings/yaml/examples/arrival_index.xl)为每辆车重置同一份索引，五次扫描得到四条有效记录和一条重复记录。

原生测试检查了 50 次重置后的可用字节数、25 次索引大小差异和分配失败时的数据保留。固定配置使用锁定的 0.9.6 内部构造函数，公开声明总数仍为 513。Linux 新版仍需运行。

[第 156 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-156.json)完成两轮静态检查，共 484 个范例。15 个库的 299 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,419 项，含 476 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 155 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 复制检查点

[MySQL 2.33.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-binlog-20261228.json)覆盖 113 个主程序，其中 35 个是范例。静态检查、JIT 和独立 AOT 均通过。[订单续读](../lib/bindings/mysql/examples/resume_orders.xl)从两次提交中提取最后的检查点，将五项设置经客户端回读，确认从第 58 字节续读。

两端客户端均核对 6 个复制接口的签名及导出，详见[接口核对](extlib-mysql-gaps.md)。原生文件打开探针在 Windows 异常退出。当前版本仅在内存解析明文 v4 事件公共头及 XID，未验证实际复制。Linux 运行仍待验收。

[第 155 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-155.json)完成两轮静态检查，共 483 个范例。15 个库的 298 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,416 项，含 475 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 154 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 Jieba 词典行长度

[Jieba 2.20.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-line-limit-20261228.json)覆盖 56 个主程序，其中 19 个是范例。静态检查、JIT 和独立 AOT 均通过。[供应商词条](../lib/bindings/jieba/examples/term_intake.xl)为每行设置 24 字节上限，接收头尾两行，跳过中间超长行的所有片段。

核对 161 个 C++ 接口约定、17 个常量和 187 个桥接导入。两种优化级别均验证 1 MiB 超长行的丢弃、7 处分配失败和下一个数据块分配失败。上限约束单行，调用方仍需控制块大小。Linux 新版仍待运行。

首次离线预检漏复制供应商词典，独立 AOT 程序无法初始化。检查工具现按范例实际引用复制词典和 IDF 数据。修复后单独运行了供应商范例，并重跑整轮。

[第 154 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-154.json)完成两轮静态检查，共 482 个范例。15 个库的 297 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,413 项，含 474 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 153 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 定长字符串

[MongoDB 2.62.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bounded-text-20261228.json)覆盖 218 个主程序，其中 64 个是范例。静态检查、JIT 和独立 AOT 均通过。[货架标签](../lib/bindings/mongodb/examples/shelf_code.xl)用格式化返回值检测截断，按完整内容和终止零的长度扩容。两种优化级别的原生测试比较了 0 至 24 字节的每种容量，并检查写入边界。

1,121 个 SDK 名称中，880 个有直接声明或原生导入，61 个有编译确认的内联路径，180 个待复核。格式化接口仅支持单个带类型的字段。Linux 新版仍待运行。

[第 153 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-153.json)完成两轮静态检查，共 481 个范例。15 个库的 296 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,410 项，含 473 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 152 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 GLAD uniform 块布局

[GLAD 2.16.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-uniform-blocks-20261228.json)覆盖 48 个主程序，其中 19 个是范例。静态检查、JIT 和独立 AOT 均通过。[工位状态灯](../lib/bindings/glad/examples/status_palette.xl)按驱动给出的块成员偏移和数组步幅上传调色板，回读两个工位的像素分别为绿色与红色。另测两种矩阵排列、重新绑定、预算边界与快照寿命。

类型夹具检查了 2,975 个命令、9,821 个参数位置和 5,636 个常量。真实驱动只执行了套件用到的调用。Linux 新版仍待运行。

[第 152 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-152.json)完成两轮静态检查，共 480 个范例。15 个库的 295 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,407 项，含 472 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 151 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 YAML 分组重置

[YAML 2.66.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-group-reset-20261228.json)覆盖 202 个主程序，其中 67 个是范例。静态检查、JIT 和独立 AOT 均通过。另有 4 项绑定、常量和原生检查。[撤销草稿](../lib/bindings/yaml/examples/batch_reset.xl)丢弃待审分组中的两个草稿，保留已确认标签 B03，再为 A18 创建新标签。

按锁定的 libfyaml 0.9.6 分配布局逐块释放。故障注入检查了重置不依赖新分配，分配器销毁后仍可关闭失效句柄。其他分组和已复制的快照保持有效。Linux 新版仍待运行。

[第 151 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-151.json)完成两轮静态检查，共 479 个范例。15 个库的 295 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,404 项，含 471 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 150 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 文件打开诊断

[MongoDB 2.61.1 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-reader-open-20261228.json)覆盖 215 个主程序，其中 63 个是范例。静态检查、JIT 和独立 AOT 均通过。[导入回退](../lib/bindings/mongodb/examples/import_fallback.xl)在 JSON 文件缺失时读取 BSON 备份，文件恢复后再读取新订单。打开失败与后续读取、解析失败分别处理。2.61.0 的断点续读在回归中失败。2.61.1 修复了非零起点的绝对位置，并覆盖跨构造方法续读和截断后的检查点。

1,121 个 SDK 名称中，873 个有直接声明或原生导入，61 个有编译确认的内联路径，187 个待复核。这些数字用于核查接口映射。两种优化级别各自通过原生读取器和所有权测试。Linux 新版仍待验证。

[第 150 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-150.json)完成两轮静态检查，共 478 个范例。15 个库的 294 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,401 项，含 470 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 149 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 LevelDB 读取错误与部分数据

[LevelDB 2.28.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-partial-reads-20261228.json)覆盖 64 个主程序，其中 28 个是范例。静态检查、JIT 和独立 AOT 均通过。[恢复扫描记录](../lib/bindings/kv_native/examples/recover_records.xl)从末页提取两条完整记录，跳过尾部 2 字节。该范例只涉及短读。另用 C++ 文件提供程序注入 I/O 错误，验证默认丢弃和 `keepPartial=true` 同时保留状态、有效前缀两种行为。

8 项原生测试、文件提供程序和后台加载检查分别通过。Windows 磁盘文件和内存文件对越过文件末尾的读取返回不同状态，按各自的提供程序结果核对。Linux 新版仍待运行。

[第 149 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-149.json)完成两轮静态检查，共 477 个范例。15 个库的 293 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,398 项，含 469 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 148 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 Sciter 宿主控件

[Sciter 2.44.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-gtk-widgets-20261228.json)覆盖 130 个主程序，其中 44 个是范例。静态检查、JIT 和独立 AOT 均通过。[补货卡片](../lib/bindings/sciter/examples/reorder_tile.xl)在 Windows 经典引擎独立窗口中重新计算整箱订货量。Windows 端也验证了平台不支持 GTK、错误尺寸和不兼容绘图参数的处理。

Linux x64 的 4 个 ELF 目标文件已交叉编译。GTK 控件嵌入、宿主销毁和事件循环等仍待 Linux 运行验收。

[第 148 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-148.json)完成两轮静态检查，共 476 个范例。15 个库的 292 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,396 项，含 468 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 147 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 稳定 API 配置

[MongoDB 2.60.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-api-profiles-20261228.json)覆盖 212 个主程序，其中 62 个是范例。静态检查、JIT 和独立 AOT 均通过。[夜间导入](../lib/bindings/mongodb/examples/api_profile.xl)演示继承默认值、显式关闭严格模式和清除弃用检查。配置关闭后，派生配置仍能独立使用。

组合测试检查了任务与默认配置的 81 种取值。两种优化级别的原生测试各检查 144 种组合。命令监控确认直连客户端保留显式的 `false`，连接池客户端清除弃用检查后省略对应字段。Linux 新版仍待验证。

[第 147 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-147.json)完成两轮静态检查，共 475 个范例。15 个库的 292 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,393 项，含 467 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 146 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 PDF 压缩调色板

[PDFio 2.21.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-palette-filters-20261228.json)覆盖 58 个主程序，其中 21 个是范例。静态检查、JIT 和独立 AOT 均通过。195 个上游函数中 146 个直接声明，49 个通过适配器调用。读取查找表的测试使用独立构造的 8 种预测设置，另测行长、截断、错误和恢复。[限制说明](../lib/bindings/pdf/README.md)列出支持的 TIFF 和 PNG 布局。Linux 新版仍待验证。

[充电站负载图](../lib/bindings/pdf/examples/load_band.xl)让 16 个读数和图例共用一个压缩颜色表。PDFium 的 32 个采样点逐通道匹配原值。Poppler 与原 RGB 的最大通道差为 8。把同一份颜色表改成内嵌字节串再用 Poppler 渲染，两张图整页像素完全一致。

[第 146 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-146.json)完成两轮静态检查，共 474 个范例。15 个库的 291 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,391 项，含 466 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 145 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MongoDB 驱动等待统计

[MongoDB 2.59.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-driver-waits-20261228.json)覆盖 210 个主程序，其中 61 个是范例。静态检查、JIT 和独立 AOT 均通过。[重试预算](../lib/bindings/mongodb/examples/retry_budget.xl)在本机让驱动等待下一次扫描，发现等待后推迟发货。两个优化级别分别验证了 32 次开关、计数上限和清零后继续观察。连接池借出的客户端无法设置独立观察器。统计只覆盖经驱动休眠钩子发起的等待，不代表命令总耗时。

[接口复核](extlib-mongodb-gaps.md)记录 869 个直接声明或原生导入、59 条内联调用路径和 193 个待核名称。Linux 新版和 OIDC 缓存共享钩子时的运行结果待验证。

[第 145 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-145.json)对 473 个范例执行两轮静态检查。15 个库的 290 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,388 项，含 465 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 144 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 MySQL 动态列

[MySQL 2.32.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-dynamic-columns-20261228.json)覆盖 110 个主程序，其中 34 个是范例。静态检查、JIT 和独立 AOT 均通过。另通过 62 次专项运行和独立的 TLS 拒绝测试。首次拒绝测试缺少探针文件，补齐并验明来源后在全新实例重跑，只有复测结果计入。未接触生产服务。

[包裹标签](../lib/bindings/mysql/examples/parcel_labels.xl)从二进制恢复货位和数量，补货至 23 件后计算需用 2 箱。Windows 3.4.11 导出和桥接导入中的 20 个动态列函数一致。两种优化级别分别通过 15 个桥接层分配失败位置和 32 轮正常生命周期。Linux 3.4.9 客户端没有这组导出，Windows 禁用动态列后的运行结果单列。Linux 新版及服务器 SQL 互操作仍待验证。[接口说明](extlib-mysql-gaps.md)记录零整数偏移、截断状态和排序规则限制。

[第 144 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-144.json)完成两轮静态检查，共 472 个范例。15 个库的 289 个离线范例均通过 JIT 和独立 AOT。各包主套件合计 1,385 项，含 464 个范例。另有 8 个 USB 范例使用模拟设备。其余 14 个包与第 143 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 BSON 投影和事务快照

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-projection-snapshots-20261228.json)覆盖 349 个主程序，其中 102 个是范例。两库均通过静态检查、JIT 和独立 AOT。Linux 新版仍待验收。

- MongoDB 2.58.0 通过 207 个程序。[出库标签](../lib/bindings/mongodb/examples/dispatch_label.xl)从嵌套订单中取出货位和装箱数量，按标签格式重组，保留数值类型。原生测试以两种优化级别核对了全部 BSON 值类型、99 层嵌套和提前释放。[接口复核](extlib-mongodb-gaps.md)记录 866 个直接声明或原生导入、59 条内联调用路径和 196 个待核名称。
- RocksDB 2.42.0 通过 142 个程序和 9 组原生测试。[交班盘点](../lib/bindings/kv_native/examples/shift_inventory.xl)记录开始盘点时的 18 件库存，更新快照后记录交班时的 23 件。乐观和悲观事务均验证了保存点恢复、延迟通知、迭代器失效和更新读取时旧快照的生命周期。

[第 143 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-143.json)对 471 个范例执行了两轮静态检查。15 个库的 288 个离线范例通过 JIT 和独立 AOT。各包主套件合计 1,381 项，含 463 个范例。另有 8 个 USB 范例使用模拟设备。其余 13 个包与第 142 轮逐文件相同。3 个跨库程序另行验证。

### Windows x64 别名注释和绘制标记

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-aliases-markers-20261228.json)覆盖 346 个主程序，其中 107 个是范例。两库主程序均通过静态检查、JIT 和独立 AOT。Linux 新版仍待验收。

- YAML 2.65.0 通过 199 个程序和 4 项附加检查。[线路提示](../lib/bindings/yaml/examples/route_notes.xl)给共用取件时间的两处别名分别添加提示。另测编辑后旧快照、复制和分配失败时的状态。libfyaml 0.9.6 会输出别名右侧的注释，重新解析时跳过这些注释。如需保留提示，请把注释写在映射键上。
- ImGui 2.36.0 桌面版通过 147 个程序。[装箱单绘制统计](../lib/bindings/imgui/examples/draw_timeline.xl)按绘制顺序统计标题和明细的索引数。[通道封闭检查](../lib/bindings/imgui/examples/zone_capture.xl)在隐藏的 OpenGL 窗口中按绘制标记回读像素。另行通过 CPU 版 115 个程序。两种构建的原生测试均以两个优化级别核对了未对齐数据、外部回调和 32 个中止位置。

[第 142 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-142.json)完成两轮静态检查，共 469 个范例。15 个库的 286 个离线范例通过 JIT 和独立 AOT。各包主套件合计 1,375 项，含 461 个范例。另有 8 个 USB 范例使用模拟设备。其余 13 个包与第 141 轮逐文件相同。

### Windows x64 读取交接和服务器诊断

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-handoff-diagnostics-20261228.json)覆盖 310 个主程序，其中 92 个是范例。两库主程序均通过静态检查、JIT 和独立 AOT，Linux 新版仍待验收。

- MongoDB 2.57.0 通过 204 个程序。[交班汇总](../lib/bindings/mongodb/examples/shift_handoff.xl)在两路读取回调之间切换，累计读入 32 个字节，合计 18 件货物。另测异常、重入、清理和提前结束。两个优化级别分别核对了 64 次切换及 19 个有检查的读取入口。[接口复核](extlib-mongodb-gaps.md)记录 857 个直接声明或原生导入、36 个内联调用路径、228 个待核名称。
- MySQL 2.31.0 通过 106 个程序，另测 62 次专项运行、两种原生模式和独立的 TLS 拒绝场景。[服务检查](../lib/bindings/mysql/examples/service_report.xl)默认仅读取状态。一次性本机实例分别验证同步、异步诊断及状态刷新获准和被拒后的连接恢复。未操作复制状态或二进制日志。[接口清单](extlib-mysql-gaps.md)区分主头文件中的 187 个已引用导出和其他头文件中的动态列等名称。

[第 141 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-141.json)完成两轮静态检查，共 466 个范例。15 个库的 284 个离线范例通过 JIT 和独立 AOT。各包主套件合计 1,368 项，含 458 个范例。另有 8 个 USB 范例使用模拟设备。其余 13 个包与第 140 轮逐文件相同。

### Windows x64 事务锁和自定义画布

[两库验收记录和 BSON 对照结果](../dev/release-materials/provenance/extlib-api-parity-windows-locks-canvas-20261228.json)涵盖 281 个主程序，其中 80 个是范例。主程序均通过静态检查、JIT 和独立 AOT，Linux 新版仍待验收。

- RocksDB 2.41.0 通过 139 项，另测 9 组原生用例。[月台占用诊断](../lib/bindings/kv_native/examples/dock_locks.xl)遇到锁冲突后核对持有者，改订 B03。另测同键多名读者、不同列族、空键、撤销读取、保存点回滚、限额和关闭后的副本。新增查询调用 C++ 的 `GetLockStatusData`，计数上限只约束返回给 xlang 的数据。公开 C 函数中有 1,044/1,049 个直接声明或导入。
- ImGui 2.35.0 桌面版通过 142 项，另测 CPU 版 112 项，不重复计入。两版均检查了 744 个导出函数。[安全间距预览](../lib/bindings/imgui/examples/bay_preview.xl)按间距选择直行或绕行。独立桌面上的 OpenGL 测试检查了凹形两翼、缺口、裁剪边界和折线共 5 个像素。两种优化构建各核对了 88 个轮廓变体。
- MongoDB 2.56.0 的包未改动。[19 个 BSON 读取入口](extlib-mongodb-gaps.md)各与已有的带检查调用对照，两个优化级别分别读取 630 份文档、5,670 个字段并比较 36 对 ObjectId。仅在已验证且类型匹配的数据上比较，单独记录，不增加导入数。

[第 140 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-140.json)两轮静态检查覆盖 464 个范例。15 个库的 283 个离线范例通过 JIT 和独立 AOT。逐包主套件共 1,362 项，含 456 个范例。另有 8 个使用模拟设备的 USB 范例。其余 13 个包与第 139 轮逐文件相同。

### Windows x64 字体图集和显式蒙版

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-textures-stencils-20261228.json)包含 192 个程序，其中 57 个是范例。全部通过静态检查、JIT 和独立 AOT，Linux 新版仍待验收。

- ImGui 2.34.0 桌面版通过 137 项。另测 CPU 版 109 项，不重复计入。两版都验证了 744 个导出函数。[装箱标签校样](../lib/bindings/imgui/examples/packing_proof.xl)关闭上下文后从保存的图集取样，8 个字符均有墨迹。GLFW 和 OpenGL3 在独立桌面绘制字体和外部图像，核对了两种纹理的编号和一个绿色像素。
- PDF 2.20.0 通过 55 项和 9 组原生检查，195 个上游函数都有生成代码调用点。[竖放标记](../lib/bindings/pdf/examples/parcel_seals.xl)的两张标签共用一块模板。Poppler 和 PDFium 分别核对 162 个位置，各有 52 格着色、110 格透明。同一渲染器内，两种执行方式生成的整页像素一致。两种优化构建还各核对了 22,610 组尺寸与极性组合，共 904,400 个像素。

[第 139 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-139.json)完成两轮静态检查，覆盖 461 个范例。15 个库的 281 个离线范例通过 JIT 和独立 AOT。逐包主套件共 1,354 项，含 453 个范例。8 个使用模拟设备的 USB 范例另计。其余 13 个包与第 138 轮逐文件相同。

### Windows x64 标签格式与连接池等待

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-labels-checkout-20261228.json)包含 398 个程序，其中 123 个是范例。均通过静态检查、JIT 和独立 AOT。两个新版均待 Linux 复测。

- YAML 2.64.0 通过 197 个程序和 4 组原生检查。[双模板打印](../lib/bindings/yaml/examples/printer_labels.xl)让两台打印机复用同一行数据，分别指定字段顺序、宽度和精度。两种优化构建各与 C 运行库对照 560 组格式。仍有 48 项受限，2 项没有独立行为。
- MongoDB 2.56.0 在独立临时副本集通过 201 个程序。[包装台复核](../lib/bindings/mongodb/examples/packing_lane.xl)等待连接超时后先释放扫描游标，再重新取用连接。两种原生构建还核对了分配失败和引用计数。[接口复核](extlib-mongodb-gaps.md)将 1,121 个名称分为 855 个有直接声明或原生导入、36 个有内联调用路径和 230 个待核项。

[第 138 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-138.json)两轮静态检查覆盖 459 个范例，15 个库的 279 个离线范例通过 JIT 和独立 AOT。逐包主套件共 1,347 项，含 451 个范例。另有 8 个 USB 范例使用模拟设备。其余 13 个包与第 137 轮逐文件相同，跨库程序单列。

### MySQL 套接字和 TLS 连接分开验收

[连接配置复测](../dev/release-materials/provenance/extlib-api-parity-mysql-tls-profile-20261228.json)使用 MySQL 2.30.0 的 Windows 包。两个独立临时实例分别使用原配置和专用 TCP 配置。TLS 选项、连接测试和[发货前连接检查](../lib/bindings/mysql/examples/dock_health.xl)两轮均通过静态检查、JIT 和独立 AOT，包括错误 CA 的拒绝路径。同一程序只计一次。

普通用例可以使用本地套接字。若 TLS 连接需要单独的地址与账号，运行 `tools/check_native_extlib.py mysql` 时同时设置 `XLANG_MYSQL_TLS_HOST`、`XLANG_MYSQL_TLS_PORT`、`XLANG_MYSQL_TLS_USER` 和 `XLANG_MYSQL_TLS_PASSWORD`。工具只为 TLS 连接测试和发货前检查切换这四项，保留原有 CA 设置。单跑 TLS 组可加 `--mysql-tls-only`。不提供上述四项时沿用原配置。Linux 临时实例首次在 TLS 连接时拒绝了客户端地址，复测尚未通过，双平台版本不变。

### Windows x64 存储查询与后台日志

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-storage-logging-20261228.json)收录 Windows 逐包和专项复测。Linux 两个新版均待验收。

- libusb 2.21.1 通过 21 个常规程序和 26 个模拟后端程序。事件锁程序在两组中各运行一次。[只读存储查询](../lib/bindings/libusb/examples/storage_inquiry.xl)另测 14 种模拟场景。成功路径发送 31 字节的 INQUIRY 命令，异步接收 36 字节数据，再核对 13 字节状态。13 个拒绝场景逐个核对错误和资源释放。原厂运行库另测无设备配置时的退出提示。未使用实体存储设备。
- LevelDB 2.27.0 通过 62 个程序（含 27 个范例）、8 组原生测试、提供器和后台加载器检查。四个线程写入 4,096 条日志，队列按序保留最后 128 条，记录 3,968 次淘汰。数据库压缩测试覆盖切换选项和关闭日志句柄后的后台写入。[发货复核](../lib/bindings/kv_native/examples/dispatch_trace.xl)把最近两条记录作为一批写入指定数据库。

[第 137 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261228-137.json)两轮静态检查覆盖 457 个范例，15 个库的 278 个离线范例通过 JIT 和独立 AOT。逐包主套件共 1,341 项，含 449 个范例。另有 8 个 USB 范例通过模拟设备验收，包含存储查询。其余 13 个包与第 136 轮逐文件相同，跨库查询和发货卡单列。

## 2026-12-27 进度

### Windows x64 跨线程分派与 BSON 缓冲区

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-dispatch-storage-20261227.json)收录完整套件和专项复测，Linux 新版本另行验收。

- 独立 WebView 2.16.0 通过 32 个常规程序和 4 个宿主程序，含 13 个范例。[库存结算](../lib/bindings/webview/examples/stock_balance.xl)用请求编号配对两个工作线程的回复，页面将期初 38 件与入库 17 件、出库 10 件合并为结存 45 件。三个线程向同一窗口分派 72 个任务，另测双窗口独立停止。三个新增程序在 Windows 隔离桌面各复跑 4 次 JIT 和 4 次独立 AOT。双消息循环仅在 Windows 验证。
- MongoDB 2.55.0 通过 198 个程序，含 57 个范例。套件使用独立临时单节点副本集。[手持终端包裹记录](../lib/bindings/mongodb/examples/parcel_buffer.xl)把 18 件包裹及二进制标签存入 64 字节的记录，拒绝超长备注后仍保留原字段。回调选择新容量时可以关闭源文档，不能重入目标缓冲区。两个优化级别分别通过 1,025 组编码对照和 1,027 次缓冲区分配失败检查。上游目录仍有 267 个名称未找到直接或原生引用。

[第 136 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-136.json)两轮静态检查覆盖 456 个范例，15 个库的 277 个离线范例通过 JIT 和独立 AOT。逐包主套件共 1,338 项，含 448 个范例。其余 13 个包与第 135 轮逐文件相同，沿用原验收记录。跨库工单查询和发货卡单列。

### Windows x64 按需加载字形和主样式重开检查

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-glyphs-styles-20261227.json)收录两个包的 Windows 主套件结果和补充复测。

- FreeType 2.28.0 通过 74 个程序（含 30 个范例）和 4 组原生检查。[小票字宽](../lib/bindings/freetype/examples/receipt_width.xl)逐字提供轮廓，将收银员代码 AVA 排成三个等宽格，共 1,920 个字体单位。复合字形检查覆盖多份缓冲同时存活、回调过期、禁止重入、异常重试和释放。另将合成字体的首个字形偏移设为 131,072，复测长偏移表。当前字形提供器处理 TrueType 轮廓。
- Sciter 2.43.1 在隔离桌面通过 127 个程序（含 43 个范例），另复测 4 个程序和两个优化级别的原生测试。Windows 经典引擎关闭最后一个窗口后清除主样式，标准引擎保留宽度、高度和内边距。上轮 Linux 检查发现经典引擎保留宽度，驱动还可能为未知过程名返回非空地址。新版按平台核对这两项，未实际绘制 EGL 表面。Linux 复测结果另计。

[第 135 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-135.json)两轮静态检查覆盖 454 个范例，15 个库的 276 个离线范例均通过 JIT 和独立 AOT。逐包主套件合计 1,332 项，含 446 个范例。其余 13 个包与第 134 轮逐文件相同，沿用原验收记录。跨库工单查询及发货卡单列。

### 第 134 轮 Windows x64 范例压缩包

[本地复核记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261227-134.json)对应 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261227-134.zip`。压缩包包含 2,071 个文件，目录页的 471 个相对链接全部有效。解压后重建的压缩包逐字节一致。两轮静态检查均通过 453 个范例，275 个离线范例通过 JIT 和独立 AOT。

另用验收工具链和本机发布版工具链各运行了拣货单、工单查询和发货卡。每项都通过静态检查、JIT 和独立 AOT。拣货单与发货卡各核对四份 PDF，每种单据的文字和两倍分辨率渲染结果分别一致。压缩包不含编译器，未覆盖本机运行时，未对外发布。

### Windows x64 压缩过滤器工厂和数据库工作线程

[Windows 专项记录](../dev/release-materials/provenance/extlib-api-parity-windows-factories-threads-20261227.json)核对了两个包的源码、锁定 SDK、测试回执和原生用例。

- RocksDB 2.40.0 通过 136 个主程序（含 40 个范例）和 9 组原生检查。[分拣路线变更](../lib/bindings/kv_native/examples/route_cleanup.xl)先取消草案，再把核准的工厂交给数据库选项。压缩后 N12 改走东线，B07 保持南线。测试覆盖重复转移、拒绝安装、异常及释放。压缩过滤可能影响已有快照读取。
- MySQL 2.30.0 通过 103 个主程序（含 32 个范例）、55 次专项复测、两种原生模式和独立的 TLS 拒绝测试。[标签容量](../lib/bindings/mysql/examples/label_workers.xl)用两个工作线程计算字符数上限。最外层调用配对初始化和清理，内层复用上下文。锁定的 Windows 驱动中该对函数为空操作，失败分支由原生测试注入。连接仍须由使用方正确管理。

[第 134 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-134.json)两轮静态检查覆盖 453 个范例，15 个库的 275 个离线范例均通过 JIT 和独立 AOT。逐包主套件合计 1,329 项，含 445 个范例。其余 13 个包与第 133 轮逐文件相同，沿用原验收记录。跨库工单查询及发货卡单列。新版 Linux 验收另计。

### Windows x64 自定义 LevelDB 迭代器

[LevelDB 2.26.0](../dev/release-materials/provenance/extlib-api-parity-windows-leveldb-iterator-20261227.json)通过 59 个主程序，含 26 个范例。另通过自定义 C++ 实现、动态库卸载和 7 组原生检查。[库位盘点](../lib/bindings/kv_native/examples/bin_audit.xl)从快照核对 N12 的两批货物，共 23 箱，排除了名称相近的 N120。前缀筛选保留原比较器顺序，最坏情况下需扫描全部剩余记录。原生实现测试覆盖工厂拒绝、异常、倒序表和清理阶段对底层游标的访问。Windows 原生检查没有启用内存检测器。

[第 133 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-133.json)两轮静态检查覆盖 451 个范例，15 个库的 273 个离线范例均通过 JIT 和独立 AOT。逐包主套件合计 1,323 项，含 443 个范例。其余 14 个包与第 132 轮逐文件相同，沿用原验收记录。跨库工单查询及发货卡单列。新版 Linux 验收另计。

### Windows x64 批量扫码和货架标签

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-batch-labels-20261227.json)保存了逐项结果、原生对照和构建输入摘要。

- MongoDB 2.54.0 通过 195 个程序，含 56 个范例。[批量扫码](../lib/bindings/mongodb/examples/scan_batch.xl)在离线批次中核对 3 次扫码、42 件货。本地隔离服务另验了批量插入、按 BSON 类型查询、二进制内容、重复键和清空后复用。两组原生优化构建各验证 1,280 次堆缓冲区移交和独立复制。重复键失败时保留本地批次，服务端可能已写入部分记录。
- YAML 2.63.0 通过 194 个程序，含 64 个范例，另通过 4 组原生检查。[货架标签](../lib/bindings/yaml/examples/shelf_tags.xl)保留条码前导零，按指定精度写入百分比。数值与输出长度对照通过 8,967 项，另覆盖 4 处分配失败。类型化参数支持常用整数、浮点和文本格式。任意 C 可变参数仍受限。

[第 132 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-132.json)两轮静态检查覆盖 450 个范例，15 个库的 272 个离线范例均通过 JIT 和独立 AOT。逐包主套件合计 1,320 项，含 442 个范例。另 13 个包与第 131 轮逐文件相同，沿用验收记录。跨库工单查询及发货卡单列。新版 Linux 验收另计。

### Windows x64 禁用控件和消息帧超时

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-item-state-deadlines-20261227.json)包括源码版本、逐项结果和原生测试证据。

- ImGui 2.33.0 桌面包通过 133 个程序，含 36 个范例。另用纯 CPU 包验证其中 106 个程序。[出库放行](../lib/bindings/imgui/examples/release_load.xl)在封签未齐时阻止点击并显示原因，补齐后只放行一次。测试还覆盖嵌套禁用、按键和编辑状态、跨上下文异常恢复。
- RabbitMQ 2.20.1 通过 55 个程序，含 21 个范例。[包裹路由](../lib/bindings/rabbitmq/examples/parcel_headers.xl)展示了如何在同一缓冲区中逐条读写字段表。本次仅调整了脚本帧测试使用的时钟，实机服务仍使用系统时钟。100 毫秒超时边界的 99、100、101 毫秒三个分支分别在两种优化级别下重复验证 8 次。服务套件通过后，关闭命令超时。已确认服务退出，并单独停止了测试用 EPMD。

[第 131 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-131.json)两轮静态检查覆盖 448 个范例，其中 270 个离线范例通过 JIT 和独立 AOT。逐包主套件合计 1,313 项，含 440 个范例。另 13 个包与第 130 轮逐文件一致，沿用其验收记录。工单查询和发货卡跨库复测单列。新版 Linux 验收另计。

### 第 130 轮 Windows x64 范例压缩包

[本地压缩包复核](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261227-130.json)对应 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261227-130.zip`。从解压目录重建的 ZIP 与原件逐字节相同，核对了 2,050 个文件和 465 个相对链接。15 个包共 447 个范例，其中 269 个离线范例在解压后重新通过 JIT 和独立 AOT。全部范例通过两轮静态检查。

拣货单、工单查询和发货卡三个跨库范例在验收工具链和本机发布版工具链上都通过了静态检查、JIT 和独立 AOT。两种 PDF 各有四份输出，按文档类型逐页核对后，文字和两倍分辨率下的渲染像素一致。压缩包不含编译器，未替换本机运行时，未对外发布。

### Windows x64 交接单与共用调度词典

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-handover-terms-20261227.json)覆盖 244 个主套件程序，含 73 个范例，均通过静态检查、JIT 和独立 AOT。

- MongoDB 2.53.0 通过 191 个程序，含 55 个范例。[交接单](../lib/bindings/mongodb/examples/handover.xl)用 BSON 模板提取货位和第一批箱数，拒收缺少货位或箱数类型不符的记录。额外生成 512 组数据，覆盖 21 种 BSON 类型，精确长度、少一个字节、键缺失和类型不符共检查 3,072 次。BCON 只接收固定的迭代器参数，保留括号开头的字面键。
- Jieba 2.19.0 通过 53 个程序，含 18 个范例。[调度词条](../lib/bindings/jieba/examples/dispatch_terms.xl)让分单和检索共用一份词典，编辑端关闭后两个使用方仍能识别新词。核对 161 个 C++ 接口约定、17 个常量和 186 个独立程序导入符号。原生测试检查词典地址、最后引用释放和构造时 26 处分配失败。视图跟随词条更新，并发读写仍需调用方协调。

[第 130 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-130.json)两轮静态检查覆盖 447 个范例，其中 269 个离线范例通过 JIT 和独立 AOT。逐包主套件合计 1,310 项，含 439 个范例。另 13 个包与第 129 轮逐文件一致，沿用其验收记录。工单查询和发货卡跨库复测单列。新版 Linux 验收另计。

### Windows x64 装车模板与月台图表

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-egl-replay-20261227.json)覆盖 318 个主套件程序，含 106 个范例，均通过静态检查、JIT 和独立 AOT。

- YAML 2.62.0 通过 191 个程序，含 63 个范例。[装车模板](../lib/bindings/yaml/examples/load_templates.xl)分批遍历展开别名后的文档，跳过模板定义，汇总得到 3 箱 29 件。原始与展开两种模式各做 896 组对照，检查事件、路径、跳过子树和中途停止。批次上限约束事件数，展开时仍需先加载当前文档。
- Sciter 2.43.0 通过 127 个程序，含 43 个范例。[月台图表](../lib/bindings/sciter/examples/dock_chart.xl)向宿主请求绘制占用率，宿主未处理时仍有文字和 CSS 进度条。标准引擎检查过程地址与未处理状态，原生替身检查 64 位参数和调用期间的对象生命周期。未验证实际 EGL 表面绘制。两种引擎的事件循环测试保留 100 毫秒业务定时器和事件次数断言，将防挂起计时延至 30 秒，避免慢机上提前退出。

[第 129 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-129.json)两轮静态检查覆盖 445 个范例，其中 267 个离线范例通过 JIT 和独立 AOT。逐包主套件合计 1,304 项，含 437 个范例。另 13 个包与第 128 轮逐文件一致，沿用其验收记录。工单查询和发货卡跨库复测单列。新版 Linux 验收另计。

### 第 128 轮 Windows x64 范例压缩包

[本地压缩包复核](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261227-128.json)对应 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261227-128.zip`。从解压目录重建的 ZIP 与原件逐字节相同，SHA-256 均为 `98b3374872976b0ed34012a1e7c4752f6b77a4aad445c28a1a63d02a734d8d8f`。核对了 2,039 个文件和 461 个相对链接。15 个包共 443 个范例，其中 266 个离线范例在解压后重新通过 JIT 和独立 AOT。全部范例通过两轮静态检查。

拣货单、工单查询和发货卡三个跨库范例在验收工具链和本机发布版工具链上都通过了静态检查、JIT 和独立 AOT。两种 PDF 各有四份输出，按文档类型逐页核对后，文字和两倍分辨率下的渲染像素一致。压缩包不含编译器，未替换本机运行时，未对外发布。

### 独立 WebView 2.15.1 双平台验收

[验收记录](../dev/release-materials/provenance/extlib-api-parity-webview-reentry-20261227.json)合并了 Windows 隔离桌面上的 WebView2 记录与本次 Linux Xvfb 下的 WebKitGTK 记录。两端各通过 29 个主程序和 4 个宿主程序，含 12 个范例。每个程序都通过静态检查、JIT 和独立 AOT。两端分别按锁定的头文件核对 17 个 C 函数、21 个常量和 6 个版本字段。

[批次签收](../lib/bindings/webview/examples/batch_signoff.xl)展示宿主与页面间的回执处理。宿主测试覆盖原生嵌入、窗口布局、关闭和创建失败。两个所有者线程和脚本重入使用可控夹具，Linux 在 ASan 和 UBSan 下另测所有者与回调槽的生命周期。没有对浏览器引擎本身插桩，也没有模拟用户的并发桌面操作。

### Windows x64 仓库标签与包裹路由

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bounded-buffers-20261227.json)覆盖 111 个主套件程序，含 46 个范例，均通过静态检查、JIT 和独立 AOT。

- LevelDB 2.25.0 通过 56 个程序，含 25 个范例。[合并标签](../lib/bindings/kv_native/examples/join_labels.xl)在同一缓冲区内顺序读取库位、按偏移读取箱数，生成 `N12:18` 和 `B07:03`。另测自定义提供者、后台任务卸载和 7 组原生用例，包含重叠视图、读取失败和返回长度越界。
- RabbitMQ 2.20.0 通过 55 个程序，含 21 个范例。[包裹路由](../lib/bindings/rabbitmq/examples/parcel_headers.xl)先测量两个消息头的长度，再一次分配、顺序编码和逐表解码。容量不足时，编码保留原有字节。原生测试还检查三处分配失败后的重试。Windows 使用隔离的 [RabbitMQ 3.10.8](https://github.com/rabbitmq/rabbitmq-server/releases/tag/v3.10.8) 和 [Erlang OTP 25.3.2.21](https://github.com/erlang/otp/releases/tag/OTP-25.3.2.21) 测试明文与 TLS 连接。未接入外部身份服务或硬件加密设备。

[第 128 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-128.json)两轮静态检查覆盖 443 个范例，其中 266 个离线范例通过 JIT 和独立 AOT。逐包主套件合计 1,300 项，含 435 个范例。另 13 个包与第 127 轮逐文件一致，沿用其验收记录。工单查询和发货卡跨库复测单列。新版 Linux 验收另计。

### Windows x64 扫描标签和 PostgreSQL 文本长度

[PostgreSQL 2.20.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-pg-text-20261227.json)覆盖 52 个程序，其中有 21 个范例，均通过静态检查、JIT 和独立 AOT。10 组原生测试和 102 个常量也已核验。[扫描标签](../lib/bindings/postgresql/examples/scanner_labels.xl)展示了本地构造的文本列包含零字节时，如何保留完整条码并转交复核。这个改动不放宽数据库对文本输入的限制。

Windows 客户端 18.7 连接本机隔离的 PostgreSQL 18.6 服务。服务端来自 [Windows 二进制发行包](https://www.postgresql.org/download/windows/)，与上轮的服务程序文件不同。用测试验证器核对 OAuth 回调，另行重跑口令轮换、加密客户端私钥、证书登录、服务拒绝和无响应分支。没有接入外部身份提供商，未验证 GSS 服务。

[第 127 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-127.json)两轮静态检查覆盖 441 个范例，其中 264 个离线范例通过 JIT 和独立 AOT。逐包主套件记录合计 1,296 项，含 433 个范例。另 14 个包与第 126 轮逐文件一致，沿用其验收记录。跨库工单查询和发货卡另行复测。新版 Linux 验收尚未完成。

### 第 126 轮 Windows x64 范例压缩包

[第 126 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261227-126.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261227-126.zip`。共 2033 个文件，入口文档的 458 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `2c7ab3c9e447808ca4ae61d097a585ea609f3f883fdb2ab0b2b3e4a61afa8c5a`。

从解压目录重新执行了 440 个范例的两轮静态检查和 263 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 透明图标与等时传输快照

[PDF 和 libusb 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-color-keys-usb-20261227.json)包含 73 个主套件用例，其中有 29 个范例，均通过静态检查、JIT 和独立 AOT。

- PDF 2.19.0 通过 52 项和 9 组原生测试。另对照了 2,560 组共 115,920 个像素，覆盖五种位深。[出库复核单](../lib/bindings/pdf/examples/check_marks.xl)把同一枚对勾放在两条底色不同的状态栏上。Poppler 和 PDFium 各自核对 126 个位置，两个执行模式生成的同一页在同一渲染器中像素完全一致。
- libusb 2.21.0 主套件通过 21 项。另在设备模拟环境通过 26 项，含 [批量流](../lib/bindings/libusb/examples/bulk_streams.xl)等 7 个范例。两套共用一个事件锁测试，去重后共 46 项。复制等时传输输入包期间会保留共享内存片段。模拟测试检查了重叠提交、相邻提交及 23 次分配失败。存储查询只验证启动保护，实体设备和真实 DMA 仍待验证。

[第 126 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-126.json)两轮静态检查覆盖 440 个范例，其中 263 个离线范例通过 JIT 和独立 AOT。逐包主套件记录合计 1,294 项，另 13 个包与第 125 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 验收尚未完成。

### Windows x64 分批读取和按层压缩

[YAML 和 RocksDB 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-batches-levels-20261227.json)覆盖 322 个 xlang 用例，含 101 个范例，均通过静态检查、JIT 和独立 AOT。

- YAML 2.61.0 通过 189 项。[分批清点](../lib/bindings/yaml/examples/manifest_slices.xl)每次最多处理四个原始事件，跳过归档清单后合计 12 箱。896 组对照测试中，39,200 条事件记录与一次处理的结果一致。批次上限不保证单次耗时，分批模式不解析别名。
- RocksDB 2.39.0 通过 133 项。[出库标签归档](../lib/bindings/kv_native/examples/label_archive.xl)只在回调报告第 0 层时应用规则，退货标签优先保留。另通过 9 组原生测试，含 24 个层级匹配组合。直接移动文件时引擎可能不调用过滤器，使用前仍需明确允许压缩改变快照可见结果。

[第 125 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-125.json)两轮静态检查覆盖 439 个范例，其中 262 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,291 项，另 13 个包与第 124 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 测试待完成。

### 第 124 轮 Windows x64 范例压缩包

[第 124 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261227-124.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261227-124.zip`。共 2024 个文件，入口文档的 455 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `ccaaa5475e54d48674ee9828d6352750efc9da286aa7f255494bcfc807924913`。

从解压目录重新执行了 437 个范例的两轮静态检查和 260 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 设备下标和材质输入

[MongoDB 和 GLAD 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-inputs-arrays-20261227.json)覆盖 233 个 xlang 用例，含 72 个范例，均通过静态检查、JIT 和独立 AOT。

- MongoDB 2.52.0 通过 188 项。[称重台](../lib/bindings/mongodb/examples/scale_slots.xl)发现 1 号秤缺报后拒绝整组数据，接收重传后合计 1,250 克。另用独立编码核对 480 次原生写入，2,880 次非法下标和 480 次回调取消均未写入残缺数据。
- GLAD 2.15.0 通过 45 项。[材质预览](../lib/bindings/glad/examples/material_check.xl)检查已链接程序的输入，在颜色类型不匹配时保留原材质，读回的中心像素为绿色。另用测试入口核对 2,975 个命令和 9,821 个参数位。实际桌面测试未覆盖所有显卡或扩展。

[第 124 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261227-124.json)两轮静态检查覆盖 437 个范例，其中 260 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,285 项，另 13 个包与第 123 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 测试待完成。

### Jieba 2.18.0 双平台词典验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-jieba-dictionary-edits-20261227.json)各覆盖 50 项，含 17 个范例，均通过静态检查、JIT 和独立 AOT。两端各核对 160 项 C++ 接口约定、17 个常量，并从独立程序中确认 174 个桥接符号。Windows 另核对了专用的 `Utf8ToWidePath`。

[包装标签](../lib/bindings/jieba/examples/unit_labels.xl)演示词条替换、撤销与旧值保留。[扫描枪字段](../lib/bindings/jieba/examples/scan_fields.xl)和[路线快照](../lib/bindings/jieba/examples/route_snapshot.xl)演示保留数量前导零和班次间刷新词典。分词、词典和前缀树另有三组原生测试，Linux 启用 ASan、UBSan 和泄漏检测。单词写入在两端各注入 242 次分配失败，均能回滚。用户文件读取和刷新分别在 Windows 注入 29、17 次失败，在 Linux 注入 28、16 次。批量导入失败时已完成的行仍然有效。

### ImGui 2.29.0 双平台桌面验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-imgui-desktop-pixels-20261227.json)各覆盖 118 项，含 32 个范例，均通过静态检查、JIT 和独立 AOT。Windows 纯 CPU 包另通过 91 项，全部包含在桌面包的用例中。两端分别核对了 744 个导出、1,144 项声明、592 个字段和 733 个常量。

[质检取样](../lib/bindings/imgui/examples/inspection_sample.xl)在交换缓冲区前保存一块图像，原纹理释放后仍可显示。[工位色标](../lib/bindings/imgui/examples/station_colors.xl)演示颜色选择和透明度，[发货确认](../lib/bindings/imgui/examples/confirm_dispatch.xl)检查同一笔订单只扣减一次库存。两端另核对像素行序和读回状态。Linux 用 Xvfb 与 Mesa 软件渲染，四组内存、剪贴板和绘制测试启用 ASan 与 UBSan。实体显卡、真实输入法、高分屏切换和后续 Windows 版本中的树形控件等仍待验证。

## 2026-12-26 进度

### 第 122 轮 Windows x64 范例压缩包

[第 122 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261226-122.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261226-122.zip`。共 2011 个文件，入口文档的 451 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `e4cef11b9e558c1ac7dfe62592a3a3cc095374c0824971bc2e374705e3c610f9`。

从解压目录重新执行了 433 个范例的两轮静态检查和 258 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 清单更新和 DirectX 渲染

[MongoDB 和 Sciter 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-directx-replacement-20261226.json)覆盖 310 个 xlang 用例，含 95 个范例，均通过静态检查、JIT 和独立 AOT。

- MongoDB 2.51.0 通过 185 项。[拣货清单](../lib/bindings/mongodb/examples/last_manifest.xl)遇到截断记录时继续显示上次的 17 箱。另用原生接口执行 2,400 轮替换和复制，9,600 次无效输入与 7,200 次只读写入失败均保留原文档。拒绝只读目标没有覆盖内存分配失败。
- Sciter 2.42.0 通过 125 项。[仓位占用条](../lib/bindings/sciter/examples/capacity_strip.xl)在经典引擎上用 DirectX WARP 绘制，读回 75 个占用像素和 25 个空闲像素。另用原生测试执行 4 轮窗口和纹理渲染，检查图层、线程和释放顺序。未验证实体 GPU、可见窗口呈现或外部交换链。

[第 123 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-123.json)两轮静态检查覆盖 435 个范例，其中 259 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,279 项，另 13 个包与第 122 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 测试待完成。

### Windows x64 批次标签扫描和宿主窗口嵌入

[YAML 和 Sciter 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-scan-win32-host-20261226.json)覆盖 308 个 xlang 用例，含 102 个范例，均通过静态检查、JIT 和独立 AOT。

- YAML 2.60.0 通过 186 项。[批次分拣](../lib/bindings/yaml/examples/sort_lots.xl)从标签中取出批次号和分拣道，把损坏的标签留给人工处理。另有 4 项原生检查，使用实际 DLL 与 libfyaml 0.9.6 对照 6,144 次路径转换，4,096 次匹配和 2,048 次停止的结果一致。每组仍只允许最后一次转换赋值。
- Sciter 2.41.0 通过 122 项。[月台看板](../lib/bindings/sciter/examples/dock_panel.xl)在现有 Win32 窗体里更新车次和托盘数。两个引擎各执行 8 轮原生测试，核对父子窗口关闭顺序、线程、调整大小和 DOM 句柄失效。经典和标准引擎分别有 171/177 和 170/174 个可用主表入口在源码中得到引用。这里未验证真实显卡。

[第 122 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-122.json)两轮静态检查覆盖 433 个范例，其中 258 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,273 项，另 13 个包与第 121 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 测试待完成。

### Windows x64 读入扫码序号和定位清单

[MongoDB 和 ImGui 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-numbers-scroll-20261226.json)覆盖 312 个 xlang 用例，含 87 个范例，均通过静态检查、JIT 和独立 AOT。

- MongoDB 2.50.0 通过 182 项。[扫码序号](../lib/bindings/mongodb/examples/scan_counter.xl)把 9007199254740993 按 BSON int64 存入文档。另行对照 5,400 次整数转换、259 个字符码和 191 项容量输入。修正 Windows x64 上 4 GiB 以上的容量取整后重新验收。已核对 567 个绑定签名，仍有 244 个上游名称待补证或适配。服务测试只使用本机临时实例。
- ImGui 2.32.0 桌面包通过 130 项，另测的 CPU 包 103 项与之重叠。[到货复核](../lib/bindings/imgui/examples/locate_carton.xl)从 60 箱中定位第 37 箱。测试覆盖双轴滚动、裁剪、嵌套异常、切换上下文及同帧重名窗口。

[第 121 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-121.json)两轮静态检查覆盖 431 个范例，其中 257 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,267 项，另 13 个包与第 120 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 测试待完成。

### 第 120 轮 Windows x64 范例压缩包

[第 120 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261226-120.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261226-120.zip`。共 1996 个文件，入口文档的 447 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `5bf14885fcdb5adb329912b29b15b45eb68b4bcf1da2eb457e6ffcf469ed20ff`。

从解压目录重新执行了 429 个范例的两轮静态检查和 255 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 字体诊断和经典窗口绘制

[FreeType 和 Sciter 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-font-errors-drawing-20261226.json)覆盖 190 个 xlang 用例，含 69 个范例，均通过静态检查、JIT 和独立 AOT。

- FreeType 2.27.0 通过 71 个用例。[备用字体](../lib/bindings/freetype/examples/backup_font.xl)只在两类格式错误下重试。原生测试核对 65,536 个状态值的错误名、说明和模块位，涵盖头文件中的 95 个基础错误码。运行库省略错误文本时仍可读取头文件说明。
- Sciter 2.40.0 通过 119 个用例。[标签工作站](../lib/bindings/sciter/examples/label_station.xl)按系统字体配置标签。经典 Windows 引擎的 Direct2D 软件绘制验证了 3,168 个像素。修复经典辅助窗口意外发出线程退出消息后，另行连续运行独立回调程序 10 次。经典和标准引擎分别有 169/177 和 169/174 个可用主表入口在源码中得到引用。这里未验证 GPU 纹理共享。

[第 120 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-120.json)两轮静态检查覆盖 429 个范例，其中 255 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,260 项，另 13 个包与第 119 轮逐文件一致。跨库工单查询和发货卡另行复测。新版 Linux 测试待完成。

### Windows x64 握手标识、分页和事务写入

[三库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-handshake-tabs-transactions-20261226.json)覆盖 435 个 xlang 用例，含 123 个范例。各项均通过静态检查、JIT 和独立 AOT。

| 候选包 | 用例 | 验收内容 |
| --- | ---: | --- |
| MongoDB 2.49.0 | 179 | 在本地临时服务端检查直连和池连接的驱动标识。另启进程验证初始化竞争及可省略的元数据。旧检查器漏掉的 3 项已随整包重跑。 |
| ImGui 2.31.0 | 126 | 在桌面包检查标签切换、关闭、嵌套和异常退出。CPU 包通过的 99 项均在桌面包内。 |
| RocksDB 2.38.0 | 130 | 在默认列族和具名列族检查单次删除、免冲突跟踪写入、锁超时与重试。另通过 9 组原生测试。 |

[第 119 轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-119.json)两轮静态检查覆盖 427 个范例，其中 254 个离线范例通过 JIT 和独立 AOT。逐包记录合计 1,254 项，另 12 个包与第 118 轮逐文件一致。跨库工单查询和发货卡另行复测。三个新版的 Linux 验收仍待完成。RocksDB 的 C++ 新增方法不改变 Windows C 接口的 1,043/1,049 直接引用数。

### 第 118 轮 Windows x64 范例压缩包

[第 118 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261226-118.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261226-118.zip`。共 1978 个文件，入口文档的 442 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `61bc092c47f65294676e6729e072e03286fe586b6fd52b24af78b21b31a8faa8`。

从解压目录重新执行了 424 个范例的两轮静态检查和 252 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 纹理局部更新

[GLAD 2.14.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-glad-update-20261226.json)覆盖 42 个 xlang 用例，含 17 个范例，均通过静态检查、JIT 和独立 AOT。[泊位指示灯](../lib/bindings/glad/examples/dock_lights.xl)只更新 A2 和 A3，读回验证其余六个泊位。隐藏桌面测试还核对了带填充的像素行、不同纹理层级、窗口切换和解包状态。原生测试注入分配、绑定、层级查询和写入失败，确认没有删除调用方的纹理。

使用带类型的测试入口核对 2,975 个命令、9,821 个参数位置和 5,636 个常量。该检查不代表实际驱动支持所有扩展。Linux x64 同版已排队。

[第一百一十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-118.json)两轮静态检查覆盖 424 个范例，252 个离线范例通过 JIT 和独立 AOT。1,244 条逐包记录中 GLAD 重跑 42 条，其余 14 个包与第 117 轮逐文件一致。另行复测跨库检索和发货卡。

### FreeType 2.26.0 双平台验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-freetype-predicates-20261226.json)覆盖 68 个用例，含 28 个范例，均通过静态检查、JIT 和独立 AOT。[字体切片](../lib/bindings/freetype/examples/font_slice.xl)按需读取文件中的一段字体，[字体菜单](../lib/bindings/freetype/examples/font_menu.xl)选择字体名称，[字形预览](../lib/bindings/freetype/examples/glyph_source.xl)按目标尺寸选择内嵌位图或轮廓。

两端均有 218 个导出函数的映射证据，排除 6 个 Apple 专用声明。三组原生测试输出一致，覆盖 65 组记录上的 18 个特征宏、自动微调及流回调的延迟读取和失败回滚。Linux 先前曾在编译字形预览时超时，本次只统计使用相同输入包完整跑通的结果。更新的 Windows 错误码接口尚未计入双平台表。

### LevelDB 2.24.0 双平台验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-leveldb-table-status-20261226.json)覆盖相同的 54 个用例，包含 24 个范例，均通过静态检查、JIT 和独立 AOT。与上一份双平台报告相比，每端增加 14 项，涉及缓存命中、写入限制、共享日志、后台任务及文件和表的打开错误。

[货架查询](../lib/bindings/kv_native/examples/warehouse_cache.xl)检查块缓存复用，[补货表](../lib/bindings/kv_native/examples/restock_table.xl)发现新表不完整时回退到旧目录。两端另通过 7 组原生测试、自定义后端三模式测试及加载器生命周期测试，均未计入 54 项。Linux 的内存和未定义行为检查覆盖适配层，上游二进制未插桩。并发关闭、分配失败及更多 C++ 后端组合仍待验证。

### PDFio 2.18.0 双平台图像验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-palettes-20261226.json)覆盖相同的 49 个用例，含 18 个范例。两端均通过静态检查、JIT 和独立 AOT。核对 PDFio 1.6.6 的 195 个函数，146 个直连，49 个仅经桥接调用。每个函数都找到生成的调用点，错误和生命周期语义仍需继续验证。

[底片校样](../lib/bindings/pdf/examples/negative.xl)反转灰度，[仓位容量图](../lib/bindings/pdf/examples/bin_capacity.xl)反向映射调色板索引，[座位预订变化](../lib/bindings/pdf/examples/seat_changes.xl)用同一个颜色表显示早晚两张图。独立解析确认新增预订 3 个、释放 1 个。PDFium 放大两倍后，Windows JIT、独立 AOT 和 Linux JIT 输出的整页像素一致，每份的 48 个座位颜色均已核对。

Windows 另通过 9 组原生检查，Linux 通过 4 组，其中流、回调和 RGBA 测试启用了 ASan 与 UBSan。Linux 虚拟机曾报告调度停顿，随后恢复并完整返回结果。该次运行不用于性能评估。

### Windows x64 注释编辑和数据库 TLS

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-comments-tls-20261226.json)覆盖 283 个 xlang 用例，含 91 个范例。均通过静态检查、JIT 和独立 AOT。Linux x64 同版已排队。

- YAML 2.59.0 通过 183 个 xlang 用例和 4 组原生检查。[末班取件时间](../lib/bindings/yaml/examples/pickup_cutoff.xl)修改副本中的线路说明和到达提示，再读回验证。原生测试在复制另外两处注释后连续 32 次模拟写入失败，原令牌和已读的文字都保持不变。拒绝修改别名与没有令牌的节点，文档输出仍有部分位置会省略注释。
- MySQL 2.29.0 通过 100 个主用例和 55 次专项复测。[开班检查](../lib/bindings/mysql/examples/dock_health.xl)使用受信任的 CA 文件连接专用测试库。同步连接、重连和异步连接都协商到 TLS。两类连接均拒绝不存在的 CA 文件、另一张自签证书和未开启 TLS 的临时服务器。回环验证不涵盖远程主机名匹配和双向 TLS。锁定的 Windows Connector/C 有 179 个声明可在实际导出中核对到调用点，另有 22 个导出尚未引用，35 个声明未找到对应导出。

[第一百一十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-117.json)两轮静态检查覆盖 423 个范例，252 个离线范例通过 JIT 和独立 AOT。1241 条逐包记录中上述两包重跑 283 条，其他 13 个包逐文件核对后沿用第 116 轮结果。另行复测跨库检索和发货卡。

### 第 116 轮 Windows x64 范例压缩包

[第 116 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261226-116.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261226-116.zip`。共 1969 个文件，入口文档的 439 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `f83ad304cf0526a245d0bfc1c985352cbcc1e365bbfe25bffb215e1ec5307108`。

从解压目录重新执行了 421 个范例的两轮静态检查和 251 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 树形清单

[ImGui 2.30.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-imgui-tree-20261226.json)覆盖隔离桌面上 GLFW/OpenGL3 包的 122 个用例，含 33 个范例。CPU 包另跑了其中 95 个用例，含 25 个范例。两包均通过静态检查、JIT 和独立 AOT。两个 API 探针分别核对 744 个导出、1144 项声明、592 个字段和 733 个常量。

[分车装箱清单](../lib/bindings/imgui/examples/shipment_tree.xl)展示同名子节点在不同车辆下保留各自的开合状态。测试向 ImGuiIO 注入鼠标事件，检查两次箭头切换和一次标题点击。另验证 32 层深度限制及回调抛出异常后的作用域恢复。尚未验证实物输入，Linux 同版在队列中。

[第一百一十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-116.json)两轮静态检查覆盖 421 个范例，251 个离线范例通过 JIT 和独立 AOT。1235 条逐包记录中计入本轮 ImGui 桌面包的 122 条，其余 14 个包逐文件核对并沿用第 115 轮结果。另行复测跨库检索和发货卡。

### Windows x64 连接超时与窗口消息

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-timeout-pump-20261226.json)包含 292 个 xlang 用例，其中 89 个是范例。均通过静态检查、JIT 和独立 AOT。Linux x64 同版本输入已经准备好，尚待验收。

- MongoDB 2.48.0 的 176 个用例使用本地单节点副本集。旧检查器漏掉的 3 项另在独立实例复测。[发货前检查](../lib/bindings/mongodb/examples/dispatch_probe.xl)为探活和查找待发货记录设置不同的读写超时。[连接池专项](../tools/check_mongodb_socket_timeout.py)让两次请求都延迟 1200 毫秒，第一次在 150 毫秒设置下返回套接字错误，第二次重新借出后按原设置成功。1121 个上游名称中有 839 个直接声明或链接，计入内联调用后还需分类 250 个。
- Sciter 2.39.0 在隔离桌面通过 116 个用例。[扫码入库](../lib/bindings/sciter/examples/scan_queue.xl)接收两次称重事件。原生检查验证了子控件消息分发、其他窗口消息隔离、退出码 37 原样保留和跨线程调用被拒绝。经典引擎的主表已引用 166/177 个可用名称，标准引擎为 169/174。每次调用的消息数量上限不约束标准引擎的任务和计时器回调。

[第一百一十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-115.json)两次静态检查覆盖 420 个范例，250 个离线范例通过 JIT 和独立 AOT。1231 条逐包记录中有 292 条为本轮重跑，另 13 个包逐文件核对后沿用第 114 轮结果。跨库检索和发货卡另行复测。

### 候选包测试入口核对

[候选包组装工具](../tools/assemble_extlib_candidates.py)会核对清单中的测试，以及包内 `test/` 目录声明 `func main` 的 xlang 文件。每个入口都要能找到源码哈希和静态检查、JIT、独立 AOT 记录。即使旧检查器和清单同时遗漏入口，组装也会失败。

LevelDB 的提供器和 WebView 的宿主测试还要核对同一清单和专项结果。libusb 的模拟设备与 QEMU 测试分别核对。随包携带的 QEMU 音频、数位板和热插拔探针在缺少相应设备且未选入验收时不会计为通过。用第 26 批的 30 个平台包回查通过，并验证了缺少两项超时测试的 MongoDB 旧记录会被拒绝。

### Windows x64 范例压缩包

[第 114 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261226-114.json)对应本地文件 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261226-114.zip`。共 1958 个文件，入口文档的 436 个链接均可在包内找到。解压后按相同规则重新打包，SHA-256 均为 `d25c00c81e454307681494830c020e1edd5feddbf91d408ee596abc1d54e9f41`。

从解压目录重新执行了 418 个范例的两轮静态检查和 250 个离线范例的 JIT、独立 AOT 测试。另用验收编译器和本地运行目录的编译器分别运行[拣货单](../examples/extlibs/pick_list.xl)、[发货卡](../examples/extlibs/dispatch_card.xl)和[票据检索](../examples/extlibs/ticket_search.xl)。每种单据在两种运行模式下的文本和二倍渲染像素均一致。包内未附带编译器，未替换运行目录，未对外发布。

### Windows x64 冷链温度与封签装车

[两库验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-real-transaction-20261226.json)覆盖 307 个通过静态检查、JIT 和独立 AOT 的用例，其中 96 个是范例。Linux x64 同版本均已排队，双端表保留原记录。

- YAML 2.58.0 有 180 个 xlang 用例和 4 组原生或绑定检查。[冷链温度](../lib/bindings/yaml/examples/cold_chain.xl)先用实测峰值 5.129 ℃ 判断是否暂扣，再用 `Writer.real` 分别保存可读回的原值和保留两位小数的显示值。另测了负零、浮点边界、JSON 拒绝非有限值后的重试。
- RocksDB 2.37.0 有 127 个 xlang 用例和 9 组原生检查。[封签装车](../lib/bindings/kv_native/examples/dispatch_seal.xl)按箱设置保存点，接受时用 `popSavepoint` 保留修改，超重时回滚，用 `putLogData` 附加封签信息。另测了死锁检测配置、二进制日志的容量边界、预提交和恢复别名、分配失败与释放。索引重建只允许一个位于批次开头的悲观事务占位符，继续拒绝事务控制记录。

[第一百一十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261226-114.json)对 418 个范例做了两次静态检查，250 个离线范例通过 JIT 和独立 AOT。逐包记录累计 1225 条，其中本轮重跑了上述 307 条，另 13 个包的文件与第 113 轮一致。跨库范例另计。见[运行指南](extlib-examples.md)和[逐项索引](extlib-example-index.md)。

## 2026-12-25 进度

[范例运行指南](extlib-examples.md)列出 15 个扩展库的运行条件和预期结果。
[范例索引](extlib-example-index.md)按库列出所有通过合并目录检查的源码，区分离线运行、逐包运行、模拟设备和仅验证启动。

### Windows x64 MySQL 会话交接

[MySQL 2.28.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-mysql-change-user-20261225.json)包含 97 个主用例和 52 次专项复测。同步与异步 `changeUser` 在有未读结果、打开的语句或活动事务时拒绝切换。[收银台交接](../lib/bindings/mysql/examples/counter_handoff.xl)用两个临时账号验证服务端身份改变、连接 ID 保持不变、旧会话的小票和临时表都已清除。原生测试逐项注入了三次参数分配失败，检查回收、重试和关闭。

锁定的 Windows SDK 中有 178 个函数已导出且有引用，23 个已导出但尚无引用，35 个未导出。Linux 同版本仍待验证，双端表继续采用 2.27.0。

### MySQL 2.27.0 双端验收

[独立服务验收记录](../dev/release-materials/provenance/extlib-api-parity-mysql-227-linux-20261225.json)使用 MariaDB Connector/C 3.4.9。94 个用例全部通过静态检查、JIT 和独立 AOT，其中有 29 个范例。批量操作、直接执行、待处理结果、本地文件、连接属性、编码和指标另复测 49 次，均属于主套件已有用例。原生和批量操作原生检查也通过。

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-mysql-227-paired-20261225.json)采用本轮重跑的 Windows 回执。Windows 使用第 112 轮中的同一份 2.27.0 包、Connector/C 3.4.11 和临时 MariaDB 10.11.18 实例，94 个主用例、49 次复测及两组原生检查全部通过。两端的用例路径一致，统一换行后 94 份源码逐字节相同。其中[拣货单](../lib/bindings/mysql/examples/pick_ticket.xl)区分空标签和 SQL NULL，[交接班](../lib/bindings/mysql/examples/shift_change.xl)验证新会话不会继承上一班的状态。

Windows 对 236 个 SDK 函数声明核对了运行库导出。其中 175 个有引用且已导出，26 个已导出但尚无引用，35 个未导出。另核对 18 个直连签名、5 个桥接签名和 68 个常量。两端数据库测试都使用隔离的 MariaDB 实例，未覆盖其他服务端实现。

### libusb 异步分配失败与回调所有权

[双端原生专项记录](../dev/release-materials/provenance/extlib-api-parity-libusb-async-faults-20261225.json)覆盖 Windows 1.0.30 和 Linux 1.0.29。每个平台分别注入 22 次分配失败，检查流、设备内存、传输和结果副本的引用回收。回调所有者拒绝保留、提交失败后，再次提交和读取均成功。Linux 启用地址、泄漏和未定义行为检查。

运行 `python tools/check_libusb_async_allocations.py --package-root <扩展库目录> --runtime-include <运行时头文件目录> --receipt <结果文件>` 可复测，Linux 另加 `--sanitize`。测试调用配套 libusb 的传输对象分配和释放函数，模拟设备、DMA、提交及完成事件。未访问物理设备，未增加 xlang 用例计数。

### Windows x64 本地范例包

[第 112 轮压缩包验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261225-112.json)和[运行说明](../examples/extlibs/README.md)对应本机 `E:/xlang-ext15-20261221/xlang-ext15-win-x64-20261225-112.zip`。压缩包保留 15 个候选包的源码、声明、原生库、资源和许可说明，未包含编译器，未改动安装目录。解压后从根目录的 `README.md` 进入 415 个包内范例和 3 个跨库范例。

- [装车复核卡](../examples/extlibs/dispatch_card.xl)用 YAML 跳过归档订单，通过 MongoDB 的 BSON 接口交接当前订单，截取 Sciter 位图中的货位图，再用 PDFio 写入并读回。四份复核卡都显示 N12、06 号闸口、18 个已装货位和 6 个空位。文字和两倍分辨率的渲染结果一致。
- [拣货单](../examples/extlibs/pick_list.xl)用 YAML、LevelDB 和 PDFio 处理四行订单。四份 PDF 的文字、页数和两倍分辨率渲染结果一致，合计可拣 13 件，缺货 3 件。
- [工单检索](../examples/extlibs/ticket_search.xl)用 MongoDB 的 BSON 接口保存工单，用 Jieba 和 RocksDB 建立倒排索引。两组中文查询和一个空结果查询均核对通过。重复词只命中一次。
- 三个跨库范例在验收工具链和仓库本地运行时均通过静态检查、JIT 和独立 AOT。它们单独计数。

解压出的 15 个库逐文件核对，415 个范例的两轮静态检查和 248 个离线范例的 JIT、独立 AOT 与打包前一致。包内 1949 个文件全部比对通过，433 个本地文件链接有效。从解压目录重建得到相同 ZIP，SHA-256 为 `b89f86eb5cf86a7d4ef9de994f3cf4801c5f2dfc6dcc7c496868dfb4f7787651`。[第 109 轮历史归档](../dev/release-materials/provenance/extlib-api-parity-windows-bundle-20261225-109.json)仍保留。

### Windows x64 独立 WebView 脚本更新

[WebView 2.15.1](../dev/release-materials/provenance/extlib-api-parity-windows-webview-reentry-20261225.json)在隔离桌面运行 29 个主套件和 4 个宿主用例。安装脚本时，同一窗口的关闭和再次修改请求返回无效状态，其他窗口可继续安装脚本。可控回调在旧桥接层复现了提前关闭，修复后连续 100 轮通过。真实 WebView2 运行单独记录，未强制复现嵌套消息顺序。Linux 仍待验证。

### Windows x64 路径回调与发货报文

[两库验证记录](../dev/release-materials/provenance/extlib-api-parity-windows-compose-wire-20261225.json)对应以下 Windows 候选版。Linux 仍待验证。

- YAML 2.57.0 有 177 个用例和 4 项原生检查。[选择配送路线](../lib/bindings/yaml/examples/dispatch_route.xl)跳过历史订单，在集合结束时恢复路径回调。被跳过的内容仍会接受语法检查，后续别名也能引用其中的锚点。513 个声明中仍有 48 个受限。
- MongoDB 2.47.0 使用独立的本地副本集通过 173 个用例。[发货报文](../lib/bindings/mongodb/examples/dispatch_packet.xl)将文档交给发送队列后，旧文档和别名全部关闭。100 轮原生检查确认小文档复制内联数据，4 KiB 负载复用堆缓冲区。560 个签名和导出核对通过，另有 251 个目录名称仍未在链接或向量内联证据中找到。

### Windows x64 独立表与局部位图

[两库验证记录](../dev/release-materials/provenance/extlib-api-parity-windows-tables-regions-20261225.json)包含构建版本、源码、运行库及原生测试的核对结果。Linux 对应版本仍待验证。

- LevelDB 2.24.0 通过 54 个用例、7 个原生测试以及提供器和后台加载器检查。`Table.openStatus` 和 `TableBuilder.openStatus` 保留上游状态。[补货清单](../lib/bindings/kv_native/examples/restock_table.xl)发现最新表的页脚截断后，回退到上一版库存。
- Sciter 2.38.0 通过 113 个用例。[货架状态灯](../lib/bindings/sciter/examples/shelf_lights.xl)只读取第二盏灯的 32 个像素。另核对引擎加载重入、并发缓存访问，以及创建或析构时销毁被拒后的同线程重试。实引擎为标准 ABI 10，像素为 BGRA，未在本轮验证 GPU 纹理或经典引擎离屏输出。

### Windows x64 进程日志与离线范例

[MongoDB 2.46.0](../dev/release-materials/provenance/extlib-api-parity-windows-classic-logs-20261225.json)的 170 个用例通过，包含 48 个范例。新增 6 个经典日志函数和 7 个级别的核对。驱动线程只向有界队列写入消息副本，处理函数可在读取时再次记录日志。[称重预警](../lib/bindings/mongodb/examples/scale_alerts.xl)从两种设备的日志中选取秤的告警。原生测试运行 100 轮，覆盖分配失败、重复订阅和接收期间关闭。Windows 驱动编译时未启用跟踪。

[Sciter 装箱进度条](../lib/bindings/sciter/examples/packing_strip.xl)加入 Windows 离线运行清单。工具会将包内引擎复制到独立程序目录。Linux 不自动选择此项，仍需验证无显示环境的行为。

### Windows x64 换班容量与质检取样

[两包的逐项验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-queue-readback-20261225.json)保留了版本、测试输入、候选包和 Linux 待验材料的哈希。这两个包已纳入第 109 轮 Windows 压缩包。

- YAML 2.56.0 的 174 个 xlang 用例和 4 项原生检查通过。[换班容量](../lib/bindings/yaml/examples/shift_capacity.xl)验证已关闭的分组仍有票据时无法缩减上限，最后一张票据释放后再缩至一组。
- ImGui 2.29.0 桌面包的 118 个用例通过。[质检取样](../lib/bindings/imgui/examples/inspection_sample.xl)在交换缓冲区前保存 RGBA 区域，关闭原纹理后重新显示。四个字体测试分别用逐点读取和区域读取执行，使用相同的采样坐标和阈值。纯 CPU 包另通过 91 个用例，不重复计入合并统计。

### Windows x64 套接字流、词典回滚与无窗口位图

[三个候选包的验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-streams-dictionary-bitmap-20261225.json)包含源码版本、候选包哈希、原生专项记录和待验的 Linux 输入。328 个 Windows 用例均通过静态检查、JIT 和独立 AOT，其中 101 个是范例。

| 候选包 | 实测 | 仍需区分的行为 |
| --- | --- | --- |
| MongoDB 2.45.0 | 167 个用例。用本地服务回归，用回环套接字测试所有权转交、预读、向量收发和超时。[批次中转](../lib/bindings/mongodb/examples/batch_relay.xl)统计两个包裹的总重量。 | 本轮只测明文流。轮询观察底层套接字，预读区已有的数据可能不触发可读事件。1121 个名称中，293 个未见直接链接，其中 32 个有内联调用路径，剩余 261 个仍待分类。 |
| Jieba 2.18.0 | 50 个用例。用 C 接口逐次注入 242 个单词写入故障和 29 个用户文件读取故障。[包装标签](../lib/bindings/jieba/examples/unit_labels.xl)演示替换、撤销和保留旧词条。 | 单个词写入失败会回滚。批量导入已完成的行继续生效。 |
| Sciter 2.37.0 | 111 个用例。标准引擎通过 `SciterProcX` 使用位图目标，实测像素顺序为 BGRA。[装箱进度条](../lib/bindings/sciter/examples/packing_strip.xl)检查 160 像素中填充的 120 像素。 | 经典引擎拒绝创建位图。尚未验证 OpenGL、DirectX 或 EGL 目标。标准主表可用指针中有 169/174 个名称被引用，经典为 165/177，引用数量不等同于行为覆盖率。 |

### Windows x64 接口复核

[第 104 轮接口记录](../dev/release-materials/provenance/extlib-api-parity-windows-interfaces-20261225-104.json)复核了以下六个包。每项工具都在合并目录重新执行，输出与对应包单独检查时的文件逐字节一致。各行采用各自的上游口径，不能相加得出功能覆盖率。

| 候选包 | 本轮核对 | 验收边界 |
| --- | --- | --- |
| PDFio 2.18.0 | 195 个公开函数均有生成代码调用点，直接声明 146 个，另有 49 个通过适配器调用 | 头文件一致，已在 Windows 编译签名断言。座位图还经独立解析器核对两张图共用一个颜色表 |
| FreeType 2.26.0 | 218 个导出均有映射证据，另核对 18 个字体特征宏 | 排除 6 个 Apple 专用函数 |
| ImGui 2.28.0 | 核对 744 个导出、1144 项声明、592 个字段和 733 个常量，探针通过 JIT 和独立 AOT | 范围是锁定的 C 绑定，仍需逐项核对控件交互 |
| libusb 2.20.0 | 104 个导出、14 个内联函数和 1 个别名 | Windows 缺少 3 个轮询接口，未增加实物设备测试 |
| RocksDB 2.36.0 | 1049 个公开函数中 1043 个有直接声明或适配器导入，83 个性能计数器核对到原生字段 | 4 个带索引批次范围删除入口在上游标明不支持，1 个构造入口缺少导出，过滤器工厂由选项接管 |
| Sciter 2.36.0 | 276 个桥接导出，275 个绑定和 1 个兼容入口。主表中经典引擎引用 165/177，标准引擎引用 168/174 | 复用相同 SDK 的函数指针测量，分母只计可用指针。源码出现名称不代表运行过相应分支 |

### Windows 范例记录

[第一百一十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-113.json)两次静态检查覆盖 416 个范例，248 个离线范例通过 JIT 和独立 AOT。1219 条逐包记录中，本轮重跑 MySQL 的 97 项，另外 14 个包逐文件核对后沿用第 112 轮记录。
[第一百一十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-112.json)两次静态检查覆盖 415 个范例，248 个离线范例通过 JIT 和独立 AOT。1216 条逐包记录中，本轮重跑独立 WebView 的 33 项，另外 14 个包逐文件核对后沿用第 111 轮记录。
[第一百一十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-111.json)两次静态检查覆盖 415 个范例，248 个离线范例通过 JIT 和独立 AOT。1216 条逐包记录中，本轮重跑 YAML 和 MongoDB 的 350 项，另外 13 个包按文件树沿用第 110 轮记录。
[第一百一十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-110.json)两次静态检查覆盖 413 个范例，246 个离线范例通过 JIT 和独立 AOT。1210 条逐包记录中，本轮重跑 LevelDB 和 Sciter 的 167 项，另外 13 个包逐文件核对后沿用第 109 轮记录。
[第一百零九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-109.json)覆盖 411 个范例。15 个库均可离线运行部分范例，合计 244 个通过 JIT 和独立 AOT。1205 条逐包记录中，MongoDB 重新执行 170 项，其余 14 个包按完整文件树核对后沿用第 108 轮记录。
[第一百零八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-108.json)核对 15 个包的 1202 条逐包记录。410 个范例通过两轮静态检查，242 个离线范例通过 JIT 和独立 AOT。YAML、ImGui 的 292 个用例重新执行，其余 13 个包的文件树与第 107 轮一致。四个 ImGui 字体测试更新前后，598 项静态输入和 80 项离线运行依赖完全相同。
[第一百零七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-107.json)覆盖 408 个范例和 1197 条逐包记录。MongoDB、Jieba 与 Sciter 重新执行 328 个用例，其余 12 个包与第 106 轮逐文件一致。全部范例通过两轮静态检查，14 个库的 241 个离线范例通过 JIT 和独立 AOT。逐包执行 400 个范例，另有 7 个使用模拟设备，1 个只检查无设备时的退出提示。跨库范例单独统计。
[第一百零六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-106.json)覆盖 405 个范例和 1189 条逐包记录。GLAD 2.13.0 的 39 项重新执行，其余 14 个包与第 105 轮逐文件一致。405 个范例全部通过两轮静态检查，其中 14 个库的 239 个离线范例通过 JIT 和独立 AOT。逐包执行 397 个范例，另有 7 个使用模拟设备，1 个只检查无设备时的退出提示。跨库范例单独统计。
[第一百零五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-105.json)覆盖 404 个范例和 1188 条逐包记录。MongoDB 2.44.0 的 164 项、独立 WebView 2.15.0 的 33 项重新执行，其余 13 个包与第 104 轮逐文件一致。404 个范例全部通过两轮静态检查，其中 14 个库的 239 个离线范例通过 JIT 和独立 AOT。逐包执行 396 个范例，另有 7 个使用模拟设备，1 个只检查无设备时的退出提示。第 104 轮归档包保持原样。
[第一百零四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-104.json)覆盖 403 个范例和 1185 条逐包记录。Sciter 2.36.0 的 108 项重新执行，其余 14 个包的完整文件树与第 103 轮一致。新增电子秤显示范例，验证挂接和解除 Windows 子窗口。403 个范例均通过两轮静态检查，其中 14 个库的 238 个离线范例在合并目录通过 JIT 和独立 AOT。逐包执行 395 个范例，另有 7 个只在模拟设备上运行，1 个只验证无设备时的退出提示。
[第一百零三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-103.json)覆盖 402 个范例和 1183 条逐包记录。PDFio 2.18.0 的 49 项重新执行，其余 14 个包的完整文件树与第 102 轮一致。新增座位预订变化范例，两张图引用同一个调色板。402 个范例均通过两轮静态检查，其中 14 个库的 238 个离线范例在合并目录通过 JIT 和独立 AOT。逐包执行 394 个范例，另有 7 个只在模拟设备上运行，1 个只验证无设备时的退出提示。
[第一百零二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-102.json)覆盖 401 个范例和 1180 条逐包记录。YAML 2.55.0 的 172 项重新执行，其余 14 个包的完整文件树与第 101 轮一致。新增分批打印范例，验证了关闭分组后排队中的标签仍能打印。401 个范例均通过两轮静态检查，其中 14 个库的 237 个离线范例在合并目录通过 JIT 和独立 AOT。逐包执行 393 个范例，另有 7 个只在模拟设备上运行，1 个只验证无设备时的退出提示。
[第一百零一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261225-101.json)覆盖 400 个范例和 1177 条逐包记录。FreeType 2.26.0、MongoDB 2.43.0、Sciter 2.35.1、ImGui 2.28.0 重新执行了逐包测试，其余 11 个包逐文件核对后沿用第 100 轮的执行结果。Sciter 2.35.0 复测时中文链接末尾被截断，修复后重新检查了两套引擎。400 个范例均通过两轮静态检查，其中 14 个库的 236 个离线范例在合并目录通过 JIT 和独立 AOT。逐包执行 392 个范例，另有 7 个只在模拟设备上运行，1 个只验证无设备时的退出提示。
[第一百轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-100.json)核对了 15 个包的 1161 条记录，加入 GLAD 2.12.0 的货架缩略图、Jieba 2.17.0 的扫描标签和 RocksDB 2.36.0 的释放备选月台。首次独立运行扫描标签时缺少随包词典，补入隔离目录后重新装配。396 个范例通过两轮静态检查。14 个库的 233 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 388 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-99.json)核对了 15 个包的 1152 条记录，加入 YAML 2.54.0 的解析进度与标签补印、MongoDB 2.42.0 的管道收货和 ImGui 2.27.0 的月台历史。393 个范例通过两轮静态检查。14 个库的 231 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 385 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-98.json)核对了 15 个包的 1138 条记录，纳入 RocksDB 2.35.0 的订单状态变更，以及 YAML 2.52.0 的清单转换器和拣货复核。清单转换器从管道读取两份文档，按行核对 JSON 输出。389 个范例通过两轮静态检查。14 个库的 227 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 381 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-97.json)核对了 15 个包的 1129 条记录，纳入 Sciter 2.34.0 的月台容量、MongoDB 2.41.0 的交接复核、MySQL 2.27.0 的拣货单和 YAML 2.50.0 的验收送货文件。386 个范例通过两轮静态检查。14 个库的 224 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 378 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-96.json)核对了 15 个包的 1117 条记录，纳入 YAML 2.49.0 的月台分区清单、ImGui 2.26.0 的月台配载和 MySQL 2.26.0 的换班装箱。382 个范例通过两轮静态检查。14 个库的 221 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 374 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-95.json)核对了 15 个包的 1106 条记录，纳入 LevelDB 2.23.0 的收货备注和 MongoDB 2.40.0 的合并扫码记录。379 个范例通过两轮静态检查。14 个库的 219 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 371 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-94.json)核对了 15 个包的 1100 条记录，纳入 FreeType 2.25.0 的字体菜单、RabbitMQ 2.19.0 的订单暂停与恢复和 YAML 2.48.0 的卸货清单。377 个范例通过两轮静态检查。14 个库的 217 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 369 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-93.json)核对了 15 个包的 1092 条记录，纳入 ImGui 2.25.0 的纸箱尺寸、MongoDB 2.39.0 的库位标签扫描和 YAML 2.47.0 的装箱备注与路线容量检查。374 个范例通过两轮静态检查。14 个库的 215 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 366 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-92.json)核对了 15 个包的 1078 条记录，纳入 PDFio 2.17.0 的仓位容量图和 Sciter 2.33.0 的库位标签。370 个范例通过两轮静态检查。14 个库的 211 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 362 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-91.json)核对了 15 个包的 1072 条记录，纳入 ImGui 2.24.0 的库存调整、MongoDB 2.38.0 的拣货单和 YAML 2.45.0 的排班交接。368 个范例通过两轮静态检查。14 个库的 210 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 360 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第九十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-90.json)核对了 15 个包的 1061 条记录，纳入 PostgreSQL 2.19.0 的库位盘点、Sciter 2.32.0 的扫码计数和 Jieba 2.16.0 的库位与重量。365 个范例通过两轮静态检查。14 个库的 207 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 357 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-89.json)核对了 15 个包的 1053 条记录，纳入 MongoDB 2.37.0 的 BSON 断点续读和 YAML 2.44.0 的库存交接。362 个范例通过两轮静态检查。14 个库的 206 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 354 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-88.json)核对了 15 个包的 1047 条记录，纳入 MongoDB 2.36.0 的派单前检查和 Sciter 2.31.0 的复核清单。360 个范例通过两轮静态检查。14 个库的 204 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 352 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-87.json)核对了 15 个包的 1040 条记录，纳入 YAML 2.43.0 的收货扫码和 ImGui 2.23.0 的发货确认。358 个范例通过两轮静态检查。14 个库的 204 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 350 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-86.json)核对了 15 个包的 1032 条记录，纳入 YAML 2.42.0 的重复货号合并、MongoDB 2.35.0 的补打拣货票和 Sciter 2.30.0 的库存告警。356 个范例通过两轮静态检查。14 个库的 202 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 348 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-85.json)核对了 15 个包的 1020 条记录，纳入 LevelDB 2.22.0 的收货日志、MongoDB 2.34.0 的装箱单副本和 MySQL 2.25.1 的异步超时修正。353 个范例通过两轮静态检查。14 个库的 201 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 345 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-84.json)核对了 15 个包的 1015 条记录，纳入 RocksDB 2.34.0 的停用库位和 MySQL 2.25.0 的装箱计划。351 个范例通过两轮静态检查。首次离线复测在编译 wal_replay.xl 时内存不足。改为单进程从头复测，14 个库的 199 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 343 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-83.json)核对了 15 个包的 1010 条记录，纳入 RocksDB 2.33.0 的列族归档和 MongoDB 2.33.0 的 UTF-8 标签预览。349 个范例通过两轮静态检查。14 个库的 198 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 341 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-82.json)核对了 15 个包的 1005 条记录，纳入独立 WebView 2.14.0 的装箱复核与关闭重试。347 个范例通过两轮静态检查。14 个库的 196 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 339 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-81.json)核对了 15 个包的 1003 条记录，纳入 Jieba 2.15.0 的词典分块导入和 GLAD 2.11.0 的拣货格纹理上传。346 个范例通过两轮静态检查。14 个库的 196 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 338 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第八十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-80.json)核对了 15 个包的 997 条记录，纳入 ImGui 2.22.0 的菜单与快捷键、MongoDB 2.32.0 的 BSON 日期换算和 LevelDB 2.21.0 的库存盘点。344 个范例通过两轮静态检查。14 个库的 195 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 336 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-79.json)核对了 15 个包的 988 条记录，纳入 RocksDB 2.32.0 刷盘检查和 YAML 2.41.0 的配置变化检测。341 个范例通过两轮静态检查。14 个库的 192 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 333 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-78.json)核对了 15 个包的 982 条记录，纳入 MySQL 2.24.0 会话可见性和独立 WebView 2.13.0 变宽后展示包裹详情的范例。339 个范例通过两轮静态检查。14 个库的 190 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 331 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261222-77.json)核对了 15 个包的 977 条记录，本轮纳入 YAML 2.40.0 的同名锚点引用查询和 libusb 2.20.0 的 DMA 缓冲区占用检查。337 个范例通过两轮静态检查。14 个库的 190 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 329 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-76.json)核对了 15 个包的 974 条记录，本轮纳入 MySQL 2.23.0 分页读取和 Sciter 2.29.2 事件循环调整。MySQL 主套件的 82 项用例全部通过，另用 MariaDB 验证了 15 项待处理查询及分页场景。336 个范例通过两轮静态检查。14 个库的 189 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 328 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-75.json)核对了 15 个包的 971 条记录，更新 ImGui 布局恢复、YAML 数量校验、PostgreSQL 大对象分块读取、GLAD 着色器重载和 LevelDB 后台写入。初次运行时后台写入在 JIT 退出时仍有回调返回路径。改用可等待的任务句柄后，该范例单独运行 40 次通过，再重测整个目录。335 个范例通过两轮静态检查。14 个库的 189 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 327 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-74.json)核对了 15 个包的 958 条记录，包含 RocksDB 2.31.0 按货号长度安排拣货顺序的范例。331 个范例通过两轮静态检查。14 个库的 187 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 323 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-73.json)核对了 15 个包的 955 条记录，包含 MongoDB 2.31.0 设置驱动信息并检查扫码器连接池的范例。330 个范例通过两轮静态检查。14 个库的 186 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 322 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。

<details>
<summary>查看前 72 轮 Windows 合并目录记录</summary>

[第七十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-72.json)核对了 15 个包的 952 条记录，包含 ImGui 2.20.0 用图集制作装箱单翻页按钮的范例。329 个范例通过两轮静态检查。14 个库的 186 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 321 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-71.json)核对了 15 个包的 948 条记录，包含 YAML 2.38.0 组合配送子树的装运清单范例。328 个范例通过两轮静态检查。14 个库的 186 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 320 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第七十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-70.json)核对了 15 个包的 945 条记录，包含 MySQL 2.22.0 中断慢查询并显示缓存库存的范例。327 个范例通过两轮静态检查。14 个库的 185 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 319 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-69.json)核对了 15 个包的 943 条记录，包含 Jieba 2.14.0 交班时重载主词典的范例。首次独立运行缺少同级 examples 目录中的物流词表。补齐离线测试夹具后重新执行。326 个范例通过两轮静态检查。14 个库的 185 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 318 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-68.json)核对了 15 个包的 940 条记录，包含 GLAD 2.9.0 读取条码像素和 RocksDB 2.30.1 进程间压缩的范例。325 个范例通过两轮静态检查。14 个库的 184 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 317 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-67.json)核对了 15 个包的 937 条记录，包含 PDF 2.16.0 对照底片与反相图的范例。324 个范例通过两轮静态检查。14 个库的 184 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 316 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-66.json)核对了 15 个包的 934 条记录，包含 MongoDB 2.30.0 跨库轮询库存变更的范例。323 个范例通过两轮静态检查。14 个库的 183 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 315 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-65.json)核对了 15 个包的 930 条记录，包含 LevelDB 2.19.0 核对数据库块缓存命中次数的范例。322 个范例通过两轮静态检查。14 个库的 183 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 314 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-64.json)核对了 15 个包的 927 条记录，包含 MongoDB 2.29.0 定向探测读取节点的范例。321 个范例通过两轮静态检查。14 个库的 182 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 313 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-63.json)核对了 15 个包的 923 条记录，包含 YAML 2.37.0 提取调度记录中内嵌参数的范例。320 个范例通过两轮静态检查。14 个库的 182 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 312 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-62.json)核对了 15 个包的 920 条记录，包含 YAML 2.36.0 分别检查手工单和严格 JSON的范例。319 个范例通过两轮静态检查。14 个库的 181 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 311 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-61.json)核对了 15 个包的 917 条记录，包含 ImGui 2.19.0 按文本选取字形的范例。318 个范例通过两轮静态检查。14 个库的 180 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 310 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第六十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-60.json)核对了 15 个包的 914 条记录，包含 MongoDB 2.28.0 统计命令日志与丢弃记录的范例。317 个范例通过两轮静态检查。14 个库的 179 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 309 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-59.json)核对了 15 个包的 910 条记录，包含 FreeType 2.24.0 从资源文件指定区间按需读取字体的范例。316 个范例通过两轮静态检查。14 个库的 179 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 308 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-58.json)核对了 15 个包的 906 条记录，包含 MySQL 2.21.0 按设备批量记录和汇总传感器读数的范例。315 个范例通过两轮静态检查。14 个库的 178 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 307 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-57.json)核对了 15 个包的 905 条记录，包含 RabbitMQ 2.18.0 批量派单、发布确认和无法路由消息退回的范例。314 个范例通过两轮静态检查。14 个库的 178 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 306 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-56.json)核对了 15 个包的 902 条记录，包含 RocksDB 2.30.0 停止索引任务和恢复扫描位置的范例。313 个范例通过两轮静态检查。14 个库的 178 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 305 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-55.json)核对了 15 个包的 899 条记录，包含 ImGui 2.18.0 关闭上下文后回放点击的范例。312 个范例通过两轮静态检查。14 个库的 177 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 304 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-54.json)核对了 15 个包的 896 条记录，包含 PostgreSQL 2.17.0 的限时库存查询。311 个范例通过两轮静态检查。14 个库的 176 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 303 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-53.json)核对了 15 个包的 892 条记录，包含 Jieba 2.13.0 的线路回退范例和 Sciter 2.29.1 按标签查找正文的 5 个范例。310 个范例通过两轮静态检查。14 个库的 176 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 302 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-52.json)核对了 15 个包的 889 条记录，包含 RocksDB 2.29.0 在两个列族共用过滤器的范例。309 个范例通过两轮静态检查。14 个库的 175 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 301 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-51.json)核对了 15 个包的 885 条记录，包含GLAD 2.8.0 的核心模式隔离和兼容窗口渲染。308 个范例通过两轮静态检查。14 个库的 174 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 300 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第五十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-50.json)核对了 15 个包的 883 条记录，包含独立 WebView 2.12.0 的窗口回收、MySQL 2.20.0 的驱动参数与连接统计。307 个范例通过两轮静态检查。14 个库的 174 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 299 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-49.json)核对了 15 个包的 877 条记录，包含 YAML 2.35.0 的线程池与有序解析、MongoDB 2.27.0 的 BSON 转换与比较。304 个范例通过两轮静态检查。14 个库的 173 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 296 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-48.json)核对了 15 个包的 871 条记录，包含 ImGui 2.17.0 的桌面图像和热力图、RocksDB 2.28.0 的存储环境与工作器日志。302 个范例通过两轮静态检查。14 个库的 171 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 294 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-47.json)核对了 15 个包的 866 条记录，包含 MongoDB 2.26.0 的混合类型数组、数据库清单与握手快照，以及 Sciter 2.29.0 的提示查找修订。300 个范例通过两轮静态检查。14 个库的 170 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 292 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-46.json)核对了 15 个包的 860 条记录，包含 YAML 2.34.0 的多文档输出、RocksDB 2.27.0 工作端合并与过滤、MySQL 2.19.1 的列清单校验。298 个范例通过两轮静态检查。14 个库的 169 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 290 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-45.json)核对了 15 个包的 852 条记录，包括 MongoDB 2.24.0 的装箱单核对和 RocksDB 2.26.0 的压缩事件检查。295 个范例通过两轮静态检查。14 个库的 166 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 287 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-44.json)核对了 15 个包的 847 条记录，包括 ImGui 2.16.0 的分区标牌和 MySQL 2.19.0 的标签回读。293 个范例通过两轮静态检查。14 个库的 164 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 285 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-43.json)核对了 15 个包的 839 条记录，包括 YAML 2.32.0 的拣货单和 MongoDB 2.23.0 的 ObjectId 生成时间筛选。291 个范例通过两轮静态检查。14 个库的 163 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 283 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-42.json)核对了 15 个包的 833 条记录，包括 Jieba 2.12.0 的配送术语和 RocksDB 2.25.0 的进程间压缩。289 个范例通过两轮静态检查。14 个库的 161 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 281 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-41.json)核对了 15 个包的 827 条记录，包括 PDFio 2.15.0 的灰阶校样和 RocksDB 2.24.0 的检查点恢复。287 个范例通过两轮静态检查。14 个库的 159 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 279 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第四十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-40.json)核对了 15 个包的 821 条记录，包括 MySQL 2.18.0 的批次标记和 LevelDB 2.18.0 的库存复核。285 个范例通过两轮静态检查。14 个库的 157 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 277 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-39.json)核对了 15 个包的 814 条记录，包括 MongoDB 2.22.0 导入前校验和 YAML 2.31.0 按标签分流。283 个范例通过两轮静态检查。14 个库的 155 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 275 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-38.json)核对了 15 个包的 808 条记录，包括 FreeType 2.23.0 的标签笔画和 ImGui 2.15.0 的货架编号。281 个范例通过两轮静态检查。14 个库的 153 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 273 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-37.json)核对了 15 个包的 800 条记录，包括 YAML 2.30.0 的配送计划导出和 Sciter 2.29.0 的库位提示。279 个范例通过两轮静态检查。14 个库的 151 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 271 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-36.json)核对了 15 个包的 794 条记录，包括 YAML 2.29.0 的配送路线文件和 LevelDB 2.17.0 的货架索引分界。277 个范例通过两轮静态检查。14 个库的 150 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 269 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-35.json)核对了 15 个包的 789 条记录，包括 ImGui 2.14.0 的货区字体检查和 PostgreSQL 2.16.0 的到货批次。275 个范例通过两轮静态检查。14 个库的 148 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 267 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-34.json)核对了 15 个包的 780 条记录，包括 MongoDB 2.21.0 的连接设置和 MySQL 2.17.0 的内存 CSV 导入。273 个范例通过两轮静态检查。14 个库的 147 个离线范例在合并目录通过 JIT 和独立 AOT。逐包测试执行了 265 个范例，另有 7 个通过 libusb 模拟设备执行。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-33.json)核对了 15 个包的 772 条记录，包含 RocksDB 2.23.0 的库存压缩计划和 Jieba 2.11.0 的物流工单关键词排序。271 个范例通过两轮静态检查，14 个库的 146 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 263 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261221-32.json)核对了 15 个包的 765 条记录，包含 MySQL 2.16.0 的异步列名核对和独立 WebView 2.11.0 的本地手册导航。269 个范例通过两轮静态检查，14 个库的 144 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 261 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-31.json)核对了 15 个包的 758 条记录，包含 FreeType 2.22.0 的距离场描边和 ImGui 2.13.0 的价签排版。267 个范例通过两轮静态检查，14 个库的 144 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 259 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第三十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-30.json)核对了 15 个包的 750 条记录，包含 RocksDB 2.22.0 的分仓出货清单和 YAML 2.28.0 的共享诊断日志。265 个范例通过两轮静态检查，14 个库的 142 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 257 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-29.json)核对了 15 个包的 744 条记录，包含 MongoDB 2.20.0 的出货单分页和 Stable API 健康检查。263 个范例通过两轮静态检查，14 个库的 140 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 255 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-28.json)核对了 15 个包的 736 条记录，包含 Sciter 2.28.0 的页面链接和 MySQL 2.15.0 的同步与异步分步查询。261 个范例通过两轮静态检查，14 个库的 140 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 253 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-27.json)核对了 15 个包的 725 条记录，包含 Sciter 2.27.0 的配送表单、局部排序和库存选择。258 个范例通过两轮静态检查，14 个库的 140 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 250 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-26.json)核对了 15 个包的 716 条记录，包含 ImGui 2.12.0 的标签裁剪和 MySQL 2.13.0 的连接重置。255 个范例通过两轮静态检查，14 个库的 140 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 247 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-25.json)核对了 15 个包的 709 条记录，包含 YAML 2.27.0 的流式选单和 RocksDB 2.21.0 的发货台账。253 个范例通过两轮静态检查，14 个库的 139 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 245 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-24.json)核对了 15 个包的 703 条记录，包含 YAML 2.26.0 的拣货批次和仓库扫码。251 个范例通过两轮静态检查，14 个库的 137 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 243 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-23.json)核对了 15 个包的 697 条记录，包含 PostgreSQL 2.15.0 和 YAML 2.24.0。249 个范例通过两轮静态检查，14 个库的 135 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 241 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-22.json)核对了 15 个包的 691 条记录，包含 FreeType 2.21.0 和 YAML 2.23.0。247 个范例通过两轮静态检查，14 个库的 134 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 239 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-21.json)核对了 15 个包的 685 条记录，包含 ImGui 2.11.0 和 Jieba 2.10.0。245 个范例通过两轮静态检查，14 个库的 132 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 237 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第二十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-20.json)核对了 15 个包的 678 条记录，包含 YAML 2.22.0 和 LevelDB 2.16.0。243 个范例通过两轮静态检查，14 个库的 130 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 235 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-19.json)核对了 15 个包的 672 条记录，包含 GLAD 2.7.0、Sciter 2.24.0 和独立 WebView 2.10.0。241 个范例通过两轮静态检查，14 个库的 128 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 233 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-18.json)核对了 15 个包的 664 条记录，包含 MySQL 2.12.0、YAML 2.21.0 和 RocksDB 2.20.0。238 个范例通过两轮静态检查，12 个库的 126 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 230 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-17.json)核对了 15 个包的 654 条记录，包含 MongoDB 2.18.0 和 RocksDB 2.19.0。235 个范例通过两轮静态检查，12 个库的 124 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 227 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-16.json)核对了 15 个包的 644 条记录，包含 MySQL 2.11.0 和 RocksDB 2.18.0。232 个范例通过两轮静态检查，12 个库的 122 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 224 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-15.json)核对了 15 个包的 637 条记录，包含 ImGui 2.10.0、MongoDB 2.16.0 和 PDF 2.14.0。230 个范例通过两轮静态检查，12 个库的 121 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 222 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-14.json)核对了 15 个包的 627 条记录，包含 MySQL 2.10.0 和 libusb 2.19.0。227 个范例通过两轮静态检查，12 个库的 118 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行覆盖 219 个范例，另有 7 个使用 libusb 模拟设备。只读存储范例在 Windows 仅验证未指定 QEMU 环境时提示并退出。
[第十三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-13.json)核对了 15 个包的 622 条记录，包含 RabbitMQ 2.17.0 和 YAML 2.20.0。224 个范例通过两轮静态检查，11 个库的 116 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 217 个范例，另有 7 个使用 libusb 模拟设备。
[第十二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-12.json)核对了 15 个包的 615 条记录，包含 GLAD 2.6.0、MongoDB 2.15.0 和 PostgreSQL 2.14.0。221 个范例通过两轮静态检查，11 个库的 114 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 214 个范例，另有 7 个使用 libusb 模拟设备。
[第十一轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-11.json)核对了 15 个包的 606 条记录，包含 ImGui 2.9.0、独立 WebView 2.9.0 和 YAML 2.19.0。218 个范例通过两轮静态检查，11 个库的 113 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 211 个范例，另有 7 个使用 libusb 模拟设备。
[第十轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-10.json)核对了 15 个包的 598 条记录，包含 YAML 2.18.0、Sciter 2.23.0、MySQL 2.9.0 和 Jieba 2.9.0。215 个范例通过两轮静态检查，11 个库的 112 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 208 个范例，另有 7 个使用 libusb 模拟设备。
[第九轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-09.json)核对了 15 个包的 586 条记录，包含 FreeType 2.20.0、Sciter 2.22.0、PDFio 2.13.0 和 MongoDB 2.14.0。211 个范例通过两轮静态检查，11 个库的 110 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 204 个范例，另有 7 个使用 libusb 模拟设备。
[第八轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-08.json)核对了 15 个包的 573 条记录，包含 LevelDB 2.15.0、MongoDB 2.13.0 和 Sciter 2.21.0。207 个范例通过两轮静态检查，11 个库的 107 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 200 个范例，另有 7 个使用 libusb 模拟设备。
[第七轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261220-07.json)核对了 15 个包的 561 条记录，包含 ImGui 2.8.0 和 MongoDB 2.11.0。203 个范例通过两轮静态检查，11 个库的 106 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 196 个范例，另有 7 个使用 libusb 模拟设备。
[第六轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261219-06.json)核对了 15 个包的 548 条记录，包含 YAML 2.17.0 和 RocksDB 2.17.0。199 个范例通过两轮静态检查，11 个库的 104 个离线范例在同一目录通过 JIT 和独立 AOT。逐包执行记录覆盖 192 个范例，另有 7 个使用 libusb 模拟设备。
[第五轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261219-05.json)校验 536 个用例的记录和包内文件，包括 ImGui 2.7.0、RabbitMQ 2.15.0 和 RocksDB 2.15.0。195 个范例通过两轮静态检查，11 个库的 100 个离线范例在合并目录中通过 JIT 和独立 AOT。逐包执行记录覆盖 188 个范例，其余 7 个来自 libusb 模拟设备。
[第四轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261219-04.json)核对了 15 个候选包的 527 个用例，包括 MongoDB 2.9.0 和 YAML 2.15.0。191 个范例均通过两轮静态检查，11 个库的 98 个离线范例在同一合并目录通过 JIT 和独立 AOT 并核对输出。逐包执行记录覆盖 184 个范例，另 7 个通过 libusb 模拟设备验证。
[第三轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261219-03.json)核验 15 个候选包的 515 个用例。187 个范例均通过两轮静态检查，11 个库中的 96 个离线范例逐一通过 JIT 和独立 AOT 并比对输出。逐包验收覆盖 180 个范例，另 7 个由 libusb 模拟设备执行。复测包括 YAML 2.13.0 和独立 WebView 2.8.0，不计入下方双端汇总。
[第二轮 Windows 合并目录复测](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261219-02.json)逐包核对了 508 个用例。合并目录中的 185 个范例均通过两次静态检查，其中 12 个离线范例复跑 JIT 和独立 AOT。逐包执行记录覆盖 178 个范例，另有 7 个通过 libusb 模拟设备验证。
[首轮 Windows 记录](../dev/release-materials/provenance/extlib-api-parity-windows-examples-20261219.json)保留先前的 177 个范例与当时的文件摘要。一百零四轮 Windows 记录均独立于下表，部分版本仍在等待 Linux 验收。第 32 轮报告的日期字段沿用了 12 月 20 日，实际两轮检查均于 2026 年 12 月 21 日完成，原始记录保留。

</details>

12 月 15 日的 Windows 和 Linux x64 本地交付记录均包含 15 个 2.0.0 基础包。
本次复核的 Windows 树仍为 2.0.0，Linux 使用隔离环境重建候选包。15 个包均已完成至少一轮
增强候选验收。独立 WebView 的 17 项公开 C 函数、常量、字段和回调生命周期已通过双端验证。
增强运行时已补充 C++ 构造异常链和诊断信息。按全部公开接口和错误语义计算，
尚无包通过完整验收。各库的接口规模与剩余工作量不同，候选包比例不能表示总工作量完成比例。

按已核对的公开 C 函数清单，至少 5 个包已有全量映射。PostgreSQL 为 193/193，
PDFio 为 195/195，LevelDB 为 68/68，独立 WebView 为 17/17，FreeType 两端各为 218/218
（排除 6 个 Apple 专用入口）。统计包括原生适配、
由对象生命周期调用的函数及 xlang 直接声明。还需分别验收运行时分支、类型与字段、
回调、错误及资源寿命。LevelDB 的公开 C++ 接口另行核对。
libusb 的公开函数、内联函数和字节序别名也已逐项对照，Windows 的三个轮询入口
标记为平台不支持，单独列在 [libusb 接口核对](#libusb-2160-公开接口核对) 中。

下表取每个库一份候选报告，按包名和用例路径去重。Windows x64 有 1195 个、Linux x64 有 1193 个
xlang 用例同时通过静态检查、JIT 和独立 AOT。Windows 专有的三项为 RocksDB 列族导入、
索引批次固定读取和 SST 空间管理器。Linux 另有一项旧版 managed 选项拒绝路径测试。
各次验收的运行时版本见对应记录。12 月 18 日至 12 月 19 日重新运行了全部 15 个库的双端候选用例。
原生 C、模拟设备和其他专项检查单独统计。

| 扩展库 | 候选版本与验收记录 | Windows x64 | Linux x64 |
| --- | --- | ---: | ---: |
| YAML | [2.61.0](../dev/release-materials/provenance/extlib-api-parity-yaml-composition-batches-20261227.json) | 189 | 189 |
| LevelDB | [2.32.0](../dev/release-materials/provenance/extlib-api-parity-leveldb-cache-slices-20261230.json) | 72 | 72 |
| MongoDB | [2.27.0](../dev/release-materials/provenance/extlib-api-parity-mongodb-field-conversions-20261222.json) | 105 | 105 |
| MySQL | [2.30.0](../dev/release-materials/provenance/extlib-api-parity-mysql-230-paired-20261228.json) | 103 | 103 |
| PostgreSQL | [2.20.0](../dev/release-materials/provenance/extlib-api-parity-postgresql-text-lengths-20261227.json) | 52 | 52 |
| RabbitMQ | [2.20.1](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-frame-deadlines-20261227.json) | 55 | 55 |
| RocksDB | [2.17.0](../dev/release-materials/provenance/extlib-api-parity-rocksdb-events-20261220.json) | 70 | 68 |
| FreeType | [2.26.0](../dev/release-materials/provenance/extlib-api-parity-freetype-predicates-20261226.json) | 68 | 68 |
| GLAD | [2.15.0](../dev/release-materials/provenance/extlib-api-parity-glad-materials-20261228.json) | 45 | 45 |
| ImGui | [2.36.0](../dev/release-materials/provenance/extlib-api-parity-imgui-markers-20261229.json) | 147 | 147 |
| Jieba | [2.18.0](../dev/release-materials/provenance/extlib-api-parity-jieba-dictionary-edits-20261227.json) | 50 | 50 |
| PDF | [2.21.0](../dev/release-materials/provenance/extlib-api-parity-pdf-palette-filters-20261230.json) | 58 | 58 |
| Sciter | [2.43.1](../dev/release-materials/provenance/extlib-api-parity-sciter-styles-20261228.json) | 127 | 127 |
| 独立 WebView | [2.15.1](../dev/release-materials/provenance/extlib-api-parity-webview-reentry-20261227.json) | 33 | 33 |
| libusb | [2.21.1](../dev/release-materials/provenance/extlib-api-parity-libusb-inquiry-20261230.json) | 21 | 21 |

运行 [`python tools/check_extlib_parity_progress.py`](../tools/check_extlib_parity_progress.py)
可从表中链接的历史记录复核候选版本、逐项结果和总数。加上 `--json` 可查看每个库的
用例数及各平台独有的用例路径。此命令只读取验收记录，未重新执行测试。

## 验证目录清理与旧记录复核

[2026 年 12 月 29 日的清理记录](../dev/release-materials/provenance/extlib-verification-storage-20261229.json)列出 9 个已清理的验证目录和第 25 至 38 批的 14 个重复构建目录。历史报告中的原路径保持不变。若原路径位于已清理的目录，可按 `builds` 中的 `before` 找到对应的 `records`，用相同的相对路径读取保留的记录。先核对 `ledgerRoot` 下清单的 SHA-256，再对照清单中的文件摘要。

[同日补充记录](../dev/release-materials/provenance/extlib-verification-storage-supplement-20261229.json)覆盖 ImGui 和 YAML 的 4 批专项验证。只清理已核对的临时子目录，保留原生探针源码、成功与失败日志、验收报告和候选包。二进制和已核对副本的文件长度合计 47,983,267 字节。此处按文件长度计数，不代表卷上物理空间的变化。

[LevelDB 专项清理记录](../dev/release-materials/provenance/extlib-verification-storage-leveldb-20261229.json)覆盖 3 个验证目录。8 个独立程序合计 8,005,632 字节，已删除。保留 67 份记录，包含首次部分读取静态检查失败的诊断和修复后的验收证据。

[Jieba 专项清理记录](../dev/release-materials/provenance/extlib-verification-storage-jieba-20261229.json)保留了 162 份源码、脚本和验证记录。校验后删除 9 个验证程序和 3 个临时动态库副本，文件长度合计 65,103,444 字节。副本与保留的 3 个原件逐字节一致。

[Jieba 旧版兼容性验证清理记录](../dev/release-materials/provenance/extlib-verification-storage-legacy-20261229.json)覆盖 2.13 至 2.17 的四轮对照。逐组核对 37、40、43 和 45 个程序，每份程序及两个工作副本哈希相同。保留五个版本的原始动态库、六份小型输入和文件哈希，清理 495 个程序文件和 8 份动态库副本，文件长度共 530,309,483 字节。本次未重跑旧版测试。

[扩展库临时测试目录清理记录](../dev/release-materials/provenance/extlib-verification-storage-fixtures-20261229.json)覆盖 11 个旧的临时目录。按测试或范例路径及程序引用的动态库核对了 294 个验证程序，按哈希核对了 60 份依赖库、引擎与字体副本。保留 20 个小型输入或输出文件和逐项哈希，清理文件的长度共 457,249,311 字节。程序归属核对不代表测试通过。

[Sciter 运行验证记录](../dev/release-materials/provenance/extlib-verification-storage-sciter-20261229.json)核对了 6 个隔离目录中的 16 个程序和 15 份运行库、引擎副本。程序与源码均按原测试记录的哈希核对，依赖副本与保留的原件一致。
[Sciter ABI 检查记录](../dev/release-materials/provenance/extlib-verification-storage-sciter-abi-20261229.json)另核对 13 个目录的 26 个探测程序，每对程序分别与 277 个经典接口名称和 278 个标准接口名称匹配。两批共保留 166 个小文件，包括生成的 C++ 源码、接口清单和日志。清理的程序与依赖副本共 260,868,291 字节。

[FreeType 清理记录](../dev/release-materials/provenance/extlib-verification-storage-freetype-20261230.json)覆盖 8 个目录。4 个原生测试程序与 2.28.0 验收记录一致。另一个字体流试验程序的摘要不同，未将它计入验收。两个预览包中的动态库分别与各自的清单一致，521 份重复文件与保留的候选包逐一比对。共清理 25,161,463 字节，保留了 5 份有差异的源码、说明和清单。

运行 `python tools/check_extlib_verification_storage.py` 可核对各份索引中 `builds` 列出的清单、保留记录及可比对的候选包原件。若连同候选包迁移了记录，按各份索引中的 `ledgerRoot` 分组，指定索引路径并传入对应的 `--ledger-root 新的清单目录`。已删除的构建产物只能核对清理前登记的摘要格式和字节数合计，无法再次按原文件计算摘要。此检查不需要重新创建原验证目录。

临时编译产物只保留删除前的大小与摘要。复测时要从对应提交重新编译。重复构建的 47,334 个文件已与交付副本逐个比对，复核交付文件请使用各批次报告的 `localDirectory`。新一轮复建在比对结束后自动删除临时副本。服务测试只清理本任务创建且已停止的临时实例数据。

## LevelDB 2.32.0 双端切片与缓存验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-leveldb-cache-slices-20261230.json)覆盖每端 72 个主程序，含 32 个范例。两端使用 LevelDB 1.23，逐一核对相同的 80 份源码输入和各自的运行库。[拣货位置查询](../lib/bindings/kv_native/examples/bin_lookup.xl)在删除缓存项后继续读取先前借出的句柄。测试也检查空切片、内嵌零字节、替换旧条目和删除回调的调用次数。

每端另行验证 8 项原生测试、C++ 文件提供器和后台加载器。提供器程序通过静态检查、JIT 和独立 AOT。所有权、后台线程和模块卸载后的行为分别核对，未穷举引擎内部的分配失败。数据库字段切片属于更新的 2.33.0，未计入这次双端结果。

## PDFio 2.21.0 双端颜色表解码验收

[Windows 和 Linux x64 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-palette-filters-20261230.json)覆盖每端 58 个主程序，含 21 个范例。两端的 69 份源码输入相同，PDFio 1.6.6 的 195 个公开函数都有生成代码调用点，其中 146 个有直接声明，49 个由适配器调用。

[充电负荷图](../lib/bindings/pdf/examples/load_band.xl)让图表和图例共用颜色表，16 个时段中有 3 个达到峰值。Windows 使用 PDFium 核对了 32 个颜色样本，并用 Poppler 对照整页。Linux 在隔离虚拟机中验证解码及错误路径。独立查看器的渲染对照只在 Windows 执行。

## libusb 2.21.1 双端存储查询与异步分配验收

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-libusb-inquiry-20261230.json)覆盖每端 21 个常规程序，含 10 个范例。另有 26 个模拟后端程序，与常规套件共用一个事件锁测试。加上单独运行的[只读存储查询](../lib/bindings/libusb/examples/storage_inquiry.xl)，每端去重后有 47 个程序。两端都通过了静态检查、JIT 和独立 AOT。14 种存储场景逐项核对成功响应、错误原因和资源释放阶段。原生测试另覆盖 23 个分配失败位置、回调所有权和提交回滚。

Linux 使用 libusb 1.0.29，在禁用网络的 QEMU 中复验虚拟数位板、只读磁盘和静音音频设备。等时传输完成 8 个包，每包 192 字节。Windows 使用 1.0.30，原厂库对存储范例仅验证未选择设备时的退出提示。Windows 仍缺少 3 个轮询接口。两端都未接入实体外设，不能据此推断真实设备的时序或吞吐量。

## ImGui 2.36.0 双端绘制标记验收

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-imgui-markers-20261229.json)覆盖每端 147 个程序，含 41 个范例。静态检查、JIT 和独立 AOT 均通过。两端的 149 份源码、4 个公共头文件及用例列表逐项相同。[通道状态采样](../lib/bindings/imgui/examples/zone_capture.xl)在同一帧的两个标记处分别取样，确认第二条通道从可通行变为关闭。

两端都检查了 OpenGL 标记回调出错后的恢复。原生测试在两个优化级别下检查未对齐数据、非本库回调和中途取消。Linux 使用不联网的 QEMU、Xvfb 和 Mesa 22.3.6 llvmpipe，另复测 35 个 JIT 程序，并对编辑存储、绘制、选项和剪贴板执行地址、未定义行为与泄漏检查。软件渲染结果不能代表所有硬件驱动。

## GLAD 2.15.0 双端材质和程序输入验收

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-glad-materials-20261228.json)覆盖每端 45 个程序，其中 18 个为范例。两端通过静态检查、JIT 和独立 AOT，48 份 xlang 源码和 3 个公共头文件逐字节一致。[材质预览](../lib/bindings/glad/examples/material_check.xl)拒绝颜色类型不符的新程序后，在两端都读回旧材质的绿色像素。Linux 另复测 28 个程序并通过带地址、未定义行为和泄漏检查的原生测试。

两端使用 GLAD 2.0.8 MX。Windows 使用 GLFW 3.5.1，Linux 使用 GLFW 3.4 和 Xvfb 下的 Mesa 22.3.6 llvmpipe 软件渲染。测试入口在两端核对了 2,975 个命令、9,821 个参数位置、5,636 个常量以及相同的 619 个扩展名称。硬件对各项命令的支持仍取决于设备和驱动。

## MySQL 2.30.0 双端线程与连接验收

[双端记录](../dev/release-materials/provenance/extlib-api-parity-mysql-230-paired-20261228.json)覆盖每端 103 个程序，含 32 个范例。两端的 114 份源码文件统一换行后内容一致。[标签工单](../lib/bindings/mysql/examples/label_workers.xl)演示工作线程的初始化和清理。另在 Windows 重复运行 55 项、Linux 重复运行 52 项，包含批量执行、待取结果和连接属性等检查。原生分配失败与语句清理测试单列。

Windows 使用 MariaDB Connector/C 3.4.11，Linux 使用 3.4.9。首次 Linux 测试中，临时服务拒绝 TLS 连接。复测在禁用外网的虚拟机中使用单独的限 TLS 账号，连接用例和全套测试通过。仅复测结果计入上表。未连接生产服务，Windows 2.31.0 的维护功能另行验收。

## Sciter 2.43.1 双端样式与窗口验收

[双端记录](../dev/release-materials/provenance/extlib-api-parity-sciter-styles-20261228.json)覆盖每端 127 个程序，保留 2.29.2 的全部用例，新增 39 个程序，其中 14 个是范例。[库位容量图](../lib/bindings/sciter/examples/dock_chart.xl)按 18 个已占用、总计 24 个位置计算并绘制 75% 的占用率。Windows 使用独立桌面，Linux 使用无网卡虚拟机和 Xvfb。两端分别实测了两套 SDK 的函数表，保留空指针和平台未声明项的差异。

关闭最后一个窗口后再打开窗口，经典引擎在 Windows 清除主样式，在 Linux 保留宽度、高度和左内边距。标准引擎在两端均保留这三个属性。EGL 查询可能为未知名称返回非空地址，测试只核对查询与借用规则，未验证 EGL 表面绘制。此前 Linux 失败的版本未计入。

## RabbitMQ 2.20.1 双平台验收

[双平台记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-frame-deadlines-20261227.json)核对了 96 份 Linux 构建输入。Windows 和 Linux 各有 55 个程序通过静态检查、JIT 和独立 AOT，其中 21 个是范例。新增的[包裹路由](../lib/bindings/rabbitmq/examples/parcel_headers.xl)和缓冲区测试覆盖消息头的长度计算、连续编码与剩余空间不足时的数据保护。两端都核对了 114 个函数的调用路径和 186 个常量。

两端使用独立的本地消息服务，Linux 虚拟机没有外部网卡。原生帧测试用可控时钟检查超时和重试。2.20.0 的 Linux 测试最终返回失败，未计入。2.20.1 通过所有分组且最终返回成功。Windows 测试通过后，管理工具等待服务关闭超时，随后检查确认服务进程已退出。尚未验证跨机集群和故障转移。

## YAML 2.61.0 双端分批处理验收

[双端记录](../dev/release-materials/provenance/extlib-api-parity-yaml-composition-batches-20261227.json)覆盖每端 189 个程序，其中有 62 个范例。与 2.39.0 的对照表相比，两端各增加 65 个程序，原有用例均保留。另有 4 组原生检查，包括 256 个常量。Linux 在无网卡虚拟机内运行，原生分配失败测试通过 ASan、UBSan 和泄漏检查。

[分批清点](../lib/bindings/yaml/examples/manifest_slices.xl)跳过归档记录，每批最多处理四个原始事件，得到 12 箱有效货物。批次上限控制事件数，无法保证耗时。两端源码与原生检查文件的哈希一致。按 2.61.0 的映射表复核了 513 个声明和 124 个关联测试文件，其中仍有 48 个声明标为受限。2.62.0 的别名解析验收另计。

## PostgreSQL 2.20.0 双端文本长度验收

[双端记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-text-lengths-20261227.json)覆盖每端 52 个程序，其中有 21 个范例，均通过静态检查、JIT 和独立 AOT。两端各核对了 102 个常量和 10 组原生测试。[扫描标签](../lib/bindings/postgresql/examples/scanner_labels.xl)区分普通标签、含零字节的标签和 NULL，避免本地构造的结果在第一个零字节处截断。服务端的文本输入限制保持不变。

Windows 使用 libpq 18.7，Linux 使用 libpq 18.6，两端分别连接隔离的 PostgreSQL 18.6 服务。Linux 在无网卡的 QEMU 虚拟机内运行，额外验证了 glibc 分配失败。OAuth 使用测试验证器，未接入外部身份提供商或 GSS 服务。

## 2026-12-30 第四十一批本地候选包

[第四十一批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261230-41.json)对应 Windows 1,195 项、Linux 1,193 项。LevelDB 更新到 2.32.0，PDFio 更新到 2.21.0。另 13 个库与第四十批逐文件一致。每端有 412 个范例和 427 个有效本地链接。两次组装所得的同平台 ZIP、文件索引和验收清单逐字节一致。归档保存在 `E:/xlang-ext15-20261221/candidates-20261230-41/`。用于比对的第二份构建和运行临时目录均已删除。

Windows 合并包的 412 个范例通过静态检查，其中 240 个离线范例通过 JIT 和独立 AOT。运行后再次校验归档。Linux 合并包沿用逐库验收记录。此批没有覆盖更新的 Windows 单端版本，也未修改安装目录或对外发布。

## 2026-12-30 第四十批本地候选包

[第四十批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261230-40.json)对应 Windows 1,168 项、Linux 1,166 项。libusb 更新到 2.21.1，另外 14 个库与第三十九批逐文件相同。每端包含 401 个范例和 416 个有效本地链接。两次组装的同平台 ZIP、文件索引和验收清单逐字节一致。归档保存在 `E:/xlang-ext15-20261221/candidates-20261230-40/`，用于比对的第二份构建目录已删除。

Windows 合并目录的 401 个范例均通过静态检查。15 个库共 229 个离线范例通过 JIT 和独立 AOT。运行后再次校验了归档。Linux 合并包采用逐库验收结果。两端各有 8 个 USB 范例通过模拟后端验证。其中 2 个还在 Linux 上用 QEMU 虚拟设备验证，分别检查描述符和只读存储查询。Windows 的原厂库只验证了未选择存储设备时的退出提示。未验收实体硬件，未替换安装目录或对外发布。

## 2026-12-29 第三十九批本地候选包

[第三十九批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261229-39.json)对应 Windows 1,168 项、Linux 1,166 项。ImGui 更新到 2.36.0，另外 14 个库与第三十八批逐文件相同。每端包含 401 个范例和 416 个有效本地链接。两次组装的同平台 ZIP、文件索引和验收清单逐字节一致。归档保存在 `E:/xlang-ext15-20261221/candidates-20261229-39/`，用于比对的第二份构建目录已删除。

Windows 合并目录的 401 个范例均通过静态检查。15 个库共 229 个离线范例通过 JIT 和独立 AOT。运行后再次校验了归档。Linux 合并包采用逐库验收结果。USB 范例中 Windows 的 7 个和 Linux 的 6 个只通过模拟设备测试，存储查询另在 Linux 上用只读 QEMU 存储验证，Windows 只验证了无设备时安全退出。未验收实体硬件，未替换安装目录或对外发布。

## 2026-12-28 第三十八批本地候选包

[第三十八批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261228-38.json)对应 Windows 1,139 项、Linux 1,137 项。GLAD 更新到 2.15.0，另外 14 个库与第三十七批逐文件相同。每端包含 392 个范例和 407 个有效本地链接。两次组装的同平台 ZIP、文件索引和验收清单逐字节一致。归档保存在 `E:/xlang-ext15-20261221/candidates-20261228-38/`。

Windows 合并目录的 392 个范例均通过静态检查。15 个库共 222 个离线范例通过 JIT 和独立 AOT。GLAD 材质绘制由单库套件验证。运行后再次校验了归档。Linux 合并包采用逐库验收结果。USB 范例中 Windows 的 7 个和 Linux 的 6 个只通过模拟设备测试，存储查询另在 Linux 上用只读 QEMU 存储验证，Windows 只验证了无设备时安全退出。未验收实体硬件，未替换安装目录或对外发布。

## 2026-12-28 第三十七批本地候选包

[第三十七批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261228-37.json)对应 Windows 1,129 项、Linux 1,127 项。MySQL 更新到 2.30.0，另外 14 个库与第三十六批逐文件相同。每端包含 388 个范例和 403 个有效本地链接。两次组装的同平台 ZIP、文件索引和验收清单逐字节一致。归档保存在 `E:/xlang-ext15-20261221/candidates-20261228-37/`。

Windows 合并目录的 388 个范例均通过静态检查。15 个库共 222 个离线范例通过 JIT 和独立 AOT，新增 MySQL [标签工单](../lib/bindings/mysql/examples/label_workers.xl)。运行后再次校验了归档。Linux 合并包采用逐库验收结果。USB 范例中 Windows 的 7 个和 Linux 的 6 个只通过模拟设备测试，Linux 存储查询另用 QEMU 验证。未验收实体硬件，未替换安装目录或对外发布。

## 2026-12-28 第三十六批本地候选包

[第三十六批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261228-36.json)对应 Windows 1,120 项、Linux 1,118 项。Sciter 更新到 2.43.1，另外 14 个库与第三十五批逐文件相同。每端有 385 个范例和 400 个有效本地链接。两次组装的同平台 ZIP、文件索引和验收清单逐字节一致，文件保存在 `E:/xlang-ext15-20261221/candidates-20261228-36/`。

Windows 合并目录的 385 个范例全部通过静态检查，15 个库的 221 个离线范例通过 JIT 和独立 AOT，新增 Sciter 的[包装进度](../lib/bindings/sciter/examples/packing_strip.xl)和[货架指示灯](../lib/bindings/sciter/examples/shelf_lights.xl)。Linux 归档使用逐库验收结果。USB 范例中 Windows 有 7 个、Linux 有 6 个仅通过模拟后端验收，存储查询另在 Linux 使用 QEMU 验证。未验收实体设备，未替换安装目录或对外发布。

## 2026-12-27 第三十五批本地候选包

[第三十五批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261227-35.json)对应 Windows 1,081 项、Linux 1,079 项。本批将 RabbitMQ 更新到两端均通过验收的 2.20.1，其余 14 个包与第三十四批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261227-35/`。每端核对了 371 个范例和 386 个本地链接。两次独立组装的 ZIP、文件索引及验收清单逐字节相同。

Windows 合并目录的 371 个范例均通过静态检查。14 个库的 219 个离线范例通过 JIT 和独立 AOT，包括 [RabbitMQ 包裹消息头](../lib/bindings/rabbitmq/examples/parcel_headers.xl)。Linux 归档沿用逐库验收记录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟后端运行。本批存储查询在 Linux 使用 QEMU，Windows 只检查未指定设备时的退出提示。两端均未验收实体硬件。未替换安装目录或对外发布。

## 2026-12-27 第三十四批本地候选包

[第三十四批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261227-34.json)对应 Windows 1,079 项、Linux 1,077 项。本批将 YAML 更新到双端验收过的 2.61.0，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261227-34/`，每端均核对 370 个范例和 385 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 370 个范例通过静态检查，14 个库的 218 个离线范例通过 JIT 和独立 AOT。本批新增的 22 个 YAML 范例均已纳入离线复测。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-27 第三十三批本地候选包

[第三十三批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261227-33.json)对应 Windows 1,014 项、Linux 1,012 项。本批将 PostgreSQL 更新到双端验收过的 2.20.0，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261227-33/`，每端均核对 348 个范例和 363 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 348 个范例通过静态检查，14 个库的 196 个离线范例通过 JIT 和独立 AOT。新纳入的扫描标签范例使用本地构造的结果集，离线复测不依赖数据库服务。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-27 第三十二批本地候选包

[第三十二批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261227-32.json)对应 Windows 1,012 项、Linux 1,010 项。本批将独立 WebView 更新到双端验收过的 2.15.1，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261227-32/`，每端均核对 347 个范例和 362 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 347 个范例通过静态检查，14 个库的 195 个离线范例通过 JIT 和独立 AOT。新增的批次签收范例需要图形环境，已在两个平台的独立 WebView 套件中运行。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-27 第三十一批本地候选包

[第三十一批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261227-31.json)对应 Windows 1,010 项、Linux 1,008 项。本批将 Jieba 更新到双端验收过的 2.18.0，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261227-31/`，每端均核对 346 个范例和 361 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 346 个范例通过静态检查，14 个库的 195 个离线范例通过 JIT 和独立 AOT，其中新增了货位编码、术语导入、路线快照、扫描枪字段和包装标签五个范例。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-27 第三十批本地候选包

[第三十批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261227-30.json)对应 Windows 997 项、Linux 995 项。本批将 ImGui 更新到双端验收过的 2.29.0，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261227-30/`，每端均核对 341 个范例和 356 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 341 个范例通过静态检查，14 个库的 190 个离线范例通过 JIT 和独立 AOT，其中新增了装箱尺寸、复盘数量、发货菜单、发货确认、月台历史、月台负载、工位布局和工位色标八个范例。质检取样需要桌面窗口，在逐包验收中运行。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-26 第二十九批本地候选包

[第二十九批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261226-29.json)对应 Windows 957 项、Linux 955 项。本批将 FreeType 更新到双端验收过的 2.26.0，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261226-29/`，每端均核对 332 个范例和 347 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 332 个范例通过静态检查，14 个库的 182 个离线范例通过 JIT 和独立 AOT，其中新增了字体切片、字体菜单和字形预览三个范例。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-26 第二十八批本地候选包

[第二十八批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261226-28.json)对应 Windows 946 项、Linux 944 项。本批将 LevelDB 更新到双端验收过的 2.24.0，其余 14 个包与上一批逐文件相同。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261226-28/`，每端均核对 329 个范例和 344 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 329 个范例通过静态检查，14 个库的 179 个离线范例通过 JIT 和独立 AOT，其中新增了盘点、货架查询、收货日志、库存备注和补货表五个范例。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-26 第二十七批本地候选包

[第二十七批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261226-27.json)对应 Windows 932 项、Linux 930 项。本批将 PDFio 更新到双端验收过的 2.18.0，其余 14 个包与上一批逐文件相同。组装工具新增核对独立 WebView 宿主测试的输入文件，每端比上批多核对 6 个文件。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261226-27/`，每端均核对 324 个范例和 339 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 324 个范例通过静态检查，14 个库的 174 个离线范例通过 JIT 和独立 AOT，其中新增了底片校样、仓位容量图和座位预订变化三个范例。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-25 第二十六批本地候选包

[第二十六批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261225-26.json)对应 Windows 923 项、Linux 921 项。本批将 MySQL 更新到双端验收过的 2.27.0，其余 14 个包与上一批一致。两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261225-26/`，每端均核对 321 个范例和 336 个本地链接。两次组装得到的压缩包、文件索引和验收清单逐字节一致。

Windows 合并目录的 321 个范例通过静态检查，14 个库的 171 个离线范例通过 JIT 和独立 AOT，其中新增了 MySQL 文本行解析范例。Linux 包使用逐库验收记录，本批没有重跑合并目录。Windows 有 7 个、Linux 有 6 个 USB 范例仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，Windows 仅检查无设备时的退出提示。两端均未完成实体硬件验收。未替换安装目录或对外发布。

## 2026-12-25 第二十五批本地候选包

[第二十五批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261225-25.json)对应 Windows 917 项、Linux 915 项。本批纳入 PostgreSQL 2.19.0、RabbitMQ 2.19.0 和 GLAD 2.11.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261225-25/`，每端均核对 319 个范例和 334 个链接。Windows 目录的 319 个范例通过静态检查，其中 14 个库的 170 个离线范例通过 JIT 和独立 AOT。安装目录保持原样。

原来源清单已不可用。使用已核验的解压目录重建来源清单并重新组装，两个 ZIP、文件索引和验收清单的 SHA-256 均与首轮相同。USB 范例中，Windows 有 7 个、Linux 有 6 个仅在模拟设备上通过。只读存储查询在 Linux 使用 QEMU，在 Windows 仅验证无设备时的退出提示，尚缺实体硬件验收。

## 2026-12-22 第二十四批本地候选包

[第二十四批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261222-24.json)对应 Windows 891 项、Linux 889 项。此次纳入 MongoDB 2.27.0 和 MySQL 2.25.1。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261222-24/`，每端 310 个范例和 325 个链接均已核对。Windows 归档目录中的 310 个范例已通过静态检查，170 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-22 第二十三批本地候选包

[第二十三批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261222-23.json)对应 Windows 821 项、Linux 819 项。此次纳入独立 WebView 2.13.0 和 YAML 2.39.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261222-23/`，每端 287 个范例和 302 个链接均已核对。Windows 归档目录中的 287 个范例已通过静态检查，159 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-22 第二十二批本地候选包

[第二十二批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261222-22.json)对应 Windows 804 项、Linux 802 项。此次纳入 ImGui 2.20.0 和 Sciter 2.29.2。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261222-22/`，每端 281 个范例和 296 个链接均已核对。Windows 归档目录中的 281 个范例已通过静态检查，154 个离线范例通过 JIT 和独立 AOT。首次并行复测在 RocksDB 的 `check_buffers.xl` 上报告编译器存储分配失败，使用同一批文件串行重跑全部通过。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-22 第二十一批本地候选包

[第二十一批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261222-21.json)对应 Windows 787 项、Linux 785 项。此次纳入 Sciter 2.29.1 和独立 WebView 2.12.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261222-21/`，每端 276 个范例和 291 个链接均已核对。Windows 归档目录中的 276 个范例已通过静态检查，151 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第二十批本地候选包

[第二十批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-20.json)对应 Windows 755 项、Linux 753 项。此次纳入 PDF 2.15.0 和 Jieba 2.13.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `E:/xlang-ext15-20261221/candidates-20261221-20/`，每端 266 个范例和 281 个链接均已核对。Windows 归档目录中的 266 个范例已通过静态检查，151 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第十九批本地候选包

[第十九批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-19.json)对应 Windows 746 项、Linux 744 项。此次纳入 LevelDB 2.18.0 和 YAML 2.34.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261221-19/`，每端 263 个范例和 278 个链接均已核对。Windows 归档目录中的 263 个范例已通过静态检查，148 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第十八批本地候选包

[第十八批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-18.json)对应 Windows 690 项、Linux 688 项。此次纳入 FreeType 2.23.0、MySQL 2.19.1 和 RabbitMQ 2.17.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261221-18/`，每端 244 个范例和 259 个链接均已核对。Windows 归档目录中的 244 个范例已通过静态检查，129 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第十七批本地候选包

[第十七批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-17.json)对应 Windows 634 项、Linux 632 项。此次纳入 GLAD 2.7.0 和 ImGui 2.15.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261221-17/`，每端 227 个范例和 242 个链接均已核对。Windows 归档目录中的 227 个范例已通过静态检查，122 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第十六批本地候选包

[第十六批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-16.json)对应 Windows 600 项、Linux 598 项。此次纳入 PostgreSQL 2.16.0 和独立 WebView 2.11.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261221-16/`，每端 218 个范例和 233 个链接均已核对。Windows 归档目录中的 218 个范例已通过静态检查，115 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第十五批本地候选包

[第十五批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-15.json)对应 Windows 582 项、Linux 580 项。此次纳入 LevelDB 2.16.0、Jieba 2.11.0 和 PDF 2.14.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261221-15/`，每端 212 个范例和 227 个链接均已核对。Windows 归档目录中的 212 个范例已通过静态检查，114 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-21 第十四批本地候选包

[第十四批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261221-14.json)对应 Windows 563 项、Linux 561 项。此次更新 RocksDB 2.17.0 和 MongoDB 2.11.0。归档后新通过的 LevelDB 2.16.0 留待下一批纳入。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261221-14/`，每端 205 个范例和 220 个链接均已核对。Windows 归档目录中的 205 个范例已通过静态检查，107 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-20 第十三批本地候选包

[第十三批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261220-13.json)对应 Windows 552 项、Linux 550 项。此次更新 RocksDB 2.16.0、YAML 2.17.0 和 ImGui 2.8.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261220-13/`，每端 202 个范例和 217 个链接均已核对。Windows 归档目录中的 202 个范例已通过静态检查，105 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-20 第十二批本地候选包

[第十二批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261220-12.json)对应 Windows 538 项、Linux 536 项。此次更新 libusb 2.19.0 和 RocksDB 2.15.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261220-12/`，每端 197 个范例和 212 个链接均已核对。Windows 归档目录中的 197 个范例已通过静态检查，101 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

USB 只读存储范例在 Linux 使用 QEMU 设备，在 Windows 仅检查未指定环境时提示退出。模拟设备及虚拟音频的记录不能替代实体硬件验收。

## 2026-12-20 第十一批本地候选包

[第十一批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261220-11.json)对应 Windows 533 项、Linux 531 项。此次更新 RabbitMQ 2.15.0 和 ImGui 2.7.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261220-11/`，每端 194 个范例和 209 个链接均已核对。Windows 归档目录中的 194 个范例已通过静态检查，99 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

## 2026-12-20 第十批本地候选包

[第十批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261220-10.json)对应 Windows 527 项、Linux 525 项。此次更新 YAML 2.15.0 和 RocksDB 2.14.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261220-10/`，每端 191 个范例和 206 个链接均已核对。Windows 归档目录中的 191 个范例已通过静态检查，98 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

## 2026-12-20 第九批本地候选包

[第九批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261220-09.json)对应 Windows 518 项、Linux 516 项。此次更新 YAML 2.13.0、MongoDB 2.9.0 和独立 WebView 2.8.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261220-09/`，每端 188 个范例和 203 个链接均已核对。Windows 归档目录中的 188 个范例已通过静态检查，95 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

## 2026-12-20 第八批本地候选包

[第八批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261220-08.json)对应 Windows 505 项、Linux 503 项。此次更新 Jieba 2.8.0、LevelDB 2.14.0、GLAD 2.5.0 和 MySQL 2.8.0。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261220-08/`，每端 184 个范例和 199 个链接均已核对。Windows 归档目录中的 184 个范例已通过静态检查，93 个离线范例通过 JIT 和独立 AOT。运行后复核了归档和解压目录。安装目录保持原样。

## 2026-12-19 第七批本地候选包

[第七批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-07.json)对应 Windows 493 项、Linux 491 项。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261219-07/`，每端有 179 个范例，已核对各 194 个链接和归档摘要。
Windows 目录中的 179 个范例通过静态检查，其中 91 个离线范例通过 JIT 和独立 AOT，输出符合预期。运行前后归档校验均通过。
本批更新了 Sciter 2.20.0、MongoDB 2.7.0、PostgreSQL 2.13.0 和 YAML 2.11.0。后续候选版本单独存放，未替换安装目录。

## 2026-12-19 第六批本地候选包

[第六批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-06.json)对应 Windows 480 项、Linux 478 项。
两个 ZIP 和各自的 `EXAMPLES.md` 位于 `build/ext15/candidates-20261219-06/`，每端有 175 个范例，已逐一核对各 190 个链接和归档摘要。
Windows 合并目录中的 175 个范例通过静态检查，其中 90 个离线范例通过 JIT 和独立 AOT 并核对输出，运行前后归档校验均通过。
本批包含 ImGui 2.6.0 和 FreeType 2.19.0。尚未通过双端验收的更新留在单独的构建目录中。

## 2026-12-19 第五批本地候选包

[第五批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-05.json)对应 Windows 465 项、Linux 463 项。
在第四批基础上更新 YAML、LevelDB、MongoDB、RocksDB 和 Jieba。两个 ZIP 及各自的 `EXAMPLES.md` 在
`build/ext15/candidates-20261219-05/`。每端有 169 个范例，已验证各 184 个链接与文件摘要。
Windows 对全部范例做了静态检查，并从组包目录重新运行区域筛选、客户备注、读取开销、词典审核和设备名解码。
这五个范例的 JIT 与独立 AOT 输出均符合预期，运行前后已验证归档。

```powershell
python tools/assemble_extlib_candidates.py --verify build/ext15/candidates-20261219-05
```

## 2026-12-19 第四批本地候选包

[第四批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-04.json)对应 Windows 449 项、Linux 447 项。
在第三批基础上更新 YAML、MySQL、RabbitMQ、GLAD、ImGui、Sciter 和独立 WebView。
两个 ZIP 和各自的 `EXAMPLES.md` 保存在 `build/ext15/candidates-20261219-04/`。每个平台都有 164 份范例，
其中 Windows 有 7 份、Linux 有 6 份仅在模拟 USB 设备上验证，Linux 的 `descriptor_deadline` 另测了 QEMU 数位板。
已检查两端各 179 个链接及文件摘要。Windows 从组包目录运行副本数检查、发货便笺和纹理过滤范例后再次校验归档。
候选包供本地验证，未替换交付目录或对外发布。

```powershell
python tools/assemble_extlib_candidates.py --verify build/ext15/candidates-20261219-04
```

## 2026-12-19 第三批本地候选包

[第三批归档记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-03.json)
对应 Windows 425 项、Linux 423 项。两个 ZIP 和各自的范例索引保存在
`build/ext15/candidates-20261219-03/`。每个平台各 157 份范例，
其中 Windows 有 7 份、Linux 有 6 份仅在 USB 模拟设备上验证。
Linux 另有 1 份同时验证 QEMU 数位板。已检查所有范例链接和文件摘要。
Windows 从组包目录运行 YAML 清单、库存校验和 ImGui 补货清单后再次复核归档。
此次仅生成本地候选包，未替换正式交付目录。

```powershell
python tools/assemble_extlib_candidates.py --verify build/ext15/candidates-20261219-03
```

## 2026-12-19 第二批本地候选包

[归档及输入记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-02.json)对应 Windows 401 项和 Linux 399 项的候选快照。
`build/ext15/candidates-20261219-02/` 内有两个 ZIP，每个平台各 150 份范例。
Windows 有 7 份、Linux 有 6 份只使用 USB 模拟设备。Linux 的 `descriptor_deadline` 还通过了 QEMU 数位板测试。
已核对全部范例索引链接、归档和文件摘要，并在 Windows 从组包目录运行 YAML 清单和库存校验范例。
各库后续新增的版本以表格为准。未对外发布。

```powershell
python tools/assemble_extlib_candidates.py --verify build/ext15/candidates-20261219-02
```

## 2026-12-19 第一批本地候选包

[组包记录](../dev/release-materials/provenance/extlib-api-parity-candidates-20261219-01.json)
固定了本批 15 个包的版本、来源、归档和逐文件清单的 SHA-256。此快照保持原样，
后续版本以进度表为准。两个 ZIP 均位于 `build/ext15/candidates-20261219-01/`，
各自包含 `EXAMPLES.md` 和 `extlibs/`。每端有 136 个范例，其中 6 个仅使用 USB 模拟设备。
组包检查逐文件核对目录、清单和压缩包，执行结果来自对应版本的验收记录。

```powershell
python tools/assemble_extlib_candidates.py --verify build/ext15/candidates-20261219-01
$env:XLANG_PACKAGE_PATH = (Resolve-Path ./build/ext15/candidates-20261219-01/win_x64/extlibs).Path
release/win_x64/xl.exe run "$env:XLANG_PACKAGE_PATH/yaml/examples/manifests.xl"
```

在独立终端中运行上面的示例，预期汇总为 `2 services, 3 images`。
需要数据库、消息队列、图形后端或设备的范例请先查看包内说明，准备隔离的测试环境。
候选包仅保留在本地，未替换交付树或发布到更新渠道。

### 同时导入全部扩展库

[联合导入程序](../test/fixtures/extlib_imports/all15.xl)在上述 Windows 快照使用独立构建的编译器，
通过静态检查、JIT 和独立 AOT。独立目录中放置程序及各包 native 目录的 47 个 DLL，
清除开发环境搜索路径后执行，预期输出为 `all 15 imports ok`。
[集成记录](../dev/release-materials/provenance/extlib-api-parity-combined-imports-20261219.json)
单独统计，不计入各库测试总数。该程序只验证共存及加载，不调用外部服务。

同一输入下，两次 `xl cgen` 生成的 4,252,324 字节 C 代码相同。使用有序函数范围快速查找、
在类型和指令种类匹配后再检查可达性，单次测量从 804.516 秒降至 48.547 秒。
乱序范围未命中时仍执行原扫描。耗时仅代表本次 Windows 测试环境和这批候选包。

## 上游基线

| 包 | 对照基线 | 首批需要补齐的公开功能 |
| --- | --- | --- |
| `yaml` | libfyaml 0.9.6 的 `libfyaml.h` 与公开子头 | 事件、令牌、文档编辑、标签与别名、回调输入输出、路径查询和发射选项 |
| `leveldb` | LevelDB 1.23 `leveldb/c.h` 与公开 C++ 接口 | 属性、压实与修复、比较器、过滤器、缓存、环境和完整读写选项 |
| `rocksdb` | Windows 11.1.1、Linux 9.11.2 的公开头 | 列族、事务、合并运算符、检查点、备份、外部 SST、批写和选项 |
| `mongodb` | MongoDB C Driver 2.5.10 的 libmongoc、libbson | BSON 类型及构建、客户端池、扩展 CRUD、会话、事务、监视流和 GridFS |
| `mysql` | Windows MariaDB Connector/C 3.4.11、Linux 3.4.9（Ubuntu libmariadb3 1:11.8.6-5ubuntu0.1） | 预处理语句、参数和结果类型、异步调用、事务、元数据和连接选项 |
| `postgresql` | libpq Windows 18.7、Linux 18.6 | 非阻塞连接与查询、参数化与预处理、流水线、COPY、通知和 Large Object |
| `rabbitmq` | rabbitmq-c 基线 Windows 0.18.1、Linux 0.15.0，TLS 候选包双端统一为 0.18.1 | TLS、确认和退回、协议方法与属性、消费及重连时的状态处理 |
| `freetype` | Windows 2.15.0、Linux 2.14.2 的公开头 | 字体和字符映射、轮廓、字距、变体、颜色、缓存和流 |
| `glad` | GLAD 2.0.8 的 API 注册表和生成器，及已交付 GLFW | API 配置、生成后的入口与扩展、共享与外部加载上下文 |
| `imgui` | Dear ImGui 1.92.5 和同批 Dear Bindings 的公开接口 | 控件族、输入、字体、绘制命令和渲染后端接入 |
| `jieba` | CppJieba 5.6.7 的分词、词典和提取接口 | 词性、关键词、HMM 及限长分词、用户词典和模型配置 |
| `pdf` | PDFio 1.6.6 的 `pdfio.h` 和 `pdfio-content.h` | 对象模型、页面内容流、图形、字体、图像、加密、密码和权限 |
| `sciter` | ABI 9 经典 TIScript SDK、ABI 10 标准 JavaScript 6.0.5.7 | DOM、事件、脚本值、资源及宿主交互，按照各自 ABI 分别验收 |
| `webview` | webview 0.12.0 `webview.h` | 宿主嵌入、原生句柄、GUI 调度、绑定管理和版本信息 |
| `libusb` | Windows 1.0.30、Linux 1.0.29 的 `libusb.h` | 配置描述符、控制及中断传输、异步与取消、事件和热插拔 |

表内功能用于定位开发起点。最终验收使用各包逐项的上游声明映射。
[YAML 函数对照表](extlib-yaml-api.md)按功能列出 513 个公开声明和相关用例，并标出受限入口及缺口。
使用 `python tools/check_yaml_mapping.py` 核对清单。验收状态仍以对应平台的逐包记录为准。

独立 `webview` 由自己的包交付，`xui.WebView` 由 XUI 管理。

使用 [头文件目录工具](../tools/catalog_extlib_header.py) 提取锁定 SDK 的声明。
`--sdk-root` 指定 SDK 根目录，`--header` 指定要编译并检查的公开头，
`--public-root` 纳入公开头引用的下级目录。使用 `--target` 选择目标平台，
并用 `-I` 提供该平台的依赖头。输出包含头文件摘要、声明类型和指定前缀的宏，
供后续绑定逐项对照。函数数量用于描述审计范围，可用性由 xlang 测试确认。

## MongoDB 2.44.0 套接字与收货单

[Windows 复核记录](../dev/release-materials/provenance/extlib-api-parity-windows-mongodb-sockets-20261225.json)逐项核对 C 驱动 2.5.10 的 17 个套接字函数，绑定签名和导出共 543 个。
[收货单中转](../lib/bindings/mongodb/examples/scan_relay.xl)在本机回环连接上按 BSON 帧长读取单据并分段回复。原生测试另行注入分配失败，检查失败的接受操作不会取走排队的连接。
同一份 SDK 目录中，调用链尚未确认的函数从 287 个降到 269 个，减少的 18 个包括单调时钟。
这一口径包含禁用的可选功能，不能用来推算完整语义覆盖率。Linux 2.44.0 仍待验证。

## MongoDB 2.27.0 BSON 数值转换与二进制比较

[合并扫码结果](../lib/bindings/mongodb/examples/scan_labels.xl)按子类型和内容核对条码，合计 int32 和 int64 存储的 15 件货物，拒绝一份子类型不符的记录。

[双端各 105 项验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-field-conversions-20261222.json)核对 448 个接口签名，覆盖空字节、空二进制、严格读取、布尔与浮点转换、NaN、无穷值和 int64 边界。文档比较以 BSON 编码字节为准。服务测试使用本地隔离副本集。

本次验收还覆盖按标志位写入、数据库用户与角色、BSON 向量与数组转换、字段定位和独立游标、固定长度字段改写、会话时间和事务策略、自动重试事务、游标复制、批次和命令回复、Stable API 与运行库版本、连接地址和连接池配置、BSON 校验和 JSON 输出选项、ObjectId 和生成上下文、按字段访问 BSON、构建混合类型的 BSON 数组、数据库清单与握手快照。这些用例在 2.27.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## MongoDB 2.11.0 单集合批量写入

[盘点补货](../lib/bindings/mongodb/examples/reconcile_stock.xl)一次提交库存修正和缺货补录，分别确认更新与新增的计数。`CollectionBulk` 可以绑定集合或通过客户端、会话指定目标，支持同步校验和延迟报错两组方法。

[双端各 51 项验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-collection-bulk-20261221.json)覆盖重复键时有序与无序批次的已写入数量和错误索引、事务回滚、关闭父对象、分配失败以及写关注快照。核对了 31 个 `mongoc_bulk_operation_*` 入口和 233 个本地签名。批次执行失败时部分请求仍可能成功。

## MongoDB 2.10.0 连续读取 Extended JSON

[入库单汇总](../lib/bindings/mongodb/examples/receiving.xl)离线读取三份对象，按 BSON 的 64 位整数类型累计 20 件商品。`JsonReader` 支持字符串、文件和同步回调，输入结束后不再调用回调。读取下一份对象的开头或输入结束后，驱动才可能返回当前结果。

[双端各 47 项验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-json-streams-20261221.json)包括跨块 UTF-8、中文文件名、内嵌零、回调异常及重入、分配失败、错误诊断和预读后的回退。核对 6 个 JSON 读取入口和 222 个本地签名。缓冲区大小不限制整份对象的长度。

## MongoDB 2.9.0 GridFS 流式归档

[出库归档](../lib/bindings/mongodb/examples/dispatch_archive.xl)逐行上传并在下载中核对 120 行、1,440 字节。`uploadFromStream`、`uploadFromStreamWithId` 和 `downloadToStream` 同步调用输入输出函数。输出按块复制，短写会中断下载。自定义编号必须独占，整段上传出错时驱动可能清理该编号的所有分块。

[双端各 43 项验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-gridfs-streams-20261220.json)核对全部 12 个存储桶函数的导入，覆盖回调异常、提前关闭、重入、嵌套命令的错误隔离、损坏分块和超量写入。多机故障切换与完整分配失败语义仍待验证。

## MongoDB 2.8.0 自定义 GridFS 文件编号

[发货标签](../lib/bindings/mongodb/examples/shipping_labels.xl)用运单号保存标签，按编号分段读回并核对 12 字节。`Bucket.uploadWithId` 复制 BSON `_id`。同一桶拒绝重复的活动键，打开前检查已有文件和孤立分块。调用者仍需独占该编号，跨客户端检查和写入之间没有原子预留。

[双端各 40 项验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-gridfs-ids-20261220.json)覆盖二进制和 64 位编号、空文件、元数据、提前关闭与写入冲突。首块被抢占时，失败的上传不会在关闭时删除对方的数据。存储桶 12 个函数中直接导入 9 个，整段流传输和多节点故障切换仍待补齐。

## MongoDB 2.7.0 原子查找与修改

[工位领取](../lib/bindings/mongodb/examples/claim_job.xl)在一次请求内选择并标记优先级最高的任务。两种 `findAndModify` 入口均保留原始回复，带选项的入口支持会话。传入会话时复制选项，原件可在事务结束后重用。

[双端各 37 项验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-modify-20261219.json)包含返回修改前后文档、无匹配、排序投影、upsert、删除、不可变字段错误、事务回滚和生命周期。核对 16 个选项函数与 4 个标志，数据库、集合和索引模型共 69 项中已导入 62 项。尚未验证多机故障切换。

## MongoDB 2.6.0 数据库、集合与索引

`Database` 和 `Collection` 可独立复制及设置读写策略。通过命令监视核对两个副本分别发出 local 和 majority 读取，以及 majority 写入。验证索引批量创建、枚举、重命名、增删改查、事务回滚和游标关闭后归还池连接。会话不接受 `hasCollection` 和 `simpleCommand`。

[库存审计](../lib/bindings/mongodb/examples/stock_audit.xl) 只读取库存低于 5 的记录，输出总数与前 10 条。
[双端验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-namespace-20261219.json) 各 34 项，使用隔离的单成员副本集。两端各检查 200 个函数签名。数据库、集合、索引模型三组共 69 个符号，二进制导入 60 个，余下 9 个见清单。未验证多机故障切换、分片或外部认证服务。

## MongoDB 2.5.0 命令耗时与拓扑监视

[双端验收](../dev/release-materials/provenance/extlib-api-parity-mongodb-monitor-20261219.json)每端 29 项。
[延迟报表](../lib/bindings/mongodb/examples/command_latency.xl)汇总 5 次库存查询的均值和最大耗时。
`Connection.monitor` 和 `Pool.monitor` 按组订阅命令、服务器、拓扑和心跳事件。
驱动线程只复制原生 BSON，`next` 和 `drain` 在调用方消费。默认省略原始命令、
回复及错误文本，按事件数和总字节数限制队列。独立客户端可替换监视器，
连接池只能在首次取出客户端之前安装一次。

两端分别使用隔离的 MongoDB 8.0.38 单成员副本集。核对 184 项签名及导出、
全部 79 个 `mongoc_apm_*` 函数和两个注册入口。实测请求关联、错误 59、池关闭、
回调重入与异常、积压和丢弃。Linux 原生测试覆盖分配失败、消费端关闭后迟到的事件和所有权，
启用 ASan、UBSan 和泄漏检查。多节点切换、实际网络中断和分片仍待验证。

## MongoDB 2.4.0 BSON 分块输入与成批写入

`BsonReader` 从自有字节或同步回调读取连续文档，在扩容前检查声明长度，区分正常结束和截断。
`BsonWriter` 支持固定容量、前缀、独立快照和追加失败回滚。[库存批次范例](../lib/bindings/mongodb/examples/bson_batches.xl) 将五项库存放入三个 64 字节批次。

Windows 和 Linux 各通过 25 个用例，使用相互隔离的 MongoDB 8.0.38 单成员副本集。
另测回调异常、重入、关闭与文档所有权、97 字节分块输入、缓冲区增长和内存分配失败。
Linux 原生测试启用 ASan、UBSan 和泄漏检测。多节点切换、其他流接口及高级客户端功能仍需继续核对。

## MongoDB 2.3.0 读写策略与服务器选择

[双端记录](../dev/release-materials/provenance/extlib-api-parity-mongodb-policies-20261219.json)
每端 22 项。新增[副本集报表](../lib/bindings/mongodb/examples/replica_report.xl)和策略复制、池化设置恢复、
服务器描述、真实写关注失败测试。两端核对 168 项签名和导出、11 个策略常量、59 个策略及服务器相关原生导入，
保留 68 个批量写入入口核查。Linux 原生测试在 ASan、UBSan 和泄漏检查下验证分配失败及描述对象所有权。

在独立 MongoDB 8.0.38 单节点副本集上，指定未配置的写关注模式会收到错误 79。
[测试](../lib/bindings/mongodb/test/write_concern.xl)同时检查错误详情、插入 ID 和最终文档数，
确认本次写入已执行。多节点切换、分片、监视回调、集合级策略、旧版批量操作及真实对冲读取仍未验收。

## MongoDB 2.2.0 候选包

[库存和收货记录](../lib/bindings/mongodb/examples/bulk_inventory.xl) 用一条批量请求更新两个集合。
`BulkWrite` 可先构造后绑定，持有所选客户端和会话。支持插入、单条与多条更新、替换、
单条与多条删除。批量执行后释放持有的客户端，重试前需先核对已生效的写入。

[双平台报告](../dev/release-materials/provenance/extlib-api-parity-mongodb-bulk-20261219.json)
记录两个独立 MongoDB 8.0.38 单节点副本集的 17 个用例、120 项签名和导出检查、
22 个 BSON 类型常量。两个桥接库均导入客户端批量写入组的全部 68 个函数。测试了无序重复键时
部分成功、遇错停止、无确认写入、可选逐项结果、提交、回滚、池耗尽和延迟归还。
Linux 原生测试启用 ASan、UBSan 和泄漏检测，执行 20 轮。还需单独测试真实写入确认失败、
多主机切换以及更多读写策略、事件回调和 BSON 流接口。

## MongoDB 2.1.0 候选包

[双平台报告](../dev/release-materials/provenance/extlib-api-parity-mongodb-collections-20261215.json)
记录 MongoDB C Driver 2.5.10、libbson、构建选项及输入摘要。复用基础版的驱动动态库和许可文件。
Windows 和 WSL Linux 客户端连接同一套独立的 MongoDB Community 8.0.38 单节点副本集，
使用不同测试库，两个平台各有 13 个用例通过静态检查、JIT 和独立 AOT。

| 接口组 | xlang 映射与验证 |
| --- | --- |
| BSON | [Document 和 Fields](../lib/bindings/mongodb/src/document.xl) 支持二进制和扩展 JSON 转换，验证 21 种 BSON 值类型和结束标记。迭代器持有快照。测试了大整数、Decimal128、嵌入零字节、嵌套文档、数组及旧类型。 |
| 写入与查询 | [Connection](../lib/bindings/mongodb/src/mongodb.xl) 支持批量插入、更新、替换、删除、计数、命令选项和聚合。无序部分失败保留错误域、代码和服务端回复。原生文档可以直接插入、过滤及读入复用的目标对象。 |
| 客户端池和游标 | 非阻塞借出，耗尽返回空值。游标可在父连接关闭后继续跨批取数。检查无结果、服务器错误、已关闭句柄和重复释放。 |
| 会话、事务和变更流 | 检查会话隔离、提交、回滚、关闭时撤销未提交修改，以及变更流空批次和基于令牌恢复。使用 `XLANG_MONGODB_REPLICA_SET=1` 启用这两项测试。 |
| GridFS | [Bucket 和 GridFile](../lib/bindings/mongodb/src/gridfs.xl) 支持分块上传下载、元数据查询、显式完成、取消、提前关闭和按 ID 删除。流持有桶的引用。 |

[接口检查](../tools/check_mongodb_api.py) 在两个平台核对 112 个原生导出及其调用签名，
其中 29 个直接调用 libbson，83 个是适配函数。另核对 22 个 BSON 类型常量。两份头文件目录各有
1,121 个函数名，包含头文件内联和辅助函数，不能直接用来计算已覆盖的行为比例。
Linux [原生测试](../lib/bindings/mongodb/native/ownership_test.c) 在 ASan、UBSan 和泄漏检测下
执行 20 轮，覆盖延迟释放与适配层分配失败。未向上游分配器注入故障。

仍需补齐批量写模型、读写策略、拓扑与监控回调、BSON 流式读写、自定义 GridFS ID 等。
本轮未验证多节点故障转移、服务端 TLS、认证或 Windows 内存检测，未替换本地交付树。

## FreeType 2.23.0 小字号标签与驱动属性

[标签笔画](../lib/bindings/freetype/examples/label_weight.xl)对比两次字形渲染的灰度总和。`darkeningCurve` 通过八个整数传递四个控制点。可分别调整自动提示器、CFF、Type 1 和 CID 的加深曲线与开关，后三种驱动还提供提示引擎和种子设置。

[双端各 57 项验收](../dev/release-materials/provenance/extlib-api-parity-freetype-drivers-20261221.json)核对原生属性值和错误码、实例隔离、曲线拒绝、关闭后访问，以及中英文字形回退和单色位图展开。首次 2.22.0 Linux 测试在旧版预处理器读取 Android 宏时中止，已优先判断 Windows 和 Linux。尚未运行 Android 或含随机指令的字体。

本次验收还覆盖共享内存预算和分配失败恢复、自动提示与价签字号、字形距离场。这些用例在 2.23.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## FreeType 2.19.0 PFR 字体度量与字距

[标签间距](../lib/bindings/freetype/examples/label_spacing.xl) 使用随包的 273 字节自制 PFR 字体，在 32 ppem 下把 AV 排列宽度从 41 调为 38 像素。生成脚本与字体一起保存，包含三个字形及四组字距。度量分辨率 2048，轮廓分辨率 1024，验证专用字距与通用未缩放字距的单位差异。

[双端各 45 项验收](../dev/release-materials/provenance/extlib-api-parity-freetype-pfr-20261219.json)包括文件、内存、截断数据、无效编号、关闭后的访问和原生 C 对照。早期 267 字节三组字距样本在 Windows 通过，Linux 的 VA 与 ΔV 联合断言失败。

[逐对复核记录](../dev/release-materials/provenance/extlib-api-parity-freetype-pfr-pairs-20261220.json)使用与原来逐字节相同的 267 和 273 字节样本。每端核对 36 组文件与内存字体读数，JIT、独立 AOT 和原生 C 均一致。三组样本的 VA 在两端都为 −128，ΔV 编码为 +64，Windows FreeType 2.15.0 返回 +64，Linux FreeType 2.14.2 返回 0。四组样本两端一致。绑定保留各自 SDK 的返回值。可用 [对照工具](../tools/check_freetype_pfr.py)复测。

## FreeType 2.18.0 压缩流、字体校验与列表

[双端验收报告](../dev/release-materials/provenance/extlib-api-parity-freetype-streams-20261219.json)包含 Windows 2.15.0 和 Linux 2.14.2 的 SDK 函数清单。两个平台各 218 个导出入口都有直接声明或适配层调用，另列 6 个 Apple 专用入口。可用 `tools/check_freetype_api.py` 核对对应头文件、动态库与候选包。

两端各 43 个静态检查、JIT 和独立 AOT 用例通过。新增 GZip、BZip2 和 LZW 压缩流，OpenType、GX 与经典字距表校验及结果复制，链表节点拆卸与复用、回调和终结处理、模块与渲染器配置。[字形合成范例](../lib/bindings/freetype/examples/synthesis.xl) 对比不同粗细与倾斜设置下的字形测量值。

真实 PFR 字体、更多损坏字体表、任意外部分配器、调试回调和模块移除后的所有权组合仍需专项测试。原生入口的使用者需要遵守相应 SDK 的 ABI 和对象寿命约定。

## ImGui 2.20.0 用图集制作带翻页按钮的装箱单

[装箱单](../lib/bindings/imgui/examples/icon_strip.xl)在同一纹理内选择不同图标。`DesktopRegion` 支持水平或垂直翻转、乘色、底色和圆角覆盖。替换像素后区域继续使用，关闭图像后拒绝新提交。

[双端桌面各 78 项验收](../dev/release-materials/provenance/extlib-api-parity-imgui-atlas-regions-20261222.json)覆盖 GLFW 和 OpenGL3 帧缓冲像素、共享同一图标的两个按钮、原图提前释放和关闭窗口后重开。点击通过 ImGuiIO 注入，未验证物理鼠标和所有显卡。Windows CPU 包另跑 60 项。

本次验收还覆盖字体集合与字形来源、桌面图像与热力图、在下一帧回放点击、按文本选择字形。这些用例在 2.20.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## ImGui 2.15.0 按字形合并字体

[货架编号](../lib/bindings/imgui/examples/bin_label.xl)将项目生成的 CID OpenType 字体、TrueType 字体和内置字体合并，生成 A-17 到 D-17 四行标签。`loadTrustedFontStack` 接受按优先级排列的可信字体字节数组，加载中途失败时清理整组新字体。

[双端桌面各 61 项验收](../dev/release-materials/provenance/extlib-api-parity-imgui-font-stack-20261221.json)及 Windows CPU 版 51 项。覆盖重复失败后的名称复用、同图集多组字体和帧内拒绝。隐藏窗口读回 A、B 和 D 的像素，调换两份字体的顺序后比较 A 的覆盖面积。未验证真实高分屏、任意字体集合或复杂文字排版。

本次验收还覆盖拖放和包裹分配、手柄导航和模拟量、多选列表和运单打印、绘制命令和高分屏裁剪、字号切换和价签排版、外部字体和字形检查。这些用例在 2.15.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## ImGui 2.8.0 按需读取组合框和列表框

[商品选择](../lib/bindings/imgui/examples/product_picker.xl)用组合框选择分类，列表框按需生成一万个货号中的少量标签。[配送排班](../lib/bindings/imgui/examples/dispatch.xl)在桌面后端切换配送区域和班次，检查三帧背景色。`combo` 和 `listBox` 每次回调都复制临时文本，异常后停止请求并恢复原上下文。

[双端桌面各 32 项](../dev/release-materials/provenance/extlib-api-parity-imgui-choices-20261220.json)及 Windows 纯 CPU 27 项，覆盖空列表、十万行裁剪、选中行、鼠标事件回放、异常恢复、内嵌零和逐次扩容失败。Linux 使用 Xvfb 和 Mesa 软件渲染，鼠标事件通过 ImGuiIO 注入。

## ImGui 2.7.0 窗口尺寸约束

[预览窗口](../lib/bindings/imgui/examples/preview_size.xl)按 16∶9 调整尺寸。[桌面调色板](../lib/bindings/imgui/examples/palette.xl)按色块宽度调整列数和总高度，点击色块更换背景。`beginConstrainedWindow` 在同步调用期间保留回调，按值传递尺寸和位置，回调出错时结束当前窗口并恢复上下文。

[双端桌面各 27 项](../dev/release-materials/provenance/extlib-api-parity-imgui-sizing-20261220.json)及 Windows 纯 CPU 23 项，验证越界和锁定单轴、重入、抛错后继续绘制、三到五列布局及背景像素。Linux 为 Xvfb 和 Mesa 软件渲染，未验证高 DPI 或手工拖动。

## ImGui 2.6.0 临时剪贴板

[粘贴订单号](../lib/bindings/imgui/examples/paste_order.xl) 将中文内容送入已取得焦点的文本框，读取处理结果。`Context.withLocalClipboard` 为指定上下文临时安装读写函数，作用域结束或回调抛错都会恢复上一层。保留原有平台用户数据，作用域内拒绝关闭上下文或新建桌面后端。

[双端各 23 项桌面验收](../dev/release-materials/provenance/extlib-api-parity-imgui-clipboard-20261219.json)另含 Windows 纯 CPU 配置 20 项。使用 ImGuiIO 回放复制、剪切和粘贴，核对嵌套作用域、切换上下文、分配失败以及旧缓冲区切片。未读写系统剪贴板，物理键盘、系统输入法和操作系统剪贴板互操作仍待验证。

## ImGui 2.5.0 动态输入框

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-imgui-growth-20261219.json)包含 Windows 和 Linux 桌面各 20 项，另测 Windows 纯 CPU 配置 17 项，后者不重复累计。
`inputTextDynamic` 和 `inputTextMultilineDynamic` 由绑定管理扩容。回调中可用 `TextEvent.resizable` 判断是否允许扩展。
[工作便笺](../lib/bindings/imgui/examples/work_note.xl)演示用 Tab 把 `ship` 展开为中文发货清单。

用 ImGuiIO 回放多字节输入，验证文本从 4 字节增长到 2550 字节、缩短至 3 字节、回调抛错和 UTF-8 游标边界。
原生夹具注入初次分配和扩容失败，Linux 使用 ASan、泄漏检测和 UBSan。
两端均核对 1144 条声明、592 个字段和 733 个常量。Linux 通过 Xvfb 和 llvmpipe 测试 GLFW/OpenGL3，
尚未验证物理键盘、系统输入法、Linux 独立显卡或上游分配器耗尽。

## ImGui 2.4.0 等高行裁剪与多列排序

[验收记录](../dev/release-materials/provenance/extlib-api-parity-imgui-tables-20261219.json)每端 17 项。
[补货清单](../lib/bindings/imgui/examples/replenishment.xl)按缺货量排序 2,000 个商品，
可设置 `XLANG_IMGUI_DEMO=1` 交互查看。托管表格复制排序方向、列索引和 ID，
排序成功后清除待处理标志。使用上游 C++ 构造和析构函数管理 `ImGuiListClipper`，
按可见范围提交等高行。初始窗口大小可指定，默认仍为 280×160。

10 万行测试检查裁剪和指定行，输入回放覆盖点击表头的三态切换和滚动。
回调可以切换上下文，抛错时恢复现场，失败的排序下帧可重试。
双端核对 744 个导出、1,144 条声明、592 个字段访问和 733 项常量。
另在 Windows 运行 14 个纯 CPU 用例。变高行、实体输入设备和其他图形后端仍需专项验证。

## ImGui 2.3.0 文本编辑与命令补全

[双端记录](../dev/release-materials/provenance/extlib-api-parity-imgui-text-20261219.json)每端 13 项。
[命令输入范例](../lib/bindings/imgui/examples/command.xl)逐帧回放前缀输入、Tab 补全、上下键历史切换和 Enter 提交。
`inputText` 与 `inputTextMultiline` 复制 UTF-8 文本，支持提示、字符过滤、编辑、补全和历史回调。
提交快照前检查容量和光标、选区的字节边界。回调可切换到其他上下文，返回时恢复原上下文。
当前上下文在回调中无法重入或关闭。托管输入采用固定上限，原始 ABI 仍支持自定义扩容。

双端重新检查 744 个导出、1,144 个声明、592 个字段访问和 733 项常量。
桌面构建包含隐藏窗口或 Xvfb 下的绘制及像素检查。Windows 另跑纯 CPU 构建 11 项。
输入由 ImGuiIO 回放，实体键盘、输入法、高 DPI、系统剪贴板及其他后端仍需验证。

## ImGui 2.2.0 桌面候选包

[双平台验收记录](../dev/release-materials/provenance/extlib-api-parity-imgui-desktop-20261218.json)每端 9 项。
在原有 7 项 CPU 测试之外，使用上游 GLFW 和 OpenGL3 后端运行
[颜色编辑器](../lib/bindings/imgui/examples/desktop.xl)和
[桌面生命周期测试](../lib/bindings/imgui/test/desktop.xl)。设置 `XLANG_IMGUI_DEMO=1` 可交互操作。
接口检查重新覆盖 744 个 C 函数、1,144 条声明、592 项字段访问和 733 个常量。

桌面包通过 `--imgui-desktop` 构建。一个进程由一个桌面上下文管理 GLFW，可另建 CPU 上下文。
在首帧前选择桌面模式，按后端决定是否预先构建字体图集。关闭时先结束未完成的托管帧，
再释放渲染器、平台回调和窗口。两端都验证了背景和矩形的像素、交换缓冲区、关闭后重开、
重复关闭以及模式冲突。Windows 使用隐藏窗口，Linux 使用 Xvfb 和 Mesa llvmpipe。
实际键鼠、输入法、高 DPI、剪贴板和其他后端仍待专项验收。

## ImGui 2.1.0 候选包

[生成器](../tools/generate_imgui_binding.py) 校验 Dear ImGui 1.92.5 和 Dear Bindings 0.29
的源码、配置、C 头文件及 JSON。当前配置保留旧版接口，使用 16 位 `ImWchar`，未启用
`IMGUI_HAS_IMSTR`。[双平台报告](../dev/release-materials/provenance/extlib-api-parity-imgui-bindings-20261215.json)
记录了构建命令、交付输入和测试范围。

| 范围 | 已验证的内容 |
| --- | --- |
| C 函数 | [接口检查](../tools/check_imgui_api.py) 预处理头文件，核对 744 个有效函数的原生导出和 xlang 声明。15 个 V 变体在调用处构造 `va_list`。 |
| 类型和常量 | 生成 528 个字段映射。包含只读视图和辅助函数在内，编译验证 1,144 条函数声明和 592 项字段访问，另用 C 静态断言核对 718 个枚举值和 15 个数字宏。 |
| 文本和指针 | 普通字符串的范围由一个地址和实际字节数计算。239 个 `Raw` 变体保留可空 C 字符指针。向量的 `_At` 方法检查下标，裸指针读写由调用方保证边界。 |
| 控件和回调 | [控件示例](../lib/bindings/imgui/examples/widgets.xl) 展示复选框、滑块、颜色编辑和两种图表。验证同步回调抛错、阻止回调期间关闭所属上下文、切换后恢复上下文。 |
| 输入和帧 | 验证键盘、中文输入、滚轮和跨帧点击。检查窗口布局、表格、样式、存储、取消帧以及绘制命令、顶点和索引。绘制视图在下一帧或关闭后失效。 |

接口检查中的占位调用只参与编译和链接。两个平台另有 7 个实际行为用例通过静态检查、JIT 和独立 AOT。
仍需逐项验证 C++ 公开面与绑定差异、持久回调、内存分配失败、原生借用生命周期和真实图形后端。
本轮没有替换 `release/` 中的基础包。

## GLAD 2.13.0 旧驱动调试回调与帧耗时诊断

[Windows 验收记录](../dev/release-materials/provenance/extlib-api-parity-windows-glad-debug-20261225.json)核对 39 个用例，包括 16 个范例。
[帧耗时诊断](../lib/bindings/glad/examples/frame_budget.xl)向 OpenGL 4.3 调试队列写入第 2 帧和第 4 帧超时的消息，再核对事件编号和内容。
无扩展的 4.6 核心配置也通过该范例和队列测试。仅有 [ARB_debug_output](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_debug_output.txt) 的路径用原生模拟函数表核对，没有在仅支持 ARB 的硬件上验证。
全扩展兼容配置通过 2975 个命令、9821 个参数位置和 5636 个常量的调用约定测试。
这项测试调用替代函数。实际图形操作以逐例测试为准。Linux 2.13.0 尚未验收。

## GLAD 2.11.0 上传带行填充的 RGBA 纹理

[拣货格](../lib/bindings/glad/examples/pick_grid.xl)用 `uploadRgba8` 上传 2 × 2 格子，绘制到后缓冲后核对四个区域的颜色。纹理由调用方删除。

[双端各 35 项验收](../dev/release-materials/provenance/extlib-api-parity-glad-upload-20261225.json)包括兼容管线、区域读回、着色器热重载、行填充、上下方向和透明度。原生夹具模拟分配、绑定和上传失败，核查新纹理释放和解包状态恢复。Windows 另测四种核心配置。启用 13 个扩展的配置首次并行复测在窗口回收时超时，原包单项重跑五次通过，重新装配后串行 30 项通过。Linux 使用 Mesa 软件渲染。

## GLAD 2.7.0 离线查询渲染模块依赖

[渲染模块预检](../lib/bindings/glad/examples/renderer_plan.xl)不用创建窗口。查询包内命令、首次引入它的核心版本、提供同一入口的扩展以及编译可选声明所需的宏。完整配置给出网格着色器的编译选项，精简包提示省略该模块。实际渲染前仍须用当前上下文检查驱动。

[双端各 24 项验收](../dev/release-materials/provenance/extlib-api-parity-glad-inventory-20261221.json)检查全部 2533 个名字、默认和可选声明、多个提供方、未知命令、内嵌 NUL 和返回数组的独立性。Windows 另用 [逐项核对工具](../tools/check_glad_inventory.py)把四种配置的 JIT 和独立 AOT 输出与上游加载代码、生成的导入和方法条件逐条比较。完整配置含 1857 个可选声明，534 个命令有多个提供方。Linux 渲染仍使用 Mesa llvmpipe。

本次验收还覆盖窗口线程和延迟销毁。这些用例在 2.7.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## GLAD 2.5.0 桌面 OpenGL 命令清单与扩展选择

按 GLAD 2.0.8 固定注册表生成 OpenGL 4.6 Core MX，覆盖 619 个桌面扩展。原有 676 个函数默认可用，新增 1857 个方法通过 `-DXL_GLAD_ALL` 或指定扩展宏（例如 `-DXL_GLAD_NV_mesh_shader`）编译。原生加载表保留全部入口。
[驱动清单](../lib/bindings/glad/examples/driver_features.xl) 区分生成配置和驱动实际报告的功能。[纹理用量](../lib/bindings/glad/examples/texture_budget.xl) 比较 64×64 图像的 RGBA8 与 DXT5 占用。

[双端各 19 项验收](../dev/release-materials/provenance/extlib-api-parity-glad-registry-20261220.json)另用测试解析器核对 2533 条命令、8725 个参数位置和 5138 个常量。Windows 补测三种较小配置。真实 3.3 上下文也可能通过扩展提供 `glClearBufferData`，相应测试按版本、扩展与函数地址核对。Linux 使用 llvmpipe。没有验证所有命令的真实驱动行为。

## GLAD 2.4.0 扩展加载和纹理质量

[双端各 16 项验收](../dev/release-materials/provenance/extlib-api-parity-glad-extensions-20261219.json)覆盖 676 个命令、2362 个参数位置、1408 个常量及 19 个版本和扩展标志。
在 4.6 的 MX 配置加入 13 个可选扩展。117 个核心命令另有扩展加载路径，19 个命令仅由扩展提供。
`loadedExtension` 查询加载器记录，`hasExtension` 查询驱动。较低版本的上下文也可能提供同名扩展命令。
Windows 另验只含核心功能的 3.3 和 4.6 配置，分别为 7 和 13 项。

[纹理质量范例](../lib/bindings/glad/examples/texture_quality.xl)在 Windows Radeon RX 6600 与 Linux llvmpipe 上都回读到各向异性过滤值 8。
两端均成功执行 ARB 和 KHR 并行着色器编译设置。Windows 还验证纹理与图像句柄的驻留切换。
Linux 的软件驱动提供 12 项扩展，缺少无绑定纹理扩展，只验证拒绝获取句柄。Linux 原生队列测试启用 ASan、泄漏检测和 UBSan。
其余扩展、更多驱动和真实 Linux 硬件仍需验证。

## GLAD 2.3.0 OpenGL 调试消息

[调试消息范例](../lib/bindings/glad/examples/debug_events.xl) 使用 `startDebug` 安装驱动回调，
`readDebug` 和 `drainDebug` 在调用方线程读取有界队列，`stopDebug` 注销并恢复原有标志。
原生回调按长度复制消息，保留内嵌零。测试覆盖队列溢出、异常、处理过程中关闭、分配失败及停止后 4096 次迟到通知。

两端各 13 例，核对 OpenGL 4.6 核心配置 657 条命令、2321 个参数和 1386 个常量。
Windows 另用 3.3 配置重跑 7 例，核对 344 条命令，并按实际库更正 GLFW 3.5.1 元数据。
Linux 使用 Xvfb 和 Mesa llvmpipe OpenGL 4.5，原生测试启用 ASan、UBSan 和泄漏检测。
迟到通知由原生夹具模拟。完整 4.6 驱动行为、更多配置、可选扩展及真实驱动线程调度另行验收。

## GLAD 2.2.0 OpenGL 4.6 核心配置

[双平台验收](../dev/release-materials/provenance/extlib-api-parity-glad-46-20261218.json)每端 10 项。
沿用 GLAD 2.0.8 的注册表，新增 `gl:core=4.6` MX 配置。保留原有 3.3 构建，两种配置的扩展列表均为空。
生成器同时校验头文件和加载器摘要，从加载器中提取每条命令的最低核心版本。
默认请求 3.3 上下文，按驱动报告的版本检查入口。旧驱动能创建上下文，调用超出其版本的命令时会抛出异常。
可通过 `hasVersion`、`hasCommand` 和 `hasExtension` 分别查询版本、绑定命令及驱动扩展。

[计算着色器](../lib/bindings/glad/examples/compute.xl)对存储缓冲区中的整数求平方并回读，
[调试日志](../lib/bindings/glad/examples/debug_log.xl)在当前线程插入标记并读取消息。
这两个范例要求 OpenGL 4.3。Windows 实测 Radeon RX 6600，Linux 使用 Xvfb 和 Mesa llvmpipe 4.5。
独立测试在模拟的 3.3 至 4.6 上下文检查两类原生加载方式、缺失入口和版本限制，
核对 657 个命令、2,321 个参数位置、19 个版本标志及 1,386 个常量。
实际渲染未逐项覆盖所有命令，扩展配置和异步调试回调仍待验证。

## GLAD 2.1.0 候选包

[上游生成配置](../dev/release-materials/provenance/desktop-extlibs-upstream-20261203.json) 固定为
GLAD 2.0.8、`gl:core=3.3`、`--mx` 和空扩展列表。已用内置注册表复现相同的 `gl.c` 和 `gl.h`。
[生成工具](../tools/generate_glad_binding.py) 校验三个输入文件，按函数指针声明生成 xlang 方法和 C 调用。

| GLAD 接口 | xlang 对应功能 |
| --- | --- |
| `GladGLContext` | `Context.api()` 的 344 个 `gl*` 方法、12 个版本标志、`userPtr` 和 `setUserPtr`。每个窗口独立绑定，创建时可选择共享 GL 对象。 |
| `gladLoadGLContext`、`gladLoadGLContextUserPtr` | `loadGLNative`、`loadGLUserPtr` 接收原生函数指针。`loadGL` 同步调用 xlang 闭包，外部上下文归宿主。缺少核心函数时拒绝该表。 |
| GL 类型和常量 | 提供标量别名、830 个 GL 常量和 GLAD 版本换算。裸指针保留为 `point`，使用 `Memory` 管理客户端内存。 |

[双平台验收](../dev/release-materials/provenance/extlib-api-parity-glad-core-20261215.json)
各 7 项，覆盖着色器编译和链接、三角形像素、共享缓冲区、同步对象、外部解析回调、内存边界和关闭顺序。
Windows 使用 Radeon RX 5700，Linux 在 Xvfb 下使用 Mesa llvmpipe 软件渲染。Linux 另测无显示服务的构造失败。
[独立 ABI 测试](../tools/check_glad_api.py) 用临时测试库对照上游函数指针类型，逐一验证 344 个方法、
1,066 个参数位置、返回值和 830 个常量。尚未逐个验证所有命令的实际渲染效果、其他生成配置、
扩展组合、分配失败和裸指针生命周期。

## MySQL 2.25.1 修正异步等待秒数的 Linux 声明

本版包含 2.25.0 的 [装箱计划](../lib/bindings/mysql/examples/carton_plan.xl)，用异步文本查询逐行读出订单，按箱规向上取整。同步和异步的 `queryText` 均在发送前检查内嵌零字节，原 `query` 保留显式长度。

Linux 2.24.0 在 `async_metrics.xl` 被编译器拒绝。交叉编译复现了旧超时声明在 Windows 通过、Linux 失败的差别，统一为 `int64_t` 后两端都能通过。另给三项异步指标增加签名检查。[双端各 88 项验收](../dev/release-materials/provenance/extlib-api-parity-mysql-timeout-abi-20261222.json)包括多组结果错误和流式读取，MariaDB 另测 21 项。

本次验收还覆盖驱动信息与连接流量、按固定行距批量写入、中断异步操作并关闭连接、分批读取装运单和驱动输入状态、检查当前会话是否可见、用文本查询按箱规逐行生成装箱计划。这些用例在 2.25.1 的完整套件中运行，中间版本没有单独计入双平台验收。

## MySQL 2.19.1 转换字符集和按会话转义

[回读标签](../lib/bindings/mysql/examples/print_label.xl)在同一连接中处理包含单引号、反斜杠和中文的标签，核对服务器返回的原文。`db.escape` 遵循当前会话的字符集和 SQL 模式，`escapeDefault` 复现驱动默认规则。`convertCharset` 返回驱动错误码、已读字节数和已转换的前缀。

[双端各 72 项验收](../dev/release-materials/provenance/extlib-api-parity-mysql-charset-conversion-20261221.json)覆盖 `NO_BACKSLASH_ESCAPES` 切换、内嵌零字节、读取未完和关闭后拒绝、无效字符集及桥接层分配失败。MariaDB 另跑四项，双端各核对 148 个原生函数引用。转换依赖驱动的 iconv 能力。Windows 实测返回不支持，不能据此认定转换成功。

测试还区分了列清单中的默认值和插入行中的实际值。旧版在 Linux 的合并断言失败。本次把查询状态、行数、字段元数据和数据内容分开检查，只有 `listFields` 的结果复制列默认值。

本次验收还覆盖库表和列元数据、字符集与命令快照、预处理结果定位、直接执行和结果列预览、连接重置和统计快照、分开发送查询和读取结果、异步分步查询、异步字段查询和多语句开关、从内存导入本地数据、连接属性和批次标记。这些用例在 2.19.1 的完整套件中运行，中间版本没有单独计入双平台验收。

## MySQL 2.8.0 异步预处理语句批量写入

[异步入库](../lib/bindings/mysql/examples/async_arrivals.xl) 在单个事务内录入三笔到货，库位 A 和 B 分别为 16 件与 4 件。异步连接支持按服务器能力选择写入方式。每条命名语句保留独立的行快照。`executeBatch` 完成后用 `takeResult` 读取结果，失败时保留批次，不自动重发。

[双端各 32 项验收](../dev/release-materials/provenance/extlib-api-parity-mysql-async-bulk-20261220.json)包含 MySQL 的不支持分支。另用 MariaDB 强制运行 6 项批处理测试，不重复计数。检查阻止等待时重新绑定、默认值、二进制数据、跳过行、重复键失败后的单行复用、分配失败和取消挂起的批量执行。自定义参数回调和可调行跨度等功能仍待补齐。

## MySQL 2.7.0 预处理语句批量写入

[批量库存](../lib/bindings/mysql/examples/bulk_stock.xl) 在事务内按服务器能力选择批处理或逐行执行。发送批次失败时回滚，不自动重发。同步语句支持 `supportsBatch`、`addBatch`、`batchSize`、`executeBatch`、`clearBatch`，可指定默认值、忽略列和跳过整行。保存的批次跨重置保留，调用方可以显式清空。

[双端各 29 项验收](../dev/release-materials/provenance/extlib-api-parity-mysql-bulk-20261219.json)使用隔离的 MySQL 和 MariaDB 服务。批处理分支的 3 项专项在 MariaDB 上强制执行，不重复计数。验证 11 列参数、长二进制数据、中文、空值、重复键回滚和绑定恢复。首轮 Linux 在异步库存范例中丢失连接，使用同一份源码重新验收，原因尚未确定。异步批处理和自定义参数回调仍待补齐。

## MySQL 2.6.0 同一异步连接管理多条预处理语句

`AsyncConnection.prepareNamed` 以名称保存语句，`selectStatement` 切换当前语句。
每条语句保有自己的绑定值和分段长数据。可以查询语句数量和当前名称，原来的
`prepare` 仍使用空名称。当连接忙碌、结果未取完或存储过程还有后续结果时，
禁止切换。关闭当前语句会恢复上一次选择，关闭连接会依次清理剩余语句。

[库存预留范例](../lib/bindings/mysql/examples/async_pick.xl) 在同一连接的事务中
复用预处理语句，验证成功扣减、库存不足和回滚后的实际余额。两端各 26 项通过三种
运行方式。原生夹具注入新建语句的四处内存分配失败，检查原绑定仍有效，并覆盖
异步关闭 11 条语句和第 12 条语句执行中取消。Linux 另用 ASan、泄漏检测和 UBSan 检查。
同一连接每次仅执行一个网络操作。多线程共享、服务端断连和全部驱动分配点仍需验证。
[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-mysql-named-20261219.json)

## MySQL 2.5.0 非阻塞预处理语句

[Windows 和 Linux 各 23 项验收](../dev/release-materials/provenance/extlib-api-parity-mysql-statement-async-20261219.json)
通过独立的 MySQL 8.4.13 实例运行。每个 `AsyncConnection` 可保留一条语句。准备、执行、
缓存、读取、释放结果、切换结果、重置、分块上传和关闭使用 Connector/C 的九对 start/cont 函数。
`examples/async_restock.xl` 复用写入语句，再按库存阈值逐行读取补货清单。首次范例输出预期漏了
两条数据，已校正精确文本并在两个新实例上重跑。

验证了未绑定参数、含零字节分块、95,000 字节长列、丢弃 2 MiB 行集、超时和取消、混合读取多组结果、
过程后续错误和连接复用。原生探针注入准备、字段绑定和复制分配失败，Linux 同时启用 ASan、
泄漏检查和 UBSan。两套头文件各核对 17 个直连签名，适配层有 104 个具名调用。
同一异步连接持有多条预处理语句、批量回调、驱动选项和插件等仍需补齐。

## MySQL 2.4.0 非阻塞逐行读取

`AsyncConnection.query(sql, buffered=false)` 和 `nextResult(false)` 先返回字段信息，按需启动 `fetchRow()`、取走行或 `discardRows()`。同一存储过程可以逐组选择流式或缓存读取。[流式报表](../lib/bindings/mysql/examples/stream_report.xl) 逐行统计 512 条记录，合计 262656 字节，最大一条 1024 字节。

双端各 19 例，使用两个临时 MySQL 8.4.13 实例。验证 91000 字节列、内嵌零、空列与 NULL、未消费行保护、丢弃 2 MiB 结果后复用连接、后续组报错及未读完时关闭。原生测试另注入行复制失败再重试，Linux 启用 ASan、UBSan 及泄漏检测。非阻塞预处理语句、批处理回调、插件和其他选项待核对。

## MySQL 2.3.0 非阻塞连接

[双端记录](../dev/release-materials/provenance/extlib-api-parity-mysql-async-20261219.json)
每端 16 项，使用隔离的 MySQL 8.4.13 实例。新增[双连接报表](../lib/bindings/mysql/examples/async_reports.xl)、
[事件循环与事务](../lib/bindings/mysql/test/async.xl)、[中断与超时](../lib/bindings/mysql/test/async_lifetime.xl)
及[多组结果与后续错误](../lib/bindings/mysql/test/async_multiple.xl)。
连接、字符集、查询、缓存、下一组结果、心跳、提交、回滚、自动提交、选择数据库和正常断开
使用 11 对驱动 start/cont 接口。调用方可以借用套接字并按驱动期限推进，或调用限时等待。

核对 17 个直接声明、82 个桥接层引用及 Windows 65 个、Linux 64 个常量。
两端原生测试均验证异步操作期间的输入持有、中途断开及 8 个桥接分配失败位置。
Linux 原生测试启用 ASan、泄漏检查和 UBSan。仍待补齐非阻塞预处理语句、流式结果、批量回调、
更多连接选项、TLS 协商期间的中断和驱动内部分配失败测试。

## MySQL 2.2.0 候选包

[报表范例](../lib/bindings/mysql/examples/read_pages.xl) 先按行读取，再在缓冲页内定位。文本结果支持
行书签和字段游标。读取期间连接拒绝并发命令，关闭语句时驱动的关闭请求会等到游标释放。
`finish()` 能报告丢弃未读结果时的错误。已复制的行和字段可在关闭连接后使用。

`queryAll`、`executePreparedAll` 和 `Statement.executeAll` 保留每组数据、过程结束状态和晚到错误。
原有接口维持首组快照的行为。会话跟踪支持按类型读取字节串，实测 SQL `USE` 的库名及 `SET`
的系统变量。驱动的 `selectDatabase` 在测试中没有返回库名跟踪项。

[双平台记录](../dev/release-materials/provenance/extlib-api-parity-mysql-rows-20261219.json)
包含两个临时 MySQL 8.4.13 实例上各 12 个用例、17 个直接声明及 Windows 61 个、Linux 60 个常量。
两端通过原生分配失败测试，包括预处理语句第二组结果的两处分配失败和提前释放。
Linux 首次原生测试缺少同目录认证插件，补齐后启用 ASan、UBSan 及泄漏检测复测通过。
预处理查询仍按组缓存，还需补齐批量回调、非阻塞接口和更多连接选项。

## MySQL 2.1.1 候选包

[2.1.1 复测](../dev/release-materials/provenance/extlib-api-parity-mysql-construction-20261215.json)
修复了构造失败时异常退出的问题。连接成功后才绑定会话，无效端口和不存在的数据库分别抛出
`ValueError` 和 `RuntimeError`，捕获后可以重新连接。双平台各 8 项和原生分配失败检查重新通过。

## MySQL 2.1.0 候选包

| Connector/C 接口组 | xlang 调用和边界 |
| --- | --- |
| `mysql_stmt_init/prepare/param_count/bind_param/execute/reset/close`、`mysql_stmt_send_long_data` | `Connection.prepare`、`Statement` 的参数绑定、分块写入、重置和重复执行。文本和二进制按长度复制保留。连接显式关闭会使所有子语句失效。 |
| `mysql_stmt_attr_get/set` | 最大长度统计、游标类型和预取行数。只读游标仍以缓存快照返回，驱动拒绝的滚动游标保留错误。 |
| `mysql_stmt_store_result/result_metadata/bind_result/fetch/fetch_column/free_result` | `executePrepared` 和 `Statement.execute` 可返回数据行。大字段按实际长度读取，结果和字段元数据在连接关闭后仍可使用。 |
| `mysql_stmt_more_results/next_result` | 返回第一组，清理后续结果。后续错误会传给语句和结果，丢弃已读数据行。 |
| `mysql_autocommit/commit/rollback`、连接信息、数据库和字符集选择、错误接口 | 直接声明 17 个 Connector/C 函数。布尔返回类型按 `my_bool`，版本和线程编号按平台的 `unsigned long`。 |

[真实 MySQL 8.4.13 验收记录](../dev/release-materials/provenance/extlib-api-parity-mysql-prepared-20261215.json)
包含 Windows 回环 TCP 和 Linux 私有 Unix 套接字各 8 项静态检查、JIT 和独立 AOT。
其中存储过程测试需要在隔离实例执行 [夹具 SQL](../lib/bindings/mysql/test/procedures.sql) 并设定 `XLANG_MYSQL_PROCEDURES=1`。
另有原生分配失败和生命周期测试，两平台各注入 8 个失败点，验证 128 轮提前退出和重用。
Linux 对原生桥测试启用 ASan、泄漏检测和 UBSan。

[SDK 检查](../tools/check_mysql_api.py) 的范围是 `mysql.h` 和引用的 SDK 头文件。
Windows 与 Linux 分别收录 236 和 235 个函数声明，包含内部辅助函数。
直接声明的 17 个函数签名均通过编译检查。常量分别通过 55 和 54 项，Linux SDK 缺少 `MYSQL_TYPE_VECTOR`。
仍需补齐多组结果逐组访问、流式读取、行定位、原生输出类型、批量回调、连接选项、非阻塞接口及其他声明和生命周期验证。

## PostgreSQL 2.19.0 预处理语句分批读取和查询超时

[库位盘点](../lib/bindings/postgresql/examples/bin_totals.xl)复用预处理语句，逐行汇总两个库位的库存。[按范围读运单附件](../lib/bindings/postgresql/examples/label_attachment.xl)演示分段读取大对象，[限时查询](../lib/bindings/postgresql/examples/stock_deadline.xl)演示取消与恢复。

[双端各 50 项验收](../dev/release-materials/provenance/extlib-api-parity-postgresql-prepared-stream-20261225.json)检查了单行和分块返回的区别、提前停止后的错误、回调异常和连接复用。尚未注入提交时断线或底层部分写入。

## PostgreSQL 2.16.0 批量查询与同步错误

[到货批次](../lib/bindings/postgresql/examples/order_batch.xl)向临时表登记两箱货并汇总数量。`runPipeline` 使用一个同步点，每条语句保留独立结果。提交时才发现的约束错误单独记录在 `syncError`。先检查 `batch.ok()` 再使用结果。

[双端各 40 项验收](../dev/release-materials/provenance/extlib-api-parity-postgresql-pipeline-20261221.json)在本机隔离服务上检查两种阻塞模式、空值、二进制数据和 5 MiB 双向传输。验证中途出错时余下语句被跳过，延迟唯一约束失败后整批回滚。正常 SQL 错误后可复用连接。超时或意外进入 COPY 时关闭连接，超时不保证服务端未提交。

本次验收还覆盖流式 COPY、订单通知与限时等待。这些用例在 2.16.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## PostgreSQL 2.13.0 分批读取和提前结束

[补货范例](../lib/bindings/postgresql/examples/replenishment.xl) 使用 `Connection.visitChunks` 分两批计算三项缺货量。每批回调结束即释放结果，需要保留时用 `copy()`。返回 false 停止投递，仍取完后续响应，最终 SQL 错误单独返回。回调异常后清理连接上剩余的结果。

[两端各 30 项验收](../dev/release-materials/provenance/extlib-api-parity-postgresql-chunks-20261219.json)覆盖二进制参数、SQL NULL、空结果、提前停止后仍保留除零错误、回调重入、连接复用及 COPY 误用。仅接受没有待取结果的阻塞连接，管线与托管事务内不可调用。提前停止不会取消服务器执行，可能等待较长时间。

## PostgreSQL 2.12.0 候选包

`Connection.withTransaction` 在空闲连接上开启事务，已有事务时使用本层保存点。测试内层取消、异常回滚、SQL 失败后拒绝提交、延迟约束、同名外层保存点与管线互斥。`examples/transactions.xl` 在临时表上执行订单库存预留，缺货时恢复整单扣减。仅支持回调中已完成的同步操作，不能撤销用户自行提交的事务。

两端用 SDK 编译核对 10 组枚举、41 个值宏，合计 102 个常量。补充 `atooid`，保留上游十进制前缀转换。Windows 对 `PQfnBounded` 显式使用 DLL 导入，链接时禁用自动导入，避免加载地址变化导致快速路径重定位失败。

Windows 18.7 和 Linux 18.6 客户端均连接隔离的 PostgreSQL 18.6，验证 SCRAM、客户端证书、测试 OAuth 校验器、服务拒绝与离线探测。另各跑 10 个原生测试，包括分配失败、回调释放、编码边界、标准 I/O 和线程锁。未复验外部身份提供方、凭据化 SSPI/GSS 登录或提交时断线恢复。

## PostgreSQL 2.1.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQexecParams`、预处理语句及游标查询与关闭 | `executeParams()`、`prepare()`、`executePrepared()`、`describePrepared()`、`describePortal()` 及对应关闭与异步方法 |
| `PGresult`、字段和错误诊断 | `QueryResult` 独立持有原生结果，提供列元数据、参数类型、SQLSTATE 和按长度读取的二进制字段 |
| 非阻塞连接、重置、查询和流水线 | `start()`、`connectPoll()`、`resetPoll()`、`pollSocket()`、`sendParams()`、`getResult()` 及单行、分块与流水线控制 |
| COPY、异步通知及现代取消请求 | `putCopyData()`、`putCopyEnd()`、`getCopyData()`、`nextNotification()`、`CancelRequest` |

本轮新增映射或调用 63 个 libpq 入口，累计 84 个。Windows x64 使用锁定的 libpq
18.7，在启用证书验证的回环 TLS 连接上测试。Linux x64 使用锁定的 18.6，经私有
Unix 套接字测试。两平台各通过 4 个静态检查、JIT 和独立 AOT 用例，并通过参数
分配失败和 2.0.0 独立程序兼容测试。测试服务端为 PostgreSQL 18.6。
[2.1.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-execution-20261205.json)

### PostgreSQL 2.2.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| 全部 16 个 `lo_*` 接口 | 创建、打开、关闭、读写、32 位和 64 位定位及截断、客户端文件导入导出和删除 |
| `PQconnectdbParams`、`PQconnectStartParams`、`PQconndefaults`、`PQconninfoParse`、`PQconninfo` | 有序键值连接、按需展开 `dbname`、默认与当前连接选项快照及原生解析诊断 |
| 字符串、标识符和 bytea 转义 | 使用当前连接的转义、旧版无连接转义和按精确长度解码 bytea |

本轮新增映射或调用 40 个 libpq 入口，累计 124 个。Windows x64 与 Linux x64
各通过 6 个静态检查、JIT 和独立 AOT 用例。真实服务端验证了超过 4 GiB 的
稀疏对象定位和截断、客户端文件往返、描述符随事务失效、选项解析及转义回读。
两平台均保留原有 16 个桥接导出并新增 18 个，2.1.0 的独立 AOT 程序可使用
新版桥接库运行。
[2.2.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-large-objects-20261205.json)

### PostgreSQL 2.3.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQsetNoticeReceiver`、`PQsetNoticeProcessor` | `Connection.setNoticeReceiver()`、`setNoticeProcessor()`、回调期 `NoticeView` 和详细诊断 |
| libpq 事件注册、实例数据及结果生命周期 | `registerEvents()`、`registerNativeEvent()`、`EventView`、`makeEmptyResult()`、`fireResultCreateEvents()`、`QueryResult.copy()` |
| TLS、GSS 和协议版本 | `sslInUse()`、`sslAttributeNames()`、`sslAttribute()`、借用的 TLS 和 GSS 句柄及 `fullProtocolVersion()` |
| 错误格式和结果内存 | `setErrorVerbosity()`、`setErrorContextVisibility()`、`verboseErrorMessage()`、`memorySize()` |

两平台各通过 8 个静态检查、JIT 和独立 AOT 用例。Windows 使用校验主机名和服务端证书的
真实 TLS，Linux 在 WSL2 中使用专用 Unix 套接字。GSS 验证了未启用时的返回值。两个原生
测试验证了登记失败后的引用回收、多个原生过程共存，以及连接关闭后复制结果仍可使用原通知
闭包。两平台均保留 34 个原桥接导出并新增 30 个，2.2.0 的独立 AOT 程序使用新版库通过回归。

锁定的两套 SDK 在四个公开头中各声明 193 个函数，2.3.0 的 xlang 实现调用其中 150 个。
其余 43 个包括结果构造及修改、服务探测、认证和口令、跟踪及旧版 C 接口。字段、常量和
回调的完整验收仍需逐项复核。详细证据和剩余函数清单见 [2.3.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-observers-20261205.json)。

### PostgreSQL 2.4.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQmakeEmptyPGresult`、`PQsetResultAttrs` | 独立或连接关联的结果工厂，`ResultAttribute` 和 `QueryResult.setAttributes()`，覆盖七个字段 |
| `PQsetvalue` | `setCell()`、`setCellBytes()`，写入、追加、SQL NULL 和带长度的二进制值 |
| `PQresultAlloc`、`PQoidValue`、`PQoidStatus` | 随结果释放的借用地址，以及数值和旧文本 OID 查询 |

Windows x64 和 Linux x64 各通过 10 个静态检查、JIT 和独立 AOT 用例。两平台均验证
描述符转换、分配失败和长度边界，并用新版动态库运行了 2.3.0 的独立 AOT 程序。
Linux 在实际 libpq 内注入名称分配失败，观察到后续字段仍借用输入名称。Windows 使用匹配
libpq 构造已有属性的结果，验证绑定的部分失败处理分支。覆盖增至 193 个公开函数中的 155 个。
其余 38 个及尚未验收的 ABI 细节见 [2.4.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-results-20261205.json)。

### PostgreSQL 2.5.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQping`、`PQpingParams`、`PGPing` | `ping()`、`pingParams()` 和四个原生状态常量 |
| `PQsetdbLogin`、`PQsetdb`、`PQtty` | `Connection.login()` 的七个可空值和 `tty()`，保留原生客户端编码和失败连接的诊断 |
| `pg_char_to_encoding`、`pg_encoding_to_char`、`pg_valid_server_encoding_id`、`PQenv2encoding` | 编码 ID、名称、服务端可用性及进程环境默认值 |
| `PQmblen`、`PQmblenBounded`、`PQdsplen`、`PQisthreadsafe` | 输入前缀的字节长度、显示宽度和库的线程能力 |

两平台各通过 12 个静态检查、JIT 和独立 AOT 用例。服务探测使用真实 PostgreSQL、
返回 `57P03` 的本地测试端点及已绑定的离线端口，验证四个返回值。42 种原生编码通过
了内存页边界的对照测试。2.4.0 的独立 AOT 程序使用新版库通过回归。覆盖增至 193 个
公开函数中的 167 个。其余 26 个和证据见 [2.5.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-probe-20261205.json)。

### PostgreSQL 2.6.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQgetCancel`、`PQcancel`、`PQfreeCancel`、`PQrequestCancel` | `legacyCancelRequest()`、`LegacyCancelRequest.dispatch()`、`close()`、`requestCancelLegacy()` |
| `PQgetline`、`PQgetlineAsync` | 同步文本分段读取和按字节数的异步读取 |
| `PQputline`、`PQputnbytes`、`PQendcopy` | 写入文本、任意字节和结束 COPY IN |

Windows x64 和 Linux x64 各通过 14 个静态检查、JIT 和独立 AOT 用例。旧版取消的两种
入口均在协议 3.0 和 3.2 上中断了真实查询，确认 `57014` 后可继续查询。旧版 COPY
测试覆盖文本片段、二进制回传、失败诊断及同一命令串中的后续结果。COPY OUT 读完后，
两套 libpq 均通过 `PQgetResult` 返回最终状态，`PQendcopy` 保留其原生返回值 `1`。
2.5.0 的独立 AOT 程序使用新版库通过回归。已覆盖 193 个公开函数中的 176 个。
剩余 17 个及验收细节见 [2.6.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-legacy-20261205.json)。

### PostgreSQL 2.7.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQtrace`、`PQsetTraceFlags`、`PQuntrace` | `Connection.trace()`、`setTraceFlags()`、`untrace()` 及两个跟踪标志 |
| `PQprint` | `QueryResult.print()`、`PrintOptions`，包含 `PQprintOpt` 的各项设置和替换列名 |
| `PQdisplayTuples`、`PQprintTuples` | `displayTuples()`、`printTuples()`，复用相同的输出流所有权 |

Windows x64 和 Linux x64 各通过 16 个静态检查、JIT 和独立 AOT 用例。三种结果输出的
原生见证逐字节对照 libpq，并验证只读流上的写入失败。Windows 通过导入表核对桥接库与
libpq 的 UCRT 依赖。Linux 在伪终端实测了 libpq 的分页器分支。覆盖增至 193 个公开函数
中的 182 个。其余 11 个和验收细节见 [2.7.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-stdio-20261205.json)。

### PostgreSQL 2.8.0 候选包

| libpq 接口组 | xlang 调用 |
| --- | --- |
| `PQencryptPassword`、`PQencryptPasswordConn`、`PQchangePassword` | `encryptPasswordLegacy()`、`Connection.encryptPassword()`、`Connection.changePassword()` |
| `PQdefaultSSLKeyPassHook_OpenSSL` | `Connection.defaultSslKeyPassword()`、回调中的 `SslKeyPasswordView.useDefault()` |
| `PQgetSSLKeyPassHook_OpenSSL`、`PQsetSSLKeyPassHook_OpenSSL` | 原生指针读写 `sslKeyPasswordHook()`、`setSslKeyPasswordHook()` 与托管作用域 `Connection.withSslKeyPasswordHandler()` |

Windows x64 和 Linux x64 各通过 18 个静态检查、JIT 和独立 AOT 用例。
两个平台均在真实服务端验证 SCRAM 改密、旧密码失效和新密码登录，并用加密的客户端私钥
验证双向证书认证、默认钩子和托管回调。原生测试验证回调嵌套、持有失败和缓冲区边界。
两平台均兼容 2.7.0 的独立 AOT 程序。公开函数映射增至 **188/193**，剩余接口涉及
快速路径、OAuth 认证数据钩子和协作线程锁。托管钩子在无并发 TLS 私钥加载时安装或恢复。
[2.8.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-credentials-20261205.json)

### PostgreSQL 2.9.0 候选包

| libpq 接口与数据 | xlang 调用 |
| --- | --- |
| `PQgetAuthDataHook`、`PQsetAuthDataHook`、`PQdefaultAuthDataHook` | 原生钩子读写、默认钩子和 `Connection.withAuthDataHandler()` |
| `PGpromptOAuthDevice`、`PGoauthBearerRequest` | 回调期 `OAuthDataView`，设备提示字段、发现文档、可空 scope、令牌、异步轮询和清理 |

Windows x64 和 Linux x64 各通过 20 个静态检查、JIT 和独立 AOT 用例。
两个平台在验证服务端证书的真实 PostgreSQL 连接中，完成即时令牌和异步令牌认证，
并验证错误令牌、回调异常、另一连接套接字的读写就绪、视图过期和取消后的清理。
2.8.0 的独立凭据用例使用新桥接库通过，原生测试也验证了此前的 TLS 口令钩子。

Linux 另使用同版本的 `libpq-oauth-18.so` 和本地 HTTPS 测试发行者完成内置设备授权，
JIT 和独立 AOT 均核对了真实设备提示。该流程依赖可由动态加载器找到的供应商模块。
公开函数映射增至 **191/193**，剩余 `PQfn` 和 `PQregisterThreadLock`。
[2.9.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-oauth-20261205.json)

### PostgreSQL 2.10.0 候选包

`registerThreadLock()` 映射 `PQregisterThreadLock`，保留 `pgthreadlock_t` 的原生地址、
前任回调的返回值和用 NULL 恢复默认锁的语义。`callThreadLock()` 供应用内需要协作的
外部代码共用原生互斥锁。两个平台的 C 测试均验证了指针往返、有符号整数参数和
4 个线程的 1,000 次受保护访问。

Windows x64 和 Linux x64 各通过 22 个静态检查、JIT 和独立 AOT 用例。
Linux 在隔离的 Kerberos 领域完成了 GSSAPI 登录，回调配对加锁和释放两次。
Windows 在实际的 SSPI 认证拒绝路径验证了一对加锁和释放。
2.9.0 的独立 OAuth 程序在两平台使用新桥接库通过，Linux 也通过了内置设备授权回归。
公开函数映射增至 **192/193**，剩余 `PQfn`。
[2.10.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-thread-lock-20261205.json)

### PostgreSQL 2.11.0 候选包

`Connection.fastPathInteger()` 和 `Connection.fastPathBytes()` 映射 `PQfn`。
补丁保留原有 C ABI，并通过 `PQfnBounded` 把输出缓冲区的字节容量传入同一个原生快速路径。
`FastPathArgument` 保留 16 位和 32 位有符号整数、二进制参数与 SQL NULL。
返回长度区分 SQL NULL（`-1`）和空字节串（`0`）。输出容量不足时，
原生调用返回 `PGRES_FATAL_ERROR`，关闭连接并保持目标缓冲区原样。
[libpq 快速路径](https://www.postgresql.org/docs/18/libpq-fastpath.html)

Windows x64 和 Linux x64 各通过 24 个静态检查、JIT 和独立 AOT 用例。
原生测试核对了整数结果与旧入口的一致性，以及二进制结果的写入边界。
2.10.0 的独立 OAuth 程序在两平台换用新桥接库和新 libpq 后均通过，Linux 也通过了
内置 OAuth 设备授权和 Kerberos 登录回归。Windows SSPI 实测覆盖了无凭据的拒绝路径。
两个锁定版本的 **193 个原有公开 C 函数**均有 xlang 映射。类型、字段、常量与回调继续逐项验收。
[2.11.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-postgresql-fast-path-20261205.json)

## RabbitMQ 2.19.0 批量发布确认和连接阻塞通知

[批量派单](../lib/bindings/rabbitmq/examples/dispatch_batch.xl)区分发布确认和消息退回。[暂停与恢复](../lib/bindings/rabbitmq/examples/pause_orders.xl)在收到确认前后处理阻塞事件。

[双端各 53 项验收](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-block-notices-20261225.json)涵盖批次确认、无法路由、通知排队、空原因和二进制原因。阻塞通知由回环协议夹具产生，未在真实代理上触发磁盘或内存告警。超时仍无法判定消息最终是否投递。

## RabbitMQ 2.17.0 接入现有 TCP 连接

[连接交接](../lib/bindings/rabbitmq/examples/check_broker.xl) 将尚未传输 AMQP 数据的套接字交给 `ProtocolConnection.fromTcp`。默认复制句柄，使用 `takeOwnership=true` 可在创建成功后转移所有权。复制的句柄共享流与非阻塞模式，原调用方需要停止读写。

[双端各 48 项验收](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-tcp-ownership-20261221.json)验证先关闭任一方后，保留的一方仍可接收协议响应。原生回环测试覆盖所有权移交、套接字包装分配失败、监听端、未连接的 TCP 及已连接的 UDP 被拒绝，核对真实协议头和句柄的释放。套接字必须是独占的明文 TCP 流，跨进程句柄和既有 TLS 流不适用。

本次验收还覆盖TLS 配置和引擎选择。这些用例在 2.17.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## RabbitMQ 2.15.0 连接续期和错误分层

[续期范例](../lib/bindings/rabbitmq/examples/renew_worker.xl)在收到确认后查询队列中的待办任务数。用 `python test/update_peer.py worker xl run examples/renew_worker.xl` 在包目录启动本机临时协议端。`updateSecret` 检查协商的单帧上限，`connectionFailure()` 保留整条连接的关闭原因，默认频道先行出错时仍可读取。

[双端各 44 项验收](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-update-20261220.json)包括 105 个直接导入、114 个上游导出和 186 个常量。固定演示数据验证 4096 字节边界、交错频道关闭、拒绝、断线和超时。其他联机用例使用临时 RabbitMQ 3.10.8 服务。未测试真实 OAuth 续期。

## RabbitMQ 2.14.0 频道和连接的终止原因

[队列健康检查](../lib/bindings/rabbitmq/examples/queue_health.xl) 在单独频道上被动声明队列。仅将 404 解释为队列不存在，其他错误继续抛出。`Channel.terminalFailure()` 在显式关闭前提供状态快照，包含关闭方法、出错方法、回复码、原始短字符串或传输错误。频道已有的关闭原因不会被后续连接错误覆盖。

[双端各 42 项验收](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-diagnostics-20261219.json)包括真实服务的 403、404、406、流控结果及 255 字节原生回复副本。[接口工具](../tools/check_rabbitmq_api.py) 在各端核对 114 个公开函数导出、104 个函数导入和 186 个数值常量。旧式正数错误码可以通过 `errorString(code, true)` 查询。尚未直接导入的 10 项单独记录，未对进程级 TLS、外部套接字和密钥更新作全量验收。

## RabbitMQ 2.13.0 分步握手、流量控制与连续字段表

`ProtocolConnection(host, port, timeoutMs)` 持有普通 TCP 连接。可调用 `login` 完成
登录，也可以像[协议范例](../lib/bindings/rabbitmq/examples/protocol_inbox.xl)一样先发送
协议头，再读取服务端的 `connection.start`。测试覆盖有限及无限等待、拒绝不存在的
虚拟主机、事务选择、重复握手和连接关闭。RabbitMQ 3.10.8 实测支持
`Channel.requestFlow(true)`。Windows 单独尝试暂停时，服务端返回 540
`NOT_IMPLEMENTED` 并关闭整条连接，此环境无法验收成功暂停。

[批量解析范例](../lib/bindings/rabbitmq/examples/header_batch.xl) 用 `TableReader`
从同一段二进制数据中依次读出两条重试记录。游标先后位于第 27 和第 56 字节。
结果独立于输入和解码池，截断或分配失败时保留原位置。原生夹具验证连续两次
失败后重试，Linux 另用 ASan 和 UBSan 检查适配层。双端各 39 项通过三种运行方式。
进程级 TLS 配置、外部套接字、更新密钥及更多并发关闭场景仍待验证。
[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-transport-20261219.json)

## RabbitMQ 2.12.0 协议连接和消息信封

[验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-protocol-20261219.json)每端 35 项。
[临时收件箱](../lib/bindings/rabbitmq/examples/protocol_inbox.xl)使用独立的 `ProtocolConnection`，
由代理命名临时队列，收取信封，手动确认并取消消费。它复用登录和 TLS 设置，
由应用读取协议帧，避免与高级消费接口争抢同一条连接的回复。
补充方法、内容头、消息体及心跳帧发送，单一或多个预期回复的 RPC、等待方法、发布确认和信封读取。

Windows 和 Linux 分别连接隔离的 RabbitMQ 3.10.8。验证 404 关闭帧、
含零字节的消息及关闭后保存的快照，原生测试补充信封和 RPC 分配失败。
按锁定清单统计，114 项中有 94 项具名调用。底层套接字所有权和部分读取失败仍待补齐。

## RabbitMQ 2.11.0 分块解析与组装 AMQP 帧

[组装消息范例](../lib/bindings/rabbitmq/examples/read_frames.xl) 从连续帧读取路由、属性和正文片段，跳过心跳。独立的 `FrameDecoder` 支持按偏移继续解析、检测截断、限制帧长和频道、重置错误。普通帧开头先在解析器内完成协议头状态转换，避免锁定 SDK 的初始 8 字节读取漏掉普通帧的首个负载字节。

双端各 31 例，使用独立 RabbitMQ 3.10.8 实例。原生测试覆盖 26 字节方法帧的全部 27 个拆分位置、分配失败重试、重用缓冲区和销毁后快照。Linux 原生测试启用 ASan、UBSan 及泄漏检测。Windows SDK 名称比对为 84/114，仍需核对在线帧收发、RPC、全局 TLS 选项及并发关闭。

## RabbitMQ 2.10.0 候选包

按固定 rabbitmq-c 0.18.1 的 `framing.h` 生成 66 种方法、8 类属性的常量及字段布局，由目标 C 编译器确定偏移和宽度。覆盖 148 个方法字段、14 个属性字段。解码结果复制到 xlang，释放临时池后仍可读。严格模式拒绝多余尾字节。`examples/decode_publish.xl` 可离线读取发布方法和属性。

两端均对照 C 的 basic.publish 和 basic properties 编码，注入九处内存分配失败。Linux 另对适配测试启用 ASan 和 UBSan。隔离 RabbitMQ 3.10.8 启用双向 TLS、通道上限及拒绝发布的溢出策略。按 Windows SDK 清单比对，原生调用名称从 70/114 增至 80/114。仍需核对底层套接字、帧、RPC、全局 TLS 行为与并发销毁。

## RabbitMQ 2.1.0 候选包

| rabbitmq-c 入口 | xlang 调用 |
| --- | --- |
| `amqp_queue_declare` | `declareQueue()` 返回实际名称、消息数和消费者数，支持被动声明和服务器生成名称 |
| `amqp_queue_purge`、`amqp_queue_delete` | `purgeQueue()`、`deleteQueue()` 保留消息计数及条件删除选项 |
| `amqp_exchange_declare`、`amqp_exchange_delete` | `declareExchange()`、`deleteExchange()`，交换机类型交由 broker 处理 |
| `amqp_queue_bind`、`amqp_queue_unbind` | `bindQueue()`、`unbindQueue()` |
| `amqp_exchange_bind`、`amqp_exchange_unbind` | `bindExchange()`、`unbindExchange()`，目的交换机在前 |
| `amqp_basic_publish` | `publishTo()` 选择交换机与路由键，保留二进制和空载荷 |

回复中的队列名按字节长度从原生解码池复制到 xlang，关闭连接后仍可访问。
Windows x64 和 Linux x64 分别使用锁定的 rabbitmq-c 0.18.1 和 0.15.0，
连接到实际的 RabbitMQ 4.0.5。两平台各通过 4 个静态检查、JIT 和独立 AOT 用例，
另各通过 10 次使用不同名称的拓扑回归。2.0.0 独立程序换用新桥接库后仍通过。
拓扑方法当前使用空 AMQP 参数表，后续继续补齐参数表、消息属性、确认、消费、TLS 与多频道。
[2.1.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-topology-20261205.json)

### RabbitMQ 2.2.0 候选包

`Connection.openChannel()` 支持自动或指定频道编号，`channelMax()` 返回协商上限。
原有连接方法继续使用默认频道 1。服务器关闭频道时，绑定回复 `channel.close-ok`、
保留该频道的错误和释放编号。同一连接的其他频道可以继续运行。
显式关闭连接会使全部频道失效，仍持有的频道对象可以独立释放。
`ackMultiple()`、`nack()` 和 `reject()` 保留按频道的标签范围和重新入队选项。
[RabbitMQ 频道](https://www.rabbitmq.com/docs/channels) · [RabbitMQ 消息确认](https://www.rabbitmq.com/docs/confirms)

Windows x64 和 Linux x64 各通过 6 个静态检查、JIT 和独立 AOT 用例。
实际 broker 将上限设为 4，用例覆盖编号耗尽、复用、跨频道错误隔离和未确认消息重新入队。
两平台原生测试注入了连接和频道的分配失败，并验证先关闭连接、再释放频道的顺序。
Linux 原生测试启用了地址、泄漏和未定义行为检测。2.1.0 独立路由程序已在新桥接库上通过。
后续继续补齐流式消费、发布者确认与退回、AMQP 参数表、消息属性和 TLS。
[2.2.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-channels-20261205.json)

### RabbitMQ 2.3.0 候选包

`enablePublisherConfirms()`、`publishTracked()` 和 `pollConfirmation()` 提供频道级发布确认。
确认结果保留原生序号、接受或拒绝状态及批量标志。同步 RPC 和确认轮询收到的其他频道确认按频道保留。
频道因 broker 错误关闭后，应用仍可取出此前收到的确认。发布者确认使用有限等候，
超时时返回 `null`。
[RabbitMQ 发布者确认](https://www.rabbitmq.com/docs/confirms)

`beginTransaction()`、`commitTransaction()` 和 `rollbackTransaction()` 映射
`amqp_tx_select`、`amqp_tx_commit` 和 `amqp_tx_rollback`。真实 broker 测试覆盖了
提交前的可见性、发布回滚、确认回滚后的重新入队，以及提交确认。
[RabbitMQ 事务语义](https://www.rabbitmq.com/docs/semantics)

Windows x64 和 Linux x64 各通过 9 个静态检查、JIT 和独立 AOT 用例。
队列溢出策略实测产生了发布拒绝确认。原生测试核对了 64 位序号、批量标志与分配失败后的确认保留，
Linux 同时运行了地址、泄漏和未定义行为检测。2.2.0 的独立多频道示例换用新桥接库后仍通过。
后续继续补齐发布退回、流式消费、AMQP 参数表、消息属性和 TLS。
[2.3.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-publisher-20261205.json)

### RabbitMQ 2.4.0 候选包

`Field` 映射锁定版 rabbitmq-c 的 18 种字段类型。嵌套表和数组保留顺序、类型和字节长度。
`encodeTable()`、`Field.decodeTable()` 使用原生编解码，解码结果和子字段可以独立持有。
编码缓冲区由 xlang 接管，解码使用原生内存池再复制到独立的字段树。
[rabbitmq-c 0.18.1 字段定义](https://raw.githubusercontent.com/alanxz/rabbitmq-c/v0.18.1/include/rabbitmq-c/amqp.h)

队列和交换机的声明、绑定及解绑新增 `WithArguments` 方法。
真实 broker 测试验证了队列长度和溢出参数、备用交换机，以及带参数的队列与交换机绑定。
Windows x64 和 Linux x64 各通过 12 个静态检查、JIT 和独立 AOT 用例，
并通过原生字段编解码及分配失败测试。2.3.0 的独立发布确认示例换用新桥接库后通过。
后续将字段表接入消息属性、连接属性和消费者参数，并继续补齐发布退回、流式消费和 TLS。
[2.4.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-fields-20261205.json)

### RabbitMQ 2.5.0 候选包

`MessageProperties` 映射 `amqp_basic_properties_t` 的全部 14 个属性。
`publishWithProperties()` 和 `publishTrackedWithProperties()` 把属性交给原生发布接口。
属性保留缺失、显式空字符串、空头表和数值零的区别。
`Delivery` 增加交换机、路由键、剩余消息数及重新投递标志，`getAutoAck()` 接通原生自动确认。
消息体、路由数据和头表均有独立寿命。
[RabbitMQ 消息属性与投递信息](https://www.rabbitmq.com/docs/consumers#message-properties)

Windows x64 和 Linux x64 各通过 14 个静态检查、JIT 和独立 AOT 用例。
真实 broker 验证了 14 个属性的往返、路由信息、重新投递和文本属性的 255 字节边界。
原生测试核对空值、全宽时间戳、头表寿命和消息体分配失败后的内存池释放。
2.4.0 的独立队列参数示例换用新桥接库后通过。
后续继续补齐连接属性、发布退回、流式消费与 QoS，以及 TLS。
[2.5.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-properties-20261205.json)

### RabbitMQ 2.6.0 候选包

| rabbitmq-c 或 AMQP 入口 | xlang 调用 |
| --- | --- |
| `amqp_basic_consume`、`amqp_basic_consume_ok_t` | `Channel.consume()`、`Consumer.tag()`，支持 broker 分配标签、独占消费者、自动确认和字段表 |
| `amqp_basic_qos` | `Channel.qos()`，保留预取数量、字节数及全频道标志 |
| `amqp_basic_cancel`、broker `Basic.Cancel` | `Consumer.cancel()`、`state()` 和 `close()`，保留主动取消、broker 取消和频道关闭状态 |
| `Basic.Deliver`、内容头与消息体帧 | `Consumer.poll()` 按频道和消费者标签分发，可继续读取上次超时前已接收的帧 |

Windows x64 和 Linux x64 均在 RabbitMQ 4.0.5 上通过 16 个静态检查、JIT 和独立 AOT 用例。
用例覆盖同频道和跨频道分流、预取计数为 1、350,000 字节的分帧二进制消息、重新投递、
与单条获取及发布确认混用、双向取消。两个平台各通过 5 项原生回归，Linux 同时检查地址、
泄漏和未定义行为。保留 2.5.0 的全部 84 个原生桥接导出，原版本的独立 AOT 示例换用新桥接库后通过。
预取字节数、全频道预取及 `noLocal` 的实际行为仍需使用支持这些参数的 broker 验收。
[2.6.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-consumers-20261205.json)

### RabbitMQ 2.7.0 候选包

| rabbitmq-c 或 AMQP 入口 | xlang 调用 |
| --- | --- |
| `amqp_basic_publish` 的 `mandatory` 与 `immediate` | `publishWithOptions()`、`publishTrackedWithOptions()`，支持可选消息属性 |
| `Basic.Return` 和内容帧 | `pollReturn()`、`ReturnedMessage`，保留回复码、文本、路由、消息体和属性 |
| `amqp_basic_recover`、`Basic.RecoverAsync` | `recover()` 与 `recoverAsync()`，保留 `requeue` 标志及协议错误 |

Windows x64 和 Linux x64 均通过 19 个静态检查、JIT 和独立 AOT 用例，各通过 5 项原生回归。
RabbitMQ 4.0.5 实测覆盖 360,000 字节退回、发布确认与退回同源、事务提交才退回、频道关闭或
后续分配失败后读取已完成的退回，以及同步和异步恢复后的新投递标签。保留 2.6.0 的 92 个原生桥接导出，
原独立 AOT 消费示例在两平台换用新桥接库后通过。

补测确认 RabbitMQ 4.0.5 在经典队列上支持全频道预取，忽略 `noLocal`，并拒绝非零预取字节数、
`immediate=true` 和 `requeue=false`。这些是锁定 broker 的行为。连接属性、TLS 和其余公开接口仍待补齐。
[2.7.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-returns-20261205.json) ·
[RabbitMQ 4.0.5 频道实现](https://github.com/rabbitmq/rabbitmq-server/blob/v4.0.5/deps/rabbit/src/rabbit_channel.erl)

### RabbitMQ 2.8.0 候选包

| rabbitmq-c 入口 | xlang 调用 |
| --- | --- |
| `amqp_login_with_properties`、配置握手与 RPC 超时 | `connectWithOptions()`、`ConnectionOptions`，支持 PLAIN、TLS EXTERNAL、客户端属性和协议协商设置 |
| 客户端及服务端属性、已协商的频道上限、帧上限及心跳 | `Connection.info()`，属性表以独立对象返回 |
| TLS Socket、CA 及默认信任路径、协议版本、校验和 PEM 私钥 | `TlsOptions`、`tlsSupported()`，支持加密文件和计长内存密钥 |

两平台统一使用未修改的 rabbitmq-c 0.18.1。Windows 原后端编译时关闭了 TLS，候选包改用
OpenSSL 4.1.1。Linux 原 0.15.0 无法发送空 EXTERNAL 身份，候选包使用系统 OpenSSL 3 ABI。
两平台保留原有后端及桥接导出，旧版 2.7.0 独立 AOT 程序换用新库后通过。

Windows x64 和 Linux x64 各通过 22 个静态检查、JIT 和独立 AOT 用例及 6 项原生回归。
独立的 TLS 1.2 与 1.3 broker 均完成了双向 TLS、证书认证和收发消息。
测试覆盖错误 CA、主机名不匹配、版本不匹配、缺少客户端证书和错误私钥口令。
原生夹具在释放加密 PEM 和口令后完成握手，Linux 对绑定与夹具运行内存和未定义行为检查。
URI 解析、连接运行期超时设置、TLS 原生上下文与其余公开接口仍待接入。
[2.8.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-tls-20261205.json)

### RabbitMQ 2.9.0 候选包

| rabbitmq-c 入口 | xlang 调用 |
| --- | --- |
| `amqp_default_connection_info`、`amqp_parse_url` | `ConnectionUri.defaults()`、`parseUri()` 和 `connectUri()` |
| `amqp_get_handshake_timeout`、`amqp_get_rpc_timeout`、`amqp_set_rpc_timeout` | `Connection.timeouts()`、`setRpcTimeout()`，保留零时限和无限等待 |
| `amqp_get_sockfd`、`amqp_connection_close` | `socketDescriptor()` 借用连接描述符，`shutdown()` 等待协议关闭并释放本地连接 |

URI 解析沿用 rabbitmq-c 的默认值、端口、IPv6 和虚拟主机规则。适配层在调用前校验百分号转义，
保留 UTF-8 字节并拒绝可能截断凭据的 NUL。解析失败使用固定消息，原生临时缓冲区在释放前清零。
查询与片段沿用原生拒绝行为，TLS 和协商参数通过 `ConnectionOptions` 传入。
[RabbitMQ URI 规范](https://www.rabbitmq.com/docs/uri-spec)

Windows x64 和 Linux x64 各通过 25 个静态检查、JIT 和独立 AOT 用例及 7 项原生回归。
真实 broker 验证了普通连接和双向 TLS 的协议关闭。频道与消费者随连接退出，已读取的投递快照仍可用。
两平台的 2.8.0 TLS 独立程序换用新桥接库后通过，保留之前的 101 个桥接导出。
[2.9.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rabbitmq-uri-20261205.json)

## WebView 0.12.0 的运行时公开接口

[Windows 2.15.0 专项记录](../dev/release-materials/provenance/extlib-api-parity-windows-webview-owner-threads-20261225.json)覆盖 29 个主用例、4 个宿主用例和 17 项接口核对。
当调用者也有活动消息循环时，`Window.stop()` 和 `stopStatus()` 现在把请求投递到目标窗口的创建线程。
旧实现误停了调用方的循环。同一测试在修复后连续运行 100 次，两个线程都正确回收了本线程的窗口。
双线程测试使用模拟消息队列。原生 WebView2 窗口在独立桌面上另行验收。Linux 2.15.0 尚未验收。

| 上游入口 | xlang 调用 |
| --- | --- |
| `webview_create`、`webview_destroy` | `Window(debug, host)`、`Window.close()` |
| `webview_run`、`webview_terminate`、`webview_dispatch` | `Window.run()`、`Window.stop()`、`Window.dispatch(action)` |
| `webview_get_window`、`webview_get_native_handle` | `Window.nativeWindow()`、`Window.nativeHandle(kind)` |
| `webview_set_title`、`webview_set_size` | `Window.title(value)`、`Window.size(width, height, hint)` |
| `webview_navigate`、`webview_set_html` | `Window.navigate(url)`、`Window.html(content)` |
| `webview_init`、`webview_eval` | `Window.init(script)`、`Window.eval(script)` |
| `webview_bind`、`webview_unbind`、`webview_return` | `Window.bind(name, handler)`、`Window.unbind(name)`、`Window.replyStatus(id, status, json)` |
| `webview_version` | `webview.version()` |

版本记录包含三个数字分量和三个字符串字段。句柄种类、尺寸提示和状态
沿用 C API 常量。状态宏对应 `succeeded()` 和 `failed()`。
绑定和调度持有各自闭包，原生排队回调保存标识。窗口销毁时清理注册和
等待调度的闭包。解绑时正在执行的回调持有独立的调用期引用。

### 独立 WebView 2.13.0 从包裹编号展开配送详情

[展开包裹标签](../lib/bindings/webview/examples/expand_label.xl)先显示固定宽度的编号，页面请求加宽窗口后，读取实际宽度并检查 CSS 中的配送详情已经显示。

[双端各 31 项验收](../dev/release-materials/provenance/extlib-api-parity-webview-native-layout-20261222.json)从原生窗口读回中文标题和缩放开关。Windows 检查最小和最大跟踪尺寸，GTK 3 检查固定和恢复可调整状态后的最小尺寸请求。未验证 GTK 窗口管理器对最大尺寸的执行、物理拖动及跨屏切换。Windows 另测原版运行库 31 项。

### 独立 WebView 2.12.0 GUI 线程回收遗留窗口

[装箱预览](../lib/bindings/webview/examples/packing_preview.xl)从页面读取 17 件货物，工作线程计算纸箱数量并释放最后一个窗口引用。事件循环退出后，创建线程等待工作结束，再调用 `collectWindows()`。

[双端各 29 项验收](../dev/release-materials/provenance/extlib-api-parity-webview-owner-cleanup-20261221.json)覆盖投递竞态、迟到通知、销毁失败重试、无消息循环时回收。Windows 另测原版运行库 29 项。诊断版的托管窗口和原版的两组测试在首次创建窗口时失败，换用新的私有桌面和浏览器数据目录后通过，原因未确定。创建线程退出前仍需完成回收。

### 独立 WebView 2.11.0 本地文件导航

[出库手册](../lib/bindings/webview/examples/dispatch_manual.xl)在本地 HTML 中显示工位和三项检查。用 `fileUrl` 把本机绝对路径转换成 URL，`navigateFile` 和 `navigateFileStatus` 发起导航。测试使用带中文、空格、井号和字面量百分号的文件名，从内嵌页切换到文件页后收回页面内容和工位编号。

[双端各 27 项验收](../dev/release-materials/provenance/extlib-api-parity-webview-files-20261221.json)覆盖真实页面导航，Windows 另跑原版运行库的 27 项。原版首次初始化失败，换用新的私有桌面和浏览器数据目录后通过，原因未确定。[接口检查](../tools/check_webview_api.py)核对 17 个公开 C 函数、21 个常量和 6 个版本字段。原生 `webview_return` 保留，托管回复采用关闭时可撤销的分派队列。未验收缺少 WebView2 的真实系统。

Linux 精简测试镜像只有 MIME 源定义，四种本地文件导航组合均超时。仅在测试虚拟机内执行 `update-mime-database /usr/share/mime` 后，GIO 对 HTML 的识别由 `application/octet-stream` 变为 `text/html`。保持扩展和验收工具输入不变，重新验证了文件导航。

本次验收还覆盖关闭时撤销待处理的回复、页面和宿主间的 JSON 值。这些用例在 2.11.0 的完整套件中运行，中间版本没有单独计入双平台验收。

### 独立 WebView 2.8.0 系统关闭和脚本注册期间的投递

[装箱单范例](../lib/bindings/webview/examples/order_preview.xl)在更新另一窗口前检查 `isOpen()`。GUI 线程确认顶层窗口已关闭后拒绝新的页面操作，保留底层对象到显式释放。WebView2 注册脚本时会处理队列消息，应用回调延后到注册完成再按序投递。

[双端各 19 项验收](../dev/release-materials/provenance/extlib-api-parity-webview-native-close-20261220.json)用 Win32 关闭消息和 GTK 销毁信号验证共享循环、迟到回调和最后一个窗口关闭。修复前在注册脚本时关闭窗口两次超时。修复后 Windows 增强版主套件另一次双窗口初始化失败，沿用原包单独指定浏览器数据目录后全套通过，原因未定。Windows 原版后端同样通过 19 项。仍待验证人工关闭与后台线程重叠的其他情形。

### 独立 WebView 2.7.0 回调保留期间解绑

[交班范例](../lib/bindings/webview/examples/shift_handover.xl) 处理第一次页面请求时替换同名绑定，第二次调用交给新处理器。分别核对两次回复和页面渲染结果。

原生注册表先保留当前记录，再释放锁并调用所有者的 `Hold`。旧实现在保留时重入解绑的 Windows 夹具中超过 12 秒。修复后核对保留成功与失败、迟到请求和引用平衡。
[双端各 18 项验收](../dev/release-materials/provenance/extlib-api-parity-webview-reentrant-20261219.json)另记录 Windows 原版后端回归和 Linux 原生内存检查。仍需验证操作系统主动关闭并发窗口的其他路径。

### 独立 WebView 2.6.0 多窗口事件循环

[订单和装箱单范例](../lib/bindings/webview/examples/order_preview.xl) 通过两个窗口
传递 JSON。预览页用整数分计算 3 件商品的总价 37.50，并请求结束录入窗口的循环。
同一 GUI 线程仅允许一个活动循环。窗口之间可以使用同名绑定，按窗口分别解绑和
应答。次窗口的回调抛出异常时，当前循环退出并把异常传回调用者。工作线程请求停止
时先向 GUI 线程投递，目标窗口提前关闭可能取消投递。宿主自有的事件循环仍由宿主管理。

Windows WebView2 和 Linux WebKitGTK 各 17 项通过静态检查、JIT 和独立 AOT。
Windows 另用原版 DLL 复测同一批 17 项，不重复计数。原生夹具检查空句柄、内存分配
失败、循环退出后的状态恢复及窗口地址复用。Linux 开启 ASan、泄漏检测和 UBSan。
系统主动关闭、跨多个 GUI 线程并发创建以及循环退出后的最终清理仍有限制。
[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-webview-siblings-20261219.json)

### 独立 WebView 2.5.0 工作线程与窗口关闭

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-webview-workers-20261219.json)每端 14 项。
[库存报表](../lib/bindings/webview/examples/stock_report.xl)在工作线程计算结果并答复 JavaScript 请求，
页面核对总库存和低库存项数。窗口记录创建线程，拒绝工作线程的界面操作。原生提交期间关闭会返回
`WEBVIEW_ERROR_INVALID_STATE`，提交完成后可重试。关闭时先让旧引用失效，再销毁原生窗口。
原生夹具暂停提交、复用底层地址并检查回调只释放一次，Linux 同时启用 ASan 和 UBSan。

Windows 增强运行库与原版 DLL 并行测试时，原版曾有一次窗口初始化失败。
两个版本单独重跑通过，原因未确定。原版 DLL 的 14 项兼容测试未重复计数。
使用方要在 GUI 线程保留引用，等生产线程退出后显式关闭窗口。GUI 循环结束后不能保证跨线程析构会完成。
旧版裸句柄 C 接口的生命周期仍由调用方管理。

### 独立 WebView 2.4.0 启动诊断

`Window.createDetailed()` 返回可空窗口和按外层到内层排列的错误数组。
[启动范例](../lib/bindings/webview/examples/startup.xl) 展示依赖提示和 JavaScript 就绪检测。
增强运行时由 `tools/build_webview_runtime.py` 从锁定的 0.12.0 头文件构建，
在同一动态库中保留 C 入口，并从 C++ 构造异常复制状态码和消息。
原版 C 运行时仍只提供通用失败信息，可用 `hasCreationDiagnostics()` 判断。

Windows WebView2 与 Linux WebKitGTK 4.1 各有 10 个常规和 2 个宿主用例通过
静态检查、JIT 和独立 AOT。验证了 COM 模式冲突、GTK 缺少显示环境、
宿主寿命、回调回收和嵌套异常链。Windows 另用原版动态库复测 12 例，未重复计数。
尚未在确实未安装 WebView2 的系统上复核，交互体验和并发销毁仍需专项验证。

### 独立 WebView 2.3.0 候选包

两端按锁定头文件分别提取了 17 项 C 函数签名、6 个类型别名、2 个结构的 7 个字段、
15 个枚举值、6 个版本常量和 2 个状态判断宏。Linux 沿用 GTK 尺寸状态修正，
两端的公开 C 声明一致。运行时动态依赖中均无 XUI。

`Window.bindSync` 和 `bindSyncStatus` 对应上游 C++ 同步绑定重载，回调返回 JSON
或表示 JavaScript `undefined` 的空串。`tryNativeHandle` 对无效种类返回空指针。
修复了 Windows 工作线程停止循环失败和 `runWith` 误删同名替代回调的问题。
独立窗口和外部宿主窗口均拒绝在自身回调中关闭或重入事件循环。

每端 8 个常规用例与 2 个宿主用例通过静态检查、JIT 和独立 AOT。Windows 通过 COM
多线程单元与所需单线程单元的冲突触发创建失败，Linux 通过移除显示环境触发。
两端还验证了 2.0.0 独立程序加载候选桥接库、分配与保留失败、解绑失败和迟到回调。
Linux 的回调生命周期原生测试另通过 ASan、UBSan 和泄漏检测。

上游 C 接口在创建失败时仅返回空指针。C++ 异常原因链、缺少 WebView2 安装的真实环境、
macOS 与非 x64 平台未在本次验收中验证。复现命令见[包说明](../lib/bindings/webview/README.md)。
[2.3.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-webview-lifecycle-20261215.json)

## PDF 2.15.0 多位深图像和灰阶校样

[灰阶校样](../lib/bindings/pdf/examples/gray_strip.xl)用 `createSampledImage` 写入五个 16 位灰度值，读回时按最近整数转换成 0、64、128、191、255。独立解析器确认样本字节完全一致。两款查看器的渲染结果与转换值最多相差两级。检查样本精度时请读原始图像流。

[双端各 40 项验收](../dev/release-materials/provenance/extlib-api-parity-pdf-samples-20261221.json)包含 1、2、4、8、16 位灰度及 RGB 样本、独立位深蒙版、行尾补位、尺寸拒绝、分配失败和关闭后访问。原生测试逐一核对 65536 个 16 位输入。自定义颜色映射和其他颜色空间仍需补齐。

## PDF 2.14.0 调色板图像读写

[仓库热力图](../lib/bindings/pdf/examples/stock_heatmap.xl)按库存写入 32 个货架的索引图，读回后逐像素核对并统计 4 个空货架、6 个低库存和 22 个库存充足的货架。写入接口接收每像素一个字节，按调色板大小自动打包。

[双端各 37 项验收](../dev/release-materials/provenance/extlib-api-parity-pdf-indexed-20261221.json)覆盖 1、2、4、8 位的原始行字节、跨行填充、索引 255、独立软蒙版、间接压缩灰度表、无效输入、错误恢复和分配失败。读取限定直接 Indexed 数组、灰度或 RGB 基色及指定过滤器。其他色彩空间、自定义颜色映射和完整解码异常仍需验证。

本次验收还覆盖灰度、RGB 与独立软蒙版。这些用例在 2.14.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## PDF 2.12.0 图像逐行读取及流错误

[扫描图像行](../lib/bindings/pdf/examples/scan_rows.xl) 逐行统计深色样本，示例的三行分别为 2、0、3，共 5 个。`PdfObject.visitImageRows` 限制单行字节数和总行数，允许回调提前结束并保留读取的行。`readChecked`、`peekChecked` 和 `consumeChecked` 保留本次流操作的诊断。

[双端各 31 项验收](../dev/release-materials/provenance/extlib-api-parity-pdf-scanlines-20261219.json)包含行截断、损坏的压缩数据、宽行、回调重入和 11 种短写失败。Linux 主套件通过后，生成范例 C 代码时超过 90 秒，随后单独复测接口清单，前后核对 70 份原始输入。仅处理无过滤或 FlateDecode 的图像采样行，未合成遮罩或进行颜色转换。

## PDF 2.11.0 候选包

`ReadStream.nextTokenChecked()` 将本次读取中 PDFio 报出的诊断与正常结束分开。无自定义处理器时也保留诊断计数。`readAll(maxBytes)` 限制解码后的长度，超限后仍可从首个超限字节继续读，图像按整行读取。`examples/content_audit.xl` 统计页面文本显示操作，遇到内嵌图片会标明页面检查不完整。

两端复核 PDFio 1.6.6 的 195 个函数，其中直接声明 146 个，适配层另外覆盖 49 个。原生测试还验证缓冲区边界、分配失败回滚、回调所有权及 11 种短写。Linux 对两项原生测试启用 ASan 和 UBSan。未覆盖 PDFio 内部的所有分配点，不能保证检出上游解码器静默忽略的损坏。

## PDF 2.1.0 候选包

| PDFio 1.6.6 接口组 | xlang 调用 |
| --- | --- |
| 文档目录、页、对象索引和对象号 | `Document.catalog()`、`page()`、`objectCount()`、`objectAt()`、`findObject()`、`identifier()` |
| 字典、数组、类型和矩形 | `Dictionary`、`PdfArray`、`Rectangle`，区分缺失值和 PDF null，保留二进制长度、日期和数值 |
| 间接对象、流及权限 | `PdfObject`、`ReadStream`、`Document.permissions()`，支持读取原始或解码的流 |

对象视图保持文档存活，显式关闭文档后视图失效。已经返回到 xlang 的字节仍可使用。
PDFio 每个文档允许一个活动流，关闭文档会先关闭该流。Windows x64 与 Linux x64
各通过 4 个静态检查、JIT 和独立 AOT 用例，以及旧版独立程序替换桥接库的兼容测试。
原生测试覆盖内存分配失败、短读、EOF 和读错误，Linux 另外启用了 ASan、UBSan
和泄漏检测。对象写入、完整内容绘制接口、加密写入及密码回调继续补齐。
[PDFio 1.6.6 公开声明](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio.h)
[2.1.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-objects-20261205.json)

### PDF 2.2.0 候选包

| PDFio 1.6.6 接口组 | xlang 调用 |
| --- | --- |
| 数组和字典的构造、修改和删除 | `Document.createArray()`、`createDictionary()`、`PdfArray.append…()`、`Dictionary.set…()` |
| 字典、数组、名字、字符串及数字对象 | `Document.createObject()` 及对应的类型方法，`PdfObject.finish()` 写入当前值 |
| 页面内容和对象流 | `Document.createPage()`、`PdfObject.createStream()`、`WriteStream.write()`、`writeText()`、`putByte()` |

名字、文本和键由原生文档持有。数组和字典校验所属文档，拒绝直接包含的循环；间接引用可前向引用。
关闭文档时先关闭活动流，再写入剩余的间接对象和文件尾。对象写出后，修改其字典或数组只影响后续写入。
Windows x64 与 Linux x64 各通过 6 个静态检查、JIT 和独立 AOT 用例，两端也通过了 2.0.0 和 2.1.0
独立程序换用新桥接库的兼容测试。原生回归覆盖字符串所有权、直接循环和嵌套深度，Linux 启用 ASan、UBSan 和泄漏检测。
文档与页面复制、元数据、绘制、图像、字体、加密和密码回调继续补齐。
[PDFio 1.6.6 公开声明](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio.h)
[2.2.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-writing-20261207.json)

### PDF 2.3.0 候选包

`WriteStream` 提供路径、裁剪、描边与填充、颜色、图形状态与变换、图像对象绘制和标记内容。
文字接口支持字体选择、定位、字距、渲染模式和 `TJ` 片段。`Document.createBaseFont()` 与
`Dictionary.addFont()` 可绑定基础字体，`PdfObject.measureText()` 可测量文字宽度。

PDFio 1.6.6 声明了 59 个 `pdfioContent*` 入口，本阶段映射 57 个。两个接受 C 可变参数的格式化
文字入口待补齐。颜色空间资源构造、嵌入字库、图像构造和其余文档接口继续验收。
Windows 和 Linux x64 各通过 8 个静态检查、JIT 和独立 AOT 用例，以及 2.0.0、2.2.0 独立程序
替换桥接库的回归。原生测试覆盖了字距片段的分配失败路径。Windows 用 Poppler 独立渲染了示例和绘制测试。
[PDFio 1.6.6 内容接口](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio-content.h)
[2.3.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-drawing-20261208.json)

### PDF 2.4.0 候选包

| PDFio 1.6.6 接口组 | xlang 调用 |
| --- | --- |
| 五种颜色空间构造与页面注册 | `createStandardColorSpace()`、`createMatrixColorSpace()`、`createPrimaryColorSpace()`、`createPaletteColorSpace()`、`createIccColorSpace()` 和 `Dictionary.addColorSpace()` |
| ICC 数据、文件及输出意图 | `createIccProfile()`、`createIccProfileFile()`、`addOutputIntent()` |
| 图像数据、PNG/JPEG 文件和行尺寸 | `createImage()`、`createImageFile()`、`PdfObject.imageWidth()`、`imageHeight()`、`imageRowBytes()` |

原始图像检查行长度与缓冲区范围，并保留 PDFio PNG 预测器的列宽上限。透明度由软蒙版保存。
图像及 ICC 文件接口使用同批 PDFio 运行库，资源归所属文档持有。
Windows 和 Linux x64 各通过 10 个静态检查、JIT 和独立 AOT 用例，包含中文路径的 PNG、JPEG、ICC 文件，
以及 RGBA 像素、软蒙版、索引色和配置字节回读。2.0.0 和 2.3.0 独立程序换用新桥接库后均通过。
原生回归覆盖图像大小、宽行计算和资源循环。Linux 使用 ASan、UBSan 和泄漏检测。
[PDFio 1.6.6 资源接口](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio-content.h)
[2.4.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-resources-20261208.json)

### PDF 2.5.0 候选包

`Document.createFont()` 和 `createFontFile()` 映射 PDFio 的 TrueType/OpenType 内存及文件嵌入接口。
Unicode 模式使用复合字体和 `ToUnicode` 映射，单字节模式使用 WinAnsi。原生文档销毁字体后，
绑定再释放嵌入内存字体时保留的字节。Windows 非 ASCII 路径交由 xlang 读取，随后走内存嵌入入口。
测试字体和许可证来自锁定的 PDFio 1.6.6 源码归档。
Windows 和 Linux x64 各通过 12 个静态检查、JIT 和独立 AOT 用例。重新打开后逐字节核对字体流，
也验证了 2.0.0、2.4.0 独立程序的桥接库替换，以及内存分配失败和作用域退出时的清理。
Windows 的 Poppler 渲染显示拉丁重音和希腊字形，pypdf 提取结果与原文一致。
[PDFio 1.6.6 字体接口](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio-content.h)
[2.5.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-fonts-20261208.json)

### PDF 2.6.0 候选包

新增文档标题、作者、创建工具、关键词、语言、来源文件名、生成工具、主题和时间字段的读取，
以及 PDFio 支持的对应写入接口。`titleValue()` 保留缺失值，`title()` 继续提供空串回退。
语言标签由 PDF 文档持有。日期沿用 PDFio 的 Unix 秒和缺失值约定。

`setPermissions()` 支持 AES-128 和 RC4-128 写入，保留原生权限位。`openWithPassword()`
提供单次密码输入，`openWithPasswordProvider()` 支持原生触发的同步重试和取消。
PDFio 1.6.6 补丁让信息字典中的十六进制日期复用上游日期解析，也恢复了加密短字符串的读取。
Windows 和 Linux x64 各通过 14 个静态检查、JIT 和独立 AOT 用例，均用新版桥接库和 PDFio
运行通过了 2.0.0 独立程序。pypdf 互读验证覆盖了加密、日期和权限，也发现仍需处理 PDF 1.7
非 ASCII 信息字典文本的编码兼容。
[PDFio 1.6.6 文件接口](https://github.com/michaelrsweet/pdfio/blob/v1.6.6/pdfio-file.c)
[2.6.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-document-options-20261208.json)

### PDF 2.7.0 候选包

PDF 1.7 文档信息字段中的非 ASCII 文本以带 BOM 的 UTF-16BE 写入，适用于明文和加密文件。
读取识别 PDFDocEncoding、UTF-16 和 PDF 2.0 带 BOM 的 UTF-8。生产工具字段标明 PDFio 1.6.6 时，
也兼容该版本早期文件中能通过严格校验的无 BOM UTF-8。该回退会优先按 UTF-8 解读有歧义的字节。
XMP 字段用流式方式转义和写入。测试覆盖字面字符串和十六进制字符串、补充平面字符、空字段，
以及转义后超过 8 KiB 的元数据。
Windows 和 Linux x64 各通过 15 个用例的静态检查、JIT 和独立 AOT。
pypdf 互读验证覆盖明文、AES-128 和 RC4-128，核对了信息字典和解密后的 XMP 内容。
[ISO 32000-1 文本字符串](https://opensource.adobe.com/dc-acrobat-sdk-docs/pdfstandards/PDF32000_2008.pdf#page=94)
[2.7.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-text-20261215.json)

### PDF 2.8.0 候选包

| PDFio 1.6.6 入口 | xlang 调用与行为 |
| --- | --- |
| `pdfioPageCopy` | `Document.copyPage()` 追加来自读文档的页面，保留继承属性并重映射共享对象 |
| `pdfioObjCopy` | `Document.copyObject()` 递归复制间接引用和流，返回已写完的目标对象 |
| `pdfioArrayCopy`、`pdfioDictCopy` | `copyArray()`、`copyDictionary()` 返回可编辑容器。跨文档复制后可关闭源文档，同一写文档内复制共享嵌套容器 |
| `pdfioDictIterateKeys` | `Dictionary.iterateKeys()` 支持嵌套读取、返回 false 提前停止和异常传播。遍历时阻止修改文档、打开流和关闭文档 |
| `pdfioStreamGetToken` | `ReadStream.nextToken()` 返回独立持有的字节。上游对文件结束和解析错误均返回 false，映射为 null |

[合并示例](../lib/bindings/pdf/examples/merge.xl)展示了逐个打开、复制和关闭源文档。
[复制补丁](../lib/bindings/pdf/native/pdfio-1.6.6-copy.patch)处理显式 null、空容器、
非流对象的数值 `/Length`、源流提前结束和部分写入失败。原生复制失败后应丢弃输出文件。

两平台的公开头各有 195 个函数，xlang 直接声明了 140 个，编译后的桥接库另外引用 47 个。
这些数字只统计声明及引用。仍需处理文件输出和错误回调、临时文件、创建选项及五个可变参数格式化入口。
`setLanguage()` 通过文档持有的字符串写入目录，规避 `pdfioFileSetLanguage` 借用临时文本的问题。

Windows 和 Linux x64 各通过 19 个用例的静态检查、JIT 和独立 AOT。pypdf 独立读取两平台的
AOT 结果，验证共享引用、循环引用、页面资源和加密文件的解码内容。Linux 原生测试使用
ASan、UBSan 和泄漏检测，验证了源流提前结束及该页面复制路径上的 64 个分配失败点。
[2.8.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-copy-20261215.json)

### PDF 2.9.0 候选包

| PDFio 1.6.6 入口 | xlang 调用与行为 |
| --- | --- |
| `pdfioFileCreate` | `pdf.create()` 的 `CreateOptions` 指定版本、默认媒体框和裁剪框。省略版本沿用 1.7，显式 null 使用上游默认 2.0 |
| `pdfioFileCreateTemporary` | `pdf.createTemporary()` 创建临时文件，关闭前可用 `filename()` 取得路径，调用者负责删除 |
| `pdfioFileCreateOutput` | `pdf.Document.createOutput()` 保留写入回调直至关闭。正数短写重试剩余部分，零、负数和超长返回值使输出失败 |
| `pdfio_output_cb_t` | `OutputChunk` 仅在本次回调有效，`copy()` 和 `prefix()` 提供可保留的字节 |
| `pdfio_error_cb_t` | 创建与读取入口可选 `ErrorHandler`，接收文件名与诊断文本，允许针对可恢复警告返回 true |

[流式输出示例](../lib/bindings/pdf/examples/stream_output.xl)展示了写入内存再读回的过程。
[输出补丁](../lib/bindings/pdf/native/pdfio-1.6.6-output.patch)为不可回写的流设置间接长度对象，
检查写入失败，并在压缩流收尾失败时释放 zlib 状态。Linux 的泄漏检测在修复前复现了
268,096 字节的泄漏，修复后同一夹具通过 ASan、UBSan 和泄漏检测。

Windows 与 Linux x64 各通过 22 个静态检查、JIT 和独立 AOT 用例。两平台保留 58 个既有
桥接导出，新增 8 个。原生测试覆盖回调持有失败、部分初始化回滚和 11 处短写中断。
[独立读取检查](../tools/check_pdf_output.py)用 pypdf 严格模式核对两个平台的输出，
包括复制前后的 32 KiB 二进制数据、尾部字节、页面边界、正文与加密元数据。

两平台的 195 个公开函数中，xlang 直接声明 140 个，桥接库另引用 49 个。
仍需处理 5 个可变参数入口并核查完整签名与生命周期。语言设置沿用目录写入方案。
选择 PDF/A 配置不保证成品符合标准，PCLm 限文件输出。Windows 非 ASCII 临时目录仍待验证。
[2.9.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-pdf-output-20261215.json)

### PDF 2.10.0 候选包

| PDFio 1.6.6 入口 | xlang 调用 |
| --- | --- |
| `pdfioStringCreate`、`pdfioStringCreatef` | `Document.withStrings()` 传入的 `StringFormatter` 提供 `createString()` 和 `createStringf()`。分配失败返回 null，使用 `FormattedString.copy()` 保留文本 |
| `pdfioDictSetStringf` | 在 `Dictionary.withFormat()` 中调用 `setStringf()`，准备后的 SDK 同时保留键和值 |
| `pdfioStreamPrintf` | 在 `WriteStream.withFormat()` 中调用 `printf()`，包含 PDFio 的 `%H`、`%N` 和 `%S` 转义 |
| `pdfioContentTextShowf`、`pdfioContentTextNewLineShowf` | 同一格式化作用域中的 `showTextf()`、`showTextOnNewLinef()`，保留 Unicode 选项和字词间距 |
| `pdfioFileSetLanguage`、`pdfioDictSetRect` | `Document.setLanguage()` 先让文档持有文本再设置并核对结果。`Dictionary.setRectangle()` 使用已检查分配失败的矩形入口 |

[发票示例](../lib/bindings/pdf/examples/invoice.xl)使用原生 C 可变参数。格式串应由程序控制，
每个参数必须与 C 转换符的类型和宽度匹配。参数不匹配会产生未定义行为。五个格式化函数
使用包含终止符在内的 8192 字节缓冲区。格式化对象和借用的文本在回调结束后失效。
流式写入期间，嵌套的输出回调也不能用仍在作用域内的格式化对象再次写入同一条流。

Windows 和 Linux x64 各通过 25 个静态检查、JIT 和独立 AOT 用例，保留 66 个原有桥接导出。
两平台均通过 2.0.0 文档示例和 2.9.0 输出测试的独立程序兼容检查。pypdf 严格读取
[手写 C 对照程序](../lib/bindings/pdf/test/format_native.c)与 xlang 的输出，核对标题、
32 个字典项、解码后的页面指令和 8250 字节数据。Linux 原生测试启用 ASan、UBSan、
泄漏检查并注入三处字符串分配失败。Windows 使用中文 TEMP 重跑测试，另验证含补充平面
字符的目录、文件删除、缓冲区过小和 TEMP 缺失时的处理。

[接口检查工具](../tools/check_pdf_api.py)使用两平台对应的 Clang 声明目录、候选包和测试回执，
编译核对 195 个函数签名、55 个枚举值、三个版本宏、矩形布局、矩阵类型和四类回调。
其中 146 个函数由 xlang 直接声明，另外 49 个逐项关联原生适配函数。每个入口均在用例生成的
C 代码中找到带 ABI 检查的调用点。调用点存在不能证明运行时已执行每条分支。
完整错误语义、所有权和生命周期仍需逐项复核，当前交付树保持 2.0.0。
[2.10.0 验收记录和逐函数清单](../dev/release-materials/provenance/extlib-api-parity-pdf-format-20261215.json)

## Sciter 2.27.0 函数表核查

[Windows 核查记录](../dev/release-materials/provenance/extlib-api-parity-sciter-win-slots-20261220.json)逐项列出 SDK 主表、图形表和请求表的名称及函数指针状态。下表分母是当前引擎上实际存在非空函数指针的表项数，分子是其中在绑定实现文件中找到同名标识符的数量。实现文件同时含有两个引擎的条件分支，名称匹配只能帮助定位待查项，不能证明调用路径或功能等价。

| Windows x64 引擎 | 主表 | 图形表 | 请求表 |
| --- | ---: | ---: | ---: |
| classic ABI 9 | 148 / 177 | 70 / 70 | 28 / 28 |
| standard ABI 10 | 149 / 174 | 72 / 72 | 29 / 29 |

standard 的 `SciterGetViewExpando` 与 `SciterProc` 指针为空。请求表中被条件编译禁用的 `Request` 未计入。
两套头文件分别定义 42 和 43 个控件编号，核对了合并后的 46 个常量。Windows DLL 的 249 个公开 C 函数均与绑定头文件匹配。xlang 直接声明 248 个，旧入口 `xl_sciter_run` 由 `xl_sciter_run_checked` 取代。

使用 `tools/check_sciter_api.py --sdk <SDK 的 include 目录> --generate <工作目录>` 生成两个探针。按原生测试的 C++17 编译选项增加 `-Ilib/bindings/sciter/native`，分别编译生成的两个源文件。运行时依次传入引擎文件路径和工作目录下对应的 `legacy.txt` 或 `standard.txt`。最后使用同一 SDK，传入 `--measure <工作目录> --runtime <绑定动态库> --output <结果文件>`。Linux 需要单独编译和实测。

## Sciter 2.29.2 经典 GTK 窗口退出与主循环

[原生专项](../lib/bindings/sciter/test/gtk_loop.cpp)关闭隐藏窗口和辅助窗口，确认主窗口仍然可以继续处理事件。宿主提前结束循环时，`run()` 返回前移除关闭监听，后续关闭窗口不会中止宿主的下一次循环。

[双端各 88 项验收](../dev/release-materials/provenance/extlib-api-parity-sciter-gtk-loop-20261222.json)另在 Linux 为原生弹窗、脚本诊断与事件循环专项打开 `G_DEBUG=fatal-criticals`，对照上轮的 GTK 退出警告。未验证所有桌面环境或其他 GTK 版本。

## Sciter 2.29.1 库位弹出提示

[库位提示](../lib/bindings/sciter/examples/bin_hint.xl)读取选中商品的库位并在旁边显示。`showPopup` 使用同窗口锚点，`showPopupAt` 使用相对窗口坐标，`hidePopup` 可从面板或子元素调用。

[双端各 88 项验收](../dev/release-materials/provenance/extlib-api-parity-sciter-children-20261221.json)覆盖位置参数、跨引擎和跨窗口误用、重新加载页面和关闭句柄。原生测试对照两套引擎的调用状态，模拟回调同时释放两个句柄。标准版在 Windows 成功隐藏后仍保留弹出标志。另核对动态库的 257 个公开 C 函数。尚未实测多显示器定位、焦点和真实鼠标操作。

前两轮 Linux 测试先后在库位提示和零件链接遇到固定子节点位置问题。5 个范例改用 `Element.childByTag` 查找正文，检查重名元素、大小写和文档替换，并在两端重新运行整套用例。 在 Linux 另核对两套引擎输出的预期语法错误和抛出值，保留失败记录。 两个原生弹窗探针按标签定位正文，并在继续访问子元素前保留句柄。 Linux 单独运行脚本诊断时，JIT 和独立程序各出现 3 次 `gtk_main_quit` 未进入主循环的警告，已记录，窗口退出语义仍待核查。

本次验收还覆盖页面函数与元素方法、元素数据请求和到达通知、表单请求、读取资源归档、读取与回填控件、子元素排序与交换、通过值传递页面元素和节点、页面链接、引擎信息与刷新。这些用例在 2.29.1 的完整套件中运行，中间版本没有单独计入双平台验收。

## Sciter 2.20.0 名称与页面变量

[双端各 58 项验收](../dev/release-materials/provenance/extlib-api-parity-sciter-variables-20261219.json)包括两套引擎的原生对照。`Window.atomValue` 保留无符号 64 位标识，`atomNameBytes` 复制回调字节，非 ASCII 名称不保证两套引擎都按 UTF-8 往返。旧版变量入口即使返回零，读取已声明的变量仍得到 `undefined`，原脚本值未改变。标准版支持读写及替换原生函数，释放回调关闭新值或窗口时只释放一次。

[补货范例](../lib/bindings/sciter/examples/reorder.xl)把库存数传入标准版脚本，读回目标库存与现有库存的差额。尚未覆盖空窗口全局变量、全部宿主和应用命令。

## Sciter 2.19.0 图像、路径和文字的脚本值

[双端各 54 项验收](../dev/release-materials/provenance/extlib-api-parity-sciter-assets-20261219.json)及两套引擎的原生对照包含图像、路径、文字布局、画布借用与设备上下文结果。
[图标目录范例](../lib/bindings/sciter/examples/icon_catalog.xl)将图形存入脚本映射，在关闭原对象后取回并绘制。可用 `XLANG_SCITER_ICONS` 保存 184×64 PNG。
相同图像的不同句柄共享绘制状态，嵌套绘图时拒绝再次修改正在绘制的图像。文字值保留原始 DOM 依赖，页面刷新后失效。
无法确认来源的脚本或容器文字对象会被拒绝。画布及设备上下文仅在回调期间有效。

两套绘图表按具名调用点核对，旧版 70/70，标准版 72/72。标准版的设备上下文入口仅在 Windows 编译。
Windows 标准版的离屏图像获取原生设备上下文失败，旧版和 Linux 不支持此入口。没有确认 Direct2D 成功绘制。
仍需检查更多图形对象保留和释放场景、原生宿主、应用命令及事件。

## Sciter 2.18.0 文字布局和元素快照

[双端验收](../dev/release-materials/provenance/extlib-api-parity-sciter-text-20261219.json)每端 50 项。
[发货标签](../lib/bindings/sciter/examples/shipping_label.xl)在 360×108 图像上排版，
可用 `XLANG_SCITER_LABEL` 保存 PNG。`Element.createText` 和 `createStyledText` 支持
布局框、度量快照、九种锚点和保留引用。原始元素包装释放后文字仍能绘制，
替换文档或关闭窗口后拒绝使用失效布局。标准版 `Element.snapshot` 返回独立图像，
旧版缺少该入口，返回 `GRAPHIN_NOTSUPPORTED`。

双端直接调用 SDK 核对同一 96 像素宽的布局，旧版为三行，标准版为一行。
保留各引擎实际返回的指标。绘图表显式调用达到旧版 62/70、标准版 63/72。
值对象转换和原生绘图句柄仍未覆盖。

## Sciter 2.17.0 路径与渐变

[双端记录](../dev/release-materials/provenance/extlib-api-parity-sciter-vectors-20261219.json)每端 47 项。
[趋势图范例](../lib/bindings/sciter/examples/trend_chart.xl)在 320×144 图像上绘制面积图，
设置 `XLANG_SCITER_TREND` 可写出 PNG。路径支持直线、圆弧、二次和三次曲线，
`closePath` 闭合轮廓，`close` 释放当前引用。补充多边形、圆角、线性与径向渐变，
检查色标、保留引用、路径剪裁与状态栈混用及引擎错配。

Windows 和 Linux 分别用两套引擎与直接调用 SDK 的原生绘制结果比较，
64×64 图像的 16,384 字节逐字节一致。按显式调用统计，旧版绘图表覆盖 55/70 项，
标准版 55/72 项。原生返回不支持的情形单独保留。

## Sciter 2.16.0 离屏图像和绘图回调

[Windows 和 Linux 各 44 项验收及原生 SDK 比对](../dev/release-materials/provenance/extlib-api-parity-sciter-graphics-20261219.json)
包含图像创建与保留、BGRA 像素、编码保存、基本几何、合成、坐标转换、状态及裁剪栈。
`examples/stock_chart.xl` 绘制 160×96 库存图，设置 `XLANG_SCITER_CHART` 可保存 PNG。
`Image.paint` 借出的画布仅在同步回调内有效；抛出异常后也会失效。同一图像的别名在绘制期间
不能保存或再次绘制。已验证窗口关闭后保留图像、跨引擎拒绝和保存回调两次分配故障。

两平台两版引擎的直接 `gCreate` 均返回 3，使用 `imagePaint` 可绘制。
Windows 经典版解码自行编码的 8×8 JPEG 返回 -1，直接 SDK 结果一致。Windows 标准版与
Linux 的两个版本均返回 0。Windows 使用独立桌面，Linux 使用 Xvfb 和 GTK。
本版有具名调用的绘图槽位为经典版 37/70、标准版 37/72，暂未验收硬件渲染。

## Sciter 2.15.0 资源加载与请求

[验收报告](../dev/release-materials/provenance/extlib-api-parity-sciter-resources-20261219.json)包含 Windows 和 Linux x64 各 40 个静态检查、JIT 和独立 AOT 用例。两种 ABI 均用真实引擎测试，Windows 使用隔离桌面，Linux 使用 GTK 3、Xvfb 和 Mesa 软件渲染。锁定的经典和标准引擎分别核对 28 和 29 个启用的 Request API 槽位，槽位被引用不能证明各个分支均已运行。

[资源加载范例](../lib/bindings/sciter/examples/resource_loader.xl) 通过 `app://` 提供页面和相对样式表，并保留 GTK 引擎的内置 `sciter:` 模块处理。事件回调可同步提供、拒绝或转交请求，也可保留请求并通过异步接口完成。测试覆盖分块数据、成功与失败状态、回调替换和异常、回调内关闭、借用视图过期，以及窗口关闭时仍未完成的请求。

双端对照 SDK 调用。Windows 上两个引擎对非 ASCII 请求头的处理都无法保证原值保留，建议使用 ASCII。真实远程 HTTP、并发网络关闭、图形、嵌入和其他事件还需专项验收。

## Sciter 窗口与文档配置

| SDK 入口 | xlang 调用 |
| --- | --- |
| `SciterLoadFile`、`SciterLoadHtml`、`SciterSetHomeURL` | `Window.loadFile()`、`loadHtml()`、`setHomeUrl()` |
| `SciterSetCSS`、`SciterSetMediaType`、`SciterSetMediaVars`、`SciterSetOption` | `setCss()`、`setMediaType()`、`setMediaVars()`、`setOption()` |
| `SciterGetPPI`、`SciterGetMinWidth`、`SciterGetMinHeight`、`SciterVersion` 和 API 表版本 | `ppi()`、`minWidth()`、`minHeight()`、`engineVersion()` |
| 标准引擎的 `SciterWindowExec` 状态、激活和位置命令 | `state()`、`setState()`、`activate()`、`placement()`、`setPlacement()` |

HTML 保留字节长度和可空的基准 URL，媒体变量要求归属于同一个窗口。窗口控制返回
原生指针宽度的有符号结果。X11 的显示和隐藏状态由窗口系统处理，查询可以返回
上一次已处理的状态。应用事件循环、宿主嵌入、DOM、资源请求和图形还需要各自的验收。

2.7.0 候选包在 Windows x64 与 Linux x64 各通过 20 个静态检查、JIT 和独立 AOT
用例。两平台均校验了原有 55 个导出符号及新增的 16 个导出。Linux GUI 运行在 WSL2
的 Xvfb 中。候选包与本地运行时的已安装包分别保留。
[2.7.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-window-20261205.json)

### Sciter DOM 遍历与文本

| SDK 入口 | xlang 调用 |
| --- | --- |
| `SciterGetRootElement`、`SciterGetFocusElement`、`SciterFindElement`、`SciterGetElementByUID` | `Window.rootElement()`、`focusElement()`、`elementAt()`、`elementByUid()` |
| 元素子项、父项、索引、UID、标签、文本及元素转节点 | `Element.childCount()`、`child()`、`parent()`、`index()`、`uid()`、`tag()`、`text()`、`setText()`、`asNode()` |
| 节点类型、子项、兄弟、父元素、元素转换及文本 | `DomNode.kind()`、`childCount()`、`child()`、`firstChild()`、`lastChild()`、`nextSibling()`、`previousSibling()`、`parentElement()`、`asElement()`、`text()`、`setText()` |

每个元素和节点句柄分别持有原生引用。开始显式加载新文档时释放旧句柄，关闭窗口时
释放当前句柄。验收覆盖 Unicode、成功但未找到元素、不能转为元素的节点和越界索引。
原生 SDK 对照显示，两套锁定的 Linux 引擎在该夹具上以 `SCDOM_OPERATION_FAILED`
返回 UID 回查失败，Windows 返回相同的元素。

2.8.0 候选包在 Windows x64 和 Linux x64 各通过 22 个静态检查、JIT 和独立 AOT
用例，各平台保留 71 个原有导出并新增 25 个。候选包尚未正式交付。
[2.8.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-dom-20261205.json)

### Sciter DOM 属性、样式与 HTML

| SDK 入口 | xlang 调用 |
| --- | --- |
| `SciterGetAttributeCount`、索引属性名和值、按名称读取或设置属性、`SciterClearAttributes` | `Element.attributeCount()`、`attributeName()`、`attributeValue()`、`attribute()`、`setAttribute()`、`clearAttributes()` |
| `SciterGetStyleAttributeCB`、`SciterSetStyleAttribute` | `style()`、`setStyle()` |
| `SciterGetElementHtmlCB`、`SciterSetElementHtml` | `html()`、`setHtml()`，覆盖 SDK 的六种位置 |

属性保留空字符串和缺失值的区别，`null` 用于删除属性。HTML 序列化以 UTF-8 字节
返回，字符串与字节输入均使用长度。两代引擎均保留被替换子树中已持有的子元素引用，
空 HTML 写入返回 `SCDOM_INVALID_PARAMETER`。

2.9.0 候选包在 Windows x64 和 Linux x64 各通过 24 个静态检查、JIT 和独立 AOT
用例，各平台保留 96 个原有导出并新增 10 个。2.8.0 的 DOM 独立 AOT 测试也在
2.9.0 原生桥上通过。
[2.9.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-dom-attributes-20261205.json)

### Sciter DOM 选择器与回调

`Element.select()` 映射 `SciterSelectElements` 和 `SciterSelectElementsW`。
`selectParent()` 映射 `SciterSelectParent` 和 `SciterSelectParentW`，保留从当前元素
开始匹配的深度规则。
字符串参数走上游宽字符入口，字节参数走窄字符入口。回调返回非零值会停止遍历。

`ElementView` 仅在单次回调中有效。`Element.retain(view)` 单独获取原生引用，供
回调结束后使用。验收覆盖嵌套查询、回调异常、视图过期、在回调中关闭来源元素，以及
延迟关闭窗口。

2.10.0 候选包在 Windows x64 和 Linux x64 各通过 26 个静态检查、JIT 和独立 AOT
用例。两平台均保留原有 106 个导出，并新增 10 个。2.9.0 的属性与 HTML 独立 AOT
测试也在 2.10.0 原生桥上通过。
[2.10.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-dom-selectors-20261205.json)

### Sciter DOM 构造与树修改

| SDK 入口 | xlang 调用 |
| --- | --- |
| `SciterCreateElement`、`SciterCreateTextNode`、`SciterCreateCommentNode` | `Window.newElement()`、`newTextNode()`、`newCommentNode()` |
| `SciterCloneElement`、`SciterInsertElement`、`SciterDetachElement`、`SciterDeleteElement` | `Element.clone()`、`insertInto()`、`detach()`、`deleteElement()` |
| `SciterNodeInsert`、`SciterNodeRemove` | `DomNode.insert()`、`remove()`，保留四种插入位置和结束行为开关 |

新建对象和深复制的对象直接接管 SDK 返回的引用。同代引擎的跨窗口移动成功后，绑定将
已持有的子树句柄转交目标文档。两代引擎的原生对照均确认，测试中分离后的注释仍可读取，
重新插入该节点返回 `SCDOM_INVALID_HANDLE`。超出正有符号索引范围的插入按 SDK 的
追加语义处理。试图将节点插入自身或其后代会返回 `SCDOM_INVALID_PARAMETER`。

2.11.0 候选包在 Windows x64 和 Linux x64 各通过 28 个静态检查、JIT 和独立 AOT
用例。两平台均保留原有 116 个导出，并新增 9 个。2.10.0 的选择器独立 AOT 测试也在
2.11.0 原生桥上通过。
[2.11.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-dom-tree-20261205.json)

### Sciter DOM 状态、布局与滚动

| SDK 入口 | xlang 调用 |
| --- | --- |
| 元素状态位、深层可见性和启用状态 | `Element.state()`、`setState()`、`visible()`、`enabled()` |
| 元素位置、固有尺寸、更新和重绘 | `location()`、`intrinsicWidths()`、`intrinsicHeight()`、`update()`、`refresh()` |
| 滚动几何、位置设置、滚动到视口 | `scrollInfo()`、`setScrollPosition()`、`scrollToView()` |
| 捕获、原生窗口句柄和高亮 | `setCapture()`、`releaseCapture()`、`nativeWindow()`、`Window.highlightedElement()`、`setHighlightedElement()` |

矩形和滚动记录保留有符号坐标。标准引擎接受 `AS_PPX` 以返回物理像素，经典引擎
对此标志返回 `UNSUPPORTED`。两代引擎公开的 30 个状态位和两个滚动标志均已对照
SDK 头文件核验。

2.12.0 候选包在 Windows x64 和 Linux x64 各通过 30 个静态检查、JIT 和独立 AOT
用例。两平台均保留原有 125 个导出，并新增 17 个。2.11.0 的 DOM 树独立 AOT
测试也在 2.12.0 原生桥上通过。
[2.12.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-dom-layout-20261205.json)

### Sciter DOM 事件订阅与派发

| SDK 入口 | xlang 调用 |
| --- | --- |
| `SciterAttachEventHandler`、`SciterWindowAttachEventHandler` 及对应解绑 | `Element.subscribe()`、`Window.subscribe()`、`EventSubscription.close()` |
| `SciterSendEvent`、`SciterPostEvent` | `Element.sendEvent()`、`postEvent()`，保留来源元素和指针宽度的原因值 |
| `SciterSetTimer` | `Element.setTimer()`，以毫秒为单位，零间隔取消指定计时器 |

回调可在派发期间解绑，元素跨窗口移动时订阅跟随元素。事件视图只在回调期间有效，
可在回调中保留元素句柄和复制行为事件的脚本值。当前提供初始化、行为和计时器三组
事件的类型化参数。其余事件组可读取组编号和监听元素。

2.13.0 候选包在 Windows x64 与 Linux x64 各通过 34 个静态检查、JIT 和独立 AOT
用例。两平台均保留 142 个原生导出并增加 19 个，且能运行 2.12.0 编译的独立 AOT
布局用例。两代引擎均通过原生回调引用失败后恢复的测试。
[2.13.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-dom-events-20261205.json)

### Sciter 类型化输入事件与具名派发

| SDK 入口或参数 | xlang 调用 |
| --- | --- |
| `SciterFireEvent` | `Element.fireEvent()`，支持名称、脚本值、来源、指针宽度的原因值和异步排队 |
| `SciterTraverseUIEvent` | `Element.traverseMouse()`、`traverseKey()`，返回原生的已处理标志 |
| 鼠标、键盘、焦点、滚动、手势和拖放交换参数 | `EventView` 的类型化读取方法、元素引用、拖放脚本数据及可写的光标、取消焦点和交换模式字段 |

经典版与标准版分别使用锁定 SDK 的键盘修饰位。经典版手势额外提供时间、位移和
缩放或角度。具名事件在两代引擎上均把发起派发的元素作为目标，并保留显式传入的
来源元素。同步派发期间源值受保护。排队后调用者可以修改或关闭原始值。

2.14.0 候选包在 Windows x64 和 Linux x64 各通过 35 个静态检查、JIT 和独立 AOT
用例，保留 161 个原生导出并新增 14 个。两代引擎的 SDK 头文件共对照了 212 个
新增常量。鼠标、键盘、焦点和具名事件用真实引擎验证，滚动、手势和拖放字段
用 SDK 结构夹具验证。Linux GUI 在 WSL2 的 Xvfb 中运行。
[2.14.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-sciter-event-payloads-20261205.json)

## YAML 标量直接转整数的编译器回归

库存范例触发了 `int(stock.scalar() ?? "0")` 的临时所有权错误。修正检查型整数转换的所有者
记录时机后，Windows 隔离编译器通过原表达式和可空原生字符串的静态、JIT、独立 AOT 回归。
[复现、文件摘要和测试边界](../dev/release-materials/provenance/extlib-api-parity-yaml-integer-20261219.json)单列了两个未通过的编译器检查：
窄整数转换数量与断言不符，以及文本分片读取操作的所有权目录与实现不一致。
未覆盖现有发布编译器，范例仍使用显式字符串局部变量。这两组编译器用例不计入扩展库总数。

## YAML 2.39.0 把节点校验结果交给编辑器

[数量校验](../lib/bindings/yaml/examples/check_quantity.xl)返回可独立保存的 `Diagnostic`。按行列展示错误，同时保留适合选中文本的起止标记。原始解析记录不变。

[Windows 和 Linux 各 124 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-node-diagnostic-20261222.json)覆盖自定义文件与行列、关闭后读取、外部节点和过期节点、原诊断对象及错误状态恢复。静态核对 513 个名字，其中显式引用 422 个。未将新建节点的合成位置作为原文标记。

Linux 旧工具链在 `dispatch_record.xl` 的整数转换处报所有权错误。在原样例上复现后，使用仓库 `4e0f454c2` 的 `xl6_ir_lower.c` 重新编译，单独替换该目标文件并在同一环境中重试。保留原失败记录。

本次验收还覆盖并行解析多份清单、逐份指定批量解析规则、从调度记录开头提取 YAML、组合订单子树写出装运清单。这些用例在 2.39.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## YAML 2.34.0 按文档写出整树和子树

[分发托盘记录](../lib/bindings/yaml/examples/split_load.xl)从两份货车清单中各选一个托盘，使用相同的标签缩写和不同的标签前缀。`TreeWriter` 输出各自带有标记和换行的文档，`Node.emitDocument()` 可单独导出含原指令的子树。

[双端各 109 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-tree-stream-20261221.json)覆盖标签切换、注释、JSON 输入、别名范围、回调短写和抛错、重入、所有权、关闭和分配失败。默认输出块式 YAML。别名指向选区外锚点时，导出会在写入前失败。

本次验收还覆盖映射键改名和复合键替换、自定义比较与标量令牌、直接查询映射的键和值、清单边界和标签指令、配置检查日志、固定容量输出、记录长度与变长编码、线性分配器与拣货批次、批次扫码去重、流式预览和选单、共享诊断日志、文件输入与多文档读取、将文档写入文件、文档范围内的标签匹配与事件注释、用事件构建可编辑文档、在可编辑树上声明标签与版本。这些用例在 2.34.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## YAML 2.17.0 节点元数据和清理回调

[路由评审](../lib/bindings/yaml/examples/route_owners.xl)记录路由所属团队，遍历时读取节点标注，写出的配置不包含内部信息。`Node.setMetadata` 按长度复制文本，`metadata` 返回独立快照，`clearMetadata` 可以清除节点或整棵树的标注。

[双端各 58 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-node-metadata-20261220.json)覆盖空值、内嵌零、映射键、修改失败、关闭、清理后重新注册、遍历重入和适配层分配失败。清理回调由绑定持有。复制文档和通过副本提交编辑都不保留原节点标注。

## YAML 2.16.0 创建别名和路径引用

[共用重试策略](../lib/bindings/yaml/examples/share_retry.xl)把同一锚点用于两个服务，修改策略后写出配置，重新解析并检查两个别名。`Value.alias` 接受锚名，`Node.referenceValue` 可生成锚名、绝对路径和相对路径。路径形式依赖 libfyaml 扩展。

[双端各 55 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-aliases-20261220.json)验证跨文档重用、分配失败、插入位置、无效名称、旧引用、前向引用与覆盖目标时的回滚。插入时检查目标和顺序，后续移动节点仍可能改变路径含义。

## YAML 2.15.0 替换映射值后保留父节点

[更新部署目标](../lib/bindings/yaml/examples/deploy_override.xl)用 `setValue` 写入包含井号的版本标签，用 `setEntry` 写入列表。修复上游直接替换映射值后父节点缺失、子节点绝对路径被截短的问题。覆盖已有值时先修改副本，再复制来恢复父节点，因此有整棵树的复制开销。

[双端各 52 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-replace-20261220.json)验证相同子树、复合键、标签、别名、替换顺序和旧节点失效。两条替换路径均注入适配层分配失败，逐次检查原值和旧引用，并验证重试。

## YAML 2.14.0 用文本和集合构造文档

[生成任务配置](../lib/bindings/yaml/examples/job_manifest.xl)把 `false`、`0042` 和 `[blue, green]` 按原文写入并读回。`Value.text`、`Value.mapping` 和 `Value.sequence` 可重复使用，写入时各自创建新节点。映射支持首尾添加并拒绝重复键，序列支持头部、中间和末尾插入。

[双端各 49 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-values-20261220.json)覆盖特殊字符、父节点、顺序、跨文档指针、失败后旧引用仍有效以及遍历时拒绝修改。每个文本字段上限 16 MiB，拒绝内嵌 NUL。公开头文件中 513 个名字已有 293 个在源码中显式引用。

## YAML 2.13.0 写入带注释的配置

[任务配置](../lib/bindings/yaml/examples/worker_config.xl)在映射键上方写中文说明，在标量值旁写范围和单位。`Writer.scalar` 在块模式下为新事件附加注释，根标量可同时使用两个位置。上游在序列项和某些键值位置可能生成不正确的缩进或丢弃注释，写入器会在发送前拒绝这些位置。

[双端各 46 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-annotations-20261220.json)逐字节比较两种输出并重新解析七处注释，验证参数错误后继续写入、回调失败和提前关闭。公开头文件中 513 个名字已有 287 个显式引用。已有令牌的注释改写仍待补齐。

## YAML 2.12.0 流式标注和令牌分类

[检查端口](../lib/bindings/yaml/examples/lint_port.xl)读取配置时直接标记第 2 行第 7 列的 `70000`。`reportEvent` 可对值、标签和锚点分别报告，`reportToken` 将原生令牌交给上游一次，复制的文本仍可读。

[双端各 43 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-stream-report-20261220.json)检查输出停止、异常恢复、游标占用和令牌所有权。核对了 253 个常量和五个令牌分类函数。公开头文件中的 513 个名字已有 285 个显式引用，剩余接口及错误语义仍待核查。

## YAML 2.11.0 预读、回退和计数

[任务分配](../lib/bindings/yaml/examples/workers.xl)先统计任务数量，再用 `peekEvent()` 和 `skipNext()` 逐项检查。`checkpoint()` 保留当前集合开始事件与解析位置。回退仅支持字符串输入且未启用流式别名解析。原生计数遇到别名可能在返回 `-1` 时已向前读取，绑定用额外回退点保留读取位置。

[双端各 40 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-lookahead-20261219.json)覆盖别名、嵌套集合、回调输入、强制 JSON、提前关闭、重置分配失败与回退后取子树。公开头文件 513 个名字中 277 个有显式引用，仍需补足其余接口和语义。

## YAML 2.10.0 从事件流选取子树

[按地区选择服务](../lib/bindings/yaml/examples/region.xl) 在遇到目标区域时调用 `Reader.takeSubtree()`，其余区域通过 `skipSubtree()` 跳过。子文档保留读取时的标签和输入，在读取器重置或关闭后仍能使用。跳过分支只检查事件结构，跨子树引用的外部锚点不会自动复制。字符串输入仍需保留原文。

[双端各 37 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-subtree-20261219.json)覆盖重复键、截断输入、别名、回调中断、重复消费和分配失败。Linux 首次构建 overlay 范例超过 60 秒，使用可配置的单步时限重跑。头文件清单的 513 个名字中有 266 个可在当前代码中找到引用，仍需逐项验收语义。

## YAML 2.9.0 路径事件和流式配置检查

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-yaml-compose-20261219.json)包含每端 34 个静态检查、JIT、独立 AOT 用例和 208 个常量。
[副本数检查范例](../lib/bindings/yaml/examples/replicas.xl)按文档序号和路径定位副本不足的服务。
`Reader.compose` 默认按流处理，复杂键使用临时文档。开启别名解析时逐份加载并回放。
`PathEvent` 可在读取器关闭后保存，`PathContext` 的整数数据槽只在回调中有效。
测试覆盖键标签、中文、空键、复杂键、别名、回调异常、提前停止、重入、重置与借用失效。

SDK 会复用含旧数据的路径组件，新集合和新键需清空相应数据。键中含转义零字节时路径模式明确报错，可用普通事件读取完整键。
原生测试在两种模式下逐个事件中断并重置，Linux 绑定层另以 ASan、泄漏检测和 UBSan 验证。
组合器头文件的 41 个公开函数均存在显式调用，整个 SDK 的 513 个函数中绑定源码引用 265 个。
上游未实现的子树跳过返回码未开放。其他诊断方式、输入输出、构造和分配器仍需补齐。

## YAML 2.8.0 结构化诊断和源码标注

[Windows 和 Linux 各 30 项验收](../dev/release-materials/provenance/extlib-api-parity-yaml-diagnostic-20261219.json)
覆盖解析错误的文件、位置、严重级别、模块和消息快照。`Document.diagnostics()` 中的数据在关闭文档后
仍可读取，`fromAdapter` 标明由适配层产生的诊断。`Document.report` 通过同步回调输出指定节点的
源码和标记。`examples/validate_stock.xl` 检查库存，设置 `XLANG_YAML_REPORT` 可将含行列的警告写入文件。

已检查中文和百分号、提前停止、回调异常、借用片段失效、报告期间拒绝修改、非终止输入与分配失败。
锁定的 libfyaml 0.9.6 声明了 FYEM_REFLECTION，模块名称表却只到 FYEM_ENCODE，适配层单独处理末项。
当前统计有 220/513 个公开函数存在具名调用，另核对了 208 个常量。尚需更多事件及令牌诊断、
输入输出方式、文档状态和分配器验证。

## YAML 2.7.0 逐事件构建与文档筛选

[双端验收记录](../dev/release-materials/provenance/extlib-api-parity-yaml-builder-20261219.json)每端 27 项。
[清单筛选范例](../lib/bindings/yaml/examples/select_manifest.xl)通过 `stepDocument()` 查看清单开头，
使用 `finishDocument()` 读完生产服务，使用 `skipDocument()` 丢弃其他环境的剩余事件。
跳过时仍检查语法，未建树的部分不做重复键检查。文档结束后，必须先取走或跳过当前文档。
已返回的树和事件快照在重置或关闭读取器后仍可使用。构建中不提供可变的半成品节点。

原生测试逐个事件中断并重置，覆盖尚未绑定值的映射键、完成待取的文档、五个桥接分配失败点和重复键。
Linux 在适配层和测试程序启用 ASan、泄漏检测和 UBSan，上游静态归档未插桩。
锁定头文件的 513 个函数名中，绑定源码显式引用 214 个。这个数字只反映源码引用情况。
自定义事件和文档状态构造、分配器、诊断回调和线程工具等仍待补齐。

## YAML 2.6.0 多文档读取与树遍历

[双端报告](../dev/release-materials/provenance/extlib-api-parity-yaml-traversal-20261219.json)包含 Windows、Linux x64 各 24 个静态检查、JIT 和独立 AOT 用例，核对 188 个常量及文档迭代头的 16 个入口。两端头文件分别列出 513 个函数声明，绑定源码出现其中 204 个名称。该统计用于定位缺口，不能证明完整语义。

[部署清单范例](../lib/bindings/yaml/examples/manifests.xl) 使用 `Reader.nextDocument()` 逐份读取服务配置，遍历容器镜像。读取器重置或关闭后，已返回的树仍能读取和复制。节点和文档可按前序遍历、回放事件和向回调发射内容。`walkStream` 支持多份文档共用一对流边界。遍历时拒绝编辑或关闭相关文档。

测试覆盖回调重入、异常、提前停止、短写、空文档、混合读模式及第二份文档语法错误。Linux 另在绑定层执行 ASan、UBSan、泄漏检测和分配失败用例。仍需补全增量构建器、诊断回调和更多输入输出接口。

## YAML 2.5.0 令牌游标与读取器复用

[双端验收与头文件清单](../dev/release-materials/provenance/extlib-api-parity-yaml-cursor-20261219.json)覆盖 Windows 和 Linux x64 各 20 个静态检查、JIT 与独立 AOT 用例。新增游标分块读取、字节和码点回推、诊断快照、输入重置及统计标量长度的范例。Linux 另用 ASan、UBSan 和泄漏检查执行绑定层分配失败测试，上游静态库未插桩。

固定版本的底层分块读取跨片段时会覆盖先前写入的位置。绑定限制每次读取的长度，并显式推进目标指针。未读完或出错时先创建新解析器再释放旧输入，避免旧流的未闭合集合影响下一次解析。双端各提取 513 个函数声明，其中 186 个名称出现在绑定源码中，名称比对不代表语义验收。

## YAML 文档树与事件流

| libfyaml 0.9.6 入口 | xlang 调用 |
| --- | --- |
| `fy_scan`、`fy_scan_token_free` | `Reader.nextToken()` 返回令牌快照 |
| `fy_parser_parse`、`fy_parser_event_free` | `Reader.nextEvent()` 返回事件快照 |
| `fy_parser_set_input_callback` | `Reader(input=read)` 按解析器请求的长度提供字节块 |
| `fy_emitter_create`、`fy_emitter_cfg.output` | `Reader.formatTo()`、`Writer(output=write)`、`finishOutput()` |
| `fy_document_state_*`、`fy_document_start_event_version` | `Event.documentState` 保留文档开始时的版本、指令、标记和 JSON 模式 |
| `fy_token_get_comment`、`fy_token_get_comments`、`fy_tag_token_*`、`fy_tag_directive_token_*` | `Token` 保存各位置注释、标签简写和指令组成部分 |
| `fy_version_default`、`fy_version_supported_iterate`、`fy_version_compare`、`fy_version_is_supported` | `defaultVersion()`、`supportedVersions()`、`Version.compare()` 和 `supported()` |
| `fy_emit_event_from_parser`、`fy_emit_to_string_collect` | `formatStream()` 格式化多文档流 |
| `fy_emit_event_create`、`fy_emit_event` | `Writer` 创建并发射流、文档及节点事件 |
| `fy_document_create`、`fy_document_set_root` | `Document()`、`replaceRoot()` |
| `fy_node_sequence_insert_before`、`fy_node_sequence_append`、`fy_node_sequence_remove` | `insert()`、`append()`、`removeAt()` |
| `fy_node_mapping_append`、`fy_node_pair_set_value`、`fy_node_mapping_remove_by_key` | `setEntry()`、`removeEntry()` |
| `fy_node_set_tag`、`fy_node_set_anchor_copy`、`fy_node_resolve_alias`、`fy_document_resolve` | `setTag()`、`setAnchor()`、`aliasPath()`、`resolve()` |

文档持有 libfyaml 借用的片段和标签文本。读取的事件和令牌为独立快照。
2.2.0 支持回调读写、分块 UTF-8、语法标记范围和隐式空值。输入回调及
Writer 的输出回调由实例持有。输出块仅在回调期间有效，可用 `chunk.copy` 保存。
短写、回调异常、重入、快照寿命及桥接分配失败均有单独测试。

Windows 和 Linux x64 各通过 8 个静态检查、JIT 与独立 AOT 用例，并在编译时
对照了 160 个常量。两端均保留 2.1.0 的 66 个桥接导出，增加 41 个，
并用旧版流测试构建的 AOT 程序加载新版原生库运行通过。Linux 另对原生桥接
分配失败用例运行了 ASan 和 UBSan。
[2.2.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-yaml-stream-20261215.json)

### YAML 2.3.0 节点与路径查询

| 上游入口 | xlang 映射 |
| --- | --- |
| `fy_path_parser_create/reset/destroy`、`fy_path_parse_expr_from_string` | `PathParser` 可复用，`compile()` 保留表达式所需的输入 |
| `fy_path_expr_build_from_string/free/dump/to_document` | `PathExpression` 支持独立编译、诊断文本及表达式树 |
| `fy_path_exec_create/reset/destroy/execute/results_iterate` | `PathExecutor.execute()` 和 `query()` 收集所有匹配节点，未命中时返回空数组 |
| `fy_node_by_path`、`fy_node_get_path*`、`fy_node_get_*reference` | `Document.node()`、`Node.find()`、路径、引用和别名查找 |
| 序列与映射迭代、键值对和下标查找 | `Node.items()`、`entries()`、`pairAt()`、`lookup()`、`lookupSimple()`、`lookupKey()`、`lookupNull()` |

节点保留所属文档，在关闭文档或成功修改树结构后失效。上游 0.9.6 在路径解析错误后
可能残留错误的表达式模式，绑定会在下一次编译时重建失败的解析器。原生 JSON 指针
经过数组时可能丢失下一个分隔符。`jsonPointer()` 逐段处理，`find()` 保留上游行为。

两端各通过 13 个检查、JIT 和独立 AOT 用例。YPath 头文件的 13 个公开函数均有
映射，另核对了 185 个常量和 49 个由 xlang 直接或经头文件适配调用的上游导出。
2.2.0 的三个旧版 AOT 用例分别加载新版原生库通过。Linux 原生桥接故障测试
通过了 ASan 和 UBSan。通用诊断对象、令牌迭代器、流解析器复用、文档复制与
插入、排序回调及其余公开头文件仍需逐项核对。
[2.3.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-yaml-path-20261215.json)

### YAML 2.4.0 复制、合并与排序

[配置合并](../lib/bindings/yaml/examples/overlay.xl)和[优先级排序](../lib/bindings/yaml/examples/sort.xl)覆盖新增操作。
文档和子树副本保留输入字节，独立管理标签指令。跨文档插入在临时树完成，失败保留原节点。
自定义比较先计算稳定顺序，再调用原生映射或序列排序。比较时禁止修改同一文档。

Windows 与 Linux x64 各 17 个 xlang 用例经过静态检查、JIT 和独立 AOT 验证。
Linux 使用本地 QEMU TCG 上的 Debian 12，分配失败测试另用 ASan 与 UBSan 验证桥接代码。
Windows 另测四个 2.3.0 独立程序加载新 DLL，原 128 个桥接导出全部保留。
[验收记录](../dev/release-materials/provenance/extlib-api-parity-yaml-copy-20261218.json)
列出本次源码摘要和范围。诊断回调、令牌迭代、解析器复用、其余输入输出接口及完整上游核对仍待完成。

## Jieba 词典、模型与 TextRank

`DictionaryFiles` 支持单独指定资源路径，新增文件和内存两种运行期用户词典加载。
HMM 查询映射四个状态的起始、转移和发射对数权重。`TextRank` 提供独立实例及
窗口大小、迭代次数和返回数设置。

### Jieba 2.3.0 候选包

[独立词典示例](../lib/bindings/jieba/examples/dictionary.xl)只加载基础词典即可做最大概率分词、
全模式分词和词性标注。`Dictionary` 和 `Segmenter` 均可读取词条原始标签、对数权重、
单字用户词状态和逐字候选词图。边的末尾位置为从零开始的 Unicode 标量下标，包含末字。
未知单字保留一条词条为空的边。查询结果在原词典修改或关闭后仍然可读。

[SDK 准备工具](../tools/prepare_jieba_sdk.py)固定上游压缩包并应用补丁。修正了删除单词时
同前缀的其他词一并消失、单字状态未同步和基础词频不合法时触发断言的问题。
同一实例需要串行使用。批量加载中途出错时，之前生效的修改仍会保留。

Windows 和 Linux 各通过 6 个用例。两端独立程序合计导入各自的 69 个 xlang 桥接声明，
另保留 2.0.0 的旧入口。2.0.0 和 2.2.0 的独立程序均能使用新桥接库。
原生测试将边、偏移和词条逐一与 `DictTrie::Find` 比对，另覆盖 44 个构造分配失败点。
Linux 启用 ASan、UBSan 和泄漏检测。独立 HMM、混合与搜索分词器构造以及底层 Unicode
工具仍有缺口。[验收记录和映射](../dev/release-materials/provenance/extlib-api-parity-jieba-dictionary-20261215.json)

### Jieba 2.4.0 候选包

[独立分词器示例](../lib/bindings/jieba/examples/segments.xl)展示了混合分词和搜索分词共享词典及
HMM 模型。最大概率、全模式和 HMM 分词器也可以单独构造。每个分词器有自己的分隔符。
共享输入的修改会立即生效，关闭输入句柄不影响现有分词器和提取器。共享对象需串行访问。

`HMMModel` 支持状态标签、起始概率、转移矩阵和四张发射表的读写。重载沿用上游的发射
条目合并语义，解析失败时保留原模型。`Segmenter.copyModel()` 复制并重新关联模型内部指针。
`RuneText` 和 `cutRange` 使用左闭右开的 Unicode 标量范围，保留原文偏移。
`Trie` 无需外部词典即可存储独立的键、替代词、权重和标签。TF-IDF、TextRank 均支持共享输入。
详细用法见[包说明](../lib/bindings/jieba/README.md)。

[接口检查工具](../tools/check_jieba_api.py)要求 `--cli`、`--package-root`、`--headers`、
`--limonp` 和 `--receipt`。两个头文件参数分别指向准备好的 CppJieba 和 limonp 的
`include` 目录。两端均核对了 91 个函数签名、20 种构造方式、41 个字段和 17 个常量。
每端 13 个用例同时通过静态检查、JIT 和独立 AOT。独立程序合计导入 156 个绑定声明。
另保留一个旧入口，复测了 2.0、2.2 和 2.3 的独立程序。

原生测试分别覆盖词典构造、Trie 插入和搜索分词器共享输入时的 45、15 和 33 个
C++ 分配失败点。Linux 同时启用 ASan、UBSan 和泄漏检测。尚未覆盖 limonp 的
全部分配失败路径。原始节点指针、诊断流与平台文件辅助接口也没有逐项独立暴露。
上游宽松的数字和 UTF-8 解码规则及 C 字符串对内嵌零字节的限制见[验收记录](../dev/release-materials/provenance/extlib-api-parity-jieba-segments-20261215.json)。

### Jieba 2.13.0 前缀回退与词条回收

[运输线路范例](../lib/bindings/jieba/examples/route_rules.xl)在冷链和南京专线依次下线时改用更短的前缀，苏州线路保持不变。前缀树在删除最后一个词条时回收空分支。插入失败会丢弃新建后缀，关闭时迭代释放节点。匹配、替换和删除按 SDK 解码后的字符序列识别键。

[双端各 37 项验收](../dev/release-materials/provenance/extlib-api-parity-jieba-prune-20261221.json)覆盖 32,768 字符长键、共享前缀、分配失败和已复制的结果。Windows 另用上一版编译的 34 个独立程序核对新旧 DLL 输出。主词典缓存和用户词典的词值存储仍沿用 SDK 生命周期，未覆盖 limonp 全部内存分配点。

本次验收还覆盖主词典和用户词频。这些用例在 2.13.0 的完整套件中运行，中间版本没有单独计入双平台验收。

### Jieba 2.11.0 关键词权重和错误文件

[物流工单](../lib/bindings/jieba/examples/ticket_keywords.xl)给超温报警更高的业务权重，展示已知词的频率乘积和未知词的回退均值。适配后的 CppJieba 在三个构造入口都拒绝带错误尾缀、下溢、非有限或内嵌 NUL 的 IDF 数字。已有提取器仍可使用。

[双端各 31 项验收](../dev/release-materials/provenance/extlib-api-parity-jieba-idf-20261221.json)另核对共享对象寿命、重复词条和关键词偏移。Windows 用 28 个独立程序对比 2.10.0 及本版 DLL 的输出。空行及列数错误仍沿用上游的跳过与行数统计规则。

本次验收还覆盖搜索位置和关键词权重、模型权重校验和失败回滚。这些用例在 2.11.0 的完整套件中运行，中间版本没有单独计入双平台验收。

### Jieba 2.8.0 批量解码和搜索高亮

[高亮范例](../lib/bindings/jieba/examples/highlights.xl) 使用 `RuneText.words` 按排名提取重叠命中，`stringsFromWords` 返回显示文字。`WordRange` 采用左闭右开的字符范围，保留原始字节和字符偏移。`decodeRunes` 区分空输入成功和截断失败。上游接受部分不合法的 UTF-8 序列，不宜用作编码验证。

[双端各 23 项验收](../dev/release-materials/provenance/extlib-api-parity-jieba-ranges-20261219.json)包括 167 个调用入口、分配失败、空数组、区间越界及关闭后读取副本。Windows 另将 2.7.0 的 20 个独立程序分别配合新旧动态库运行，核对输出一致。

### Jieba 2.7.0 逐行检查用户词典

[词典检查](../lib/bindings/jieba/examples/dictionary_review.xl) 逐行统计有效词条、词性和词频。`DictionaryInput` 持有原生输入流，支持保留或去掉行尾回车、模型行读取、重新定位与关闭。区分空行、内嵌零字节、流错误和文件结束。Windows 另核对补充平面字符的 UTF-16 路径单元。

[双端各 20 项验收](../dev/release-materials/provenance/extlib-api-parity-jieba-input-20261219.json)包括独立程序使用的 165 个接口、无效流状态与构造分配失败。Linux 首次导入检查在构建第 17 个程序时超时，重测前后核对原候选包全部文件。Windows 另用上一版 17 个独立程序回归。原生输入能读到的字节不一定是合法模型数据。

### Jieba 2.6.0 按长度传递词条

词典、前缀树、分词图、词性和分隔符等 27 个接口改用带长度字符串，保留旧符号。
[分类词典范例](../lib/bindings/jieba/examples/taxonomy.xl) 展示包含零字节的分类键。
双端各 17 例，独立程序的导入合并后覆盖 156 项当前声明，另核对 49 项旧入口。
Windows 上 15 个按 2.5.0 编译的独立程序使用新旧动态库时输出逐字节相同。
Linux 两项原生测试启用 ASan、UBSan 和泄漏检测，覆盖构建、共享和替换词条时的分配失败。

### Jieba 2.5.0 候选包

[建立倒排索引](../lib/bindings/jieba/examples/index_text.xl) 将标题和正文以零字节分隔，按原文记录两处命中位置。
分词、词性标注、标签查询、TF-IDF 与 TextRank 使用带长度的文本，保留开头、中间及结尾的零字节。
词典键、文件名和分隔符仍遵循 C 字符串限制。SDK 补丁修正了 Linux 载入 Windows 换行文件时
标签和停用词残留回车的问题。两端显式构造 CRLF 夹具。

[双平台记录](../dev/release-materials/provenance/extlib-api-parity-jieba-counted-20261218.json)
包含每端 15 个用例、152 项 C++ 接口检查、17 个常量和 156 个独立程序导入。另保留 22 个旧入口。
Windows 将 2.4.0 的 13 个独立程序逐个换用新旧动态库，输出逐字节相同。
两端复测了词典、Trie 和共享模型的 45、15、33 个分配失败点。Linux 启用 ASan、UBSan 及泄漏检测。
原生节点指针、诊断流、平台文件工具与 limonp 全部分配失败路径仍待核对。

## LevelDB 2.18.0 自定义环境工厂与只读文件视图

[库存复核](../lib/bindings/kv_native/examples/inventory_audit.xl)通过 `Environment.readOnly()` 查看库存，拒绝覆盖后重新读取原数量。该视图不提供只读数据库打开方式。`withProvider()` 接收与 LevelDB 1.23 匹配的原生 C++ 工厂，保留底层环境直到自定义实例析构。

[双端各 40 项验收](../dev/release-materials/provenance/extlib-api-parity-leveldb-env-factories-20261221.json)检查磁盘和内存写入限制、嵌套观察器和关闭视图后的读操作。独立 C++ 提供器验证工厂失败、数据库、顺序文件、表迭代器、写文件、日志、锁及两种后台任务。七个环境均在最后一个依赖释放后析构一次。自定义缓存、并发关闭与完整失败语义仍需补齐。

本次验收还覆盖C++ 比较器和过滤策略。这些用例在 2.18.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## LevelDB 2.16.0 统计环境操作

[库存交接](../lib/bindings/kv_native/examples/stock_handoff.xl)先检查数据库锁定，再核对数据库关闭后的加锁和解锁次数。用 `Environment.observe()` 包装已有磁盘或内存环境，`target()` 返回独立持有的下一级环境。十九项计数包含失败的调用。时钟、休眠和后台调度也经当前环境转发。

[双端各 35 项验收](../dev/release-materials/provenance/extlib-api-parity-leveldb-environment-wrapper-20261221.json)核对嵌套环境、独立快照、内存数据与磁盘隔离、原始引用提前关闭，以及工作线程完成通知。七组原生测试另核对四线程并发计数和被包装对象的销毁顺序。计数是单项原子读取，跨项比较应在后台任务结束后进行。

本次验收还覆盖独立表的排序与缓存。这些用例在 2.16.0 的完整套件中运行，中间版本没有单独计入双平台验收。

## LevelDB 2.14.0 打开、修复和销毁状态

[初始化目录](../lib/bindings/kv_native/examples/start_catalog.xl) 使用 `openStatus` 独占建库，确认第二次初始化保留原值。支持传入 `OpenOptions`。打开失败返回状态和空数据库。快照继续持有原库及锁，释放后可重新打开。修复和销毁分别使用 `repairStatus` 与 `destroyDatabaseStatus`，原有异常接口保留。

[双端各 30 项验收](../dev/release-materials/provenance/extlib-api-parity-leveldb-open-status-20261219.json)另含自定义提供程序和 C++ 直接对照。修复分别使用独占创建的临时库和私有内存环境，销毁只操作内存库。未穷举损坏数据、多线程关闭或 C++ 自定义子类。

## LevelDB 2.13.0 保留数据库操作状态

`Database.getStatus`、`putStatus`、`removeStatus`、`writeStatus` 和 `Snapshot.getStatus` 通过各平台配套的 C++ 适配层保留原生状态。读取时区分缺失与空值。[可选备注](../lib/bindings/kv_native/examples/optional_note.xl) 演示继承默认值、隐藏、自定义和恢复。

[双端各 27 项验收](../dev/release-materials/provenance/extlib-api-parity-leveldb-db-status-20261219.json)另附独立实现和 C++ 对照。测试五类失败、含零字节的消息、销毁数据库后的错误副本、快照失效和分配异常。第一次 Linux 运行返回成功但没有导出有效归档，报告使用重新执行的结果。打开、修复与销毁仍须补齐状态语义，尚未覆盖所有公开 C++ 子类及扩展点。

## LevelDB 2.12.0 二进制键切片和范围

`Slice.view()` 共享字节并保留独立位置，支持前缀移除、子范围、无符号字节读取、相等和字节顺序比较。
`Status.copy()` 独立保留状态消息，`Range.fromSlices` 和 `Database.approximateRanges` 支持成组估算。
[租户订单范例](../lib/bindings/kv_native/examples/tenant_keys.xl) 遍历带零字节的复合键，根据前缀截取订单号。小范围的估算可为零。

双端各 25 项主套件，另运行独立提供者测试。原生代码按 SDK 对照 5376 个视图、32256 对比较，
Linux 启用 ASan、UBSan 及泄漏检测。仍需核对自定义 C++ 子类、数据库状态精度和并发关闭。

## LevelDB 2.11.0 比较器、过滤器和打开选项

[双端报告](../dev/release-materials/provenance/extlib-api-parity-leveldb-policy-20261219.json)包含 Windows 和 Linux x64 各 23 个静态检查、JIT 和独立 AOT 用例。另对自定义比较器、过滤器和日志器执行独立提供者测试，未重复计入主套件。[目录过滤范例](../lib/bindings/kv_native/examples/catalog_filter.xl) 先排除一定不存在的商品编码，再查询可能命中的条目。

`Comparator` 支持默认字节序、自定义顺序、名称及两种键缩短操作。C 端自定义比较器的缩短操作保持原值。`FilterPolicy` 支持按一组键生成过滤器、附加到已有前缀及检查可能命中。内置布隆过滤器接受空键组，固定版本的 C 端自定义提供者要求至少一个键。`OpenOptions.settings()` 读取选项快照，`setReuseLogs` 设置恢复时尝试复用日志。

原生用例对照了 256 种字节值、四种过滤器参数、默认和修改后的选项。Linux 对适配代码启用 ASan、UBSan 和泄漏检测。仍需继续核对任意 C++ 子类、值类型、故障注入和并发关闭。

## LevelDB 2.10.0 内存文件系统与数据库

[双端报告](../dev/release-materials/provenance/extlib-api-parity-leveldb-memory-20261219.json)记录两端各 21 个静态检查、JIT 及独立 AOT 用例。使用 [临时修改范例](../lib/bindings/kv_native/examples/preview.xl) 对同一逻辑路径上的持久数据库和内存库做隔离验证。`Environment(memory=true)` 选择 `NewMemEnv`，打开选项、数据库和锁各自保留依赖。读写、列表、改名、日志、锁和独立表使用所选环境。内存目录、文件锁、同步和日志遵循 SDK 的简化语义。

两端用原生 C 和 C++ 接口执行 16 轮创建和销毁，在删除文件、移除数据库、释放环境后读取已打开的文件。Linux 适配层另启用 ASan、UBSan 及泄漏检测。Windows 包缺少助手头文件，使用相同 1.23 源码归档中的声明并实测 DLL。原生环境句柄布局依赖锁定版本。

用 `tools/catalog_extlib_header.py --language c++ --public-cpp` 分别提取两端公开头，再用 `tools/check_leveldb_cpp_api.py` 核对声明分组。两端均包含 131 个公开方法，Windows 有 13 个自由函数声明，Linux 有 14 个。清单另记构造、析构、字段、类型和常量，排除不可访问、隐式生成和已删除成员。自定义环境和任意包装器仍待补齐。

## LevelDB 2.9.0 通用 LRU 缓存

[双端验收报告](../dev/release-materials/provenance/extlib-api-parity-leveldb-cache-20261219.json)记录 Windows 和 Linux x64 各 19 个静态检查、JIT 及独立 AOT 用例。新增的 `LruCache` 独立存放应用字节，避免与数据库的原生块缓存混用。[响应缓存范例](../lib/bindings/kv_native/examples/response_cache.xl) 从数据库读取响应并刷新，旧请求的句柄继续读取之前的值。

原生测试按四种容量执行 1,024 轮操作，逐轮对照 SDK 的命中、计费和删除次数。回调在分片锁释放后才执行，测试覆盖借用失效、重新查询、关闭缓存、抛出异常和拒绝持有回调。Linux 对测试和适配层启用 ASan、泄漏检测和 UBSan。自定义原生缓存子类及并发关闭仍需单独核对。

## LevelDB 2.8.0 批次和迭代器状态

新增 `WriteBatch.assign`、`approximateSize` 和 `visitStatus`。
[按大小提交批次](../lib/bindings/kv_native/examples/batch_budget.xl) 演示复制、预算检查与提交。
遍历分别返回原生状态和访问者的停止码。停止后不再调用访问者，借用切片在回调返回后失效。
`Iterator.status()` 区分正常结束和原生错误。

Windows 和 Linux x64 各 17 例通过静态检查、JIT 和独立 AOT。
双端原生测试与 C++ 批次对照，并用五类错误迭代器验证释放后仍能读取含零字节的诊断。
Linux 在测试和适配代码上启用 ASan、泄漏检测和 UBSan。
C++ 适配依赖 LevelDB 1.23 的两处内部布局，打包时核对锁定的二进制散列。
其他构建的 ABI、可自定义的 C++ 抽象类及并发关闭尚未全部验证。

## LevelDB 1.23 的 C 接口基线

Windows 和 Linux 已交付的 LevelDB 原生库均导出 `leveldb/c.h` 声明的全部
68 个函数。当前 xlang 桥接调用其中 15 个，公开了数据库打开、关闭、读写和删除，
以及创建、独占打开和同步写入参数。[LevelDB 1.23 C 头文件](https://github.com/google/leveldb/blob/1.23/include/leveldb/c.h)

| 上游接口组 | 函数数 | 剩余映射及验收点 |
| --- | ---: | --- |
| 数据库 | 12 | 原子批写、迭代器与快照创建、属性、批量范围大小估计及范围压实。属性字符串由调用者用 `leveldb_free` 释放。范围使用带长度的键，压实允许省略边界。 |
| 数据库管理 | 2 | 销毁和修复数据库，沿用打开数据库时的路径编码、选项和错误处理。 |
| 迭代器 | 10 | 状态、错误、双向移动、二进制键定位及键值读取。上游键值只借用至下次修改迭代器，迭代器依赖存活的数据库。 |
| 写入批次 | 7 | 创建、释放、清空、添加写入或删除、遍历和追加。遍历回调的键值仅在调用期间有效。 |
| 打开选项 | 16 | 公开已有的创建和独占设置对应的选项对象，以及校验、缓冲区、文件和块大小、重启间隔、压缩、比较器、过滤器、缓存、环境及日志器。 |
| 比较器与过滤器 | 5 | 自定义比较、名称、过滤及析构回调和内置 Bloom 过滤器。保留回调状态至依赖它的数据库结束，过滤器返回的内存须由上游分配器兼容地释放。 |
| 读写选项 | 8 | 按调用指定校验和、缓存填充、同步写入及快照。快照须由创建它的数据库释放。 |
| 缓存与环境 | 5 | LRU、默认环境及测试目录。数据库持有对配置中原生对象的借用。 |
| 内存与版本 | 3 | `leveldb_free` 已用于归还上游缓冲区，主次版本仍需公开。 |

C 接口之外继续按同版本公开 C++ 头文件核对状态分类、自定义 `Env` 和文件对象、
日志器、通用缓存与独立表的读写。

### LevelDB 2.1.0 候选包

| 上游入口 | xlang 调用 |
| --- | --- |
| `leveldb_write`、`leveldb_writebatch_create/destroy/clear/put/delete/append` | `WriteBatch`、`Database.write()` |
| `leveldb_create_snapshot`、`leveldb_release_snapshot`、`leveldb_readoptions_set_snapshot` | `Database.snapshot()`、`Snapshot.get()`、`Snapshot.iterator()`、`Snapshot.close()` |
| `leveldb_create_iterator`、全部十个 `leveldb_iter_*` | `Database.iterator()` 以及 `Iterator` 的定位、读取、状态和关闭方法 |
| `leveldb_readoptions_set_verify_checksums`、`leveldb_readoptions_set_fill_cache` | 创建快照和迭代器时的读取参数 |

批次的创建、编辑、释放和迭代器的移动使用权威头文件声明直接调用。xlang
在移动前检查迭代器位置，以免触发上游的有效性断言。数据库、快照和迭代器
共享原生数据库引用。每次读取迭代器键或值复制一次原生切片，返回值可在
后续移动或关闭后继续读取。迭代器创建时固定快照序列号。
[LevelDB 1.23 迭代器实现](https://github.com/google/leveldb/blob/1.23/db/db_impl.cc)

候选包直接或间接调用了 68 个 C 函数中的 38 个。批次遍历回调、通用的
逐次读写选项、管理接口和其余打开配置仍需映射。

### LevelDB 2.2.0 候选包

| 上游入口 | xlang 调用 |
| --- | --- |
| `leveldb_options_*` 的标量配置 | `OpenOptions`、`open(path, options)`、两种压缩常量 |
| `leveldb_get`、`leveldb_create_iterator` 和读取选项 | `get(key, options)`、`iterator(options)`、`ReadOptions.setSnapshot()` |
| `leveldb_put`、`leveldb_delete`、`leveldb_write` 和写入选项 | `put`、`remove`、`write` 的 `WriteOptions` 参数 |
| `leveldb_writebatch_iterate` | `WriteBatch.visit()`，保留操作顺序及删除与空值的区别 |
| `leveldb_property_value`、`leveldb_approximate_sizes`、`leveldb_compact_range` | `Database.property()`、`approximateSizes()`、`compact()` |
| `leveldb_repair_db`、`leveldb_destroy_db`、主次版本查询 | `repair()`、`destroyDatabase()`、`majorVersion()`、`minorVersion()` |

读取选项独立持有快照引用。使用时检查数据库身份，迭代器创建后保留自己捕获的视图。
读取选项多持有一个原生所有权记录，逐次读取和创建迭代器时进行一次归属检查。
批次回调在调用期间借用原生切片，显式读取 `copy` 可保留对应字节。回调内部拒绝
修改、关闭或提交当前正在遍历的批次。范围估算按列投影带长度的二进制键，桥接
使用一块工作区重排为上游数组并保存输出，原生调用后逐项填入 xlang 数组。
[LevelDB 1.23 C 接口实现](https://github.com/google/leveldb/blob/1.23/db/c.cc)

候选包直接或间接调用了 68 个 C 函数中的 53 个。余下 C 接口涉及缓存、环境、
日志器、自定义比较器和过滤器，以及它们的打开选项。C++ 公开接口继续按相同版本核对。

### LevelDB 2.3.0 候选包

| 上游入口 | xlang 调用 |
| --- | --- |
| `leveldb_cache_create_lru`、`leveldb_cache_destroy`、`leveldb_options_set_cache` | `Cache`、`OpenOptions.setCache()` |
| `leveldb_create_default_env`、`leveldb_env_destroy`、`leveldb_env_get_test_directory`、`leveldb_options_set_env` | `Environment`、`testDirectory()`、`setEnvironment()` |
| `leveldb_comparator_create`、`leveldb_comparator_destroy`、`leveldb_options_set_comparator` | `Comparator(ComparatorProvider)`、`setComparator()` |
| `leveldb_filterpolicy_create`、`leveldb_filterpolicy_create_bloom`、`leveldb_filterpolicy_destroy`、`leveldb_options_set_filter_policy` | `FilterPolicy`、`FilterProvider`、`setFilterPolicy()` |
| `leveldb_options_set_info_log` | `Logger(LoggerProvider)`、`setLogger()` |

打开选项为原生依赖持有引用，数据库在打开时保留一份依赖引用。因此替换选项中的
缓存或过滤器不会释放已经打开的数据库仍在使用的对象。依赖保存依靠引用计数，
热路径的键和值不经过额外转存。比较器和过滤器的提供方使用 C 回调签名，并负责
其代码在原生后台线程调用期间驻留。日志器使用提供方交付的同版原生句柄。
[LevelDB 1.23 C 绑定与回调实现](https://github.com/google/leveldb/blob/1.23/db/c.cc)

候选包已为 68 个公开 C 函数提供对应入口或由对象生命周期调用。
公开 C++ 接口仍需逐项映射，包括文件与环境对象、独立表、C++ 日志器构建及比较器的优化方法。

### LevelDB 2.4.0 候选包

| 上游 C++ 接口 | xlang 调用 |
| --- | --- |
| `Status` 分类与构造、`ToString` | `Status`、`makeStatus()`、带长度的 `detail` |
| `Env` 的顺序读取、随机读取、创建和追加文件 | `SequentialFile`、`RandomAccessFile`、`WritableFile` |
| `Env::GetFileSize`、`DumpFile` | `fileSize()`、`dumpFile()` |
| `TableBuilder`、`ChangeOptions`、`Add`、`Flush`、`Finish`、`Abandon` | `TableBuilder` 的对应方法 |
| `Table::Open`、`NewIterator`、`ApproximateOffsetOf` | `Table`、`TableIterator`、`approximateOffsetOf()` |

构建器检查键顺序并保留上一个键的副本。迭代器持有表，表持有随机访问文件，
读取键值时复制为独立结果。顺序和随机文件读取按长度返回字节并区分失败与 EOF。
Windows 的 C++ 模块使用与锁定 LevelDB 二进制匹配的 UCRT。
环境的目录与锁接口、自定义 C++ 比较器和过滤器等能力仍需补齐。
[LevelDB 1.23 TableBuilder 实现](https://github.com/google/leveldb/blob/1.23/table/table_builder.cc)

### LevelDB 2.5.0 候选包

| 上游 C++ 接口 | xlang 调用 |
| --- | --- |
| `Env::FileExists`、`GetChildren`、`CreateDir`、`RemoveDir`、`RemoveFile`、`RenameFile`、`GetFileSize` | `Environment` 的文件和目录方法 |
| `Env::NewSequentialFile`、`NewRandomAccessFile`、`NewWritableFile`、`NewAppendableFile` | `Environment` 的同名文件工厂 |
| `WriteStringToFile`、`ReadFileToString` | `writeFile()`、`readFile()`，保留二进制内容 |
| `Env::LockFile`、`UnlockFile` | `lockFile()`、`FileLock.release()` |
| `Env::NewLogger`、`Logger::Logv` | `newLogger()`、`FileLogger.writeLine()` |
| `Env::NowMicros`、`SleepForMicroseconds` | `nowMicros()`、`sleepForMicroseconds()` |

目录条目沿用上游顺序，Linux 保留原始文件名字节，Windows 返回从原生文件代码页转换的 UTF-8。
Windows 和 POSIX 上游均在解锁成功时销毁锁句柄，绑定会在解锁失败时保留句柄供调用方重试。
原生文件日志器可单独使用，数据库日志器注入沿用 `LoggerProvider`。
后台调度、可替换环境和自定义 C++ 比较器、过滤器仍需补齐。
[LevelDB 1.23 Env](https://github.com/google/leveldb/blob/1.23/include/leveldb/env.h)
[Windows 实现](https://github.com/google/leveldb/blob/1.23/util/env_windows.cc)
[POSIX 实现](https://github.com/google/leveldb/blob/1.23/util/env_posix.cc)

### LevelDB 2.6.0 候选包

| 上游 C++ 接口 | xlang 调用 |
| --- | --- |
| 写批次复制构造 | `WriteBatch(source)`，通过上游 C API 将操作追加到新批次 |
| `NewEmptyIterator`、`NewErrorIterator` | `emptyIterator()`、`errorIterator()` |
| `Iterator::RegisterCleanup` | 数据库、快照、独立表及工厂迭代器的 `registerCleanup()` |

迭代器清理使用 xlang 保活的闭包，指针实参按原值传递。原生表和独立迭代器直接注册，
使用 C API 的数据库和快照迭代器则按需创建辅助原生迭代器，由它在数据库引用释放前执行清理。
保活和注册各有原生记录，辅助迭代器只在首次注册时分配。写批次仍需补齐原生大小统计和
赋值接口，数据库 C 迭代器仍使用原有的诊断接口。
[LevelDB 1.23 写批次](https://github.com/google/leveldb/blob/1.23/include/leveldb/write_batch.h)
[LevelDB 1.23 迭代器](https://github.com/google/leveldb/blob/1.23/include/leveldb/iterator.h)

### LevelDB 2.7.0 候选包

| 上游 C++ 接口 | xlang 调用 |
| --- | --- |
| `Env::Schedule`、`Env::StartThread` | `Environment.schedule()`、`startThread()`，传递单次回调与指针参数 |
| `Env::GetTestDirectory` | `testDirectoryStatus()`，返回原生状态和可空的路径字节 |

已提交任务持有 xlang 闭包，并独立于发起提交的环境对象。原生模块在首次提交时保留至进程退出，
以覆盖 LevelDB 默认后台线程的寿命。后台错误由 xlang 的待处理回调错误通道交付。
1.23 的调度器在启动工作线程或分配队列节点时抛出异常，可能留下已加锁的内部互斥量。
绑定会释放未交付的闭包，原生调度器的这个限制仍然存在。
[LevelDB 1.23 Env](https://github.com/google/leveldb/blob/1.23/include/leveldb/env.h)
[Windows 实现](https://github.com/google/leveldb/blob/1.23/util/env_windows.cc)
[POSIX 实现](https://github.com/google/leveldb/blob/1.23/util/env_posix.cc)

## RocksDB 2.17.0 维护事件

[库存压缩](../lib/bindings/kv_native/examples/stock_events.xl)通过三个版本的重叠键触发重写，核对实际库存及合并后的记录数。`EventListener` 在后台回调返回前复制字段和路径。注册后可以共享设置，消息数和载荷字节均有上限。Windows 使用 SDK 的 C 入口，Linux 通过锁定的 9.11.2 C++ 头文件和动态库接入。

[双端验收](../dev/release-materials/provenance/extlib-api-parity-rocksdb-events-20261220.json)检查内存表封存、刷盘、压缩和子压缩、外部文件导入、预算、提前关闭和分配异常。Windows 直接引用 966/1049 个公开 C 函数。尚未实际触发写入停顿和后台错误，监听器不会重置数据库错误。

## RocksDB 2.16.0 后台日志

[订单导入](../lib/bindings/kv_native/examples/import_log.xl)写入 100 条订单，刷新并关闭数据库后再检查保留的错误消息。`Options.captureLog` 让后台线程把原始字节写入有界队列，xlang 通过 `take()` 读取独立副本。可以复制、替换或重置日志设置，队列提前关闭后丢弃旧回调。绑定不开放跨线程 xlang 回调。

[双端验收](../dev/release-materials/provenance/extlib-api-parity-rocksdb-log-20261220.json)覆盖实际数据库的打开和写入、四个并发生产者、队列覆盖、截断、标准错误前缀、分配失败和关闭后的旧回调。Windows 直接引用 922/1049 个公开函数。原生故障注入不含上游 C++ 分配器。

## RocksDB 2.15.0 复用读取缓冲区

[标签读取](../lib/bindings/kv_native/examples/label_buffer.xl)在同一快照中重试容量不足的读取。`ReadBuffer` 区分空值、缺失、容量不足与数据库错误，只有完整值可复制。Windows 普通数据库使用 11.1.1 的缓冲区读取和新版固定值句柄，Linux 9.11.2 以及没有该入口的事务数据库通过固定切片实现。

[双端验收](../dev/release-materials/provenance/extlib-api-parity-rocksdb-buffer-read-20261220.json)覆盖字节边界、快照、不同列族、错误后重用、两种事务模式、固定值的提前关闭和原生分配失败。Windows 公开 C 函数中已有 917/1049 个能查到直接引用。

## RocksDB 2.14.0 读取最新持久化配置

[写缓冲区核对](../lib/bindings/kv_native/examples/check_buffers.xl) 用 `SavedOptions` 打开最新的 OPTIONS 文件。默认列族和索引列族各取一个缓冲区，配置值合计 6 MiB，实际内存用量取决于缓冲区数量和使用状态。

[双端验收](../dev/release-materials/provenance/extlib-api-parity-rocksdb-saved-options-20261220.json)包括内存文件环境、动态修改后的配置、非法索引和原生分配失败。关闭缓存、环境和原始配置组后，使用独立选项副本只读重开双列族并核对二进制值。持久化设置无法还原全部自定义运行时对象。

## RocksDB 2.13.0 线程性能计数和快照序号

[读取开销](../lib/bindings/kv_native/examples/read_cost.xl) 用相同的快照重复读取两种记录，累计返回 330 和 80 字节。这是应用层读取量，不能据此推算磁盘流量。
`measurePerformance` 重置调用线程的计数器，拒绝嵌套测量，结束时恢复通过绑定设置的级别。上游 C API 没有读取当前级别的入口。`PerfSnapshot` 保存独立结果。

[双端验收](../dev/release-materials/provenance/extlib-api-parity-rocksdb-perf-20261219.json)包括线程之间的计数隔离及错误清理。Windows 和 Linux 分别核对 83 和 77 个具名指标，拒绝未命名编号。[接口核对工具](../tools/check_rocksdb_api.py)分别对照两端的头文件和运行库。两个 SDK 都声明了 `rocksdb_writebatch_wi_create_from`，当前二进制未导出它。

## RocksDB 2.12.0 本地只读副本和分列族过期

[两平台验收与上游源文件摘要](../dev/release-materials/provenance/extlib-api-parity-rocksdb-secondary-20261219.json)
记录了 Windows 55 项和 Linux 53 项。新增 `examples/read_replica.xl`，用不同的日志目录打开
共享主库文件的只读副本。单列族及多列族用例都检查读到旧值、显式追赶、拒绝写入和持有父对象，
覆盖 WAL 和刷盘后的 SST。它需要共享本地文件，未验收远程复制、故障切换和文件损坏恢复。

`openColumnFamiliesWithTtl` 和 `createColumnFamilyWithTtl` 支持分别设置过期时长，并拒绝在
普通数据库上使用专属接口。原生探针验证了超过 TTL 后仍可读取、手动压实后才删除的行为，以及
分配失败、重复列族和部分构造清理。两版锁定的 `c.cc` 在创建失败时都可能返回未初始化内部指针的
外壳。错误路径只用配套 C++ 运行库释放该外壳。这个处理依赖锁定实现，其他构建需重审。
复杂事务、更多配置和自定义提供者仍未完成。

## RocksDB 2.11.0 候选包

`Database.identity()` 读取数据库标识，`holdFiles()` 在持有期间暂停删除，释放时配对恢复。`updatesSince(sequence)` 返回 WAL 迭代器。按整批读取请求序号所在的写批次，记录包含批次起始序号、条数和独立保存的序列化内容。关闭迭代器后仍可按明确的列族映射重建写批次。

`examples/wal_replay.xl` 在两个临时数据库之间回放已保留的日志。两端验证批次所有权转移、列族映射和异常清理，Linux 原生测试另启用 ASan 和 UBSan。只接受已支持的用户变更及日志记录。源库并发写入、缺失 WAL、内部事务记录与故障切换尚不在该范例覆盖范围内。

## RocksDB 2.1.0 候选包

| RocksDB C 接口组 | xlang 调用 |
| --- | --- |
| 读写及只读列族打开、枚举、创建和删除 | `openColumnFamilies()`、`openColumnFamiliesReadOnly()`、`listColumnFamilies()`、`Database.createColumnFamily()`、`ColumnFamily.drop()` |
| 列族读写、范围删除、快照和有序迭代 | `ColumnFamily.get()`、`put()`、`remove()`、`removeRange()`、`snapshot()`、`iterator()` |
| 写批次 | `WriteBatch` 可在同一数据库内跨默认及具名列族原子提交 |

列族、快照和迭代器持有各自依赖，底层数据库在最后一个引用释放时关闭。
Windows x64 和 Linux x64 各通过 4 个静态检查、JIT 和独立 AOT 用例，均保留
原有 14 个桥接导出，并以新桥接库运行 2.0.0 独立程序。两平台的原生用例覆盖
重复列族、分配失败、快照资源寿命和释放后重新打开，Linux 用例启用 ASan 和 UBSan。
事务、合并运算符、检查点、备份、外部 SST 和完整选项继续补齐。
[2.1.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rocksdb-columns-20261205.json)

### RocksDB 2.2.0 候选包

两端都支持备份、按 ID 或最新版本恢复、验证、清理和检查点。通过
`BackupOptions` 配置备份目录、环境、共享文件、限速及并行度等选项。
检查点持有数据库引用，打开的备份引擎独立持有环境。备份和文件信息复制为
xlang 数据，文件的最小键和最大键按字节长度读取。示例见 [recovery.xl](../lib/bindings/kv_native/examples/recovery.xl)。

Windows 11.1.1 的 `ExportMetadata` 和 `importColumnFamily` 支持从另一数据库
导入列族，测试覆盖关闭源库后导入，以及把导出信息重建后再次导入。非空导出文件
的原生条目计数可能为零，测试独立检查导入后的实际内容。Linux 9.11.2 的 C 接口
未提供这组函数。

两端均保留 14 个基础包导出，使用候选桥接库通过旧版独立程序的持久化测试。
原生故障注入覆盖内存分配失败、内存环境和备份信息寿命。Linux 另通过 ASan、UBSan
和泄漏检测。事务、合并运算符、外部 SST 和其他选项仍在补齐。
[2.2.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rocksdb-recovery-20261215.json)

### RocksDB 2.3.0 候选包

两端锁定的 `rocksdb/c.h` 各声明 94 个以 `rocksdb_transaction` 或
`rocksdb_optimistic` 开头的函数，运行库均有对应导出。候选桥接库各引用 82 个。
该数字只反映事务相关的链接情况。尚缺 12 个入口，涉及崩溃后枚举已准备的事务、
合并、写批次重建、时间戳、运行时创建列族和多列族刷盘。

| 接口 | 已验证的行为 |
| --- | --- |
| `openTransactionDatabase`、`openTransactionColumnFamilies` | 悲观锁超时、乐观提交冲突、跨列族原子写入、数据库先关闭、检查点 |
| `begin`、`getForUpdate`、`savepoint`、`rollbackToSavepoint` | 初始快照与当前读、事务内可见性、部分回滚、迭代器失效 |
| `setName`、`prepare`、`commit`、`rollback` | 名称含零字节、准备后拒绝修改、提交与撤销、重新打开后验证数据 |
| `getPinned`、`getPinnedForUpdate` | 区分空值和缺失键，事务结束或数据库关闭后仍能复制数据，重复关闭安全 |
| `multiGet`、`multiGetForUpdate` | 保留顺序、重复键、混合列族、逐项错误，拒绝列族数量不匹配或来自其他数据库 |

见 [事务示例](../lib/bindings/kv_native/examples/transactions.xl) 和
[批量读取用例](../lib/bindings/kv_native/test/rocksdb_reads.xl)。原生测试覆盖分配失败、
部分取走批量结果、销毁未提交事务和游标释放顺序。Linux 通过 ASan、UBSan 和泄漏检测。
两端均保留 2.2.0 的全部桥接导出，并用 2.0.0 的示例独立构建后加载新桥接库验证持久化。
[2.3.0 验收记录](../dev/release-materials/provenance/extlib-api-parity-rocksdb-transactions-20261215.json)

### RocksDB 2.4.0 候选包

Windows 11.1.1 与 Linux 9.11.2 的事务相关 C 函数均已覆盖 **94/94**。逐项对照
公开头、运行库导出、候选桥接库导入与 xlang 入口。常规验收后，用同一份包的临时副本
运行[事务调用检查](../tools/check_rocksdb_transactions.py)。两端的 JIT 和独立 AOT
各记录到 718 次调用，四组均覆盖这 94 个入口。跟踪代码仅用于测试，计数包含被中断的
写入进程。调用次数与函数覆盖率均不代表全部分支或整个 RocksDB 的验收进度。

| 新增接口 | 验证内容 |
| --- | --- |
| `preparedTransactions()`、`isRecovered()` | 同一事务只有一个原生所有者，别名共享决议。枚举对象关闭后，尚未决定的恢复事务可再次打开。 |
| `createColumnFamily()`、`flushColumns()` | 动态创建、重复创建失败、多列族刷盘和跨库拒绝。Linux 9.11.2 创建失败时仅释放外层 C++ 包装对象。 |
| `writeBatch()`、`rebuildFromWriteBatch()`、`rebuildFromIndexedBatch()` | 只读索引视图、读取未提交写入、回退到数据库读取、保存点回滚、重放及视图失效。 |
| `merge()` 与 `uint64Add=true` | 默认列、命名列、事务及批量写入、溢出、撤销、重开和只读校验。 |
| `setCommitTimestamp()`、`setReadTimestampForValidation()` | 上游 C 接口返回 void，已验证传参和调用。启用用户时间戳的比较器及其验证行为仍待测试。 |

[重启用例](../lib/bindings/kv_native/test/rocksdb_restart.xl)准备两个命名事务并同步 WAL，
随后由测试工具终止写入进程。第一次打开仅检查并关闭，第二次打开后提交一个事务、
回滚另一个，第三次打开验证跨列族数据和未准备事务的处理。恢复事务可能未重新加锁，
应先由协调者确认每个事务的结果，再接受新写入。该测试只模拟进程中断。

原生测试覆盖接管第一个及第二个恢复事务时分配失败、部分领取枚举结果和重复创建列族。
Linux 通过 ASan、UBSan 与泄漏检查。两端保留 2.3.0 的全部桥接导出，并用 2.0.0
和 2.3.0 的独立程序加载新桥接库复测。后续仍需补齐自定义合并回调、独立索引批次、
外部 SST 和其他配置接口。[2.4.0 验收记录及逐函数调用次数](../dev/release-materials/provenance/extlib-api-parity-rocksdb-prepared-20261215.json)

### RocksDB 2.5.0 候选包

[独立索引批次示例](../lib/bindings/kv_native/examples/indexed.xl)演示提交前读取待写数据、
回滚删除、导出批次及恢复写入。`IndexedWriteBatch` 支持默认列族与命名列族、
分段键值、合并、单次删除、日志、保存点、回滚、事务重放及时间戳后缀更新。
组合迭代器保留数据库、列族、快照和批次的引用。修改批次时旧迭代器失效。
比较器接受任意负数、零或正数。比较器抛出异常后，禁止再用该索引读取或提交数据。

| 索引批次 C 接口 | Windows 11.1.1 | Linux 9.11.2 |
| --- | ---: | ---: |
| 公开头声明，含 `rocksdb_write_writebatch_wi` | 41 | 37 |
| 声明但未导出 | 1 | 1 |
| SDK 明确不支持的范围删除 | 4 | 4 |
| JIT 与独立 AOT 均实际调用的可用入口 | 36/36 | 32/32 |
| 每种运行模式下的索引批次调用次数 | 198 | 189 |

两端均未导出 `rocksdb_writebatch_wi_create_from`。`fromData` 检查记录边界、条数和列族映射后
重放支持的操作，生成新的序列号头。Windows 额外提供默认及命名列族的固定读取和带读取选项
的组合迭代器。Linux 仍可通过基础迭代器使用快照。

运行[调用检查](../tools/check_rocksdb_transactions.py)时加入 `--include-indexed`，
可在临时副本中同时跟踪上述接口及 94 个事务入口。Windows 的 JIT 和独立 AOT 各覆盖
130 个入口、941 次调用，Linux 各覆盖 126 个入口、932 次调用。两端各通过四组原生测试，
包括分配失败、过期迭代器、回调释放和序列化数据截断。Linux 通过 ASan、UBSan 和泄漏检查。
两端均保留 2.4.0 的全部桥接导出，2.0.0 和 2.4.0 的独立程序加载新桥接库通过回归。
自定义合并回调、带时间戳的数据库比较器、外部 SST 和其他配置项仍待补齐。
[2.5.0 验收记录及逐函数调用次数](../dev/release-materials/provenance/extlib-api-parity-rocksdb-indexed-20261215.json)

### RocksDB 2.6.0 候选包

[外部文件示例](../lib/bindings/kv_native/examples/ingest.xl)演示写入有序键、结束文件、导入数据并读取列族元数据。
[包说明](../lib/bindings/kv_native/rocksdb.md)列出比较器选择、回填、快照、文件移动和时间戳的约束。

| 接口组 | Windows 11.1.1 | Linux 9.11.2 | 实测范围 |
| --- | ---: | ---: | --- |
| SST 写入与导入 | 25 | 25 | 二进制空键和空值、多文件、命名列族、覆盖与回填、合并、点删除和范围删除、六项导入选项 |
| 列族、层级及文件元数据 | 19 | 19 | 文件大小、相对路径、目录、边界键和逐层释放，关闭数据库后仍可访问结果 |
| 带时间戳的数据库读写 | 11 | 11 | 默认和命名列族、单键与批量历史读取、实际版本、快照、删除、单次删除、重开 |
| 选项与比较器 | 3 | 3 | 原生选项解析、新建列族继承、逆序比较、比较回调异常和重入 |
| SST 空间管理器 | 13 | 无此 C 接口 | 空间限制、压实预留、删除速率、回收空间占比、内存环境与数据库分别关闭 |

两个 SDK 的 `rocksdb_sstfilewriter_create_with_comparator` 都会忽略比较器实参。绑定同时
把比较器装入选项，测试用逆序键验证实际写入顺序。自定义 xlang 比较器只用于同步写文件，
数据库后台线程的自定义回调仍待实现。两端的原生选项解析器均可能接受未知比较器名并沿用
默认排序，示例使用实际验证过的内置名称。时间戳用例使用原生 64 位小端比较器。

[调用检查](../tools/check_rocksdb_transactions.py)加上 `--include-indexed --include-sst`，
两端 JIT 与独立 AOT 均跑到事务和索引批次的全部既有跟踪入口，以及本轮新增的
61 个 Windows 和 58 个 Linux 桥接入口。Windows 另有 10 个空间管理器函数直接声明，
由独立程序导入表和行为测试核对，未计入桥接跟踪。两端各通过 5 组原生测试，
覆盖部分领取多键结果、写入中止、内存分配失败和回调释放。Linux 通过 ASan、UBSan 和泄漏检查。
保留 2.5.0 的全部桥接导出，2.0.0 和 2.5.0 独立程序均已换用新桥接库回归。

以公开头声明和实际导出的交集为范围，Windows 共 1,048 个 C 函数名，当前桥接导入和
xlang 直接声明合计引用 381 个。Linux 为 881 个中的 335 个。这项统计包含内部依赖的
调用和上游标注不支持的声明，不能据此推断完整功能覆盖率。后续包括自定义合并运算符、
时间戳迭代、其他配置以及仅 C++ 提供的功能。
[2.6.0 验收记录和逐函数调用次数](../dev/release-materials/provenance/extlib-api-parity-rocksdb-sst-20261215.json)

### RocksDB 2.7.0 候选包

[范围扫描示例](../lib/bindings/kv_native/examples/scan.xl)在关闭选项和数据库后继续读取游标。
游标保留上下界、时间戳和快照，修改共享的读选项时才复制设置。
[包说明](../lib/bindings/kv_native/rocksdb.md)列出读取层级、时间单位、写入约束与资源释放顺序。

| C 接口组 | Windows 11.1.1 | Linux 9.11.2 | 实测范围 |
| --- | ---: | ---: | --- |
| ReadOptions | 36 | 37 | 全部公开读选项，含快照、空边界、缓存、前缀和读时间戳。Linux 保留 managed 入口，启用后由引擎返回不支持错误 |
| WriteOptions | 14 | 14 | 同步、禁用 WAL、忽略缺失列族、禁止降速、低优先级和批量插入提示，覆盖普通写入与两类批次 |
| 迭代器 | 19 | 16 | 单次获取多个列族的一致视图、独立释放、刷新、重新定位、历史版本及删除记录 |
| 批量固定读取与缓存探测 | 4 | 3 | 重复键、空键、逐项失败、关闭父对象后读取、区分缓存空值、确定未命中与不确定结果 |
| SingleDelete | 2 | 2 | 默认和命名列族的单次删除 |

历史迭代保留原生内部键，另可读取用户键、时间戳、序列号和记录类型。Windows 提供三项
迭代器切片入口和一项批量切片入口。两平台均从独立程序导入表核对 42 个读写选项函数，
其中 31 个也由桥接库使用。通过[调用跟踪工具](../tools/check_rocksdb_transactions.py)
的 `--include-indexed --include-sst --include-options` 组合，核对事务、索引批次、SST 和本轮
接口的桥接调用。按函数名去重，JIT 和独立 AOT 在 Windows 各执行 254 个目标函数，
在 Linux 各执行 244 个。两端各通过 6 组原生测试，包含分配失败、部分领取和资源关闭顺序。
Linux 通过 ASan、UBSan 和泄漏检查。2.6.0 的桥接导出全部保留，两端均回归 2.0.0 和 2.6.0 的独立程序。

按公开头和实际导出的交集，桥接导入及直接声明引用的函数名为 Windows 436/1,048、
Linux 387/881。此数包含内部依赖。异步 I/O、超时和预读已验证选项传递，文件系统实际调度
仍待验证。自定义合并运算符、后台回调、压实和其他数据库配置、仅 C++ 提供的功能仍需补齐。
[2.7.0 验收记录和逐函数调用次数](../dev/release-materials/provenance/extlib-api-parity-rocksdb-options-20261215.json)

### RocksDB 2.8.0 候选包

[配置示例](../lib/bindings/kv_native/examples/tuning.xl)演示创建数据库、配置写缓冲区、手动压实、
等待后台操作和关闭后读取统计。使用 `Options()` 时保留 SDK 的默认值，首次创建需显式设置
`setCreateIfMissing(true)`。[包说明](../lib/bindings/kv_native/rocksdb.md)列出复制、借用和关闭规则。

| 接口组 | Windows 11.1.1 | Linux 9.11.2 | 验证内容 |
| --- | ---: | ---: | --- |
| 本轮涉及的 `rocksdb_options_*` | 242/263 | 239/254 | 分别测试 104、103 对标量访问方法，另有配置复制和解析、压缩、预设、目录、前缀与统计 |
| 手动压实和等待选项 | 27/27 | 27/27 | 目标层级、并行度、历史时间戳下限、微秒超时、刷新与关闭 |
| FIFO 和 Universal 压实选项 | 24/24 | 20/20 | 读写策略参数，将配置复制到数据库选项后释放原对象 |
| 直方图数据 | 11/11 | 11/11 | 样本数、总量、分位数、均值、标准差、最大值、最小值与结果生命周期 |
| 统计指标 ID | 235 计数器、68 直方图 | 214 计数器、62 直方图 | 核对版本编号、越界拒绝、未启用时的返回值、实际写入计数与共享统计对象 |

[绑定生成器](../tools/rocksdb_configuration.py)在打包时读取锁定版本的 `rocksdb/c.h`。
[统计目录工具](../tools/catalog_rocksdb_statistics.py)从两个版本的 `include/rocksdb/statistics.h`
提取枚举，使用 `--windows` 和 `--linux` 指定对应文件。
[独立签名检查](../tools/check_rocksdb_configuration.py)使用 `--package-root`、`--statistics`
及 `--receipt`，由 C++ 编译器核对直接函数指针类型和常量。两端分别通过 298、291 个
函数签名和 329、302 个常量检查。独立程序导入表也覆盖了相同的直接函数集合。

真实数据库测试包括按列族配置合并运算符、只读拒写、动态参数、未知属性、手动压实后
第 0 层文件数量和历史时间戳下限。SDK 的范围压实 C 接口不返回底层错误。
[独立 TTL 测试](../lib/bindings/kv_native/test/rocksdb_ttl_expiry.xl)使用新目录作为
`XLANG_KV_PATH`，等待 3.1 秒后重开。1 秒期限的数据在压实后消失，1 小时对照数据仍可读取。
这项依赖时钟的测试两端均通过检查、JIT 和独立 AOT，未计入上方常规用例数。

在既有跟踪参数上增加 `--include-configuration` 后，JIT 和独立 AOT 分别执行全部
280 个 Windows 和 270 个 Linux 目标函数。两端各通过 7 组原生回归，Linux 启用
ASan、UBSan 和泄漏检测。保留 2.7.0 全部桥接导出，另用 2.0.0 与 2.7.0 独立程序回归。
公开头和实际导出交集中的函数名引用增至 Windows 752/1,048、Linux 696/881。
这项数字包含内部依赖。缓存、表工厂、限速器、自定义合并及压实回调等仍有缺项。
[2.8.0 验收记录与逐函数映射](../dev/release-materials/provenance/extlib-api-parity-rocksdb-configuration-20261215.json)

### RocksDB 2.9.0 候选包

[共享缓存示例](../lib/bindings/kv_native/examples/cache.xl)演示如何配置表工厂、
让数据库继续持有缓存，以及读取内存统计。过滤策略交给表设置后不能再次转移。
环境由原生库借用，配置副本、打开的数据库和仍存活的子对象需要保留它。
[接口及使用限制](../lib/bindings/kv_native/rocksdb.md)列出了关闭顺序、缓存和大小估计的单位。

| 本轮公开 C 接口 | Windows 11.1.1 | Linux 9.11.2 |
| --- | ---: | ---: |
| LRU、HyperClock 与缓存统计 | 24 | 24 |
| 块表、Cuckoo 表和过滤策略 | 41 | 38 |
| 写缓冲区与限速 | 15 | 15 |
| 内存统计与分配器 | 12 | 12 |
| 数据路径与范围大小估计 | 5 | 5 |
| 文件校验及 SST 分区工厂 | 4 | 0 |
| 以上对象与数据库配置的关联 | 11 | 9 |
| 合计 | 112 | 103 |

[签名与常量检查](../tools/check_rocksdb_storage.py)使用 `--package-root`、`--headers` 和 `--receipt`。
`--headers` 指向对应版本源码的 `include/rocksdb`，需含 `db.h`、`table.h` 和 `rate_limiter.h`。
按函数指针类型核对了 102 / 93 个直接绑定，另核对 23 / 20 个常量，含 Windows 版的
`INDEX_BLOCK_AUTO`。六个新增示例及用例的独立程序合计导入了上述全部直接绑定。

在 2.8 跟踪参数上增加 `--include-storage`，本轮新增 10 个适配调用。
JIT 和独立 AOT 分别执行全部 290 / 280 个目标原生函数。两平台各通过 8 组原生回归，
Linux 启用 ASan、UBSan 和泄漏检测。2.0.0 与 2.8.0 的独立程序均能加载新版桥接库。
两个 SDK 都未启用 jemalloc nodump，已验证失败和释放，未执行成功创建及配置该分配器的分支。

公开声明与导出交集内的函数名引用增至 Windows 863/1,048、Linux 799/881，含内部依赖。
尚有 8 / 5 个 `rocksdb_options_*` 名称没有引用，包括合并运算符、日志器和压实过滤器。
普通写批次、部分打开模式、回调及仅 C++ 提供的功能仍需补齐。
[2.9.0 验收记录与逐函数映射](../dev/release-materials/provenance/extlib-api-parity-rocksdb-storage-20261215.json)

### RocksDB 2.10.0 候选包

[写批次示例](../lib/bindings/kv_native/examples/batches.xl)演示保存点、回滚、序列化和恢复。
`WriteBatch` 还支持分片键值、单次删除、范围删除、日志记录、访问回调和时间戳。
普通写批次与索引写批次分别核验。恢复时校验每条记录和非默认列族的 ID。
编码没有数据库身份，调用方需要传入目标库的列族。恢复支持用户写操作和日志数据，
遇到内部事务或引擎记录会拒绝。访问期间借用的字节只能在回调内读取或复制。

| 原生调用跟踪 | Windows 11.1.1 | Linux 9.11.2 |
| --- | ---: | ---: |
| 普通写批次实际调用函数数 / 公开函数数 | 37/37 | 35/35 |
| 普通写批次调用次数，每种运行方式 | 287 | 287 |
| 所有跟踪组实际调用的不同函数数 | 327 | 315 |
| 公开声明和导出交集内有引用的函数名 | 888/1,048 | 822/881 |

[跟踪工具](../tools/check_rocksdb_transactions.py)在 2.9 的参数上增加 `--include-batches`。
JIT 与独立 AOT 分别命中每一个跟踪目标。两平台各通过九组原生回归，Linux 同时启用
ASan、UBSan 和泄漏检测。两端均复测 2.0.0 和 2.9.0 独立程序加载新桥接库，
另测过期数据压实清除。引用数包含内部依赖，不能由此推断行为覆盖率。

两个锁定 SDK 的时间戳更新器按范围的两个端点推进保护信息索引，但每个范围只存一个校验值。
开启逐键保护后，在范围删除处及后续记录更新非零宽度的时间戳会在修改前被拒绝。
上游 C 追加函数丢弃详细状态，绑定可检测拒绝，无法给出具体原因。自定义合并与压实回调、
部分打开模式和仅 C++ 提供的功能仍需补齐。
[2.10.0 验收记录与逐函数映射](../dev/release-materials/provenance/extlib-api-parity-rocksdb-batches-20261215.json)

## libusb 2.1.0 候选包

| libusb 1.0.30 / 1.0.29 入口 | xlang 调用 |
| --- | --- |
| `libusb_get_device_list`、`libusb_ref_device`、`libusb_unref_device` | `Context.enumerate()`、`DeviceReference.close()` |
| `libusb_get_device_descriptor` | `DeviceReference.descriptor()`，保留全部字段和宽度 |
| `libusb_get_bus_number`、`libusb_get_device_address`、`libusb_get_port_number`、`libusb_get_port_numbers`、`libusb_get_device_speed` | 总线、地址、端口、端口路径及 `SPEED_*` |
| `libusb_get_config_descriptor`、`libusb_get_active_config_descriptor`、`libusb_get_config_descriptor_by_value`、`libusb_free_config_descriptor` | `configuration()`、`activeConfiguration()`、`configurationByValue()` |
| `libusb_open`、`libusb_close` | `DeviceReference.open()`、`Device.close()` |

枚举返回保持原生设备身份的引用，同一 VID/PID 的设备可分别打开。配置快照按上游顺序
复制接口、备用设置、端点和额外描述符字节，调用者收到原生状态码和可空快照。
匹配的 SDK 头随候选包交付。BOS 和补充描述符、异步传输及热插拔等接口仍需补齐。
[libusb 设备描述符](https://libusb.sourceforge.io/api-1.0/group__libusb__desc.html)

### libusb 2.2.0 候选包

| libusb 1.0.30 / 1.0.29 入口 | xlang 调用 |
| --- | --- |
| `libusb_get_configuration`、`libusb_set_configuration`、`libusb_set_interface_alt_setting` | `Device.getConfiguration()`、`setConfiguration()`、`setAlternateSetting()` |
| `libusb_clear_halt`、`libusb_reset_device` | `clearHalt()`、`resetDevice()` |
| `libusb_kernel_driver_active`、`libusb_attach_kernel_driver`、`libusb_detach_kernel_driver`、`libusb_set_auto_detach_kernel_driver` | `Device` 的驱动查询、分离、附加及自动分离方法 |
| `libusb_bulk_transfer`、`libusb_interrupt_transfer`、`libusb_control_transfer` | 批量、中断和控制的同步读写 |
| `libusb_get_descriptor`、`libusb_get_string_descriptor`、`libusb_get_string_descriptor_ascii` | `readDescriptor()`、`readStringDescriptor()`、`readAsciiStringDescriptor()` |

设备管理直接调用同版的 C 符号。同步读写保留原生状态和实际字节数，批量及中断传输
可以收到超时前已传输的数据。控制接口按原生位宽检查方向和字段，0 毫秒沿用上游的无限等待语义。
资格夹具验证设备状态、短传输、部分超时、零长度及原始描述符字节。物理开关、复位及
同步传输仍需要专用设备验收。
[libusb 同步 I/O](https://libusb.sourceforge.io/api-1.0/group__libusb__syncio.html)

### libusb 2.3.0 候选包

| libusb 1.0.30 / 1.0.29 入口 | xlang 调用 |
| --- | --- |
| `libusb_alloc_transfer`、`libusb_free_transfer` 和传输填充函数 | `Device` 的异步批量、中断、控制、等时读写工厂与 `AsyncTransfer.close()` |
| `libusb_submit_transfer`、`libusb_cancel_transfer` | `submit(callback?)`、`cancel()`，回调及结果保留原生完成状态 |
| `libusb_iso_packet_descriptor` | 每包长度、实际长度、状态与输入字节 |
| `libusb_handle_events`、`libusb_handle_events_timeout` | `Context.handleEvents()`、`AsyncTransfer.handleEvents()` |
| `libusb_interrupt_event_handler`、`libusb_get_next_timeout` | `interruptEvents()`、`nextEventTimeout()` |

提交后，原生完成持有独立的传输引用，设备和缓冲区存活到回调结束。取消仍需驱动事件循环，
部分完成的数据随结果返回。等时传输支持不等长的包，快照独立保存各包结果。
当前仍需补齐轮询描述符及通知、事件锁的完整接口、流 ID、设备内存和热插拔。
[libusb 异步 I/O](https://libusb.sourceforge.io/api-1.0/group__libusb__asyncio.html) ·
[libusb 事件与超时](https://libusb.sourceforge.io/api-1.0/group__libusb__poll.html)

### libusb 2.4.0 候选包

| libusb 1.0.30 / 1.0.29 入口 | xlang 调用 |
| --- | --- |
| `libusb_has_capability`、`libusb_capability` | `hasCapability()`、全部 `CAP_*` 常量 |
| `libusb_hotplug_register_callback`、`libusb_hotplug_deregister_callback` | `Context.subscribeHotplug()`、`HotplugWatch.close()`，支持到达、离开、初始枚举和三个过滤条件 |
| `libusb_hotplug_get_user_data`、`libusb_hotplug_callback_handle` | `HotplugWatch.active()` 查询原生登记身份，`nativeHandle()` 返回有效 ID，xlang 闭包承载用户状态 |
| `libusb_get_pollfds`、`libusb_free_pollfds`、`libusb_pollfds_handle_timeouts` | `Context.pollDescriptors()`、`pollDescriptorsHandleTimeouts()`，保留 `fd` 和 `events` 的原生类型与字段 |

回调收到确切设备的拥有型引用。初始枚举在注册调用内同步执行，期间忽略回调返回值。
后续派发接受非零返回值自动注销。关闭可在回调内执行，事件锁确认当前派发结束后才释放闭包。
轮询描述符在事件锁内复制，成功返回快照，锁竞争返回 `ERROR_BUSY`。Windows 使用 `handleEvents()`。
轮询描述符变更通知、多线程事件锁和等待接口仍需接入，物理插拔验收还需支持热插拔的后端与实际设备。
[libusb 1.0.30 热插拔实现](https://github.com/libusb/libusb/blob/v1.0.30/libusb/hotplug.c) ·
[libusb 1.0.29 热插拔实现](https://github.com/libusb/libusb/blob/v1.0.29/libusb/hotplug.c) ·
[libusb 轮询及事件](https://libusb.sourceforge.io/api-1.0/group__libusb__poll.html)

### libusb 2.5.0 候选包

| libusb 1.0.30 / 1.0.29 入口 | xlang 调用 |
| --- | --- |
| `libusb_set_pollfd_notifiers` | `Context.setPollNotifiers(added?, removed?)`，独立保留两种闭包，保留 `int fd` 与 `short events` |
| `libusb_lock_events`、`libusb_try_lock_events`、`libusb_unlock_events` | `withEventLock()`、`tryWithEventLock()`，动作执行完毕或抛出异常时释放事件锁 |
| `libusb_event_handler_active`、`libusb_event_handling_ok`、`libusb_handle_events_locked` | `eventHandlerActive()`、`eventHandlingOk()`、`handleEventsLocked(timeoutUs)` |
| `libusb_lock_event_waiters`、`libusb_unlock_event_waiters`、`libusb_wait_for_event` | `withEventWaitersLock()`、`waitForEvent(timeoutUs)`，保留等待超时与唤醒的不同返回值 |
| `libusb_handle_events_completed`、`libusb_handle_events_timeout_completed` | `EventCompletion.handleEvents()`，使用与 libusb 事件锁及等待锁同步的原生完成标志 |

通知闭包成对发布，回调只在快照持有期内访问闭包。Linux 验证了实际描述符移除通知，Windows
保留相同的事件锁、等待锁和完成标志接口，其上游后端不支持轮询描述符通知。两个平台均用真实
库验证了线程间锁竞争、唤醒、等待超时及完成标志。物理设备开关通知仍需设备与后端支持。
[libusb 1.0.30 事件实现](https://github.com/libusb/libusb/blob/v1.0.30/libusb/io.c) ·
[libusb 1.0.29 事件实现](https://github.com/libusb/libusb/blob/v1.0.29/libusb/io.c)

### libusb 2.6.0 候选包

| libusb 1.0.30 / 1.0.29 入口 | xlang 调用 |
| --- | --- |
| `libusb_get_bos_descriptor`、`libusb_free_bos_descriptor` | `Device.bosDescriptor()`，完整保留头字段、能力顺序和原始字节 |
| USB 2.0 Extension、SuperSpeed、SuperSpeedPlus、Container ID、Platform 解析及释放 | `BosCapability` 的五种原生解码方法，保留 SSPlus 各子链路字段及 UUID 原始字节 |
| `libusb_get_ss_endpoint_companion_descriptor` 及对应释放 | `EndpointDescriptor.superSpeedCompanion()`、`decodeSuperSpeedEndpointCompanion()` |
| 按索引或活动配置获取 IAD 及原生释放 | `DeviceReference.interfaceAssociations(index)`、`activeInterfaceAssociations()`，区分空数组与错误 |

BOS 先复制通用记录，调用者选择类型化解码时才调用匹配版本的 libusb 解析器。BOS 和 IAD
快照独立于设备和上下文寿命。对 BOS 读取期间交付的回调异常，绑定释放已获取的原生描述符。
设备状态和故障注入由确定性夹具提供，描述符解码仍由候选包携带的实际 libusb 执行。
[libusb 1.0.30 描述符实现](https://github.com/libusb/libusb/blob/v1.0.30/libusb/descriptor.c) ·
[libusb 1.0.29 描述符实现](https://github.com/libusb/libusb/blob/v1.0.29/libusb/descriptor.c)

### libusb 2.7.0 候选包

| libusb 入口 | xlang 调用 |
| --- | --- |
| `libusb_get_device`、`libusb_get_parent` | `Device.reference()`、`DeviceReference.parent()`，独立持有返回的设备引用 |
| `libusb_get_port_numbers`、`libusb_get_port_path` | `portNumbers(capacity)`、`portPath(capacity)`，保留计数和容量不足状态 |
| `libusb_get_max_packet_size`、`libusb_get_max_iso_packet_size`、`libusb_get_max_alt_packet_size` | `maxPacketSize()`、`maxIsoPacketSize()`、`maxAltPacketSize()` |
| `libusb_open_device_with_vid_pid` | `Context.openFirst()`，保留空结果和首匹配规则 |
| `libusb_get_version`、`LIBUSB_API_VERSION` | `backendVersion()`、`nativeApiVersion()` |
| 1.0.30 的 `libusb_get_session_data`、`libusb_get_device_string` | `sessionData()`、`deviceString()`，保留原生无符号标识、UTF-8 截断边界和包含终止符的完整所需长度 |

父设备查询在原生枚举仍有效时增加引用计数，并按设备实例区分已经拔出的设备和复用其地址的设备。
1.0.30 的 UTF-8 查询同时支持长度探测、空串和带容量的读取。绑定在上下文内串行化原生字符串缓存的读取，
以保护同一设备的多个别名。1.0.29 构建保留版本探测与通用查询，并对该版本尚未提供的接口返回原生不支持状态。
[libusb 1.0.30 设备查询](https://github.com/libusb/libusb/blob/v1.0.30/libusb/core.c) ·
[libusb 1.0.29 设备查询](https://github.com/libusb/libusb/blob/v1.0.29/libusb/core.c) ·
[libusb 1.0.30 设备字符串](https://github.com/libusb/libusb/blob/v1.0.30/libusb/descriptor.c)

### libusb 2.20.0 共享设备内存分区与结果读取

[流式接收](../lib/bindings/libusb/examples/bulk_streams.xl)用 `tryResult()` 区分结果复制状态和设备传输状态。相邻区域可以同时提交，重叠请求在原传输完成前返回 `ERROR_BUSY`。控制请求还会校验方向与数据长度。复用数据区前应先保存结果。

[双端各 21 项验收](../dev/release-materials/provenance/extlib-api-parity-libusb-memory-slices-20261222.json)另运行各 26 项模拟用例，[共享内存专项](../lib/bindings/libusb/test/advanced_io_fixture.xl)核对取消、拒绝后重试、重叠快照、等时包和控制头。Linux 在 QEMU 中验证虚拟数位板、只读存储及音频输出，尚未验证实体设备的 DMA 行为。

### libusb 2.19.0 等时传输的逐包结果

[丢包统计](../lib/bindings/libusb/examples/audio_dropouts.xl) 复现一次整体完成、其中一包超时的传输。`isoSummary()` 分开统计请求量、实际报告长度和成功包字节数。三个包共报告 400 字节，其中 336 字节来自成功包。

[双端各 21 项验收](../dev/release-materials/provenance/extlib-api-parity-libusb-isochronous-20261220.json)另外核对模拟设备的 26 项用例。Linux 通过 xHCI 连接静音的 QEMU USB Audio，切换备用设置后提交 8 个等时包，核对完成回调、逐包状态和 1536 字节的总长度，再恢复设置。虚拟数位板和只读存储也在同一来宾内复测。未验证物理设备、等时输入、音质或实时调度。

### libusb 2.18.0 只读虚拟存储专项

[查询设备信息](../lib/bindings/libusb/examples/storage_inquiry.xl)在 Linux 隔离客户机内匹配总线、地址、厂商、产品、序列号和未绑定的接口，向只读虚拟盘发送 31 字节查询命令。异步批量读取请求 64 字节，实际收到 36 字节。关闭异步传输后仍能核对厂商信息，并检查 13 字节状态回复中的标识、剩余长度和状态。

[验收记录](../dev/release-materials/provenance/extlib-api-parity-libusb-storage-20261219.json)覆盖静态检查、JIT、独立 AOT 和同一客户机内的数位板拔插回归。Windows 仅验证无设备时的保护分支。未接入物理磁盘或外部 USB 设备。沿用原包，专项不重复计入主表。协议和设备实现参见 [USB Mass Storage Bulk-Only Transport 第 5 节](https://www.usb.org/sites/default/files/usbmassbulk_10.pdf)、[QEMU USB 存储](https://github.com/qemu/qemu/blob/master/hw/usb/dev-storage.c)和 [SCSI 响应](https://github.com/qemu/qemu/blob/master/hw/scsi/scsi-disk.c)。

### libusb 2.18.0 虚拟设备热拔插专项

[Linux 专项记录](../dev/release-materials/provenance/extlib-api-parity-libusb-hotplug-20261219.json)沿用原候选包的动态库和清单。只在虚拟机工作副本中加入[热拔插测试](../lib/bindings/libusb/test/qemu_hotplug.xl)。
在中断读取挂起时移除 QEMU 数位板。完成回调仅调用一次，状态为 `TRANSFER_NO_DEVICE`，再次提交返回 `ERROR_NO_DEVICE`。保留的旧引用仍可查询描述符。重新连接后相同端口上的新设备可打开并读取名称。
JIT 时地址由 2 变为 3，独立 AOT 时由 3 变为 4。两次均核对离开和到达事件各一次及自动注销。未使用物理设备，也未验证 Windows 拔插。此专项不增加主套件计数。

复测使用[宿主程序](../tools/run_libusb_hotplug_qemu.py)的 `--qemu`、`--kernel`、`--initrd`、`--console` 和 `--archive` 参数，后两项使用新路径。
在离线 Linux 镜像中准备匹配的 xlang、候选包、Python、GCC、usbcore、xHCI、virtio_console 和 udevd，保持数位板接口未被输入驱动占用。
镜像入口 `/debug` 挂载 proc、sysfs 和 devtmpfs，启动 udevd 后加载 xHCI，等待数位板枚举。
运行 `python3 -u tools/check_libusb_qemu.py --hotplug --cli release/linux_x64/xl --package-root candidate --receipt hotplug.json --timeout 600`，标准输出送至 `/dev/ttyS0`。
成功后用 `tar cf - hotplug.json >/dev/vport0p1` 导出，向串口输出独立一行 `RESULT=0` 并关机。宿主通过私有 QMP 接口操作虚拟数位板并核对归档。

### libusb 2.18.0 异步等待与虚拟数位板

[读取设备描述符](../lib/bindings/libusb/examples/descriptor_deadline.xl) 使用 `AsyncTransfer.wait` 和 `waitUs` 限制等待时长。
等待预算耗尽时传输仍在进行，区别于设备超时或取消。使用单调时钟和 libusb 的完成标志，等待期间保留传输对象，测试回调中的关闭、重提和异常。

双端各 19 项主套件和 26 项模拟设备用例通过。Linux 另将 QEMU USB Tablet（0627:0001）接入虚拟 xHCI，
使用候选包原有 libusb 运行描述符范例和数位板测试，均通过静态检查、JIT、独立 AOT。
验证语言及字符串描述符、中断传输、取消和超时。模拟设备和虚拟数位板用例单列，物理设备与热插拔另行验收。

### libusb 2.17.0 语言表与字符串描述符

[双平台记录](../dev/release-materials/provenance/extlib-api-parity-libusb-strings-20261218.json)包括每端 19 个常规用例，
另有每端 23 个模拟设备用例。接口、常量和 ABI 专项重新通过。Windows 使用 1.0.30，Linux 使用
1.0.29。Linux 在隔离的 x86_64 虚拟机运行，没有直通 USB 设备。

[语言表范例](../lib/bindings/libusb/examples/languages.xl)可离线运行。
`Device.stringLanguages()` 保留设备报告的语言顺序，`readStringText` 按语言 ID 读取字符串。
`decodeStringLanguages` 和 `decodeStringDescriptor` 也可独立处理原始字节。
验证类型、长度及 UTF-16LE 代理对，保留嵌入的零字符。测试分别覆盖空名称、畸形数据和设备返回错误。
指定硬件的热插拔、拔出竞态、等时传输和驱动行为仍需实机验证。

### libusb 2.16.0 公开接口核对

[接口检查工具](../tools/check_libusb_api.py)使用 `--package-root` 和 `--receipt` 读取候选包、
校验头文件摘要、核对 SDK 导出与桥接库导入，并检查每个对应的 xlang 公开方法是否存在。
[逐项记录](../dev/release-materials/provenance/extlib-api-parity-libusb-inventory-20261215.json)
将资源释放归到拥有该资源的操作。调用方只能通过 `HotplugWatch.active()` 检查已保留的
回调数据是否仍与该对象匹配，不能直接取得任意用户指针。

| 范围 | Windows 1.0.30 | Linux 1.0.29 |
| --- | ---: | ---: |
| 公开函数与 SDK 导出一致 | 104 | 99 |
| 头文件内联函数及字节序宏别名 | 14 + 1 | 14 + 1 |
| 直接声明或桥接库导入，按名称去重 | 113 | 111 |
| 通过其他 SDK 入口实现的旧接口 | 3 | 3 |
| 平台不支持的轮询接口 | 3 | 0 |

`Context()` 用无选项的 `libusb_init_context` 初始化，`setDebug` 调用 `setLogLevel` 并忽略返回值，
`DeviceReference.portPath` 按旧接口的容量范围检查后调用 `portNumbers`。
Windows 端 `pollDescriptors` 和 `setPollNotifiers` 返回 `ERROR_NOT_SUPPORTED`，没有可释放的描述符列表。
Linux 端使用三个轮询入口。两个版本均复测 17 个常规用例。
[常量检查](../tools/check_libusb_constants.py)另在两端验证 183 个 xlang 数值声明。
其中 Linux 端的 11 个较新常量用于源码兼容。实机插拔、专用设备传输和驱动切换仍待验证。

[直接绑定检查](../tools/check_libusb_abi.py)使用相同的 `--package-root` 和 `--receipt` 参数。
两端均用 C11 核对 44 个直接函数签名、70 个字段读取、15 个字段写入及原生传输回调入口。
改变批量传输输出参数位置、回调参数位置、版本号或超时字段宽度时，检查均能检出错误。
详见 [libusb 类型检查记录](../dev/release-materials/provenance/extlib-api-parity-libusb-abi-20261215.json)。
