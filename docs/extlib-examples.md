# 十五个扩展库的运行范例

[范例索引](extlib-example-index.md)按扩展库列出全部范例和验证方式。下表选取常用范例，说明运行条件和预期结果。运行时请选用同一平台的完整候选包，包含 `native`、`resources` 和测试夹具。表中版本是本轮复测使用的 Windows x64 候选版本。Linux 的可用版本以[双端验收表](extlib-api-parity.md)为准。旧版 2.0.0 可能缺少相应接口。

## 先跑离线范例

在仓库根目录打开 PowerShell。将 `$packages` 指向包含 `yaml`、`imgui` 等 15 个目录的候选包根目录。以下路径是本机隔离副本，不随 Git 分发。

```powershell
$packages = (Resolve-Path 'E:/xlang-ext15-20261221/examples/joint19win203a/extlibs').Path
$xl = (Resolve-Path 'release/win_x64/xl.exe').Path
$env:XLANG_PACKAGE_PATH = $packages
& $xl run "$packages/yaml/examples/region.xl"
```

程序按顺序输出 `west api`、`west cache`、`west mail`。切换到其他地区时，读取器跳过不需要的子树。若只需检查语法和类型，将 `run` 换成 `check`。也可以一次检查所有范例，并在临时目录运行 15 个库的 334 个离线范例。

```powershell
python tools/check_extlib_examples.py --cli $xl --package-root $packages --run-offline --jobs 2 --timeout 1200
```

如果使用本页对应的 Windows 合并目录，可先运行 `python tools/check_extlib_example_index.py --package-root $packages`。工具会核对 15 个包的清单、相对路径和文件内容，包括仅在图形环境、模拟设备或数据库测试中使用的资源。此命令只读文件，不执行范例。

省略 `--run-offline` 只做静态检查。添加 `--receipt` 和一个尚不存在的文件名可保留输入摘要与通过清单。工具在离线执行时移除继承的 `XLANG_*` 设置，再为 JIT 和独立程序分别准备库、资源、数据库和 PDF 路径，逐个比对预期输出。独立程序仅使用复制到临时目录的包内动态库和夹具，运行时移除 `XLANG_PACKAGE_PATH`。

### 只检查或运行指定范例

用 `--list` 查看候选目录中的实际名称。输出中的 `offline` 表示可以在临时目录自动运行，`check-only` 表示本工具仅对该范例做静态检查。列出范例无需启动编译器。

```powershell
python tools/check_extlib_examples.py --package-root $packages --list
python tools/check_extlib_examples.py --cli $xl --package-root $packages --example mysql/query
python tools/check_extlib_examples.py --cli $xl --package-root $packages --example pdf/stock_heatmap --example mongodb/reprice_order --run-offline
```

`--example` 使用“包名/范例名”，省略 `.xl`，可重复指定。只需准备所选包及其依赖。第二条命令不连接 MySQL，第三条命令会检查并运行两个范例，打印货架统计和新旧报价。若显式指定的任一范例不在离线清单内，`--run-offline` 会在启动编译器前退出并指出该名称。指定 `--receipt` 后，记录仅包含所选范例及其实际使用的包。工具会清理临时目录，如需保留 PDF，请单独设置 `XLANG_PDF_FIXTURE` 并用 `xl run` 运行范例。

