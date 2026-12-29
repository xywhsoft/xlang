# xlang 标杆应用

每项以一个用户能独立完成的工作流程验收。进入下一项前，核对工程入口、示例数据、核心流程、失败处理、使用说明和本地测试结果。已有项目优先核实和复用，测试使用独立数据。

| 顺序 | 项目 | 需要实际完成的操作 | 状态 |
| --- | --- | --- | --- |
| 01 | [表镜 · 桌面数据库管理工具](dbdesk/README.md) | 用 XUI 打开 SQLite，浏览表格，编辑并核对事务，导入和导出 CSV | Windows x64 已验收 |
| 02 | [沿岸 · 完整博客及管理后台](journal/README.md) | 在 [xadmin 教学工程](../network/blog.xl) 的基础上，用 xs、模板和对象映射完成多用户内容的撰写、审核、发布、检索和管理 | Windows x64 已验收 |
| 03 | [墨页 · AI 桌面助手](assistant/README.md) | 在 XUI 中进行可取消的流式对话，检索本地资料，确认并调用 MCP 工具 | Windows x64 已验收，模型使用回环夹具 |
| 04 | [签收簿 · 自动化办公工具](office/README.md) | 在可复查的批处理流程中读取 Excel、PDF 与扫描件，通过 OCR 提取信息，在本机浏览器表单中校验并导出报告 | Windows x64 已验收 |
| 05 | [月笺 · 跨平台记账软件](ledger/README.md) | 在桌面和 Android 上记账、分类、查阅图表，使用 SQLite 离线保存并验证跨设备同步与冲突处理 | Windows 已验收，Android 包已验证，待设备实测 |
| 06 | [脉冲台 · 数字电路模拟器](circuit/README.md) | 在 XGE 与 XUI 中放置和连接原版器件，观察时钟波形并跨进程恢复存档 | Windows x64 已验收，构建依赖本地 demo2 源码 |
| 07 | [潮灯邮路 · 可扩展的原创游戏](tidepost/README.md) | 通过 XGE 逐岛投递并返港，装载资源、脚本和示例模组，验证启停和存档兼容性 | Windows x64 已验收，脚本模组需要本机 SDK |
| 08 | [工尺 · xlang 开发工具](xlens/README.md) | 创建和管理工程，接入编译器 API 与 LSP，定位诊断、运行程序并启用示例插件 | Windows x64 已验收 |
| 09 | [同页 · 实时协作看板](board/README.md) | 用两个窗口同步分配、推进和完成卡片，验证旧版本冲突与持久化 | Windows x64 与 Chrome 已验收 |
| 10 | [拾影 · 本地图像整理](photodesk/README.md) | 离线对照副本和近似图，勾选后导出原图，保留源目录 | Windows x64 与 Chrome 已验收 |
| 11 | [纸舟 · 离线文档发布](press/README.md) | 检查 Markdown 章节和链接，发布单文件手册，全文搜索、翻页和打印 | Windows x64 与 Chrome 已验收 |
| 12 | [留席 · 阅览室预约服务](seat/README.md) | 用两个窗口预约同一座位，核对冲突、重复提交、取消与持久化 | Windows x64 与 Chrome 已验收 |
| 13 | [接力 · TCP 任务队列](dispatch/README.md) | 多客户端长连接派发任务，断线重投、确认并重启读取回执 | Windows x64 独立程序已验收 |
| 14 | [雨尺 · UDP 多站雨量采集](weatherhub/README.md) | 多发送端采集、去重、识别缺测、滚动统计和重启恢复 | Windows x64 独立程序已验收 |
| 15 | [候铃 · 实时叫号大厅](callboard/README.md) | 取号、叫号、多个大厅显示屏同步，补发遗漏事件 | Windows x64 与 Chrome 已验收 |
| 16 | [泊箱 · 文件中转](parcel/README.md) | 分段上传、暂停后恢复、核对完整内容并按字节区间下载 | Windows x64 与 Chrome 已验收 |
| 17 | [温棚 · MQTT 环境传感器](greenhouse/README.md) | 发布温湿度、通配符订阅、晚到客户端读取和清除保留值 | Windows x64 独立程序已验收 |
| 18 | [仓格 · 双端库存调拨](stockroom/README.md) | 两个终端盘点、扣减和调拨库存，验证分包、流水线与重启恢复 | Windows x64 独立程序已验收 |
| 19 | [冲线 · 现场计时与排名](finishline/README.md) | 两个计时器上报成绩，两块屏幕分别暂停、追赶和核对并列名次 | Windows x64 与 Chrome 已验收 |
| 20 | [回邮 · 物流 Webhook 投递](outbox/README.md) | 保存待投通知、重发丢失回执的事件、隔离冲突并核对收件记录 | Windows x64 独立程序已验收 |
| 21 | [邮灯 · 本机 SMTP 收件箱](maildrop/README.md) | 接受多收件人邮件，处理截断、行首句点和重复通知 | Windows x64 独立程序已验收 |
| 22 | [借物台 · 器材借还](toolcrib/README.md) | 通过 JSON-RPC 批量查询，处理竞争借用、归还和原单重试 | Windows x64 独立程序已验收 |
| 23 | [夜巡 · 日志看板](nightlog/README.md) | 用 UDP 汇集日志，在 HTTP 页面筛选、暂停和追看最近事件 | Windows x64 与 Chrome 已验收 |

