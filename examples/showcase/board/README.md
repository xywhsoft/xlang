# 同页 · 实时协作看板

同页把待安排、进行中、已完成三栏放在一个页面上，适合在同一台电脑的多个窗口一起更新任务。程序用 xlang 标准库的 TcpListener、HTTP/1 与 WebSocket 交接接口运行，界面随程序提供，不依赖外部网站。需要 Windows x64 完整 SDK 和较新的浏览器。

## 启动

在仓库根目录从 PowerShell 执行。用一个专用数据目录保存看板。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$src = ".\examples\showcase\board"
$folder = New-Item -ItemType Directory -Force (Join-Path $HOME "Tongye")
& $xl run "$src\board.xlp" -- --port=8093 "--file=$folder\board.json"
~~~

在两个浏览器窗口打开 [本机看板](http://127.0.0.1:8093/)。左侧新建「布置展览」，填写负责人，右侧点「开始」。在左侧编辑的同时，右侧再点「完成」。此时左侧试图保存旧版本会收到提示，草稿仍保留。复制需要的内容后取消并重新打开卡片即可核对差异。停止服务可按 Ctrl+C。使用相同文件重启会恢复卡片。

默认使用当前目录下的 board.json。可通过 --port=0 选择空闲端口，按终端打印的地址访问。工作文件的父目录必须存在。服务只监听 IPv4 回环地址，使用同源的 /live 连接。没有用户登录和远程权限管理，本机其他用户也可能访问。不要将其作为公共站点暴露。一个文件同一时间只启动一个服务实例。

## 数据和网络

[服务入口](main.xl)使用单网络工作线程顺序处理消息。每条连接独立拼接分片，单条消息上限为 4096 字节，最多 24 个已加入的客户端。[卡片存储](cards.xl)按卡片版本核对编辑、移动与删除，写入成功再广播最新状态。每份看板最多 100 张卡片。标题最多 80 个字符，负责人最多 16 个字符。服务自动为新卡分配递增编号。损坏的存档会拒绝打开。

[网页](web.xl)与服务使用 JSON 消息。连接后发 `{"op":"join"}` 获取当前快照，新增用 add，修改和移动用 update，删除用 delete。修改与删除须带当前卡片的 id 和 version。重新连接会取回快照，不会自动重发未确认的写入。断线后先核对卡片是否已保存。

## 领取任务

新建待办时留空负责人，另一窗口填写「领取人」并点击「领取」。发出的消息例如 `{"op":"claim","id":1,"version":1,"owner":"云"}`。服务端在一次版本核对和存盘中设置负责人、移到进行中并递增版本。两人同时领取时，先提交者成功，另一人收到过期提示。空姓名、已分配或非待办的卡片会被拒绝。领取人是协作标签，服务没有身份认证。

## 回归

~~~powershell
& $xl run "$src\check.xl"
node "$src\check_browser.cjs" (Resolve-Path $xl) "C:\Program Files\Google\Chrome\Application\chrome.exe" playwright
~~~

第二条需要 Node.js、Playwright 和 Chrome。最后一个参数可以是 Playwright 模块的绝对路径。测试进程在自己的临时目录使用随机端口，退出时关闭测试服务并清理数据。

Windows x64 上的持久化测试返回 board revisions OK，包含重开、失效版本、无效消息、写入失败回滚与坏存档保留。Chrome 的两个独立上下文分别为 1260 和 390 像素宽。实测新建、跨窗口移动、过期提交被拒时保留草稿、刷新、删除、中文路径与尖括号文本，通过 board protocol OK 和 board browser OK。

## 交还待办

在有人负责的进行中卡片上点「退回待领」，会同时清空负责人、移回待办、递增版本并通知所有窗口。普通移动继续保留负责人。发送 `release` 时只需 id 和 version，旧版本及非进行中卡片会被拒绝。所有本机窗口均可执行这项操作。
