# Linux 原版扩展范例对照

[返回扩展库路线](README.md)

原版路径从 Linux 发行目录的 `examples/extlibs/` 开始。先做中列的短课，再按右列条件打开原范例。

| 原版脚本 | 逐课入口 | 原版中的深入内容 |
| --- | --- | --- |
| `cli.xl` | [读取选项与默认值](cli/01_named_option.xl)、[识别未知选项](cli/02_reject_option.xl) | 原版还演示短选项、终端格式、位置参数与 `--` 分隔符。 |
| `vcard.xl` | [读名片上的显示名](vcard/01_read_name.xl)、[展开折行](vcard/02_unfold_name.xl) | 原版生成带两个邮箱的联系人，并可用参数指定输出文件。 |
| `serial.xl` | [回环收发文本](serial/01_loopback_text.xl)、[保留零字节](serial/02_loopback_bytes.xl) | 原版另演示部分读取、刷新和缓冲区满。回环使用内存，实际设备需指定端口。 |
| `redis_live.xl` | [编码 Redis 请求](redis/01_encode_ping.xl)、[解析整数响应](redis/02_decode_integer.xl)、[区分空正文和空值](redis/03_distinguish_empty_and_null_bulk.xl)、[通过回环收发二进制](redis/04_echo_binary_bytes_on_loopback.xl) | 短课从协议字节推进到本机回环，原版的数据读写使用仓库的专用 Redis 实例运行入口。 |

Redis 原版脚本可从仓库根目录用 `python tools/run_redis_live_example.py --help` 查阅运行条件。