## 第六期 · 借用登记、邮件通知与运行日志

想马上跑通三个服务，可先执行[借用联调](LENDING.md)的单条命令。想自己写一个客户端，可先从[网络服务学习路线](NETWORK.md)选择协议，跟读各服务的请求、落盘和回执，再回到联调实验。

| 先做什么 | 运行时观察 | 改动一个条件 |
| --- | --- | --- |
| [借物台](toolcrib/README.md)借出相机 | 核对 ref、器材与借用人 | 用另一个单号同时借相机，检查哪笔入账 |
| [邮灯](maildrop/README.md)投递通知 | 比较首次与重复保存的 250 应答 | 改变正文，沿用原通知号，检查是否拒收 |
| [夜巡](nightlog/README.md)筛选日志 | 区分日志序号和本次启动的丢弃数 | 暂停刷新再发一条，恢复后核对先后顺序 |

### 现有二十项的动手实验

| 应用 | 本期可以尝试的操作 |
| --- | --- |
| [表镜](dbdesk/README.md) | 输入 `#1[9..110]` 核对整数区间端点、分页和导出 |
| [沿岸](journal/README.md) | 修改相关文章但暂不发布，检查文末推荐仍显示公开标题 |
| [墨页](assistant/README.md) | 从检索摘录的起止行号返回原文核对 |
| [签收簿](office/README.md) | 下载已登记回执表，把待复核行留给下批处理 |
| [月笺](ledger/README.md) | 在横屏和竖屏核对同额支出的分类顺序 |
| [脉冲台](circuit/README.md) | 在测量视图比较交替电平与含未知样本的短脉冲数 |
| [潮灯邮路](tidepost/README.md) | 改道后重新查看完成投递的最短返港步数与余油 |
| [工尺](xlens/README.md) | 用 budget 为每份源码设定非空行上限 |
| [同页](board/README.md) | 筛选负责人，观察另一个窗口转交卡片后的实时变化 |
| [拾影](photodesk/README.md) | 勾选完全相同和近似的图片，核对两种情况下的可节省字节数 |
| [纸舟](press/README.md) | 标记已读，在书签与未读条件下翻页，刷新后恢复 |
| [留席](seat/README.md) | 改签同一座位的另一时段，冲突后核对原预约 |
| [接力](dispatch/README.md) | 用 stats 查看等待、租用、完成数与最近到期时间 |
| [雨尺](weatherhub/README.md) | 用 trend 比较最近六次有效读数的前后两组雨量 |
| [候铃](callboard/README.md) | 跟踪号码，重载后核对排队位置与最近五次叫号 |
| [泊箱](parcel/README.md) | 完成续传后回读副本，比较长度与摘要 |
| [温棚](greenhouse/README.md) | 清除一个保留主题，用 report 区分缺报与数值零 |
| [仓格](stockroom/README.md) | 用 MSETNX 批量开仓，模拟一处已有库存的冲突 |
| [冲线](finishline/README.md) | 跟踪同一号码的三轮成绩和领先差距 |
| [回邮](outbox/README.md) | 给 flush 指定单号，确认其余通知的投递次数没有变化 |

### 第六期验收结果

