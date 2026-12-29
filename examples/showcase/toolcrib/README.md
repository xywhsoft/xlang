# 借物台 · JSON-RPC 2.0 器材借还

服务管理相机 camera、三脚架 tripod 和测量仪 meter 各一件。借用时给每笔业务一个独立单号。单号相同、器材和借用人也相同时，重投返回现有记录；已归还的单号不能再次借用。

## 在两个终端试用

从仓库根目录执行。第一个终端启动服务，按 Ctrl+C 停止。重复最后一行并使用原文件可以恢复记录。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\toolcrib\toolcrib.xlp"
$book = Join-Path $env:TEMP ("tools-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $app -- serve 8121 $book
~~~

第二个终端借出相机。用另一单号争用同一件器材时会返回错误，退出码为 3。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\toolcrib\toolcrib.xlp"
& $xl run $app -- open 8121 B17 camera 小禾
& $xl run $app -- open 8121 B18 camera 小南
& $xl run $app -- free 8121
& $xl run $app -- get 8121 B17
& $xl run $app -- close 8121 B17
~~~

## 一次 HTTP 请求传多个调用

~~~powershell
$batch = '[{"jsonrpc":"2.0","method":"tools.free","id":7},{"jsonrpc":"2.0","method":"loans.get","params":{"ref":"B17"},"id":"lookup"}]'
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:8121/rpc -ContentType application/json -Body $batch | ConvertTo-Json -Depth 6
~~~

- [网络入口](main.xl)接收 POST /rpc，正文不超过 16 KiB。响应为 JSON。纯通知没有正文，返回 HTTP 204。
- [RPC 层](rpc.xl)实现命名参数子集。方法有 tools.free、loans.open、loans.get、loans.close。请求 id 使用字符串、整数或 null，省略 id 表示通知，批次限 1 到 16 项，按序独立执行。客户端应按 id 对照结果，不能按数组下标对号。
- [账本](loans.xl)的 ref 为 1 到 32 位英文字母、数字、连字符或下划线，who 最长 32 字。最多 128 笔，含已归还单据。写入成功才答复。单号冲突、器材占用和查无此单返回 -32001。需要重试时保持 ref 和内容一致；RPC id 只用于一次请求。
- [终端](client.xl)核对应答编号。只适用于本机教学，没有人员权限、过期回收或跨进程写锁，勿让多个服务实例写同一个文件。

## 验收

~~~powershell
& $xl run .\examples\showcase\toolcrib\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\toolcrib\check_network.py
~~~

[模型测试](check.xl)检查写入回滚与通知。[网络测试](check_network.py)让两个独立终端同时申请一件器材，混合有返回值的调用、通知和无效项，再重启并用 xlang 客户端核对归还与重新借用。