| 库与版本 | 范例 | 单独运行时的输入与预期 |
| --- | --- | --- |
| YAML 2.74.0 | [拣货单](../lib/bindings/yaml/examples/picking_steps.xl) | 把区域和包装提示写在货位旁，重新读取拣货顺序。 |
| YAML 2.74.0 | [交班空档](../lib/bindings/yaml/examples/shift_gap.xl) | 从上一班的结束时间检查交班空档，报告班组和班次。 |
| YAML 2.74.0 | [站点通知](../lib/bindings/yaml/examples/route_exceptions.xl) | 保留共用同一时间的站点各自的取件说明。 |
| YAML 2.74.0 | [批次内存预算](../lib/bindings/yaml/examples/batch_budget.xl) | 比较回收暂存区前后的有效数据量和底层占用量。 |
| YAML 2.74.0 | [封存线路标签](../lib/bindings/yaml/examples/seal_routes.xl) | 使用匿名映射，在封单后先归还未使用的尾页，保留可读标签至交接完成。 |
| YAML 2.74.0 | [包裹分拣](../lib/bindings/yaml/examples/sort_parcels.xl) | 按车运、自提分组分配单据，发车时保存回执并释放整批车运单，核对自提单。 |
| YAML 2.74.0 | [托盘称重](../lib/bindings/yaml/examples/pallet_weights.xl) | 完整匹配公斤单位和单字母月台编号，分别统计合格托盘、总重和待复核件数。 |
| YAML 2.74.0 | [到货复核](../lib/bindings/yaml/examples/arrival_index.xl) | 给两辆车复用固定索引。相同货号在同一车中只计一次，换车后重新计数。 |
| YAML 2.74.0 | [撤销草稿](../lib/bindings/yaml/examples/batch_reset.xl) | 分组撤销待审标签，保留已确认订单和审计快照。重用原分组为 A18 制单。 |
| YAML 2.74.0 | [线路提示](../lib/bindings/yaml/examples/route_notes.xl) | 两条线路共用 17:30 的取件时间，分别提示提前 15 分钟和 5 分钟到达。重新读取时核对别名和时间。 |
| YAML 2.74.0 | [双模板打印](../lib/bindings/yaml/examples/printer_labels.xl) | 复用货架编号和条码，按两台打印机的格式分别输出 `N12-00042` 和 `00042/N12`。 |
| YAML 2.74.0 | [货架标签](../lib/bindings/yaml/examples/shelf_tags.xl) | 生成库位 N12-007、条码 00000421 和百分比 82.5%，再从 YAML 中读回核对。 |
| YAML 2.74.0 | [装车模板](../lib/bindings/yaml/examples/load_templates.xl) | 展开两次引用的同一个模板，每批最多遍历 3 个事件。只统计装车清单，合计 3 箱 29 件。 |
| YAML 2.74.0 | [分批清点](../lib/bindings/yaml/examples/manifest_slices.xl) | 每次读取四个事件，跳过归档区，合计两份有效清单的箱数。 |
| YAML 2.74.0 | [批次分拣](../lib/bindings/yaml/examples/sort_lots.xl) | 读出混合标签中的批次号和分拣道，向 A 道发送两批货，另有一条损坏的标签待复核。 |
| YAML 2.74.0 | [末班取件时间](../lib/bindings/yaml/examples/pickup_cutoff.xl) | 更新模板副本中取件时间的两处注释，核对原模板、到达提示和取件时间 17:30。 |
| YAML 2.74.0 | [冷链温度](../lib/bindings/yaml/examples/cold_chain.xl) | 读取四条温度记录，保留峰值 5.129，显示 5.13 ℃。超过 5 ℃ 后暂扣 N12。 |
| RocksDB 2.43.0 | [包裹出库](../lib/bindings/kv_native/examples/parcel_record.xl) | 在一个键下保存状态、重量和路线。旧程序仍可直接读取状态。 |
| RocksDB 2.43.0 | [交班盘点](../lib/bindings/kv_native/examples/shift_inventory.xl) | 从第一次更新时取得的快照读取 18 件期初库存，补货后另存 23 件交班库存。使用新的测试数据库目录。 |
| RocksDB 2.43.0 | [月台占用诊断](../lib/bindings/kv_native/examples/dock_locks.xl) | 在全新的 `XLANG_KV_PATH` 下查找占用 A17 的事务，尝试锁定并预订 B03，提交后确认没有遗留锁。 |
| RocksDB 2.43.0 | [分拣路线变更](../lib/bindings/kv_native/examples/route_cleanup.xl) | 取消草案，安装核准的压缩过滤器工厂，确认只有 N12 的路线发生改变。 |
| RocksDB 2.43.0 | [出库标签归档](../lib/bindings/kv_native/examples/label_archive.xl) | 在第 0 层压缩时移除作废标签、归档出库标签，保留退货和待处理标签。 |
| RocksDB 2.43.0 | [刷新闸口屏](../lib/bindings/kv_native/examples/gate_refresh.xl) | 将 `XLANG_KV_PATH` 设为全新目录。保留调度记录的冲突检查，允许显示缓存被并发刷新，提交后核对 N12 和 06 号闸口。 |
| RocksDB 2.43.0 | [封签装车](../lib/bindings/kv_native/examples/dispatch_seal.xl) | 将 `XLANG_KV_PATH` 设为全新的数据库目录。20 kg 限载下，保留 8 kg 和 4 kg 两箱，撤回 15 kg，输出 `Seal N12, 12 kg loaded`。 |
| YAML 2.74.0 | [按区域选择服务](../lib/bindings/yaml/examples/region.xl) | 内置三地配置，只构造 west 的文档。 |
| LevelDB 2.32.0 | [拣货位置查询](../lib/bindings/kv_native/examples/bin_lookup.xl) | 从扫描记录提取货架位置，删除缓存项后核对已借出的记录。 |
| LevelDB 2.32.0 | [货架索引](../lib/bindings/kv_native/examples/shelf_index.xl) | 从已排序的包裹记录生成只读表，扫码后精确匹配货架号。 |
| LevelDB 2.32.0 | [扫码清单](../lib/bindings/kv_native/examples/scan_manifest.xl) | 用同一帧中的包裹号和库位切片组批，解析成功后提交入库和出库变更。 |
| LevelDB 2.32.0 | [运单日志](../lib/bindings/kv_native/examples/shipment_journal.xl) | 从扫码帧与补录单中各取四字节，追加到同一日志。可用 `XLANG_KV_PATH` 指定新目录，保留 `shipments.bin`。 |
| LevelDB 2.32.0 | [恢复扫描记录](../lib/bindings/kv_native/examples/recover_records.xl) | 默认在内存中运行。传入 `XLANG_KV_PATH` 时使用一个尚不存在的目录。从 10 字节尾页保留两条完整的 4 字节记录。 |
| LevelDB 2.32.0 | [发货复核](../lib/bindings/kv_native/examples/dispatch_trace.xl) | 设置 `XLANG_KV_PATH` 为一个新数据库路径。只保留最近两条发货记录，批量写入数量和放行结果，输出 `N12 ready 1 earlier record dropped`。 |
| LevelDB 2.32.0 | [库位盘点](../lib/bindings/kv_native/examples/bin_audit.xl) | 从快照中筛选 N12 的两批货，合计 23 箱。排除 N120 和盘点启动后的修改。 |
| LevelDB 2.32.0 | [合并库位标签](../lib/bindings/kv_native/examples/join_labels.xl) | 将库位和箱数读入同一缓冲区，生成两张标签。默认使用内存，指定全新的 `XLANG_KV_PATH` 可将结果写入磁盘。 |
| LevelDB 2.32.0 | [客户备注](../lib/bindings/kv_native/examples/optional_note.xl) | 将 `XLANG_KV_PATH` 指向未使用的路径。依次验证继承、隐藏、自定义、重置。 |
| RocksDB 2.43.0 | [读取成本](../lib/bindings/kv_native/examples/read_cost.xl) | 另设全新的 `XLANG_KV_PATH`。在同一快照中分别读取十次，返回值合计为 330 和 80 字节。该指标不计磁盘实际读取量。 |
| RocksDB 2.43.0 | [释放备选月台](../lib/bindings/kv_native/examples/choose_dock.xl) | 另设全新的 `XLANG_KV_PATH`。第一辆车占用 A17 后撤销对 B03 的读锁，第二辆车可在首笔事务提交前占用 B03。 |
| ImGui 2.43.0 | [装车看板](../lib/bindings/imgui/examples/dispatch_columns.xl) | 在箱数和装车口之间切换，保留订单列。 |
| ImGui 2.43.0 | [收货核对](../lib/bindings/imgui/examples/receiving_grid.xl) | 在可滚动表格中标出短收的货物和实际数量。 |
| ImGui 2.43.0 | [装卸说明卡](../lib/bindings/imgui/examples/handling_note.xl) | 按内容测量换行宽高，为三行装卸说明选择合用卡片。 |
| ImGui 2.43.0 | [装箱工作台](../lib/bindings/imgui/examples/packing_rows.xl) | 多个订单共用按钮名称，使用独立控件标识只处理被选中的订单。无需桌面窗口。 |
| ImGui 2.43.0 | [冷库温度提示](../lib/bindings/imgui/examples/cold_storage.xl) | 对异常温度临时使用警示色，打印合格和待复核的货位数。无需桌面窗口。 |
| ImGui 2.43.0 | [检查灯调节](../lib/bindings/imgui/examples/light_panel.xl) | 分别调节三色亮度和灯头方向，计算总驱动值并检查超限。使用内存帧。 |
| ImGui 2.43.0 | [纸箱称重](../lib/bindings/imgui/examples/weight_window.xl) | 拖动称重区间的下限，按新阈值复核 5 箱货品，核对合格数。使用内存帧。 |
| ImGui 2.43.0 | [装箱单绘制统计](../lib/bindings/imgui/examples/draw_timeline.xl) | 在标题和明细之间插入绘制标记，关闭上下文后按快照统计索引数。无需显示器。 |
| ImGui 2.43.0 | [通道封闭检查](../lib/bindings/imgui/examples/zone_capture.xl) | 在绿色通道上绘制红色作业区，在覆盖前后读取同一像素。需要 GLFW 和 OpenGL 3.3。 |
| ImGui 2.43.0 | [月台路线](../lib/bindings/imgui/examples/loading_bay.xl) | 用局部坐标绘制 L 形货区、通道和箭头，检查裁剪范围。无需显示器。 |
| ImGui 2.43.0 | [安全间距预览](../lib/bindings/imgui/examples/bay_preview.xl) | 需要 GLFW 和 OpenGL 3.3。默认绘制两帧。将 `XLANG_IMGUI_DEMO` 设为 `1` 可拖动滑块，在直行 32 米和绕行 44 米之间切换。 |
| ImGui 2.43.0 | [装箱标签校样](../lib/bindings/imgui/examples/packing_proof.xl) | 保存绘制网格和字体图集，关闭界面后检查 `N12-0042` 的 8 个字形都有墨迹。无需显示器。 |
| ImGui 2.43.0 | [出库放行](../lib/bindings/imgui/examples/release_load.xl) | 封签不足时，按钮显示禁用原因。补扫后再次点击，N12 携带 12 个封签放行。无需显示器或输入设备。 |
| ImGui 2.43.0 | [到货复核](../lib/bindings/imgui/examples/locate_carton.xl) | 在有 60 箱货物的滚动区域定位第 37 箱，确认该行可见。无需显示器或输入设备。 |
| ImGui 2.43.0 | [按车次分页](../lib/bindings/imgui/examples/load_pages.xl) | 选择 N12 页，统计车上 3 箱货物共 17 千克。 |
| ImGui 2.43.0 | [分车装箱清单](../lib/bindings/imgui/examples/shipment_tree.xl) | 首帧只展开 N12 的箱组，统计可见的两箱货物，合计 12 kg。无需显示器或输入设备。 |
| ImGui 2.43.0 | [预览窗口尺寸](../lib/bindings/imgui/examples/preview_size.xl) | 将初始宽度 493 对齐到 16 的倍数，按 16∶9 计算尺寸，输出 `Preview 480 x 270`。 |
| ImGui 2.43.0 | [扫码粘贴订单](../lib/bindings/imgui/examples/paste_order.xl) | 模拟 Ctrl+V，得到 `Received 订单-2048`，不修改系统剪贴板。 |
| ImGui 2.43.0 | [商品选择](../lib/bindings/imgui/examples/product_picker.xl) | 在 1 万条记录中按需生成可见行，输出 `Lighting-10042`。 |
| ImGui 2.43.0 | [手柄监视器](../lib/bindings/imgui/examples/controller_monitor.xl) | 回放方向和扳机输入，显示 50% 转向与 75% 油门。无需实体手柄。 |
| ImGui 2.43.0 | [运单打印预览](../lib/bindings/imgui/examples/shipping_labels.xl) | 批量选择订单，统计 3 张订单、6 个包裹。只绘制预览，无需连接打印机。 |
| ImGui 2.43.0 | [月台配载](../lib/bindings/imgui/examples/dock_load.xl) | 回放鼠标操作，用竖向滑块分配 12 个托盘。3 号月台最多容纳 8 个托盘，共 144 盘货。 |
| ImGui 2.43.0 | [月台历史](../lib/bindings/imgui/examples/dock_history.xl) | 从同一组循环记录画到货折线图与破损柱状图。最近 20 分钟入库 108 件，另有 4 件破损。 |
| ImGui 2.43.0 | [工位配色](../lib/bindings/imgui/examples/station_colors.xl) | 无需显示器。回放点击，将 B03 的工位标记改成绿色并保留 75% 的不透明度。 |
| ImGui 2.43.0 | [标签裁剪](../lib/bindings/imgui/examples/label_clip.xl) | 按双倍帧缓冲区比例计算标签的像素范围，左上角位于 (24, 40)，宽 320 像素、高 90 像素。 |
| ImGui 2.43.0 | [回放线路点击](../lib/bindings/imgui/examples/lane_pick.xl) | 无需窗口。关闭上下文后按顶点、索引和剪裁框重放点击，输出 Picked express lane。 |
| ImGui 2.43.0 | [价签排版](../lib/bindings/imgui/examples/price_fit.xl) | 测量价格字符串，在 156 像素的可用宽度内选中 26 像素字号。 |
| ImGui 2.43.0 | [货区标签](../lib/bindings/imgui/examples/zone_font.xl) | 将 `XLANG_IMGUI_FONT` 指向包内 `test/fixtures/metrics_fixture.ttf`。检查自定义字体能否显示 A、B、C、D，缺少的 D 改用默认字体提示。 |
| ImGui 2.43.0 | [通道标牌](../lib/bindings/imgui/examples/aisle_sign.xl) | 将 XLANG_IMGUI_FONT 指向 test/fixtures/metrics_fixture.ttf，只让 A 和 C 使用标牌字体，核对 B 与数字的回退来源。 |
| ImGui 2.43.0 | [装箱单翻页](../lib/bindings/imgui/examples/icon_strip.xl) | 桌面包从同一图集选两个翻页箭头。默认隐藏窗口绘制，设置 XLANG_IMGUI_DEMO=1 后可点击。 |
| ImGui 2.43.0 | [质检取样](../lib/bindings/imgui/examples/inspection_sample.xl) | 用桌面包读取 RGBA 区域，关闭原纹理后在下一帧复核绿、红色块的上下顺序。 |
| ImGui 2.43.0 | [恢复装箱台布局](../lib/bindings/imgui/examples/packing_layout.xl) | 把窗口布局保存在项目字符串中，再在新的上下文恢复位置和尺寸。无需桌面窗口。 |
| ImGui 2.43.0 | [保存调度计划](../lib/bindings/imgui/examples/dispatch_menu.xl) | 让菜单和 Ctrl+S 共用保存操作，按住快捷键只保存一次。CPU 模式无需开窗。 |
| ImGui 2.43.0 | [发货确认](../lib/bindings/imgui/examples/confirm_dispatch.xl) | 用模拟指针先取消再确认 2048 号订单。只扣一次库存，输出 Shipped 2048 once, A17 remaining 18。 |
| ImGui 2.43.0 | [库存调整](../lib/bindings/imgui/examples/recount.xl) | 在数值框中依次输入 2 和 5，按回车后将库存从 18 调整到 25。输出 A17 counted 25 adjustment 7。 |
| ImGui 2.43.0 | [纸箱尺寸](../lib/bindings/imgui/examples/carton.xl) | 在长宽高输入组中修改宽度，以厘米计，从 20 改成 30，重算体积，输出 Carton 40 30 15 cm 18000 cm3。 |
| ImGui 2.43.0 | [货架编号](../lib/bindings/imgui/examples/bin_label.xl) | 将 `XLANG_IMGUI_PRIMARY` 和 `XLANG_IMGUI_FONT` 分别指向包内 `test/fixtures/metadata_cid.otf` 和 `test/fixtures/metrics_fixture.ttf`。合并后备字体和内置字体，绘制 A-17 到 D-17 四行编号。 |
| ImGui 2.43.0 | [分区标牌](../lib/bindings/imgui/examples/zone_sign.xl) | 将 `XLANG_IMGUI_COLLECTION` 指向包内 `test/fixtures/labels.ttc`，在一份集合中为 A 选择三角标识，保留 B 和 C 的常规字形，用内置字体补齐数字。 |
| libusb 2.21.1 | [多语言设备名](../lib/bindings/libusb/examples/languages.xl) | 解码内置描述符，得到 Sensor 和传感器，无需插入 USB 设备。 |
| libusb 2.21.1 | [音频丢包统计](../lib/bindings/libusb/examples/audio_dropouts.xl) | 离线回放 3 个包。设备报告 400 字节，扣除失败包后可用 336 字节。 |
| Jieba 2.21.0 | [导入回执](../lib/bindings/jieba/examples/intake_report.xl) | 将 `XLANG_JIEBA_DICT` 指向包内资源。按行号报告跨块超长记录，继续装入后面的词条。 |
| Jieba 2.21.0 | [供应商词条](../lib/bindings/jieba/examples/term_intake.xl) | 将 `XLANG_JIEBA_DICT` 指向包内资源。拒收一条超长记录，保留两条有效词条。 |
| Jieba 2.21.0 | [调度词条](../lib/bindings/jieba/examples/dispatch_terms.xl) | 将 `XLANG_JIEBA_DICT` 指向包内资源目录。分单和检索共用“冷链直送”词条，关闭编辑端后仍能分词和读取标签。 |
| Jieba 2.21.0 | [审核用户词典](../lib/bindings/jieba/examples/dictionary_review.xl) | 将 `XLANG_JIEBA_DICT` 设为包内 `jieba/resources` 的绝对路径。随包词典有三条记录，其中两条带词性、一条指定频率。 |
| Jieba 2.21.0 | [扫描标签](../lib/bindings/jieba/examples/scan_fields.xl) | 将 `XLANG_JIEBA_DICT` 设为包内 `jieba/resources` 的绝对路径，保留 `examples/logistics.utf8`。按竖线切分字段后标注词性，保留货号 A-17 和数量 005 的前导零。 |
| PDFio 2.21.0 | [充电站负载图](../lib/bindings/pdf/examples/load_band.xl) | 写出 `load_band.pdf`，用共享色带标出 3 个负载达到 12 kW 的时段。读回后核对 16 个读数的颜色。 |
| PDFio 2.21.0 | [竖放标记](../lib/bindings/pdf/examples/parcel_seals.xl) | 复用模板制作白色和双色两张包裹标签，各有 26 格着色。默认生成 `parcel-seals.pdf`，可用 `XLANG_PDF_FIXTURE` 指定路径。 |
| PDFio 2.21.0 | [出库复核单](../lib/bindings/pdf/examples/check_marks.xl) | 把单色图标贴在两条不同底色的状态栏上。色键使底色透出来，重读时检查每枚对勾的 18 个白色像素。 |
| PDFio 2.21.0 | [灰度扫描](../lib/bindings/pdf/examples/scan_rows.xl) | 将 `XLANG_PDF_FIXTURE` 设为新的 PDF 输出文件路径。写入并逐行读取 4×3 图像，共五个暗像素。 |
| PDFio 2.21.0 | [透明印章](../lib/bindings/pdf/examples/stamp_coverage.xl) | 设置新的 `XLANG_PDF_FIXTURE` 输出路径，写入勾号并读回软蒙版，共 7 个不透明像素和 8 个半透明像素。 |
| PDFio 2.21.0 | [库存热力图](../lib/bindings/pdf/examples/stock_heatmap.xl) | 写入三色索引图，重新读取 32 个货架的颜色，核对缺货 4 个、库存偏低 6 个、充足 22 个。 |
| PDFio 2.21.0 | [灰阶校样](../lib/bindings/pdf/examples/gray_strip.xl) | 将 `XLANG_PDF_FIXTURE` 指向新文件。写入 16 位灰阶条，按 RGBA8 读回 0、64、128、191、255。Poppler 和 PDFium 在本次测试中渲染的中间色阶与这些读数最多相差 2。 |
| PDFio 2.21.0 | [底片校样](../lib/bindings/pdf/examples/negative.xl) | 将 XLANG_PDF_FIXTURE 指向新文件。写入两组相同的原始样本，核对第二张图以相反的灰阶显示。 |
| PDFio 2.21.0 | [仓位容量图](../lib/bindings/pdf/examples/bin_capacity.xl) | 将 XLANG_PDF_FIXTURE 指向新文件。用相同索引数据绘制已用和剩余仓位，六个库位共余 8 格。 |
| PDFio 2.21.0 | [座位预订变化](../lib/bindings/pdf/examples/seat_changes.xl) | 将 XLANG_PDF_FIXTURE 指向新文件。用同一份调色板绘制早晚两张座位图。读回 24 个座位，核对新增预订 3 席，释放 1 席。 |
| FreeType 2.28.0 | [小票字宽](../lib/bindings/freetype/examples/receipt_width.xl) | 将 `XLANG_FONT_FIXTURE` 设为包内 `resources/font_fixture.ttf` 的绝对路径。按需提供字形，给 AVA 预留总宽 1,920 个字体单位的三个等宽格。 |
| FreeType 2.28.0 | [备用字体](../lib/bindings/freetype/examples/backup_font.xl) | 将 `XLANG_FONT_FIXTURE` 设为包内 `resources/font_fixture.ttf` 的绝对路径。内嵌字体损坏时选用备用文件，检查字形能否渲染。 |
| FreeType 2.28.0 | [标签排版](../lib/bindings/freetype/examples/label_spacing.xl) | 将 `XLANG_PFR_FIXTURE` 设为包内 `freetype/test/fixtures/spacing.pfr` 的绝对路径。字距调整让 AV 从 41 像素缩至 38 像素。 |
| FreeType 2.28.0 | [内存预算](../lib/bindings/freetype/examples/font_budget.xl) | 将 `XLANG_FONT_FIXTURE` 设为包内 `freetype/resources/font_fixture.ttf`，在 4 MiB 预算内渲染标签并检查释放结果。 |
| FreeType 2.28.0 | [价签字号](../lib/bindings/freetype/examples/price_label.xl) | 将 `XLANG_FONT_FIXTURE` 指向随包字体，测量四种字号的小写 x 高度。设置 `XLANG_FONT_REPORT=1` 可显示实际像素值。 |
| FreeType 2.28.0 | [图集描边](../lib/bindings/freetype/examples/atlas_stroke.xl) | 将 `XLANG_FONT_FIXTURE` 指向随包字体，为字母 A 生成有符号距离场，统计两像素宽的外描边。 |
| FreeType 2.28.0 | [标签笔画](../lib/bindings/freetype/examples/label_weight.xl) | 用 `XLANG_FONT_FIXTURE` 指定包内字体，设置 `XLANG_FONT_REPORT=1` 可对比两次渲染的灰度总和。 |
| FreeType 2.28.0 | [资源包字体](../lib/bindings/freetype/examples/font_slice.xl) | 指定字体所在的文件区间，按需读取字形数据并渲染字母 A。 |
| FreeType 2.28.0 | [字体菜单](../lib/bindings/freetype/examples/font_menu.xl) | 用同一个字体比较排印名称和传统菜单名称。开启 XLANG_FONT_REPORT=1 显示两组标签。 |
| FreeType 2.28.0 | [字形来源](../lib/bindings/freetype/examples/glyph_source.xl) | 用 `XLANG_FONT_FIXTURE` 指定随包字体。优先尝试匹配 16 像素的内嵌位图，没有合适位图时渲染轮廓，输出 `A outline at 16 px`。 |
| YAML 2.74.0 | [分配任务](../lib/bindings/yaml/examples/workers.xl) | 使用内置配置，预读并统计 6 项任务，得到 3 个工作线程。 |
| LevelDB 2.32.0 | [初始化目录](../lib/bindings/kv_native/examples/start_catalog.xl) | 使用全新的 `XLANG_KV_PATH`。第一次建库写入版本 1，第二次尝试会保留原有数据。 |
| LevelDB 2.32.0 | [商品价目表](../lib/bindings/kv_native/examples/price_table.xl) | 使用全新的 `XLANG_KV_PATH`，让两个读者共用缓存，查得牛奶 190 美分、茶叶 240 美分。 |
| LevelDB 2.32.0 | [补货清单](../lib/bindings/kv_native/examples/restock_table.xl) | 使用全新的 XLANG_KV_PATH。最新库存表已截断，回退后输出 `Previous catalog has 18 tea packs`。 |
| LevelDB 2.32.0 | [库存交接](../lib/bindings/kv_native/examples/stock_handoff.xl) | 将 `XLANG_KV_PATH` 指向新目录，检查两次开库的锁交接。设置 `XLANG_LEVELDB_REPORT=1` 可查看锁计数和文件操作。 |
| LevelDB 2.32.0 | [货架索引分界](../lib/bindings/kv_native/examples/index_route.xl) | 将 `XLANG_KV_PATH` 指向新目录，按比较器计算分界键，检查输出 Separator aisle/B left 2 right 3。 |
| LevelDB 2.32.0 | [库存复核](../lib/bindings/kv_native/examples/inventory_audit.xl) | 将 `XLANG_KV_PATH` 指向新目录。只读视图拒绝写入后，复核货位 A7 的原始数量 48。 |
| LevelDB 2.32.0 | [收货备注](../lib/bindings/kv_native/examples/inventory_note.xl) | 根据文件打开状态决定是否记录本次收货。重复处理后只保存一次，输出 B17 24 units saved once。 |
| LevelDB 2.32.0 | [货架查询](../lib/bindings/kv_native/examples/warehouse_cache.xl) | 将 XLANG_KV_PATH 指向新目录。两次查询同一货架的库存，验证块缓存未命中后再次读取成功命中。 |
| LevelDB 2.32.0 | [等待后台写入](../lib/bindings/kv_native/examples/background.xl) | 将 XLANG_KV_PATH 指向新目录。等到回调返回并释放资源，读取生成的文件，检查内容为 generated。 |
| LevelDB 2.32.0 | [只允许盘点读取](../lib/bindings/kv_native/examples/stock_review.xl) | 设置 XLANG_KV_PATH 为全新目录，写入 24 后以受限句柄重新打开，确认尝试清零时仍能读到 24。 |
| LevelDB 2.32.0 | [收货记录](../lib/bindings/kv_native/examples/receiving_log.xl) | 设置 XLANG_KV_PATH 为全新目录，让应用和数据库共用一个日志，回读 B17 的 24 件收货记录。 |
| RocksDB 2.43.0 | [复用读取缓冲区](../lib/bindings/kv_native/examples/label_buffer.xl) | 另设全新的 `XLANG_KV_PATH`。在同一快照中重试过长的标签，区分空值和缺失。 |
| RocksDB 2.43.0 | [查看后台任务](../lib/bindings/kv_native/examples/stock_events.xl) | 另设全新的 `XLANG_KV_PATH`。库存最后为 18，收到三次刷盘和至少一次压缩完成的通知。 |
| RocksDB 2.43.0 | [整理商品目录](../lib/bindings/kv_native/examples/prune_catalog.xl) | 在新的 XLANG_KV_PATH 写入重叠记录，手动压缩时移除一条过期记录并更新一件商品的价格。过滤器会影响快照可见的数据。 |
| RocksDB 2.43.0 | [日结库存](../lib/bindings/kv_native/examples/closing_stock.xl) | 同步刷盘后保存检查点。副本保留 24 件，原库剩余 21 件。使用全新的 XLANG_KV_PATH 和同级的 -reports 目录。 |
| RocksDB 2.43.0 | [包裹轨迹](../lib/bindings/kv_native/examples/parcel_route.xl) | 对一个包裹追加三条记录，中间刷盘，再按原顺序读回收件、分拣和发货状态。 |
| RocksDB 2.43.0 | [订单发货台账](../lib/bindings/kv_native/examples/dispatch_book.xl) | 同时创建订单和配送两个列族，再用一个写入批次保存 71 号订单的付款状态和配送城市。 |
| RocksDB 2.43.0 | [分仓出货清单](../lib/bindings/kv_native/examples/warehouse_scan.xl) | 用分隔符扫描 west 仓库的两条记录，排除名字相近的 westlake 仓库。 |
| RocksDB 2.43.0 | [库存压缩计划](../lib/bindings/kv_native/examples/compaction_plan.xl) | 刷盘三次后在本地压缩，确认库存为 18，再从队列读取手动压缩请求的输入字节数。 |
| RocksDB 2.43.0 | [恢复库存副本](../lib/bindings/kv_native/examples/recover_stock.xl) | 将 `XLANG_KV_PATH` 指向新路径，另留出同名加 `-recovery` 后缀的检查点路径。恢复操作会永久删除副本中过晚的版本。核对副本为 18，原库仍为 81。 |
| RocksDB 2.43.0 | [进程间压缩](../lib/bindings/kv_native/examples/compact_stock.xl) | 将 `XLANG_KV_PATH` 指向新库的绝对路径，允许启动本机子进程。父进程安装子进程生成的压缩结果，再核对两个货位的库存分别为 17 和 12。 |
| RocksDB 2.43.0 | [短货号优先拣货](../lib/bindings/kv_native/examples/short_codes.xl) | 设置 XLANG_KV_PATH 为新目录。按字节数再按无符号字节排列货号，并定位到第一个两字节货号。 |
| RocksDB 2.43.0 | [检查装运单刷盘](../lib/bindings/kv_native/examples/flush_health.xl) | 设置 XLANG_KV_PATH 为新目录，写入 A17 后检查刷盘完成、事件丢弃和错误重置计数。 |
| RocksDB 2.43.0 | [只归档已完成批次](../lib/bindings/kv_native/examples/archive_picks.xl) | 用全新路径设置 XLANG_KV_PATH。关闭源库后仍能导入 B17 的 24 件记录，目标库不含 B18。 |
| RocksDB 2.43.0 | [停用库位](../lib/bindings/kv_native/examples/retire_bins.xl) | 用全新路径设置 XLANG_KV_PATH。复用删除标记收集器并刷盘，停用 B01 和 B02，保留 B03。 |
| RocksDB 2.43.0 | [订单状态变更](../lib/bindings/kv_native/examples/dispatch_changes.xl) | 用全新路径设置 XLANG_KV_PATH。三次状态更新涉及两个订单，在提交前读取操作次数和持锁键数。 |
| RocksDB 2.43.0 | [分区路由](../lib/bindings/kv_native/examples/audit_compaction.xl) | 将 `XLANG_KV_PATH` 指向新库的绝对路径，核对工作端子任务的开始与完成事件，再读取 A:17 和 B:26 的装货口。 |
| RocksDB 2.43.0 | [包裹跟踪](../lib/bindings/kv_native/examples/compact_tracking.xl) | 将 `XLANG_KV_PATH` 指向不存在的数据库，在工作端合并三次扫码结果、移除过期条目、更新分拣口，主库安装结果后读回。 |
| RocksDB 2.43.0 | [归档线路](../lib/bindings/kv_native/examples/archive_routes.xl) | 将 `XLANG_KV_PATH` 指向不存在的目录。关闭环境和日志配置后运行压缩任务，核对 R-17 最终分配给 C 装货口。 |
| RocksDB 2.43.0 | [清理过期标签](../lib/bindings/kv_native/examples/retire_labels.xl) | 选择新的数据库目录。在默认和退货两个列族共用一条规则，核对过滤器创建一次、删除两张过期标签。 |
| RocksDB 2.43.0 | [停止索引任务](../lib/bindings/kv_native/examples/stop_indexer.xl) | 使用新目录。写入进度、刷盘，取消后台工作并关闭，再打开核对货架 A-17。 |
| RocksDB 2.43.0 | [检查导入日志](../lib/bindings/kv_native/examples/import_log.xl) | 另设全新的 `XLANG_KV_PATH`。导入 100 笔订单，检查日志队列中保留的错误。 |
| RocksDB 2.43.0 | [核对写缓冲区](../lib/bindings/kv_native/examples/check_buffers.xl) | 另设全新的 `XLANG_KV_PATH`。每个列族取一个写缓冲区，合计配置值为 6 MiB。 |
| Jieba 2.21.0 | [重叠命中高亮](../lib/bindings/jieba/examples/highlights.xl) | 无需外部词典，输出“长江大桥 / 南京市 / 长江”。 |
| Jieba 2.21.0 | [检索跟踪](../lib/bindings/jieba/examples/search_trace.xl) | 使用随包词典，比较 TF-IDF 和 TextRank 返回的“南京市”在第 0 和第 23 字节的两处命中。 |
| Jieba 2.21.0 | [冷链词权重更新](../lib/bindings/jieba/examples/weight_update.xl) | 使用随包模型，拒绝包含错误数字的更新，再以科学计数法写入新权重。只更新内存副本。 |
| Jieba 2.21.0 | [物流工单关键词](../lib/bindings/jieba/examples/ticket_keywords.xl) | 将 `XLANG_JIEBA_DICT` 指向包内 `resources`，保留相邻的 `examples/ticket.idf`。输出“超温报警 / 配送站点”。 |
| Jieba 2.21.0 | [合并配送术语](../lib/bindings/jieba/examples/route_terms.xl) | 保留 `examples/logistics.utf8` 和相邻的 `resources`，用 `XLANG_JIEBA_DICT` 指向资源目录。调整合并词的频率后输出“冷链 / 配送 -> 冷链配送”。 |
| Jieba 2.21.0 | [停运后的线路选择](../lib/bindings/jieba/examples/route_rules.xl) | 无需词典。撤销冷链和南京市规则后重新匹配前缀，输出“冷链专线 -> 华东干线 -> 全国干线”。 |
| Jieba 2.21.0 | [包装标签](../lib/bindings/jieba/examples/unit_labels.xl) | 设置 XLANG_JIEBA_DICT 为包内 resources，保留同级 examples/logistics.utf8。更换临时包装标签并保留首批记录，输出 `A17 carton / B05 crate / C12 insulated`。 |
| Jieba 2.21.0 | [两班配送](../lib/bindings/jieba/examples/route_snapshot.xl) | 将 `examples/logistics.utf8` 与 `resources` 放在同级目录下。刷新物流词表，保留上一班分词器里的临时用语，新班次按磁盘词条接单。 |
| Jieba 2.21.0 | [分块导入调度词](../lib/bindings/jieba/examples/import_terms.xl) | 用包内词典和三段输入拼出“夜间班车”和“紧急补货”，检查两条词性记录。 |
| Jieba 2.21.0 | [库位与重量](../lib/bindings/jieba/examples/bin_code.xl) | 将 XLANG_JIEBA_DICT 指向包内词典。按点号拆分 A17.32，恢复空白分隔后保留重量的小数点，输出 Aisle A17 slot 32, weight 17.32。 |
| YAML 2.74.0 | [检查端口配置](../lib/bindings/yaml/examples/lint_port.xl) | 在 `service.yml` 第 2 行第 7 列定位 `70000`。范例主动打印这条诊断，程序正常结束。 |
| YAML 2.74.0 | [生成配置模板](../lib/bindings/yaml/examples/worker_config.xl) | 生成带中文说明的配置，工作线程数设为 3，重试间隔为 5 秒。 |
| YAML 2.74.0 | [生成任务配置](../lib/bindings/yaml/examples/job_manifest.xl) | 把编号、环境变量和参数按文本写入，重新解析后仍保留前导零和方括号。 |
| YAML 2.74.0 | [更新部署目标](../lib/bindings/yaml/examples/deploy_override.xl) | 分别更新版本标签和目标列表，读取第二个区域的完整路径。 |
| YAML 2.74.0 | [共用重试策略](../lib/bindings/yaml/examples/share_retry.xl) | 让两个服务引用同一份配置，重新解析后各自读到 3 次尝试。 |
| YAML 2.74.0 | [路由评审](../lib/bindings/yaml/examples/route_owners.xl) | 只给内存中的路由附加负责团队，确认写出的 YAML 未发生变化。 |
| YAML 2.74.0 | [迁移配置](../lib/bindings/yaml/examples/migrate_config.xl) | 将端口字段改名并检查顺序，输出 /http/listenPort 8080。 |
| YAML 2.74.0 | [请求头核对](../lib/bindings/yaml/examples/check_headers.xl) | 忽略两项请求头配置的大小写和键顺序，检出连接策略变化，输出 Connection changed to close。 |
| YAML 2.74.0 | [冷链分拣](../lib/bindings/yaml/examples/dispatch_zone.xl) | 用地区和温层组成的复合键选取运输路线，核对冷链月台编号为 3。 |
| YAML 2.74.0 | [清单检查](../lib/bindings/yaml/examples/manifest_audit.xl) | 根据完整标签校验任务列表，再用起止令牌定位到第 3 至第 7 行。 |
| YAML 2.74.0 | [上线检查](../lib/bindings/yaml/examples/deploy_check.xl) | 在生产配置中检查调试开关，将违规值定位到第 3 行第 10 列。 |
| YAML 2.74.0 | [工单标签](../lib/bindings/yaml/examples/ticket_buffer.xl) | 把工单节点写成紧凑 JSON，限制为 64 字节并读回核对产线和数量。 |
| YAML 2.74.0 | [订单日志](../lib/bindings/yaml/examples/record_log.xl) | 给两张订单加上 UTF-8 字节数前缀，跳过首条正文，读取发往苏州的 71 号订单。 |
| YAML 2.74.0 | [拣货批次](../lib/bindings/yaml/examples/pick_batch.xl) | 预留批次数量，写入两张带长度的拣货单，再回填数量并检查整个批次。 |
| YAML 2.74.0 | [仓库扫码](../lib/bindings/yaml/examples/scan_batch.xl) | 按仓库和货号去重，五次扫码中保留三条记录，识别两次重复。 |
| YAML 2.74.0 | [按仓库选单](../lib/bindings/yaml/examples/route_preview.xl) | 在逐事件构建中读取仓库名称，跳过西仓订单，取出东仓的牛奶和面包。 |
| YAML 2.74.0 | [出货单检查](../lib/bindings/yaml/examples/inspect_shipments.xl) | 检查三份输入并保留共享日志，找出箱数格式有误的一份。 |
| YAML 2.74.0 | [配送路线文件](../lib/bindings/yaml/examples/route_files.xl) | 将 `XLANG_YAML_ROUTES` 指向包内 `examples/route_files.yaml`，逐份读取路线，检查两条路线共有五站。 |
| YAML 2.74.0 | [导出配送计划](../lib/bindings/yaml/examples/dispatch_plan.xl) | 将 `XLANG_YAML_OUTPUT` 指向新文件，保存路线后核对三站，输出 Dispatch D-17 via west。 |
| YAML 2.74.0 | [按标签分流](../lib/bindings/yaml/examples/route_schema.xl) | 按两份文档中各自的 `%TAG` 声明区分同名记录，输出 `Stock R-02` 和 `Return T-17`。 |
| YAML 2.74.0 | [生成拣货单](../lib/bindings/yaml/examples/pick_list.xl) | 逐行构建可修改的清单，补上装货口，重读后核对货号中的冒号、井号和前导零，输出 `East 3 lines`。 |
| YAML 2.74.0 | [沿用标签指令](../lib/bindings/yaml/examples/dispatch_tags.xl) | 关闭原入库单，用保存的版本和标签前缀生成发货单，复核货号和装货口。 |
| YAML 2.74.0 | [分发托盘](../lib/bindings/yaml/examples/split_load.xl) | 从两份清单各取一棵子树，合成多文档流。重读时核对同名标签的不同前缀。 |
| YAML 2.74.0 | [并行检查入库单](../lib/bindings/yaml/examples/inspect_manifests.xl) | 用两个工作线程并行解析三份清单，找出需要复核的西区记录，另外两份合计 19 件。 |
| YAML 2.74.0 | [混合收货](../lib/bindings/yaml/examples/intake_formats.xl) | 同批解析手工 YAML 和严格 JSON，保留文件顺序并标记终端发送的错误格式。 |
| YAML 2.74.0 | [读取调度记录](../lib/bindings/yaml/examples/dispatch_record.xl) | 从记录开头的内嵌 YAML 读取东区托盘数，保留后面的装车指令和时间。 |
| YAML 2.74.0 | [装运清单](../lib/bindings/yaml/examples/shipment_manifest.xl) | 组合两份订单里的配送子树，不带内部备注。读回清单核对两个装货口共 10 箱。 |
| YAML 2.74.0 | [校验订货数量](../lib/bindings/yaml/examples/check_quantity.xl) | 根据数量节点生成结构化诊断，关闭文档后显示订单上数量为零的位置和原因。 |
| YAML 2.74.0 | [检查重试策略的影响](../lib/bindings/yaml/examples/anchor_impact.xl) | 配置中两次定义了同名策略，第一份只影响 /build 和 /test，部署任务使用第二份。 |
| YAML 2.74.0 | [只解析变化的配置](../lib/bindings/yaml/examples/config_changes.xl) | 比较连续输入的原始字节摘要，三次输入只解析两次，输出 north 2 和 west 3。 |
| YAML 2.74.0 | [合并重复货号](../lib/bindings/yaml/examples/keep_latest.xl) | 每个货号保留最后一次登记的库位，重新解析后输出 Kept B21 B02, A17 B03。 |
| YAML 2.74.0 | [收货扫码](../lib/bindings/yaml/examples/first_scan.xl) | 构造明细前检查条码，跳过重复的 A17。输出 Accepted A17 12 and B21 7, skipped 1。 |
| YAML 2.74.0 | [交接库存](../lib/bindings/yaml/examples/stock_export.xl) | 保存大于有符号 64 位上限的扫码计数和调整量，保留库位前导零，输出 Bin 007 adjustment -3, recount pending。 |
| YAML 2.74.0 | [排班交接](../lib/bindings/yaml/examples/shift_routes.xl) | 排班表关闭时一并关闭两份线路文件。交接副本保留西线的 4 趟，输出 Morning trips 9 west next shift 4。 |
| YAML 2.74.0 | [装箱备注](../lib/bindings/yaml/examples/packing_note.xl) | 从订单挑选库位和数量，以片段形式写入备注，输出 A17 2 packages 9 units。 |
| YAML 2.74.0 | [路线容量](../lib/bindings/yaml/examples/route_limits.xl) | 把零容量标注到事件原位置，输出 Line 2 column 13 capacity must be positive。 |
| YAML 2.74.0 | [卸货清单](../lib/bindings/yaml/examples/dock_manifest.xl) | 从带单位的字段取出月台、托盘数和每托箱数，输出 Dock 3 unload 72 boxes。 |
| YAML 2.74.0 | [月台分区清单](../lib/bindings/yaml/examples/slot_manifest.xl) | 在同一块缓冲区内按 64 字节对齐打包两个清单，核对各段内容，输出 Dock A offset 64 Dock B offset 128。 |
| YAML 2.74.0 | [验收送货文件](../lib/bindings/yaml/examples/incoming_files.xl) | 按文件后缀选择 JSON 或 YAML 解析，退回格式不符的清单，输出 24 accepted, review return.json。 |
| YAML 2.74.0 | [清单转换器](../lib/bindings/yaml/examples/manifest_pipe.xl) | 从标准输入逐份读取发货单并逐行写出 JSON。使用离线验收命令时自动输入 A17 和 B03 两份清单。 |
| YAML 2.74.0 | [拣货复核](../lib/bindings/yaml/examples/review_picks.xl) | 忽略已拣齐的 A17，按终端能力显示 B03 缺少的 2 件。重定向时显示 B03: 2。 |
| YAML 2.74.0 | [收货进度](../lib/bindings/yaml/examples/manifest_progress.xl) | 在工作线程中解析四份清单。按完成情况统计 1 份拒收和 24 件到货。 |
| YAML 2.74.0 | [标签补印](../lib/bindings/yaml/examples/reprint_queue.xl) | 为每张标签保留独立的字节块，确认打印后逐张释放。B03 仍需补印。 |
| YAML 2.74.0 | [换班容量](../lib/bindings/yaml/examples/shift_capacity.xl) | 夜班缩减包装线时等待 B03 确认，释放最后一张票据后缩到一条线。 |
| YAML 2.74.0 | [选择配送路线](../lib/bindings/yaml/examples/dispatch_route.xl) | 跳过历史订单，输出 `Dispatch N12 via gate 6`。 |
| YAML 2.74.0 | [分批打印](../lib/bindings/yaml/examples/label_batches.xl) | 东区和西区共享两个分组。西区批次关闭后仍能打印 B03，释放完成后退件批次复用空出的标签。 |
| GLAD 2.19.0 | [货位检查](../lib/bindings/glad/examples/inspect_slot.xl) | 只读取货架纹理中的一个像素。需要 OpenGL 3.3 桌面。 |
| GLAD 2.19.0 | [通道预览](../lib/bindings/glad/examples/aisle_preview.xl) | 绘制到已有纹理，读回通道状态并检查原窗口。需要 OpenGL 3.3 桌面。 |
| GLAD 2.19.0 | [通道指示灯](../lib/bindings/glad/examples/lane_buffer.xl) | 映射实例缓冲区的一段修改中间通道的颜色，读回三处像素。需要 OpenGL 3.3 桌面。 |
| GLAD 2.19.0 | [工位状态灯](../lib/bindings/glad/examples/status_palette.xl) | 查询着色器的缓冲区布局后上传两种状态色。需要 OpenGL 3.3 桌面。 |
| GLAD 2.19.0 | [渲染模块预检](../lib/bindings/glad/examples/renderer_plan.xl) | 读取包内的命令和扩展，不创建窗口。设置 `XLANG_GLAD_REPORT=1` 可查看编译选项。 |
| GLAD 2.19.0 | [材质预览](../lib/bindings/glad/examples/material_check.xl) | 检查新版着色器需要的颜色类型，类型不匹配时继续使用原材质绘制。需要 OpenGL 3.3 桌面。 |
| GLAD 2.19.0 | [泊位指示灯](../lib/bindings/glad/examples/dock_lights.xl) | 在八个泊位中仅改动相邻的两个指示灯，读回整张纹理核对其他六个泊位。需要 OpenGL 3.3 桌面环境。 |
| GLAD 2.19.0 | [帧耗时诊断](../lib/bindings/glad/examples/frame_budget.xl) | 使用 OpenGL 4.3 调试队列回放四个耗时样本。超过 16 毫秒的两帧会留下诊断消息，输出 `Late frames 2 and 4`。 |
| GLAD 2.19.0 | [货架信号灯](../lib/bindings/glad/examples/rack_signal.xl) | 申请 OpenGL 3.3 兼容模式，用固定管线绘制两个货架的库存状态，回读并核对红绿像素。 |
| GLAD 2.19.0 | [标签预览](../lib/bindings/glad/examples/label_preview.xl) | 需要图形环境。绘制黑白条纹并回读像素，检查 80 个像素中有 40 个深色像素。 |
| GLAD 2.19.0 | [状态灯着色器热重载](../lib/bindings/glad/examples/program_reload.xl) | 需要图形环境。尝试替换着色器，检验编译失败时原程序仍显示绿色，并回读中心像素。 |
| GLAD 2.19.0 | [拣货格](../lib/bindings/glad/examples/pick_grid.xl) | 需要图形环境。上传带行填充的四格图，核对 2 格可拣、1 格暂缓和 1 格空闲。 |
| GLAD 2.19.0 | [货架缩略图](../lib/bindings/glad/examples/atlas_preview.xl) | 需要图形环境。生成半尺寸的纹理层级，只用 8 字节读取两个货位的颜色。 |
| 独立 WebView 2.17.0 | [按重量报价](../lib/bindings/webview/examples/shipping_fee.xl) | 直接调用页面使用的 JSON 处理函数，核对续重边界和 1750 克包裹的 840 分运费。 |
| MongoDB 2.76.0 | [发货台身份配置](../lib/bindings/mongodb/examples/dispatch_identity.xl) | 检查 OIDC 和 TLS 的配置，不触发登录。 |
| MongoDB 2.76.0 | [装箱复核](../lib/bindings/mongodb/examples/reconcile_scans.xl) | 按原先的字段顺序累加扫描记录，扣除冲销后复核缺件数量。 |
| MongoDB 2.76.0 | [标签续打](../lib/bindings/mongodb/examples/resume_labels.xl) | 定位同一包裹的首张标签，核对剩余打印数量。 |
| MongoDB 2.76.0 | [冷链记录](../lib/bindings/mongodb/examples/sensor_packet.xl) | 读取二进制字段里的通道、报文序号和温度。 |
| MongoDB 2.76.0 | [拣货查询计划](../lib/bindings/mongodb/examples/pick_routes.xl) | 为两条拣货路线配置独立的服务器编号和每批读取数量。 |
| MongoDB 2.76.0 | [发运配置](../lib/bindings/mongodb/examples/secure_dispatch.xl) | 在首次借用前设置 TLS，并给借用连接设定超时。 |
| MongoDB 2.76.0 | [发运网关](../lib/bindings/mongodb/examples/dispatch_gate.xl) | 网关返回明文维护信息时停止握手，保留未发运的运单。 |
| MongoDB 2.76.0 | [装车交班](../lib/bindings/mongodb/examples/close_manifest.xl) | 保留发运快照，缩小已清空的 BSON 缓冲区，并交给下一个装卸口复用。 |
| MongoDB 2.76.0 | [签收对账](../lib/bindings/mongodb/examples/count_receipts.xl) | 核对导出件数后逐行区分可用和破损件数。无需数据库。 |
| MongoDB 2.76.0 | [预留装车通道](../lib/bindings/mongodb/examples/shipment_channel.xl) | 在没有预留连接时保留待发货单。无需数据库。 |
| MongoDB 2.76.0 | [按订单批次打印标签](../lib/bindings/mongodb/examples/worker_snapshot.xl) | 演练子进程清理继承的游标，再从保存的订单快照汇总标签数。无需数据库。 |
| MongoDB 2.76.0 | [发货单汇总](../lib/bindings/mongodb/examples/scan_dispatches.xl) | 从标准输入逐条解析 JSON，检查整数重量，汇总待发货和暂缓件数。无需数据库。 |
| MongoDB 2.76.0 | [容量检查](../lib/bindings/mongodb/examples/catalog_budget.xl) | 使用临时测试实例逐项检查可见数据库占用，超过 64 MiB 时停止，不输出名称。 |
| MongoDB 2.76.0 | [冷链复检](../lib/bindings/mongodb/examples/inspection_fields.xl) | 只在温度合格时追加本组字段，离线检查第一次取消后的文档和第二次写入的字段。 |
| MongoDB 2.76.0 | [货架标签](../lib/bindings/mongodb/examples/shelf_code.xl) | 从 BSON 订单读取批次，检测定长输出截断并扩容到 9 字节。无需启动数据库。 |
| MongoDB 2.76.0 | [导入回退](../lib/bindings/mongodb/examples/import_fallback.xl) | 主文件缺失时从 BSON 备份导入订单 41，主文件恢复后从 JSON 导入订单 42。无需启动数据库。 |
| MongoDB 2.76.0 | [夜间导入](../lib/bindings/mongodb/examples/api_profile.xl) | 继承团队默认配置，导入任务保留弃用检查，预览任务交给服务器决定。无需启动数据库。 |
| MongoDB 2.76.0 | [重试预算](../lib/bindings/mongodb/examples/retry_budget.xl) | 在本机模拟服务器暂时不响应握手，测量驱动的等待请求。遇到重试就推迟发货，无需数据库服务。 |
| MongoDB 2.76.0 | [出库标签](../lib/bindings/mongodb/examples/dispatch_label.xl) | 读取嵌套订单，给货位和数量改名，排除内部备注和数量类型错误的记录，输出北区 18 件、2 箱。无需服务器。 |
| MongoDB 2.76.0 | [交班汇总](../lib/bindings/mongodb/examples/shift_handoff.xl) | 两个扫码器分块送入 BSON。切换输入后继续计数，合并早晚两班的 18 件货物，再核对字节位置。离线运行。 |
| MongoDB 2.76.0 | [手持终端包裹记录](../lib/bindings/mongodb/examples/parcel_buffer.xl) | 为扫描结果预留 64 字节。拒绝超长备注后仍能读出标签，输出 `N12 parcel 18 units`。无需数据库。 |
| MongoDB 2.76.0 | [批量扫码](../lib/bindings/mongodb/examples/scan_batch.xl) | 离线合并 3 次扫码，核对 42 件货，演示移交文档和读取独立快照。 |
| MongoDB 2.76.0 | [交接单](../lib/bindings/mongodb/examples/handover.xl) | 离线按 BSON 模板挑选货位和第一批箱数。B07 交接 18 箱，另有两条数据不合格。 |
| MongoDB 2.76.0 | [称重台](../lib/bindings/mongodb/examples/scale_slots.xl) | 离线按工位编号记录重量，遇到缺号时放弃该批数据，等待重传后再计算合计重量。 |
| MongoDB 2.76.0 | [拣货清单](../lib/bindings/mongodb/examples/last_manifest.xl) | 离线接收三次清单更新，最后一次缺少箱数，保留上次的 17 箱并记录一次拒收。 |
| MongoDB 2.76.0 | [扫码序号](../lib/bindings/mongodb/examples/scan_counter.xl) | 离线读取长序号，用 BSON int64 保留精度，按二次幂计算缓冲区容量。 |
| MongoDB 2.76.0 | [扫码器启动](../lib/bindings/mongodb/examples/scanner_startup.xl) | 在本进程首次连接之前登记扫码 SDK 的名称和版本，连接专用测试服务并探活。 |
| MongoDB 2.76.0 | [发货前检查](../lib/bindings/mongodb/examples/dispatch_probe.xl) | 使用专用测试库与集合，先在 10 秒套接字超时下探活，再用 30 秒查询至多一条待发货记录。空集合也能通过。 |
| MongoDB 2.76.0 | [分批读取 BSON](../lib/bindings/mongodb/examples/bson_batches.xl) | 在内存里把五条记录分成三批。 |
| MongoDB 2.76.0 | [入库单汇总](../lib/bindings/mongodb/examples/receiving.xl) | 逐份读取 Extended JSON，输出 `3 receipts, 20 units`。 |
| MongoDB 2.76.0 | [一周库存预测](../lib/bindings/mongodb/examples/demand_vector.xl) | 用浮点和压缩位向量查得一周内有 3 个缺货日。 |
| MongoDB 2.76.0 | [订单余额](../lib/bindings/mongodb/examples/order_balance.xl) | 从嵌套 BSON 读取商品代码与数量，输出 R-17 remaining 8。 |
| MongoDB 2.76.0 | [订单重新报价](../lib/bindings/mongodb/examples/reprice_order.xl) | 更新 BSON 文档并保留原报价，核对 12.50 和 10.75。无需连接服务端。 |
| MongoDB 2.76.0 | [结账策略](../lib/bindings/mongodb/examples/checkout_policy.xl) | 离线设置快照读、majority 写和 1500 毫秒提交预算，验证会话保留独立副本。 |
| MongoDB 2.76.0 | [出货单分页](../lib/bindings/mongodb/examples/shipment_page.xl) | 设置 XLANG_MONGODB_URI。关闭命令回复和连接后，继续从首批数据读出 A-12 和 B-34。 |
| MongoDB 2.76.0 | [服务健康检查](../lib/bindings/mongodb/examples/stable_health.xl) | 设置 XLANG_MONGODB_URI，在支持 Stable API v1 的服务器上用严格模式执行 ping，并输出两个本地运行库版本。 |
| MongoDB 2.76.0 | [命令日志](../lib/bindings/mongodb/examples/command_logs.xl) | 对测试服务执行一次 ping，统计命令级事件及丢弃量，默认不记录命令正文。 |
| MongoDB 2.76.0 | [探测读取节点](../lib/bindings/mongodb/examples/server_probe.xl) | 选取可读服务器，向该 ID 发送一次 ping，核对回复。 |
| MongoDB 2.76.0 | [仓库库存通知](../lib/bindings/mongodb/examples/stock_feed.xl) | 需要有集群监听权限的副本集。轮询各库 stock 集合的一次变更，空批次正常退出。 |
| MongoDB 2.76.0 | [扫码器连接池自检](../lib/bindings/mongodb/examples/scanner_health.xl) | 创建连接池前设置驱动信息和错误分类，从池中借连接并检查服务可用性。需要可连接的 MongoDB 服务。 |
| MongoDB 2.76.0 | [库存连接设置](../lib/bindings/mongodb/examples/warehouse_uri.xl) | 离线设置数据库名、应用名和 1500 毫秒的读取超时，复制配置供日报使用并核对原配置。 |
| MongoDB 2.76.0 | [导入前校验](../lib/bindings/mongodb/examples/check_import.xl) | 离线检查两行 BSON。输出 `Rejected row 2 at byte 13` 和 `Accepted rows 1`。 |
| MongoDB 2.76.0 | [按生成时间筛选](../lib/bindings/mongodb/examples/import_window.xl) | 离线按 ObjectId 记录的生成秒数筛选 `[1700000000, 1700000060)`。五行中有两行命中、一行无效。生成时间与入库时间可能不同。 |
| MongoDB 2.76.0 | [核对装箱单](../lib/bindings/mongodb/examples/inspect_carton.xl) | 离线按 BSON 字段顺序累加重复货号，碰到 B-48 的负数就停止，已核对 7 件。 |
| MongoDB 2.76.0 | [合并订单](../lib/bindings/mongodb/examples/pack_orders.xl) | 离线构造三个包裹的 BSON 数组，关闭原始文档后核对六件货物。 |
| MongoDB 2.76.0 | [合并扫码结果](../lib/bindings/mongodb/examples/scan_labels.xl) | 离线核对含零字节的条码和二进制子类型，汇总 int32 和 int64 两种数量，接收 15 件并拒绝一次错误扫码。 |
| MongoDB 2.76.0 | [核对交接延误](../lib/bindings/mongodb/examples/handoff_delay.xl) | 离线写入并读回 BSON 日期，核对 B-17 的扫码时间比计划晚 2375 毫秒。 |
| MongoDB 2.76.0 | [货架标签](../lib/bindings/mongodb/examples/shelf_preview.xl) | 离线比较标签的 7 字节和 8 字节预览，确保最后一个四字节字符完整。 |
| MongoDB 2.76.0 | [装箱单副本](../lib/bindings/mongodb/examples/packing_slip.xl) | 离线排除成本和内部备注，关闭订单后从副本读出货号与数量，输出 Pack A17 x 24。 |
| MongoDB 2.76.0 | [补打拣货票](../lib/bindings/mongodb/examples/reprint_ticket.xl) | 为隔离的测试库设置 XLANG_MONGODB_URI 和 XLANG_MONGODB_TEST_DB。跨块把 B21 数量从 04 改为 24，输出 Reprint B21 x 24，清理临时集合。 |
| MongoDB 2.76.0 | [派单前检查](../lib/bindings/mongodb/examples/dispatch_ready.xl) | 为隔离测试库设置 XLANG_MONGODB_URI 和 XLANG_MONGODB_TEST_DB。用 ping 触发发现，检查读取策略和写入目标，输出 Dispatch database available。写入目标可用不代表账号有写权限。 |
| MongoDB 2.76.0 | [分班收货](../lib/bindings/mongodb/examples/resume_import.xl) | 从上班次保存的字节位置继续读取同一份 BSON 导出，输出 A17 received 18 after resume。使用临时文件，无需数据库。 |
| MongoDB 2.76.0 | [拣货单](../lib/bindings/mongodb/examples/pick_list.xl) | 嵌套写入两个库位的明细并从 BSON 读回，输出 P24 2 bins 11 units。无需数据库。 |
| MongoDB 2.76.0 | [库位标签扫描](../lib/bindings/mongodb/examples/label_scan.xl) | 按行写入模拟扫描的二进制图像，读回并统计已标记的像素，输出 A17 label 12 pixels 7 marked。 |
| MongoDB 2.76.0 | [批次中转](../lib/bindings/mongodb/examples/batch_relay.xl) | 本机回环连接转为带预读的流。用向量读写收取两份包裹记录，无需数据库。输出 `A17 2 parcels 550 grams`。 |
| MongoDB 2.76.0 | [称重预警](../lib/bindings/mongodb/examples/scale_alerts.xl) | 忽略打印机的提醒，只输出秤的警告 `Scale warning A17 load 95%`。 |
| MongoDB 2.76.0 | [发货报文](../lib/bindings/mongodb/examples/dispatch_packet.xl) | 转移 BSON 缓冲区，在接收端读取 N12 的数量。输出 `Ship 18 packs of N12`。 |
| Sciter 2.45.1 | [冷库警示带](../lib/bindings/sciter/examples/cold_display.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。在 7 °C 时单独读取警示条。Windows 使用 WARP，Linux 使用内存位图。需要图形桌面。 |
| Sciter 2.45.1 | [补货卡片](../lib/bindings/sciter/examples/reorder_tile.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。Windows 使用经典引擎独立窗口。A17 的库存变化后，卡片提示订购 3 箱。 |
| Sciter 2.45.1 | [月台图表](../lib/bindings/sciter/examples/dock_chart.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。向宿主发送绘制请求，未处理时使用 CSS，显示 B07 月台已用 18 个位置，占 75%。需要图形桌面。 |
| Sciter 2.45.1 | [仓位占用条](../lib/bindings/sciter/examples/capacity_strip.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。Windows 使用经典引擎和 WARP，读取占用和空闲像素数。需要图形桌面。 |
| Sciter 2.45.1 | [月台看板](../lib/bindings/sciter/examples/dock_panel.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。Windows 在隐藏的宿主窗体内更新看板，Linux 使用普通窗口。需要图形桌面。 |
| Sciter 2.45.1 | [标签工作站](../lib/bindings/sciter/examples/label_station.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。经典 Windows 引擎查询系统字体，生成标签后核对车次和闸口。需要图形桌面。 |
| Sciter 2.45.1 | [扫码入库](../lib/bindings/sciter/examples/scan_queue.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内资源目录。Windows 在已有循环内处理两个扫码事件，合计 12 kg。Linux 代码使用同步事件。 |
| Sciter 2.45.1 | [装箱进度条](../lib/bindings/sciter/examples/packing_strip.xl) | Windows 离线工具会准备包内引擎。手动运行时将 XLANG_SCITER_ENGINES 设为包内 resources。输出 `Packed 120 / 160 pixels`。 |
| Sciter 2.45.1 | [货架状态灯](../lib/bindings/sciter/examples/shelf_lights.xl) | 将 XLANG_SCITER_ENGINES 指向包内 resources。只读取第二盏灯所在矩形，输出 `Shelf B restocked: 32 green pixels`。 |
| MongoDB 2.76.0 | [收货单中转](../lib/bindings/mongodb/examples/scan_relay.xl) | 在本机回环临时端口接收一张 BSON 收货单，按帧长读满后返回确认。无需数据库，输出 `A17 received 18 units`。 |
| MongoDB 2.76.0 | [合并扫码记录](../lib/bindings/mongodb/examples/merge_scans.xl) | 把两个扫码点的 BSON 记录分段写入新文件，按长度读回并核对货号与数量，输出 A17 2 scans 18 units。 |
| MongoDB 2.76.0 | [交接复核](../lib/bindings/mongodb/examples/retry_review.xl) | 对三份离线回复按错误标签分流，分别有一份需要核实提交、重试事务或人工复核。 |
| MongoDB 2.76.0 | [管道收货](../lib/bindings/mongodb/examples/receive_pipe.xl) | 从标准输入连续读取 JSON。离线验收命令自动提供四份记录，共接收两单 17 件，拒绝两单。 |
| MongoDB 2.76.0 | [扫描批号](../lib/bindings/mongodb/examples/scan_lot.xl) | 离线读取固定宽度字段，保留批号前导零，避免将相邻字段当作价格的指数。输出 `Lot 0042 price 12.50`。 |
| MongoDB 2.76.0 | [清点数据库](../lib/bindings/mongodb/examples/database_inventory.xl) | 使用 `XLANG_MONGODB_URI`，按名称清单和详情游标统计数据库，区分空结果和读取错误，只打印数量。 |
| RabbitMQ 2.20.1 | [包裹路由](../lib/bindings/rabbitmq/examples/parcel_headers.xl) | 将两个包裹的消息头写入同一缓冲区，解码后区分冷链和普通线路。无需消息服务。 |
| RabbitMQ 2.20.1 | [统计重试帧](../lib/bindings/rabbitmq/examples/header_batch.xl) | 逐帧解析本地输入，报告两个需要重试的路由及字节位置。 |
| RabbitMQ 2.20.1 | [部署前检查](../lib/bindings/rabbitmq/examples/tls_preflight.xl) | 使用支持 TLS 的包，离线检查两个服务的虚拟主机和证书策略。 |
| PostgreSQL 2.20.0 | [扫描标签](../lib/bindings/postgresql/examples/scanner_labels.xl) | 在本地检查三条扫描记录，分别统计可用条码、含零字节的待复核条码和缺失值。无需数据库服务。 |
| PostgreSQL 2.20.0 | [构造查询结果](../lib/bindings/postgresql/examples/result_construction.xl) | 本地构造结果集并核对字段和行数据，无需连接服务器。 |
| MySQL 2.40.0 | [归档检查器](../lib/bindings/mysql/examples/archive_commits.xl) | 按事件读取日志，通过校验后输出事务数和续读偏移。无需服务器。 |
| MySQL 2.40.0 | [发货台账](../lib/bindings/mysql/examples/shipment_changes.xl) | 在独立测试日志中按表提取完整镜像，汇总发货数量净变化。需要行模式和范例数据。 |
| MySQL 2.40.0 | [订单提交统计](../lib/bindings/mysql/examples/watch_commits.xl) | 读取服务端日志并统计 XID 提交。需要专用测试连接、已启用的二进制日志、日志名和空闲副本 ID。 |
| MySQL 2.40.0 | [订单续读](../lib/bindings/mysql/examples/resume_orders.xl) | 从两次提交中取最后一个位置，在本地读回复制设置。无需数据库。 |
| MySQL 2.40.0 | [包裹标签](../lib/bindings/mysql/examples/parcel_labels.xl) | 把 B5 货位的 18 件库存打包存储，恢复后增加 5 件，按每箱 12 件取整得到 2 箱。缺少动态列支持时用普通字段完成计算。无需服务。 |
| MySQL 2.40.0 | [服务检查](../lib/bindings/mysql/examples/service_report.xl) | 使用测试服务器检查连接与统计信息。在专用测试实例设置 `XLANG_MYSQL_DUMP_DEBUG=1` 时会请求服务器写诊断日志。默认关闭此项。 |
| MySQL 2.40.0 | [标签容量](../lib/bindings/mysql/examples/label_workers.xl) | 用两个线程计算 240 字节标签栏在两种编码下能保证容纳的字符数。 |
| MySQL 2.40.0 | [开班检查](../lib/bindings/mysql/examples/dock_health.xl) | 将 `XLANG_MYSQL_TLS_CA` 指向受信任的 CA 文件，用 TCP 连接专用测试库，检查 TLS 密码套件和连接状态。 |
| MySQL 2.40.0 | [标签批次预算](../lib/bindings/mysql/examples/label_payload.xl) | 用 utf8mb4 的最大宽度估算 4096 字节能存下 32 条标签，十六进制显示以零开头的标记。无需服务端。 |

上表选取了常用入口。完整的离线运行清单见[范例索引](extlib-example-index.md)。较早版本的候选目录只运行其中存在的范例。

| 扩展库 | 离线范例数 | 批量运行覆盖 |
| --- | ---: | --- |
| FreeType | 30 | 字形来源、字体菜单、自动提示、字形、字体表、字距、轮廓、可变字体、SVG 和内存预算 |
| LevelDB | 32 | 合并库位标签、库存表回退、文件状态、批量写入、快照、迭代器、后台任务、独立表和缓存 |
| RocksDB | 43 | 释放备选月台、事务统计、批量建列族、事务、合并记录、日结检查点、备份恢复、日志、后台任务和压缩过滤 |
| YAML | 75 | 装车模板、配送路线、换班容量、分批打印、补印标签、解析进度、管道和终端展示、文件格式识别、对齐分区、流式选单、扫码去重、按路径读取标量、批量打包、片段输出、变长记录、定长缓冲区、生成、解析、合并、改名、比较、别名、标签指令、行号、标注和诊断 |
| PDFio | 21 | 生成、座位预订变化、调色板与索引映射、图片与透明度、字体、合并、回调和审阅 |
| Jieba | 20 | 调度词条、扫描标签、模型权重回滚、分隔符切换、分词、词典审核、索引、检索跟踪和高亮 |
| ImGui | 38 | 工位配色、月台历史、竖向滑块、标签裁剪、多选列表、手柄输入回放、纯 CPU 界面帧、控件、尺寸约束、数值和文本输入、本地剪贴板和商品目录 |
| RabbitMQ | 5 | 包裹路由、离线发布记录、帧组装和部署前配置检查 |
| MongoDB | 52 | 交接单、发货报文、称重预警、回环收货、扫描批号、管道收货、错误标签、事务策略、BSON 编解码、报价更新、分块写入、嵌套读写、向量、分批读取、文件续读、分段读写和连续 JSON 对象 |
| MySQL | 9 | 文本行解码、批次连接属性、客户端缓冲区和标签净载荷预算 |
| PostgreSQL | 3 | 构造结果、复核扫描标签和验证线程锁 |
| libusb | 2 | 内置字符串描述符、等时音频丢包统计 |
| GLAD | 1 | 查询渲染入口和编译宏 |
| Sciter | 2 | 货架状态灯、装箱进度位图，仅列入 Windows 离线清单 |
| 独立 WebView | 1 | 页面 JSON 参数和报价计算 |

## 在本机模拟连接续期

[RabbitMQ 2.19.0 续期范例](../lib/bindings/rabbitmq/examples/renew_worker.xl)使用独立的回环协议端和固定示例数据，无需 RabbitMQ 服务。确认续期后查询队列，预期输出 `Worker renewed, 3 jobs pending`。此范例需要 Python 和临时本机监听端口，单独执行。

[RabbitMQ 2.19.0 订单暂停与恢复](../lib/bindings/rabbitmq/examples/pause_orders.xl)用同一个回环程序在发布确认前后插入阻塞和恢复通知。预期先输出 Orders paused，再输出 Order 42 confirmed after recovery。

```powershell
python "$packages/rabbitmq/test/update_peer.py" worker $xl run "$packages/rabbitmq/examples/renew_worker.xl"
python "$packages/rabbitmq/test/update_peer.py" pressure $xl run "$packages/rabbitmq/examples/pause_orders.xl"
```

## 使用测试服务或图形桌面

以下程序需要独立准备的测试环境，批量运行命令对它们只做静态检查。连接参数请用当前进程的环境变量提供，避免把凭据写入范例、命令记录和报告。请使用测试实例，确认服务地址及权限后再执行。

| 库与版本 | 范例 | 前提和行为 |
| --- | --- | --- |
| MongoDB 2.76.0 | [包装台复核](../lib/bindings/mongodb/examples/packing_lane.xl) | 通过 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB` 指定测试库。只读查询 `packing_lane`，模拟连接被扫描游标占用，释放后重试成功。 |
| MongoDB 2.76.0 | [低库存清单](../lib/bindings/mongodb/examples/stock_audit.xl) | 配置 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB`。按 majority 读取 inventory 中 quantity 小于 5 的记录，显示总数和前十项。 |
| MySQL 2.40.0 | [订单审计](../lib/bindings/mysql/examples/audit_orders.xl) | 校验订单日志中的提交和停止事件，全部通过后输出续读位置。无需数据库。 |
| MySQL 2.40.0 | [入库检查](../lib/bindings/mysql/examples/intake_gate.xl) | 普通 SQL 禁用本地文件后，显式传入两条收货记录并核对总量。需要测试实例允许本地导入。 |
| MySQL 2.40.0 | [分批收货](../lib/bindings/mysql/examples/crate_feed.xl) | 分块写入会话临时表并核对 3 个货箱共 21 件。需要测试实例允许本地导入。 |
| MySQL 2.40.0 | [补货卡](../lib/bindings/mysql/examples/restock_card.xl) | 用 MariaDB 动态列更新 B17 的库存。客户端或服务器不支持时用整数参数计算，输出 `Restocked B17 to 21`。 |
| MySQL 2.40.0 | [整批到货](../lib/bindings/mysql/examples/bulk_stock.xl) | 配置 `XLANG_MYSQL_HOST`、`XLANG_MYSQL_PORT`、`XLANG_MYSQL_USER`、`XLANG_MYSQL_PASSWORD`，可选 `XLANG_MYSQL_SOCKET`。需在 mysql 库建 InnoDB 临时表的权限。写入前探测批量能力，失败时不重复导入。 |
| MySQL 2.40.0 | [传感器读数](../lib/bindings/mysql/examples/sensor_rows.xl) | 建临时表，按设备汇总最高读数和标签数量。MariaDB 使用固定行距的批量写入，MySQL 使用单行写入。 |
| MySQL 2.40.0 | [库存预览](../lib/bindings/mysql/examples/stock_preview.xl) | 模拟慢查询，只等一次 50 毫秒轮询。超过等待预算时关闭连接并显示缓存库存 42。 |
| MySQL 2.40.0 | [分批打印装运标签](../lib/bindings/mysql/examples/shipment_pages.xl) | 连接测试库。每页读取两行，三张标签分两页输出 2 sheets A17 B21 / C04。 |
| MySQL 2.40.0 | [检查会话可见性](../lib/bindings/mysql/examples/session_visibility.xl) | 连接测试库并检查当前连接 ID，成功时只输出 Current session visible。 |
| MySQL 2.40.0 | [装箱计划](../lib/bindings/mysql/examples/carton_plan.xl) | 连接测试库，流式读取固定查询，按每箱容量向上取整，输出 A17 x 3, B21 x 2。 |
| MySQL 2.40.0 | [报价比较](../lib/bindings/mysql/examples/compare_offers.xl) | 在测试连接上用参数限制最高报价，定位末行核对入选上限 16，再通过书签回到备选供应商 West。只查询内联数据。 |
| MySQL 2.40.0 | [运费报价](../lib/bindings/mysql/examples/freight_quote.xl) | 在测试连接上绑定目的地和包裹数，查询内联费率表，核对西区四件包裹运费为 19。 |
| MySQL 2.40.0 | [清空发货批次](../lib/bindings/mysql/examples/dispatch_session.xl) | 在单独的测试连接上设置配送区域，重置后确认会话变量已清空，不需要建表。 |
| MySQL 2.40.0 | [库存汇总](../lib/bindings/mysql/examples/warehouse_totals.xl) | 在两条连接上发送只读查询，反向取回结果。北仓 19 件，南仓 23 件，合计 42 件。 |
| MySQL 2.40.0 | [可发货数量](../lib/bindings/mysql/examples/async_warehouse.xl) | 分别异步读取库存和预留量，得到可发货数量 42。 |
| MySQL 2.40.0 | [送货单导入检查](../lib/bindings/mysql/examples/delivery_columns.xl) | 在会话临时表上异步核对商品编号、数量和装卸区的列名及顺序。 |
| MySQL 2.40.0 | [到货单 CSV](../lib/bindings/mysql/examples/inbound_csv.xl) | 连接允许本地导入的测试库，用内存中的三行 CSV 填充临时表，汇总 AV-10 和 AV-12 的数量，分别为 13 和 4。 |
| MySQL 2.40.0 | [批次标记](../lib/bindings/mysql/examples/batch_tags.xl) | 离线复用连接属性，输出 `Receiving B-14` 和 `Packing B-15`。 |
| MySQL 2.40.0 | [回读标签](../lib/bindings/mysql/examples/print_label.xl) | 连接测试库，对带单引号、反斜杠和中文的机架标签做会话转义，再读回并核对原文。 |
| MySQL 2.40.0 | [标签批量估算](../lib/bindings/mysql/examples/driver_profile.xl) | 离线读取客户端缓冲区和最大包限制，估算一次能否发送 64 张标签。 |
| MySQL 2.40.0 | [拣货单](../lib/bindings/mysql/examples/pick_ticket.xl) | 离线读取文本行中的库位和数量，检查空标签与缺失备注，输出 A17 24 units no note。 |
| MySQL 2.40.0 | [装箱单查询流量](../lib/bindings/mysql/examples/query_budget.xl) | 对比读取 8 KiB 全文和只取字节数的流量，检查汇总请求与回复是否合计在 1 KiB 内。 |
| MySQL 2.40.0 | [收银台交接](../lib/bindings/mysql/examples/counter_handoff.xl) | 同一连接重新登录后，小票号和临时表均已清空，下一单共 5 件。要验证不同账号，另设 `XLANG_MYSQL_NEXT_USER` 和 `XLANG_MYSQL_NEXT_PASSWORD`，两个账号都需要在测试库创建临时表的权限。 |
| MySQL 2.40.0 | [换班装箱](../lib/bindings/mysql/examples/shift_change.xl) | 在测试库显式重连，检查连接编号已变且上一班的会话变量已清空。每箱装 12 件，85 件共需 8 箱。 |
| PostgreSQL 2.20.0 | [整单预留](../lib/bindings/postgresql/examples/transactions.xl) | 设置 `XLANG_PG_CONNINFO`，需可创建临时表。第二单缺货时验证前一项的扣减也已撤销。 |
| PostgreSQL 2.20.0 | [收货汇总](../lib/bindings/postgresql/examples/receipts_csv.xl) | 设置 XLANG_PG_CONNINFO，需可创建临时表。用 COPY 导入分段 CSV 并导出汇总，核对两种商品共 11 件。 |
| PostgreSQL 2.20.0 | [订单发货](../lib/bindings/postgresql/examples/dispatch_notice.xl) | 设置 `XLANG_PG_CONNINFO`，用两个连接订阅、发送并接收订单提交后的通知，无需建表。 |
| PostgreSQL 2.20.0 | [到货批次](../lib/bindings/postgresql/examples/order_batch.xl) | 用 `XLANG_PG_CONNINFO` 连接允许建临时表的数据库。一次发送两次入库和一次汇总，检查批次提交后输出 Received A-17 x 23。 |
| PostgreSQL 2.20.0 | [限时查询可售库存](../lib/bindings/postgresql/examples/stock_deadline.xl) | 用 `XLANG_PG_CONNINFO` 连接允许建临时表的数据库。等待上限 5 秒，正常输出 Available A-17 x 22。取消时保留服务端查询状态。 |
| PostgreSQL 2.20.0 | [按范围读运单附件](../lib/bindings/postgresql/examples/label_attachment.xl) | 设置 XLANG_PG_CONNINFO 连接允许创建大对象的测试库。分块写入标签、跳过头部读回货号 A-17，退出时回滚。 |
| PostgreSQL 2.20.0 | [库位盘点](../lib/bindings/postgresql/examples/bin_totals.xl) | 设置 XLANG_PG_CONNINFO 连接测试库。以 VALUES 提供样本，准备一次查询，逐行汇总两个库位，输出 A17 11 B21 4。 |
| RabbitMQ 2.20.1 | [队列健康检查](../lib/bindings/rabbitmq/examples/queue_health.xl) | 连接回环地址，配置 `XLANG_RABBIT_PORT`、`XLANG_RABBIT_USER` 和 `XLANG_RABBIT_PASSWORD`。指定 `XLANG_RABBIT_HEALTH_QUEUE` 时只在单独通道被动查询。留空时创建并删除临时队列。 |
| RabbitMQ 2.20.1 | [连接交接](../lib/bindings/rabbitmq/examples/check_broker.xl) | 设置 XLANG_RABBIT_PORT。将本机的 TCP 连接交给 AMQP 读取器，核对频道 0 收到 connection.start。 |
| RabbitMQ 2.20.1 | [批量派单](../lib/bindings/rabbitmq/examples/dispatch_batch.xl) | 在测试服务上发送 3 条订单。查看每批的确认结果，单独核对其中 1 条无法路由的退回消息。 |
| ImGui 2.43.0 | [调色板](../lib/bindings/imgui/examples/palette.xl) | 需要 GLFW 和 OpenGL 3.3。默认核对三种布局和背景像素，设置 `XLANG_IMGUI_DEMO=1` 后可拖动右下角改变列数，单击颜色切换背景。 |
| ImGui 2.43.0 | [分区发货](../lib/bindings/imgui/examples/dispatch.xl) | 需要 GLFW 和 OpenGL 3.3。默认验证三个画面的数量限制和背景像素。设置 `XLANG_IMGUI_DEMO=1` 可手动选择分区。 |
| ImGui 2.43.0 | [拣货班次](../lib/bindings/imgui/examples/dispatch_board.xl) | 需要 GLFW 和 OpenGL 3.3。设置 XLANG_IMGUI_DEMO=1 后将包裹拖至目标班次，悬停时预览，松开后确认分配。默认检查隐藏窗口的渲染。 |
| ImGui 2.43.0 | [排队热力图](../lib/bindings/imgui/examples/route_heatmap.xl) | 需要 GLFW 和 OpenGL 3.3。逐帧更新 12 个分拣口的等待量，红色代表至少十件。设置 `XLANG_IMGUI_DEMO=1` 后点击图像切换班次。 |
| GLAD 2.19.0 | [纹理预算](../lib/bindings/glad/examples/texture_budget.xl) | 需要可创建 OpenGL 上下文的桌面。在隐藏窗口中比较两种纹理，设 `XLANG_GLAD_REPORT=1` 输出驱动选择的存储字节数。 |
| GLAD 2.19.0 | [货架占用图](../lib/bindings/glad/examples/shelf_map.xl) | 在工作线程生成图像，在创建窗口的线程上传纹理。需要支持 OpenGL 的桌面，核对 256 格中有 136 格已占用。 |
| Sciter 2.45.1 | [订单图标集](../lib/bindings/sciter/examples/icon_catalog.xl) | 设置 `XLANG_SCITER_ENGINES` 为包内 `sciter/resources` 的绝对路径。可用 `XLANG_SCITER_ICONS` 指定新的 PNG 输出文件。 |
| Sciter 2.45.1 | [库存页面](../lib/bindings/sciter/examples/stock_bundle.xl) | 将 `XLANG_SCITER_WINDOW_FIXTURES` 指向包内 `test/fixtures`，设置引擎目录，读取归档，关闭后再显示页面。 |
| Sciter 2.45.1 | [配送表单](../lib/bindings/sciter/examples/dispatch_form.xl) | 恢复草稿并读取控件当前值，输出 Dispatch route NW-08。 |
| Sciter 2.45.1 | [配送队列](../lib/bindings/sciter/examples/shipping_queue.xl) | 按优先级排列配送方式，保留表头和合计，输出 Priority queue Air Rail Road。 |
| Sciter 2.45.1 | [库存选择](../lib/bindings/sciter/examples/stock_selection.xl) | 在值列表中保存选中的行，恢复元素并显示商品编号 P-42。 |
| Sciter 2.45.1 | [零件资料](../lib/bindings/sciter/examples/parts_link.xl) | 按目录页地址解析零件文档链接，校验中文路径、版本参数和安装章节锚点，输出 app://warehouse/files/P-42.pdf，无需联网。 |
| Sciter 2.45.1 | [库位提示](../lib/bindings/sciter/examples/bin_hint.xl) | 将 `XLANG_SCITER_ENGINES` 指向包内 `resources` 目录。在商品行右侧显示提示后自动关闭，输出 P-42 Bin B-07。 |
| Sciter 2.45.1 | [库存告警](../lib/bindings/sciter/examples/stock_warning.xl) | 将 XLANG_SCITER_ENGINES 指向包内 resources 目录。读取标准引擎隐藏窗口的告警，输出 Stock warning B17 3。 |
| Sciter 2.45.1 | [复核清单](../lib/bindings/sciter/examples/checklist.xl) | 将 XLANG_SCITER_ENGINES 指向包内 resources 目录。重复扫描 B21 不会取消勾选，输出 Checklist A17 B21 checked once。 |
| Sciter 2.45.1 | [扫码计数](../lib/bindings/sciter/examples/scan_counter.xl) | 将 XLANG_SCITER_ENGINES 指向包内 resources 目录。隐藏窗口累计三次扫码，在下一帧更新一次，输出 A17 scanned 7 in one update。 |
| Sciter 2.45.1 | [库位标签](../lib/bindings/sciter/examples/stock_labels.xl) | 将 XLANG_SCITER_ENGINES 指向包内 resources 目录。为两个打包台追加同一份主样式表，核对低库存标记，输出 A17 refill B21 ready。 |
| Sciter 2.45.1 | [月台容量](../lib/bindings/sciter/examples/dock_limits.xl) | 使用标准引擎，两个窗口共享整数数组，更新容量后东区剩 3 个空位，西区剩 5 个。撤销后核对旧页面不再返回容量值。 |
| Sciter 2.45.1 | [标签分流](../lib/bindings/sciter/examples/label_route.xl) | 在标准引擎中挂接并移除打印机标记。A17 先选择打印，移除后转为人工处理。无需连接打印机。 |
| Sciter 2.45.1 | [电子秤显示](../lib/bindings/sciter/examples/scale_display.xl) | 设置 XLANG_SCITER_ENGINES 为包内 resources 目录。在 Windows 中挂接真实的子窗口显示重量，解除关联后销毁。Linux 路径使用网页文字。示例读数固定为 12.50 kg，无需连接电子秤。 |
| 独立 WebView 2.17.0 | [退货核对](../lib/bindings/webview/examples/return_count.xl) | 使用系统浏览器后端。保留已有的发货量查询，遇到重名时使用备用绑定，输出 `B17 returns 3 of 32`。 |
| 独立 WebView 2.17.0 | [库存结算](../lib/bindings/webview/examples/stock_balance.xl) | 需要系统浏览器后端。两个工作线程分别回复入库和出库数量，页面核对后自动关闭，输出 `N12 closing stock 45`。 |
| 独立 WebView 2.17.0 | [交接班](../lib/bindings/webview/examples/shift_handover.xl) | 需要配套浏览器后端。在同一页面重新绑定处理函数，完成后自动退出并报告第 17 批共 84 件。 |
| 独立 WebView 2.17.0 | [拣货单](../lib/bindings/webview/examples/pick_list.xl) | 使用系统浏览器后端，核对两条逆序回复。笔已预留 3 支，笔记本缺 2 本。 |
| 独立 WebView 2.17.0 | [出库复核单](../lib/bindings/webview/examples/dispatch_manual.xl) | 将 `XLANG_WEBVIEW_MANUAL` 指向同目录 `dispatch_manual.html` 的绝对路径，页面报告 4 号工位和三项复核内容。 |
| 独立 WebView 2.17.0 | [装箱预览](../lib/bindings/webview/examples/packing_preview.xl) | 页面提交 17 件货物，工作线程计算箱数。消息循环退出后在创建线程回收窗口。 |
| 独立 WebView 2.17.0 | [展开包裹标签](../lib/bindings/webview/examples/expand_label.xl) | 在系统浏览器后端显示包裹编号，页面调用 xlang 加宽窗口，确认配送详情出现后自动退出。 |
| 独立 WebView 2.17.0 | [装箱复核](../lib/bindings/webview/examples/batch_signoff.xl) | 首次扫码 22 件，补扫 2 件后页面显示复核结果，通知主线程结束循环并关窗。 |

## 在 Linux 来宾查询虚拟磁盘

[只读存储查询](../lib/bindings/libusb/examples/storage_inquiry.xl)可以在 Windows 用 [模拟后端](../tools/check_libusb_descriptor_fixture.py) 和参数 `--cli $xl --package-root $packages` 运行。工具会在临时副本中编译模拟后端，验证一次成功查询和 13 种错误路径。需要 GCC。使用包内原厂库时，请在隔离的 Linux 来宾内用 [QEMU 验收工具](../tools/check_libusb_qemu.py) 的 `--storage` 模式运行。程序校验专用虚拟磁盘的标识和序列号，接收 36 字节的 INQUIRY 回复并检查状态。普通启动只提示所需环境后退出。

## 继续试用

以下范例使用上表对应服务和图形环境。运行前请先确认隔离的测试实例与输出路径。

- [MongoDB 领取任务](../lib/bindings/mongodb/examples/claim_job.xl) 使用查找并更新操作，检查任务领取后的文档。
- [MongoDB 库存调拨](../lib/bindings/mongodb/examples/restock.xl) 在可写测试副本集上使用新的 XLANG_MONGODB_TEST_COLLECTION，从仓库调三件商品到货架。提交后剩余五件，最后删除本次创建的集合。
- [MongoDB 发货标签](../lib/bindings/mongodb/examples/shipping_labels.xl) 额外设置 `XLANG_MONGODB_TEST_COLLECTION` 为新桶名前缀，按 `SHIP-2048` 读回 12 字节的标签。
- [MongoDB 出库归档](../lib/bindings/mongodb/examples/dispatch_archive.xl) 用随机桶名逐行上传 CSV，下载时核对 120 行、1,440 字节。两个 GridFS 范例都会清理本次创建的文件和分块集合。
- [MongoDB 盘点补货](../lib/bindings/mongodb/examples/reconcile_stock.xl) 额外设置 `XLANG_MONGODB_TEST_COLLECTION` 为未使用的集合名。执行一次无序批量写入，输出 `1 updated, 1 added`，最后删除临时集合。
- [MongoDB 清退旧标签](../lib/bindings/mongodb/examples/retire_labels.xl) 同样需要全新集合名。批量标记和移除两条过期记录，保留有效记录。
- [MongoDB 角色统计](../lib/bindings/mongodb/examples/role_audit.xl) 需要查询用户的权限。只统计用户总数和直接拥有当前库 `read` 角色的人数，输出不包含用户名。
- [MySQL 异步入库](../lib/bindings/mysql/examples/async_arrivals.xl) 在事务中登记到货，核对库位 A 为 16 件、B 为 4 件。
- [MySQL 导入检查](../lib/bindings/mysql/examples/check_import.xl) 在临时发货表上核对列约束和数量类型，关闭连接后读取计量单位默认值 box。
- [PostgreSQL 分块读取](../lib/bindings/postgresql/examples/replenishment.xl) 分批处理补货数据，三种货品共需补 19 件。
- [Sciter 补货量](../lib/bindings/sciter/examples/reorder.xl) 在窗口和脚本间传递数据，按 50 件目标和 17 件余量计算补货量。
- [Sciter 订单报价](../lib/bindings/sciter/examples/order_quote.xl) 调用页面函数，4 件商品加上运费合计 1340 美分。
- [Sciter 库存卡](../lib/bindings/sciter/examples/stock_card.xl) 为页面元素提供本地库存记录，窗口关闭后计算可用量 33 件。标准引擎等待数据时可能短暂显示窗口。
- [Sciter 配送报价](../lib/bindings/sciter/examples/delivery_quote.xl) 通过本地资源回调处理两个同名包裹字段，返回加急运费 16。需要图形桌面，无需外部网络。