[第六期验收记录](../../dev/release-materials/provenance/showcase-vi-20261230.json)由 12 份互不重叠的本机记录汇总。Windows x64 上 23 个工程共 116 步通过，其中 16 个网络服务 33 步，表镜、墨页和签收簿共 4 步，月笺、脉冲台和潮灯邮路共 8 步，工尺 71 步。工尺逐一读取 23 个工程的清单，核对登记文件并统计各文件行数。

另行运行了[借用通知](check_lending.py)与[队列交接](check_handover.py)两组跨服务实验、三个新客户端和联调程序的 xl run 命令，并复测[汇总工具](check_summary.py)在缺项、重复和源码统计过期时的行为。这些检查不重复计入 116 步。

网络服务只做本机回环验证。墨页使用本机模型夹具和实际 MCP 工具，签收簿只提交本地样单，脉冲台核对了 14 份本机 demo2 文件。月笺重新构建了 Android ARM64 调试包并检查签名、对齐和入口，尚未进行设备实测。

## 第五期 · 多客户端与服务间协作

先从[网络服务学习路线](NETWORK.md)选择要练习的协议。三个新增项目都能独立运行。再做一次[接力与回邮联调](HANDOVER.md)，把队列中待交付的通知送到 HTTP 接收端，比较中断前后的任务号、领取票号与收件记录。

| 想动手解决的问题 | 建议从这里开始 | 观察结果 |
| --- | --- | --- |
| 两个终端同时扣减，库存够谁取 | [仓格](stockroom/README.md) · TCP 8111 | 库存 10 件，两端各取 7 件，只有一个成功。两个货架之间的调拨一次落盘 |
| 计时帧丢包重发，排行榜会不会算两次 | [冲线](finishline/README.md) · UDP 与 HTTP 8112 | 同一选手同一轮只记一次，乱序到达仍按个人最好成绩排名 |
| 接收方保存后，回执在路上丢失 | [回邮](outbox/README.md) · HTTP 8113 | 同一事件可以重投，收件记录保持一条。编号冲突的消息需要人工处理 |

### 现有十七项的动手实验

| 工程 | 试一试 |
| --- | --- |
| [表镜](dbdesk/README.md) | 对比 #2=货物-1 和 #2:货物-1，核对导出结果 |
| [沿岸](journal/README.md) | 搜索关键词，按作者查看分类数量。修改草稿后公开统计保持不变 |
| [墨页](assistant/README.md) | 用 @.md 「交接时间」检索来源和连续短语 |
| [签收簿](office/README.md) | 对照每组复核原因的申报件数与数量无效行 |
| [月笺](ledger/README.md) | 在预算页比较已支出金额与截至当天的均摊刻度 |
| [脉冲台](circuit/README.md) | 切换测量视图，观察连续 X、Z 形成的最长不确定区间 |
| [潮灯邮路](tidepost/README.md) | 回放中按空格跳到下一次投递，退出后核对进度 |
| [工尺](xlens/README.md) | 用 compare 比较两个工程，分别查看增加、删除及内容变化的文件 |
| [同页](board/README.md) | 一个窗口转交进行中的卡片，另一个窗口验证负责人和版本变化 |
| [拾影](photodesk/README.md) | 在只看已选时取消勾选，再撤销找回隐藏的图片 |
| [纸舟](press/README.md) | 在书签与检索词的交集里顺序翻页 |
| [留席](seat/README.md) | 比较上午空位和上下午均空闲的座位，换座后重新核对 |
| [接力](dispatch/README.md) | 撤销待领任务，对比租用中和已完成任务的拒绝响应 |
| [雨尺](weatherhub/README.md) | 一次 UDP 请求列出窗口累计达标站和存在历史缺测的站 |
| [候铃](callboard/README.md) | 跟踪号码，核对等待、正在呼叫和已经叫过三种状态 |
| [泊箱](parcel/README.md) | 携带 If-Range 下载，比较强标签命中和旧标签失效的结果 |
| [温棚](greenhouse/README.md) | 取消一条通配订阅，观察另一条重叠订阅继续接收消息 |

### 第五期验收结果

