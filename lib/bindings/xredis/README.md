# xredis 命令编码

从 `import "xredis" as redis` 开始。当前候选只启用上游 `xredis_command` 模块，生成 RESP2 和 RESP3 共用的请求字节。不需要 Redis 实例，也不打开网络连接。旧 `redis` 包的回复解码和在线命令仍在迁移范围内。

## 先练习两种写法

1. [PING](examples/ping.xl) 先用 `Command.size(args)` 算出 14 字节，再把 `Buffer` 的可写长度设到 14，写入并逐字节核对结果。
2. [二进制 SET](examples/binary_set.xl) 演示已有足够空间时直接调用 `Command.write(wire, args)`，使用返回值截取有效数据。零字节和换行都属于参数本身。

在仓库根目录使用源码候选时，指定包含本包的目录。下面用 PowerShell 保留原有包搜索路径设置。

```powershell
$old = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/ping.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/binary_set.xl
} finally {
    $env:XLANG_PACKAGE_PATH = $old
}
```

在安装了原生候选的独立工具链中，直接运行 `xl run extlibs/xredis/examples/ping.xl`。预期两例分别输出 `PING 14` 和 `SET 31`。

## 输入、输出与错误

两个静态方法接收 `array<bytes>`，首项是命令名。数组至少包含一项，参数内容可以为空。可选的末尾参数 `count` 默认为 -1，表示全部。指定非负值时，编译器选取至多这么多项，即使请求数超过数组长度也只读取已有项。其他负数由编译器拒绝。

`Buffer(n)` 只预留空间。先用 `resize(n)` 设置可写长度。上游函数只写返回值指定的字节数，不追加终止符，不改动缓冲区剩余部分。容量不足时产生 `RangeError`，错误域为 `xrt.redis`，错误码为 `XREDIS_COMMAND_CAPACITY`。失败时整个缓冲区保持调用前的内容，可以扩容后重试。空数组对应 `XREDIS_COMMAND_ARGUMENT`。另保留上游的溢出与重叠错误码。

两个方法按调用借用输入。编译器固定输入数组并临时构造一张 `xbytesview` 表，记录实际地址和字节数，返回前释放。内联函数将上游布尔状态转换为编译器输出参数所需的整数状态，每次只调用一次原生函数。原生成功路径自身无需分配，xlang 的描述符表有额外成本。

## 源码来源

`vendor/xredis.h` 和 `vendor/LICENSE` 是 XRT 的原始合并头和 MIT 许可证。锁定版本为 `4dec969e`，复核 `9d278380` 时产品源码树和两个合并头均未变化。包版本标识用于 xlang 发行格式。
