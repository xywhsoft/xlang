# 温棚 · MQTT 环境传感器

运行一个小型 MQTT 3.1.1 消息代理和两种 xlang 客户端。演示使用完整 Windows x64 SDK 随附的 xmqtt 扩展。用三个 PowerShell 窗口从仓库根目录操作。所有数据均为演示读数。

## 发布与观察

第一个窗口启动服务。Ctrl+C 停止，使用同一文件重启保留最近读数。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$house = ".\examples\showcase\greenhouse\greenhouse.xlp"
$store = Join-Path $env:TEMP ("house-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $house -- serve 8103 $store
~~~

第二个窗口查看所有分区的温度，收到 SUBACK 后再发送读数。按 Ctrl+C 结束观察。

~~~powershell
& .\release\win_x64\xl.exe run .\examples\showcase\greenhouse\greenhouse.xlp -- watch 8103 "house/+/temp"
~~~

第三个窗口依次发布温度与湿度。第二个窗口只会显示温度 215，代表 21.5 ℃。重新启动一个 read 客户端，即使传感器离线也能读取已保留的湿度 670，代表 67.0%。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$house = ".\examples\showcase\greenhouse\greenhouse.xlp"
& $xl run $house -- send 8103 house/north/temp 215
& $xl run $house -- send 8103 house/north/humidity 670
& $xl run $house -- read 8103 house/north/humidity
& $xl run $house -- clear 8103 house/north/temp
~~~

## 协议范围

- [主题与读数](topics.xl)使用 house/分区/temp 和 house/分区/humidity。分区为 1 到 18 位小写字母、数字、连字符和下划线。负载使用十进制整数，温度范围 -400 到 850，湿度范围 0 到 1000。订阅支持分区或测量名位置的 + 以及末尾的 #。
- [服务端](broker.xl)用 xmqtt 组帧和解析，每个连接独立缓存，单帧上限 4096 字节。支持 Clean Session、最多 24 条连接，每条最多 16 个过滤器。重复的客户端编号替换旧连接，支持 PINGREQ 和保活超时。
- [客户端](client.xl)以 QoS 1 发布保留读数。服务先原子写入，再回 PUBACK。每个主题仅保留一值，最多 64 个主题。清除时发送零长度的保留消息。在线订阅收到的消息不带保留位，重新订阅时重发的快照带保留位。read 最多等待约 10 秒取一条，watch 持续观察。
- 演示服务接受 QoS 0 或 1 发布，订阅仅授予 QoS 0。重叠过滤器只分发一次。没有持久会话、遗嘱、身份校验或 TLS。无效读数会关闭发布连接。只供可信本机使用，勿当作通用消息代理部署。

## 验收

~~~powershell
& $xl run .\examples\showcase\greenhouse\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\greenhouse\check_network.py
~~~

[模型回归](check.xl)检查通配符、范围、清除及保存失败。[网络回归](check_network.py)用独立的 MQTT 报文客户端检查分包、合并报文、匹配和不匹配的主题、保留位、异常读数与心跳。重启后再用 xlang 客户端读取、覆盖和清除。

## 第五期 · 在线取消订阅

显示屏可用 UNSUBSCRIBE 一次取消 1 至 16 个本例支持的过滤器，收到带原报文编号的 UNSUBACK 后继续用同一连接。只移除完全相同的过滤器，重叠订阅独立生效。取消不删除已保留的读数。网络回归先取消一条通配订阅，验证仍能接收另一条，再取消剩余订阅、检查心跳并重新订阅。

## 第六期 · 按温室配对读数

`greenhouse report FILE` 直接读取服务端留存文件的一个快照，无需启动网络。每区一行 JSON 对象，`temp10` 和 `humidity10` 以十分之一为单位。`complete` 表示两项齐全，不代表同时采样。注销某项后该字段消失，最后一项也注销后整区消失。