Windows x64 上 20 个工程共 101 步通过。网络专项 13 项 27 步、表镜和墨页 2 项 3 步、签收簿 1 步、图形与打包 3 项 8 步、工尺 62 步。[第五期验收记录](../../dev/release-materials/provenance/showcase-v-20261230.json)汇总五份互不重叠的结果，保留各工程输入摘要、步骤耗时和 SDK 摘要。工尺的 62 步包含对 20 项工程逐一执行 info、inventory、stats。

此外单独运行了[跨服务实验](check_handover.py)，验证接收成功后丢掉回执、同号不同内容和两端重启。仓格、冲线、回邮以及联调工作者还按教程执行了 xl run 客户端命令。汇总工具的 12 项反向检查通过，重复写入已有报告时原件未被覆盖。这些补充检查都不重复计入 101 步。

网络实验使用真实本机回环连接，未验证公网部署或压力负载。月笺重新构建并核验 Android ARM64 调试包，尚未在设备上运行。墨页的流式模型使用本机夹具，MCP 工具是独立子进程。脉冲台依赖本机 demo2 的 11 份源码及头文件与 3 份模块清单。

## 第四期 · 实时消息与传输恢复

本期新增三个独立服务，也为已有十四个应用各增加一项可操作的功能。每个目录的 README 都包含运行命令和测试方法。[网络服务学习路线](NETWORK.md)列出各本机服务的协议、端口、处理函数和失败实验。

| 想做的实验 | 从这里开始 | 客户端应该观察到什么 |
| --- | --- | --- |
| 大厅屏幕断线几分钟后追上进度 | [候铃](callboard/README.md) · HTTP 8101 | 两个浏览器实时显示相同号码，带上次事件编号重连可补发 |
| 分两次传完同一文件 | [泊箱](parcel/README.md) · HTTP 8102 | 暂停后刷新可续传，重复分段不增长，单个下载区间返回 206 |
| 传感器先离线，再打开显示屏 | [温棚](greenhouse/README.md) · MQTT 8103 | 新订阅先读到已保留的值，其他分区和测量项可用通配符筛选 |

| 已有项目 | 本期可以直接试的操作 |
| --- | --- |
| [表镜](dbdesk/README.md) | 输入 `#2:货物-1` 按列筛选，翻页并导出 CSV 或 JSON Lines |
| [沿岸](journal/README.md) | 点击作者，在该作者已发布的文章中搜索、翻页或订阅 |
| [墨页](assistant/README.md) | 用 `@.md 交接` 将本次检索限定在 Markdown 资料中 |
| [签收簿](office/README.md) | 分别核对已登记件数、待复核申报件数和无有效数量的行数 |
| [月笺](ledger/README.md) | 在横屏和竖屏图表中查看分类支出占比 |
| [脉冲台](circuit/README.md) | 查看确定样本中高电平占比，排除 X 和 Z |
| [潮灯邮路](tidepost/README.md) | 回放时跳到起点或末步，退出后恢复本局 |
| [工尺](xlens/README.md) | 用 `stats` 核对混合工程中的源文件、总行数及非空行数 |
| [同页](board/README.md) | 在一个窗口退回待办，另一个窗口接手，旧版本不能覆盖新状态 |
| [拾影](photodesk/README.md) | 只反选当前筛选结果，保留其他已选照片 |
| [纸舟](press/README.md) | 收藏多个章节并只在书签内搜索，刷新后继续阅读 |
| [留席](seat/README.md) | 改换同一时段的空座，目标被占时保留原预约 |
| [接力](dispatch/README.md) | 工作者在原 TCP 连接续租，过期后旧票号失效 |
| [雨尺](weatherhub/README.md) | 查看最近一到六份有效读数、合计和峰值 |

### 第四期验收结果

Windows x64 分三组验收，17 个工程的 86 步全部通过。其中网络服务 10 项 21 步，桌面与开发工具 4 项 57 步，图形与打包 3 项 8 步。[第四期验收记录](../../dev/release-materials/provenance/showcase-iv-20261229.json)列出各步耗时、源码与工具摘要。第一次分组验收在编译潮灯邮路时中断，汇总只采用重新跑完的图形组记录。

网络服务使用真实本机回环连接。候铃验证了两个订阅端的实时更新、断线补发和重启，泊箱验证了浏览器刷新续传、重复分段和区间下载，温棚用独立 MQTT 客户端及 xlang 客户端交叉验证发布、读取与清除。没有做公网部署或压力测试。

