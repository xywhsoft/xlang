# etcd 2.2.0

纯 xlang 的同步客户端，使用 [etcd v3 JSON 网关](https://etcd.io/docs/v3.6/dev-guide/api_grpc_gateway/) 读写键值、按版本更新、执行多键条件事务和管理租约。无需安装 Go 或原生扩展。使用明文 HTTP，仅适合隔离的本地服务或受保护的可信网络。当前未实现 TLS、认证、Watch、续租或多节点切换。

## 注册一个临时键

[范例](examples/register.xl) 在指定的本机实例上申请租约，仅在键不存在时创建它，读回后撤销租约。选择一个专用测试键。成功时输出 `ready`。无需常驻实例的验证办法见文末。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/etcd/examples/register.xl -- 2379 /demo/services/worker-1
```

## 一次发布多项配置

[配置发布范例](examples/publish.xl) 仅在 `host` 和 `port` 两个键都不存在时将它们一起写入。在专用测试实例上运行，首次输出 `published`，重复运行输出 `conflict`。这两个键会保留在测试实例中。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/etcd/examples/publish.xl -- 2379 /demo/config
```

`client.transact(conditions, changes)` 以一个[服务端事务](https://etcd.io/docs/v3.6/learning/api/#transaction)提交所有条件与变更。可将不同键的更新、创建和删除放在一起。[双客户端测试](test/transaction.xl)演示了另一个客户端修改条件键时如何识别冲突。

- 每个 `etcd.Revision(key, expected)` 比较该键的修改修订号。0 表示键必须不存在。所有条件都满足才提交。空条件数组表示无条件提交。
- `etcd.Change(key, value, lease=0)` 表示写入字节串。传入 `b""` 会保存空值，传入 `null` 则删除该键，删除时不能绑定租约。条件最多 128 项，变更 1 至 128 项。变更中不允许重复的键。仍受正文长度和服务端配置限制。
- 返回 `CommitResult`。检查 `succeeded` 判断是否满足条件。失败时没有执行变更，重新读取有关键后再决定如何处理。成功且实际改动了数据时，所有改动共享返回的 `revision`。没有改动时它是响应头中的当前修订号。`deleted` 只统计实际删除的键。
- 服务不可用、租约无效或响应损坏会抛出异常。写入应答丢失后应先核实状态，不能把异常当作条件冲突。

## 分页遍历一个快照

[只读范例](examples/scan.xl)接受端口和前缀，逐页统计键数。要处理每条记录，可以用以下循环。

```xl
auto cursor = client.scanPrefix(b"/demo/config/", pageSize=64)
while cursor.remaining() != 0
    for item in cursor.nextPage()
        println(codec.base64Encode(item.key))
    end
end
println(cursor.revision())
```

- `scanPrefix(prefix, pageSize=128, revision=0)` 遍历指定非空前缀。`scanRange(key, rangeEnd, pageSize=128, revision=0)` 按字节升序遍历左闭右开区间。两个边界都不能为空，单个零字节的上界表示没有上限。页大小必须为正数。
- 创建游标不发送请求。默认在第一次成功读页时固定修订号，此后即使有其他客户端插入、更新或删除，也按原快照取数。传入正数可直接遍历历史版本。可用 `revision()` 读取选定的修订号，默认在第一次成功读取前为 0。
- `nextPage()` 返回本页的 `array<KeyValue>`。游标不会保留整页。后续请求从最后一个键追加零字节处开始。`remaining()` 为尚未取回的键数，首次成功前为 -1，耗尽后为 0。耗尽后再读会返回空数组，无需联网。
- 读取失败不会推进位置。客户端检查返回的键序、上下界、修订号和剩余数量。历史数据被压缩后需要重新开始一次扫描，不能把另一个版本的内容接到当前结果上。游标和客户端顺序使用，遍历期间保持客户端打开。见[并发改写和二进制边界测试](test/pages.xl)。

## 一致性与错误处理

`etcd.Client(host="127.0.0.1", port=2379, timeoutMs=5000)` 使用裸主机名或 IP 地址。每个客户端顺序使用，一个调用建立一条连接。无论成功或失败，调用方均应在 finally 中调用 `close()` 释放资源。可重复关闭。

键和值均用 bytes，可包含 NUL 和任意二进制数据。用 `string.bytes(text)` 传入 UTF-8 数据。读取文本前确认值的实际编码。

| 调用 | 含义 |
| --- | --- |
| `put(key, value, lease=0)` | 覆盖写入，返回提交修订号。默认不绑定租约 |
| `get(key, revision=0)` | 返回可空的 `KeyValue`，缺失为 null，存在但值为空时 `value.length` 等于 0 |
| `getRange(key, rangeEnd=b"", limit=0, revision=0)` | 默认只查一个键。提供上界后查询左闭右开的字节区间，按键升序返回。单字节零值上界表示无上限 |
| `getPrefix(prefix, limit=0, revision=0)` | 按非空字节前缀查询，处理以 0xff 结束和全为 0xff 的前缀 |
| `comparePut(key, expectedRevision, value, lease=0)` | 使用一个服务端事务，比较键的 `modRevision` 后写入。传 0 表示仅在键不存在时写入，比较不匹配返回 false |
| `remove(key)`、`removePrefix(prefix)` | 删除单个键或整个前缀，返回实际删除数。禁止空键和空前缀 |
| `grant(ttlSeconds)`、`revoke(lease)` | 申请正秒数租约并取得 ID，或撤销租约并删除仍附着在其上的键 |

`KeyValue` 包含 `key`、`value`、`createRevision`、`modRevision`、`version` 和 `lease`。条件更新要使用该键的修改修订号。其他键的写入会改变全局修订号。

范围查询返回 `RangeResult`，含响应头的 `revision`、匹配总数 `count`、是否还有结果 `more` 和当前页 `entries`。limit 为 0 表示不限制条数。revision 为 0 读取最新数据。如需自行分页，可保存首次最新查询的修订号，后续用 `getRange`，起点取上一页最后的键追加一个零字节，上界不变，始终指定首次修订号。历史数据可能已被压缩清理。见[并发写入期间的分页测试](test/store.xl)。

单次请求的 JSON 正文上限为 4 MiB，响应正文上限为 16 MiB。服务端限制可能更低。客户端参数无效时抛出 `ValueError`，关闭后使用会抛出 `RuntimeError`。服务错误或响应损坏会抛出异常。超时或连接中断后，写入可能已经生效。客户端不会自动重发，应用应先读取当前状态。

保留 1.0 的 11 个查表、键校验和地址辅助函数。`encodeKey` 与 `decodeKey` 沿用十六进制表示，`validKey` 沿用旧的 2048 字节限制。实际请求自动用 Base64 编码。`endpoint` 生成地址文本，客户端自身只使用明文 HTTP。

## 独立验收

用 Python 3.12 或更新版本在仓库根目录运行。首次下载 [etcd 3.6.7](https://github.com/etcd-io/etcd/releases/tag/v3.6.7) 的发行包并核对固定 SHA-256，已有缓存可去掉 `--fetch`。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check etcd --fetch
```

默认在仓库外创建新的数据目录，服务只监听回环地址和临时端口。Windows 下也可追加 `--linux-server D:/linux`，使用该目录的 `qemu/qemu-system-x86_64.exe`、`qemu/share` 和 `CorePure64-16.2.iso`，另需 7-Zip，可用 `--seven` 指定路径。此模式把 Linux x64 的 etcd 与 etcdctl 放在 2 GiB 隔离虚拟机内，端口只转发到本机回环地址。两种模式都通过 etcdctl 写入种子值，xlang 读写后由 etcdctl 校验最后的键集合、版本、修订号和二进制正文。另用本地 HTTP 对端验证[响应损坏、截断和写入应答丢失](test/responses.xl)。脚本只关闭自己启动的实例，不连接现有集群。
