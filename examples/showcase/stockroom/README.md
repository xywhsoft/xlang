# 仓格 · 两个货架之间调拨库存

本例在 TCP 上实现 RESP2 的小型子集，便于跟踪长连接上一次完整的收发过程。库存按货架名称计件，不能减到负数。只在本机使用。

## 开始

从仓库根目录运行。首个终端打开服务，停止时用 Ctrl+C。再次打开同一文件即可恢复。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$project = ".\examples\showcase\stockroom\stockroom.xlp"
$bins = Join-Path $env:TEMP ("bins-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $project -- serve 8111 $bins
~~~

第二个终端作为盘点机。NX 只在货架尚未建立时赋初值，重复初始化不会覆盖盘点结果。TRANSFER 是本例扩展的调拨命令。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$project = ".\examples\showcase\stockroom\stockroom.xlp"
& $xl run $project -- send 8111 SET 东 10 NX
& $xl run $project -- send 8111 TRANSFER 东 西 3
& $xl run $project -- send 8111 INCRBY 西 -1
& $xl run $project -- send 8111 MGET 东 西 北
~~~

第一次运行依次看到 +OK、+OK、:2，最后三行是 7、2、(未建仓)。再试着从西架调走 3 件，服务会拒绝并保留两个余额。INCRBY 和 TRANSFER 不去重，应答丢失后需先核对库存。

## 跟读

1. [报文](resp.xl)只接受由批量字符串组成的数组，用 UTF-8 字节数定界，末尾严格检查 CRLF。每帧 1 到 16 项，每项最多 128 字节。
2. [连接](main.xl)按会话保留未完成的帧。一次读到多个命令时依次执行、按序答复。协议错误只关闭当前连接，业务错误回复 -ERR。最多 24 个会话，60 秒无输入则关闭。
3. [库存](inventory.xl)支持 PING、GET、MGET、SET（可带 NX）、INCRBY 和 TRANSFER。货架名区分大小写，长度 1 到 32，最多 128 个货架，数量 0 到 9999999。调拨时构造一份新快照，两端一起写入成功才替换内存。不提供通用 Redis 服务、事务流水线或多进程共享写入。

## 验收

~~~powershell
& $xl run .\examples\showcase\stockroom\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\stockroom\check_network.py
~~~

[模型检查](check.xl)覆盖落盘失败、坏存档与库存下界。[独立客户端](check_network.py)拆开发送中文货架名，合并多条命令，再让两个终端各取 7 件。初值 10 时只有一次成功。最后中断一个未发完的命令，重启并用 xlang 客户端核数。

## 第六期 · 原子开仓

`send PORT MSETNX 北 8 中 9` 在所有仓位均未建档时一次写入并返回 `:1`。任一仓位已存在则返回 `:0`，不创建其余仓位。限 1 至 7 对，重复键、负数、超限或落盘失败都不会留下部分更新。
