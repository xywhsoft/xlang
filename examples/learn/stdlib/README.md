# 标准库

[返回学习入口](../README.md)

## 文本

清理、度量和拆分来自输入的文本。

- [去掉输入两端的空白](01-text/01_trim.xl)
- [区分字符数与 UTF-8 字节数](01-text/02_utf8_length.xl)
- [按分隔符拆分文本](01-text/03_split.xl)

## JSON

先读一个字段，再写数组和校验输入。

- [解析 JSON 并读取字段](02-json/01_read_field.xl)
- [把数组转成 JSON 文本](02-json/02_write_array.xl)
- [验证 JSON 文本是否合法](02-json/03_validate_json.xl)

## 路径和文件

先处理路径字符串，再在临时目录中读写；运行后清理。

- [从路径文本提取文件名](03-files/01_path_parts.xl)
- [写入并读取临时文本文件](03-files/02_temporary_text.xl)

## 日期和时间

使用固定日期学习格式化和解析。

- [用格式串显示日期](04-time/01_format_date.xl)
- [将时间文本解析为 time](04-time/02_parse_time.xl)
- [在日历日期上加天数](04-time/03_add_days.xl)

## 字节和编码

理解零字节，练习把字节转换为可传输的 Base64 文本。

- [读取包含零字节的数据长度](05-bytes/01_embedded_zero.xl)
- [将原始字节编码为 Base64](05-bytes/02_base64.xl)

## 数值计算

- [计算非负数的平方根](06-math/01_square_root.xl)

## 环境与进程

- [在当前进程读写环境变量](07-process/01_environment.xl)
- [运行子进程并读取标准输出](07-process/02_capture_output.xl)

## 摘要

- [把 SHA-256 摘要显示成十六进制](08-crypto/01_sha256.xl)

## 网络地址

- [检查数字地址和端口](09-network/01_numeric_endpoint.xl)
- [只通过本机 TCP 发送和读取字节](09-network/02_loopback_tcp.xl)
- [通过回环地址收发一个 UDP 数据报](09-network/03_loopback_udp.xl)

## HTTP

- [从 HTTP 请求头读取方法和目标](10-http/01_parse_request.xl)
- [按 Content-Length 读取 HTTP 消息正文](10-http/02_read_fixed_body.xl)
- [按块读取 HTTP 响应正文](10-http/03_read_chunked_body.xl)
- [在本机 TCP 连接上完成一次 HTTP 请求和响应](10-http/04_loopback_exchange.xl)

## WebSocket

- [构造并读回 WebSocket 帧头](11-websocket/01_frame_header.xl)
- [验证 HTTP 到 WebSocket 的升级应答](11-websocket/02_validate_upgrade.xl)

## 综合练习

- [从 JSON 数据文件汇总库存](12-inventory/README.md)