墨页用本机流式模型夹具和实际 MCP 子进程。月笺重新构建了 Android ARM64 调试包，核验了签名、16 KiB 对齐、原生入口与字体，仍待设备实测。脉冲台核对了本机 demo2 的 11 份源码及头文件、3 份模块清单。

## 第三期 · 网络服务

第三期提供了七个本机服务。从标准库开始可选雨尺与接力，从 xs 与 xweb 开始可选留席与沿岸。所有监听地址都限于本机。

| 已有项目 | 本期改进 |
| --- | --- |
| 表镜 | 分批导出筛选后的 JSON Lines，保留列序与前导零 |
| 沿岸 | 按编号读取公开文章 JSON，区分未发布、改稿和下架 |
| 墨页 | 取回上次提问及所附摘录，保护草稿，等待手动重发 |
| 签收簿 | 按复核原因汇总，点击原始行号定位明细 |
| 月笺 | 按剩余天数计算每天可用金额，包含闰日和跨年边界 |
| 脉冲台 | 显示每个探针最长的连续高低电平样本数 |
| 潮灯邮路 | 连续撤销与重做，改道后清空旧航步 |
| 工尺 | inventory 核对遗漏、重复登记及缺失源码 |
| 同页 | 以一条 WebSocket 消息领取待办，核对版本并广播 |
| 拾影 | 本机 HTTP 选片预览，限定只读页面和编号缩略图 |
| 纸舟 | HTTP 手册预览、HEAD 与 ETag 条件请求 |

### 第三期验收结果

Windows x64 共验证 14 个工程、57 个步骤。[第三期验收记录](../../dev/release-materials/provenance/showcase-iii-20261229.json)按工程列出通过步骤和耗时，并保留整轮失败项与后续复验记录。单独执行 `--network` 时，7 个应用的 15 步全部通过。它们也在整轮验收中通过，计入 57 步。

整轮有 12 个工程直接通过，共 55 步。签收簿遇到 Chrome 输入超时，九条样单全部留待复核。将每项输入和点击的等待上限延长到 30 秒后，正常场景登记两行、复核七行，浏览器不可用时九行均保留。潮灯邮路完成回放后，PowerShell 找不到 Get-FileHash。改用 .NET 直接校验 RGBA 数据后，重新构建并通过九帧检查。另用测试数据确认能拒绝重复、错误颜色和截断的画面。

汇总时重新核对 14 项输入、统一验收脚本、SDK 中的 xl.exe、xlc.dll、xlangs.exe 和脉冲台的 14 份 demo2 依赖。网络服务使用真实本机回环连接，未做公网部署或压力测试。墨页使用本机流式模型夹具与实际 MCP 子进程。月笺已核验 Android 调试包的签名、16 KiB 对齐、原生入口和字体，仍待设备实测。

## 第二期验收

第二期为原有八项增加功能，新增三个独立工程。想练习网络服务，可以先从[同页](board/README.md)的 WebSocket 消息和断线恢复入手，再看[沿岸](journal/README.md)的多角色审核与 HTTP 订阅。想直接处理本地文件，可以先运行拾影或纸舟的 demo 命令。

| 工程 | 本期工作 | 进度 |
| --- | --- | --- |
| 表镜 | 跨页筛选与导出 | 已通过 111 行匹配与界面回归 |
| 沿岸 | 公开内容订阅 | 已通过四会话与 Chrome 复测 |
| 墨页 | 多来源资料检索 | 已通过列表排序、选择引用与工具复测 |
| 签收簿 | 复核清单 | 已通过 Excel 回读、OCR 与浏览器复测 |
| 月笺 | 月度预算 | 已通过 Windows 数据、竖屏触点与 Android 打包复验 |
| 脉冲台 | 波形分析 | 已通过 32 次采样、确定边沿及五帧回归 |
| 潮灯邮路 | 航程回放 | 已通过存档保护、海流回放与九帧复测 |
| 工尺 | 多工程检查 | 已通过故障隔离与 JSON 报告回归 |
| 同页 | WebSocket 实时协作 | 已通过双窗口与数据回归 |
| 拾影 | 本地图像整理 | 已通过离线选片、原图复制和失败清理 |
| 纸舟 | 离线文档发布 | 已通过断链检查、单文件搬移、检索和打印 |

