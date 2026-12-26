# 从固定首部到本机协议交换

PCAP、FTP、RTMP 和 SOCKS 课使用 Windows x64 发行目录。XSSH 课使用 Windows 或 Linux x64 的 XRT 版 `xssh` 1.0.0。先读取现成字段，再练习编码与解码。最后用本机 TCP 在课程客户端和一个固定测试对端之间交换报文。

## PCAP 的文件标记和网络首部

先从文件起始四字节判断捕获记录的字节序和时间精度，再读出以太网、IPv4 和 TCP 首部的字段。MAC、IP 与 TCP 的访问器使用最近一次解析写入的状态，课例在新解析成功后立即取值。所有输入是预设字节。 [PCAP 格式说明](https://www.ietf.org/archive/id/draft-ietf-opsawg-pcap-07.html) · [IPv4](https://www.rfc-editor.org/rfc/rfc791.html) · [TCP](https://www.rfc-editor.org/rfc/rfc9293.html)

- [从 PCAP 起始字节判断字节序和时间精度](01_identify_the_pcap_timestamp_format.xl)
- [读出以太网的源、目的地址与类型](02_read_mac_addresses_and_ethertype.xl)
- [从 IPv4 首部读取地址、协议与 TTL](03_read_ipv4_addresses_and_protocol.xl)
- [记录 TCP 首部的端口和标志位](04_read_tcp_ports_and_flags.xl)

## FTP 的应答与被动端口

从固定应答分辨开始、完成和还需一步。PASV 课用文档保留地址，从回复读取地址和端口，并独立核对端口的高低字节。 [FTP 规范](https://www.rfc-editor.org/rfc/rfc959.html)

- [区分 FTP 传输开始与完成的应答](../ftp/01_distinguish_start_and_completion_replies.xl)
- [从 PASV 应答读取地址和端口](../ftp/02_decode_a_passive_address_and_port.xl)
- [区分登录完成和等待下一步](../ftp/03_check_whether_the_login_step_completed.xl)

## RTMP 的消息、事件和媒体编号

分别查看消息类型、媒体类型对应的编解码器编号，以及用户控制消息里的事件号。课程沿用发行包的名称表，用固定字节解释查表前的字段取值。 [RTMP 1.0 规范](https://veovera.org/docs/legacy/rtmp-v1-0-spec.pdf)

- [区分 RTMP 控制、音频和视频消息类型](../rtmp/01_read_control_audio_and_video_message_types.xl)
- [按媒体类型查对应的编解码器名称](../rtmp/02_choose_the_codec_table_by_media_kind.xl)
- [从用户控制消息前缀读取事件号](../rtmp/03_read_a_user_control_event_field.xl)

## SOCKS5 的协商与应答

先用固定字节区分方法协商和连接请求，再检查应答状态。最后的课例需要本机 IPv4 回环。测试对端只在随机选择的本机端口接收指定字节并回复，在程序内结束。 [SOCKS5 规范](https://www.rfc-editor.org/rfc/rfc1928.html)

- [编码协商方法列表并读取对端选择](../socks/01_encode_offered_methods_and_read_the_choice.xl)
- [比较域名和 IPv4 的 CONNECT 地址字段](../socks/02_compare_domain_and_ipv4_connect_frames.xl)
- [先检查应答状态，再使用绑定地址](../socks/03_check_reply_status_before_using_bound_address.xl)
- [用本机回环交换两阶段 SOCKS5 报文](../socks/04_exchange_fixed_frames_on_loopback.xl)

在 Windows 发行目录中，可以用下面的命令单独运行 SOCKS 回环课。

```powershell
.\xl.exe run examples/learn/extlibs/socks/04_exchange_fixed_frames_on_loopback.xl
```

每课源码开头给出预期输出和一项可以变化的输入。

## XSSH 的编码与增量解析

`WireReader.readString` 返回状态、正文范围和下一次读取的位置。先检查状态，再按范围读取原始字节。

从四字节长度前缀开始，再观察字符串不足时读取游标保持原位。最后确认标识行收到 CRLF 才完整，并从有序列表里选出双方都支持的名字。 [SSH 数据类型](https://www.rfc-editor.org/rfc/rfc4251.html) · [SSH 传输协议](https://www.rfc-editor.org/rfc/rfc4253.html)

- [写入并读回 SSH 的定长前缀字符串](../xssh/01_write_and_read_a_length_prefixed_string.xl)
- [确认输入不完整时读取游标停在原处](../xssh/02_keep_reader_position_on_incomplete_input.xl)
- [区分不完整和完整的 SSH 标识行](../xssh/03_distinguish_partial_and_complete_identification.xl)
- [按首选方的顺序选择共同算法](../xssh/04_select_the_first_common_algorithm.xl)

### 确认所用的 XSSH 包

这四课只读写内存里的固定数据，无需连接 SSH 服务。配套的 XRT 包在 `xlang.package.json` 中声明 `"kind": "xlang-extlib"`，并导出 `WireWriter.writeString`、`WireReader.readString` 和 `XSSH_OK`。旧包也可能标为 1.0.0、ABI 1，使用 `demo6-extlib` 和另一套接口。若看到 `import package has no such exported symbol`，先核对清单和实际导出。

在源码仓库根目录，可以临时选用 `lib/bindings` 下的配套包。以下命令运行第一课。替换最后的文件名即可继续练习。

```powershell
$previousPackages = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = (Resolve-Path ./lib/bindings).Path
    ./release/win_x64/xl.exe run examples/learn/extlibs/xssh/01_write_and_read_a_length_prefixed_string.xl
} finally {
    $env:XLANG_PACKAGE_PATH = $previousPackages
}
```

```sh
XLANG_PACKAGE_PATH="$PWD/lib/bindings" ./release/linux_x64/xl run examples/learn/extlibs/xssh/01_write_and_read_a_length_prefixed_string.xl
```

第一行的 `00000003` 是三个字节的长度，余下的 `746561` 是正文。第二行输出 `tea`。最后的 `0` 表示读完这个字段后没有剩余字节。第二课刻意少给一个字节，对照游标是否移动。