Windows x64 共验证 11 个工程、34 个步骤。[第二期验收记录](../../dev/release-materials/provenance/showcase-ii-20261229.json)保留各步骤名称、耗时、输入摘要和原始记录的文件名与摘要。统一执行时，10 个工程完成了 28 步，月笺在编译 Android 原生库时达到 600 秒时限，首次单独重试时临时目标文件仍被占用。月笺随后使用仓库打包脚本，把编译时限设为 1800 秒，单独重跑 6 步全部通过。重新打包约 747 秒。签名、16 KiB 对齐、原生入口及随包字体均已检查。

汇总时逐项核对了当前源码、验收脚本、三份 SDK 可执行文件及 14 份 demo2 依赖。Android 仍需真机或模拟器复测。墨页使用本机模型测试服务和实际 MCP 工具，签收簿只在本机提交样单。验收不涉及线上账号或业务数据。

## 打开工程

每个目录里都有一个可单独打开的 .xlp 工程。清单登记了各项目的 xlang 和 C 文件，包括独立的测试入口、模组脚本和工尺插件。编译时从 main.xl 加载依赖。登记独立入口只为方便在 IDE 中查看源码。

从仓库根目录运行以下命令即可打开表镜的内存示例。随后可以在工尺中查看表镜的文件登记。构建工尺时使用一个新目录。

~~~powershell
if (($env:PATHEXT -split ";") -notcontains ".EXE") { $env:PATHEXT = ".EXE;" + $env:PATHEXT }
$xl = ".\release\win_x64\xl.exe"
& $xl run .\examples\showcase\dbdesk\dbdesk.xlp
$tools = New-Item -ItemType Directory (Join-Path ".\build\showcase" ("tools-" + [guid]::NewGuid().ToString("N")))
$lens = Join-Path $tools.FullName "xlens.exe"
& $xl build .\examples\showcase\xlens\xlens.xlp -o $lens | Out-Host
if ($LASTEXITCODE -ne 0) { throw "XLens build failed" }
& $lens info .\examples\showcase\dbdesk\dbdesk.xlp
~~~

沿岸、墨页和签收簿需要各自的依赖。月笺、脉冲台和潮灯邮路的构建脚本还会准备字体、器件或游戏素材。启动命令和数据位置见上表的项目链接。

## 第二期新应用快速上手

在仓库根目录运行同页，在两个窗口打开控制台打印的本机网址。新建一张卡片并在另一个窗口推进它。按 Ctrl+C 停止，工作文件保留在 $work 目录。拾影和纸舟可在另一个 PowerShell 窗口单独运行。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$work = Join-Path $env:TEMP ("board-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory $work | Out-Null
& $xl run .\examples\showcase\board\board.xlp -- --port=0 "--file=$work\board.json"
~~~

运行下面的命令可打开两个离线页面。拾影会在样图中区分副本与相似候选，纸舟可以用「退潮」检索观察日志。两项都只在新目录里写入演示文件。保留目录即可离线复看。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
foreach ($app in "photodesk","press") {
    $dest = Join-Path $env:TEMP ($app + "-" + [guid]::NewGuid().ToString("N"))
    & $xl run ".\examples\showcase\$app\$app.xlp" -- demo $dest
    if ($LASTEXITCODE -ne 0) { throw "无法生成 $app 示例" }
    Invoke-Item "$dest\index.html"
}
~~~

## 第一期验收

八个工程均已完成。Windows x64 统一回归的 24 个步骤全部通过，其中月笺复用刚生成的 ARM64 调试包。另从源码单独执行月笺全流程，包含重新打包的 6 个步骤也全部通过。两轮的工程输入、SDK 和 APK 摘要已复核，脉冲台的实际依赖与登记指纹一致。下一步是在空白 Android 测试设备上复测月笺的旋转、重启和双向同步。

表镜已完成 Windows x64 的数据回归及离屏界面检查。脚本和 Clang 静态程序均正常退出。TCC 动态版使用配套图形库通过，默认 TCC 静态链接的已知限制见[构建说明](dbdesk/README.md)。数据检查包括 203 行三页结果、错误 CSV 回滚、提交与重开、只读与关窗回滚。离屏检查调用真实控件和命令处理器，未自动点击系统窗口。

沿岸已完成 Windows x64 脚本与 Clang 独立程序验证。模型检查覆盖编辑冲突、重启与发布快照。四个客户端完成 HTTP 回环验证。Chrome 实测作者和访客使用 390 像素视口，管理员使用 1180 像素视口，覆盖发稿、审核、搜索、详情、审计与撤稿。运行说明见[博客工程](journal/README.md)。

墨页已在 Windows x64 完成脚本与 Clang 独立程序检查。回环模型服务验证首段增量、挂起取消、历史和工具回传。真实 MCP 计数器通过批准与拒绝检查。两种运行方式的窗口像素一致。未调用付费或真实推理服务，详见[助手说明](assistant/README.md)。

签收簿已在 Windows x64 上核对 Excel、PDF 与扫描件。9 条样单取得 2 条 Chrome 本机回执，7 条待复核。浏览器不可用时保留了 9 条核对结果。脚本版与 TCC 动态版报告一致，未访问外部业务系统。详见[运行记录](office/README.md)。

月笺已通过 Windows 脚本和 Clang 程序的数据与 XUI 触点测试，以及隔离剪贴板的双向同步。Android ARM64 调试 APK 已检查架构、入口、资源、签名和对齐。当前环境没有可用 Android 设备或模拟器，[设备复测仍待完成](ledger/README.md)。

脉冲台已通过 demo2 原版数字引擎回归、工作台双进程存档测试和五帧触点回放。TCC 与 Clang 输出像素完全一致，独立程序在中文路径完成缩放和关闭。没有修改原游戏或玩家数据。复现构建需匹配的 [demo2 依赖](circuit/README.md)。

潮灯邮路已验证原版五关和模组三关的最短航线、VFS 资源叠加、xlang 脚本、进度保护和切换续玩。九帧图形回放通过，正式窗口经方向键消息完成首关并保存最短航程。详见[游戏运行与扩展说明](tidepost/README.md)。

工尺已在 TCC 与 Clang 下完成工程创建、文件登记、独立程序运行、xlc.dll 快照诊断、语言服务器跨文件跳转与插件回归。语言服务与插件均启动实际子进程。详见[工尺使用说明](xlens/README.md)。

## 批量回归

在仓库根目录用完整 Windows x64 SDK 执行 [verify.py](verify.py)。可先选表镜和工尺，确认编译器、图形库、语言服务与工具目录可用。每次执行创建独立临时目录，并在退出前自动清理。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
$verify = ".\examples\showcase\verify.py"
& $py -I -B -X utf8 $verify --only dbdesk xlens
# 仅验证第三期三个新应用
& $py -I -B -X utf8 $verify --only seat dispatch weatherhub
# 仅验证第四期三个新应用
& $py -I -B -X utf8 $verify --only callboard parcel greenhouse
# 第五期新增的三个服务与独立联调练习
& $py -I -B -X utf8 $verify --only stockroom finishline outbox
& $py -I -B -X utf8 .\examples\showcase\check_handover.py
# 第六期新增的三个服务与借用通知联调
& $py -I -B -X utf8 $verify --only maildrop toolcrib nightlog --playwright playwright
& $py -I -B -X utf8 .\examples\showcase\check_lending.py
# 验证全部十六个本机网络服务
& $py -I -B -X utf8 $verify --network
~~~

全部工程还要准备以下本机依赖，脚本不会安装软件或下载模型。

- 留席和沿岸均需按[沿岸说明](journal/README.md)准备课程锁定的包。需要 Node.js、Playwright 模块和本机 Chrome 或 Edge。浏览器路径可通过 XCDP_BROWSER 指定，模块路径通过 --playwright 指定。
- 同页、拾影、纸舟、候铃、泊箱、冲线和夜巡的浏览器回归也需要 Node.js、Playwright 和 Chrome 或 Edge。使用预览成品时无需 Node.js。拾影需要 SDK 中的 stb_image、stb_image_resize2、stb_image_write 和 imagehash。纸舟需要 md4c。
- 温棚需要带有 MQTT 3.1.1 帧接口的 xmqtt 扩展。发布、订阅及重启测试在本机完成，不需要另装消息代理。
- 按[签收簿说明](office/README.md)设置 OFFICE_PYTHON，指向已安装 pypdf 的解释器。另需 SDK 中的 RapidOCR 模型与 xbot.web。
- 月笺使用 gcc.exe 编译隔离剪贴板测试，并使用 SDK 中的 Android 工具链。默认重新生成调试 APK。也可以传入 --apk 和已有 APK 的路径，检查指定包。
- 准备 [demo2 依赖](circuit/README.md)，用 CIRCUIT_DEMO2 指向它的目录。脚本读取 game 中的器件和引擎。游戏及模组测试仅运行随附脚本。
- 验收脚本通过 XL_SHOWCASE_WORK 让测试使用临时程序和资源副本。检查不覆盖 build/showcase 中的个人安装。账本、站点、工作台存档及游戏进度均使用隔离数据。需要保留调试 APK、示例工作簿或报告时，请按对应应用说明单独构建或运行 Demo。

~~~powershell
# 按各项目说明准备依赖后运行全部项目
& $py -I -B -X utf8 $verify
# 也可单独执行办公测试，或指定月笺调试包
& $py -I -B -X utf8 $verify --only office --python $env:OFFICE_PYTHON
$apk = Get-ChildItem .\build\showcase\ledger\Yuejian-*.apk | Sort-Object LastWriteTime -Descending | Select-Object -First 1
& $py -I -B -X utf8 $verify --only ledger --apk $apk.FullName
~~~

退出码 0 代表选中项目都通过。终端首尾会显示系统临时目录下的 `xlang-showcase-<随机编号>.json` 路径。文件记录每个步骤的退出码、预期标记、缺失标记、耗时与输入文件摘要。selected 列出本轮选中工程，runnerStable 表示验收脚本前后是否一致。脚本比较每项测试前后的源码摘要和整轮执行前后的 xl.exe、xlc.dll、xlangs.exe 摘要，发现变化会判定失败。sameDemo2Inputs 表示所用游戏依赖是否与验收清单一致。androidDeviceTested 固定为 false，设备复测另按[月笺步骤](ledger/README.md)进行。工尺会对每个工程执行 info、inventory 和 stats，脚本根据原始源码独立核对各文件行数。签收簿还会逐行比对复核工作簿、已登记回执工作簿和 JSON 报告，检查完毕即清理本轮样单。

## 核对分批验收结果

[汇总脚本](summarize.py)接受一份成功的全量记录，也能组合多份互不重叠的成功记录。运行时重新核对工程输入、验收脚本、三份 SDK 可执行文件和脉冲台依赖。网络专项可单独使用 `--network` 核对。汇总不会重跑测试，原始记录应来自自己的本机验收。

使用上文的 `$py` 和 `$verify`。准备好依赖后，以下命令会把每组的记录路径保存在变量中。如果 Playwright 没装在 Node.js 默认查找路径，替换 `$pw` 为模块绝对路径。

~~~powershell
$pw = "playwright"
$summary = ".\examples\showcase\summarize.py"

function Invoke-ShowcaseVerification([string[]]$Selection) {
    & $py -I -B -X utf8 $verify --playwright $pw @Selection | Tee-Object -Variable trace | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "本批验收失败，请核对终端输出" }
    return @($trace)[-1]
}

$network = Invoke-ShowcaseVerification -Selection @("--network")
& $py -I -B -X utf8 $summary --network $network

$desktop = Invoke-ShowcaseVerification -Selection @("--only","dbdesk","assistant","office","xlens")
$graphics = Invoke-ShowcaseVerification -Selection @("--only","ledger","circuit","tidepost")
$result = Join-Path $env:TEMP ("showcase-summary-" + [guid]::NewGuid().ToString("N") + ".json")
& $py -I -B -X utf8 $summary $network $desktop $graphics --output $result
~~~

用 `--output` 只会创建新文件。失败或中断时重跑对应分组，替换该组记录，避免重复计数。默认重建 APK 时完整验收为 23 项 116 步。用 `--apk` 指定已有包会少一个构建步骤，汇总中的 `android.rebuilt` 会标明差异。网络专项 16 项 33 步已包含在完整验收中。两组跨服务联调另行执行，不计入 116 步。

用 `& $py -I -B -X utf8 .\examples\showcase\check_summary.py $network` 执行[汇总工具回归](check_summary.py)。可传入多份互不重叠的网络记录。传入 `--full $network $desktop $graphics` 还能检查全量步骤和工尺统计。工具使用临时副本模拟缺项、重复、失败和输入变化等情况，最后核实原件未变。
