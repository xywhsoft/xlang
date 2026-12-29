# xlang 跨平台生态使用与验收

本页对应 2026-12-20 的本地 Windows x64 SDK。[建设方案](cross-platform-ecosystem.md)说明设计目标。[首轮记录](../dev/release-materials/provenance/xlang-ecosystem-20261219.json)与[第二轮记录](../dev/release-materials/provenance/xlang-ecosystem-20261220.json)保留历史验证范围。[第三轮记录](../dev/release-materials/provenance/xlang-ecosystem-network-20261220.json)对应当前网络与协议扩展。

## 从一个工程开始

在仓库根目录运行以下 PowerShell 命令。示例不需要手工复制扩展或设置全局包路径。

```powershell
$xl = ".\release\win_x64\xl.exe"
New-Item -ItemType Directory -Force build\eco\example
& $xl sdk doctor --target linux_x64
& $xl pm explain zip --cc clang --target linux_x64
& $xl check test/eco/portable.xl --cc clang --target linux_x64
& $xl check test/eco/app.xl --cc clang --target android_arm64 --activity --check-native
& $xl build test/eco/portable.xl --cc clang --target linux_x64 -O0 --plan-json build/eco/example/linux.json -o build/eco/example/portable
```

- `sdk doctor` 检查当前 SDK。`pm explain` 对包执行实际导入检查，输出来源或诊断。旧的 `pkg explain` 仍可用。
- 普通 `check` 检查条件分支、包和接口。`--check-native` 用 Clang 在私有临时目录完成编译和链接，不执行目标程序。它不能与 `-o`、`--json`、`--plan-json` 一起使用。
- `--plan-json` 记录本次 Clang 构建的目标、工具链、sysroot、优化级别、API、入口、所选包和 ABI、依赖、原生源码、头文件目录、链接项及缓存计数。路径属于生成计划的机器。
- 可用 `--object-cache build/eco/example/cache` 缓存原生 C 编译单元。编译器将编译参数、编译器摘要和预处理后的内容纳入键，读取时校验对象内容。只使用受信任的本地目录。整个程序仍需重新链接。

### 编辑器与构建

打开含 xlang 工程的工作区，在 **工具 → 分析目标** 下选择跟随工程、Windows x64 Clang、Linux x64 或 Android ARM64。选择对当前工作区的工程生效，刷新诊断和补全，随工作区执行状态保存。独立源码文件沿用原有分析环境。**构建** 菜单里的三个 Clang 动作用于生成对应产物。分析选择不改变 F5 的运行平台。

跟随工程时，未配置 `analysisTarget` 的工程保持原有本机分析。可把下列字段合入已有的 .xlp，保留其他平台和项目字段。

```json
{
  "analysisTarget": "android_arm64",
  "analysisApiLevel": 24,
  "targetOptions": {
    "android_arm64": {
      "activity": true,
      "xlDefines": ["MOBILE=1"]
    }
  }
}
```

`analysisApiLevel` 只配置分析上下文。实际构建用 `--api-level` 传入相同值。工程的 `xlDefines` 先于目标配置生效。IDE 与 xlangs 需成对更新。旧上下文仍使用协议版本 1 或 2，显式 Clang 目标使用版本 3。

## 扩展库开发

### 发现与安装

| SDK 相对目录 | 用途 |
| --- | --- |
| `extlibs/` | 原有本机扩展和交付源包 |
| `toolchains/targets/<target>/extlibs/` | 优先匹配的平台实现，含 XGE、XUI、FreeType、YAML 和内部原生包 |
| `toolchains/packages/common/` | 已锁定的可移植源码、支持头文件、缺失实现说明 |

Clang 先查目标目录，再查公共目录。跨目标查找止于此，不会把宿主的 DLL 带入其他目标。Windows 本机 Clang 保留宿主兼容路径。显式 `--extlibs` 使用隔离目录。原生 TCC 保留本机解析方式。

### HTTP 与 WebSocket

用双引号导入带连字符的包，并指定别名。例如 `import "xhttp-client" as client` 和 `import "xws-client" as websocket`。新接口使用 `xhttp-client`，旧的 `xhttp.client` 是另一套接口，不能只替换包名。

[回环样例](../test/eco/network.xl)在本机临时端口模拟对端，不依赖外网。Clang 默认使用公共包。本机 TCC 直接运行单文件时，显式选择公共目录，避免使用旧的宿主绑定。

```powershell
& $xl pm explain xws-client --cc clang --target linux_x64
& $xl run test/eco/network.xl --extlibs release/win_x64/toolchains/packages/common
& $xl build test/eco/network.xl --cc clang --target linux_x64 -O0 -o build/eco/example/network
python tools/build_android_apk.py test/eco/network.xl --application-id org.xlang.network --api-level 24 --permission android.permission.INTERNET -o build/eco/example/network-debug.apk
```

已有工程可以从配套 SDK 安装扩展。在 `app.xlp` 所在目录执行以下命令，`$xl` 使用绝对路径。先核对来源和原生依赖，再允许安装带原生代码的包。目标名按需要替换为 `linux_x64` 或 `android_arm64`。

```powershell
& $xl pm search xws-client --source sdk --target win_x64
& $xl pm add xws-client --project app.xlp --source sdk --target win_x64 --allow-native
& $xl check app.xlp --cc clang --target win_x64
```

如需完整复现回环样例，再为同一目标执行 `xl pm add xws-group --project app.xlp --source sdk --target win_x64 --allow-native`。两个顶层包会安装全部六个网络包。样例还通过相对路径引用[测试对端](../lib/bindings/xws-client/examples/loopback_peer.xl)，移入工程时同步调整该路径。

### 应用存储与下载

[appstorage](../lib/bindings/appstorage/README.md) 用相同的相对路径操作三种应用目录。data 用于存档，config 用于配置，cache 用于允许丢失的文件。每类都有独立的子目录。写入时自动建立父目录，并调用标准库的原子写入。需要保留的已选文档应在 mobile.release 之前复制到 data。

[xhttp-download](../lib/bindings/xhttp-download/README.md) 使用现有的 HTTP 客户端。下面的例子在工作线程下载地图。只有服务器返回完整的 200 响应，且内容通过指定摘要检查后才替换原文件。首次下载失败时可能没有旧文件可用。

```xl
import appstorage
import "xhttp-client" as client
import "xhttp-download" as download

func updateMap(client.HttpClient http, string url, string digest) as int
    return download.fetch(http, url, "maps/地图.bin", "data", 4194304, 15000, digest)
end
```

响应保存在内存中，默认上限 16 MiB，允许设置的最大值为 64 MiB。摘要参数默认留空，提供时使用可信来源的 SHA-256 十六进制值。XGE 可用 download.start 提交请求，在每帧用 pending.waitFor(0) 检查状态，完成后用 download.save 保存。保存会执行同步文件操作，耗时较长的操作放在工作线程。最终调用 pending.close()。应用自行决定是否使用上次下载的文件，cache 目录可能被系统清理。

```powershell
& $xl pm add xhttp-download --project app.xlp --source sdk --target android_arm64 --allow-native
& $xl pm restore --project app.xlp --target android_arm64 --locked --offline --allow-native
& $xl check app.xlp --cc clang --target android_arm64
```

该工程锁定 appstorage、xhttp-download、xhttp、xhttp-client 和 xhttp-policy。单文件测试可在仓库根运行以下命令。APK 中的测试自行启动回环服务，不需要外部服务器。

```powershell
& $xl run test/eco/storage.xl --extlibs release/win_x64/toolchains/packages/common
& $xl run test/eco/download.xl --extlibs release/win_x64/toolchains/packages/common
python tools/build_android_apk.py test/eco/download.xl --application-id org.xlang.test.download --api-level 24 --permission android.permission.INTERNET -o build/eco/example/download.apk
```

本轮两个用例在 Windows TCC、Windows Clang 和 Debian 12 虚拟机实际运行，在 Android ARM64 通过编译链接。下载 APK 另验签名和权限声明。未连接 Android 设备，未验证真实移动网络或外部 HTTPS 服务。

### 流式传输与断点续传

较大的应用文件可以用 [xhttp-transfer](../lib/bindings/xhttp-transfer/README.md)。使用配套的 HTTP 客户端，文件名相对于 appstorage 的数据、配置或缓存目录。以下函数应在工作线程执行。

```xl
import "xhttp-client" as client
import "xhttp-transfer" as transfer

func updatePack(client.HttpClient http, string url, string digest) as int
    return transfer.download(http, url, "maps/地图包.bin", "data", 1073741824, 300000, digest)
end

func sendSave(client.HttpClient http, string url) as int
    return transfer.upload(http, url, "save/进度.bin", "data", "PUT")
end
```

- download 逐块写入临时文件，默认上限 8 GiB，默认存储区 cache。可传入可信的 SHA-256 摘要。写入成功、长度与摘要检查通过后才替换目标。
- 如果服务器提供强 ETag，传输中断时会保存断点。用相同 URL 和目标重试，客户端复核本地数据后发送 Range 和 If-Range。收到匹配的 206 才追加，收到 200 会重新下载。416 会清理无效断点并抛出异常。不要同时操作同一个目标。
- upload 默认从 data 读取，返回 HTTP 成功状态码。可选择 PUT 或 POST，服务器需支持 HTTP/1.1 分块请求。每块 64 KiB，队列最多四块。上传不自动重试，也不提供上传续传。
- 两个接口的最后一个参数都可以传 CancellationToken。取消会中断传输，不会回滚服务端已执行的写入。Android 打包必须明确传入 --permission android.permission.INTERNET。

```powershell
& $xl pm add xhttp-transfer --project app.xlp --source sdk --target android_arm64 --allow-native
& $xl pm restore --project app.xlp --target android_arm64 --locked --offline --allow-native
& $xl build test/eco/transfer.xl --cc clang --target win_x64 -O0 -o build/eco/example/transfer.exe
python tools/check_http_transfer.py build/eco/example/transfer.exe --mib 72
```

最后一条命令在 127.0.0.1 启动测试服务器，传输 3 MiB 后主动断开，核对续传位置、完整下载、上传内容与进程峰值内存。Linux 原生环境可以传入同一测试的 Linux 可执行文件。直接运行测试程序时只执行小文件回环与失败用例。

### 应用数据库与存档

[appdb](../lib/bindings/appdb/README.md) 使用应用私有数据目录中的 SQLite 文件。Windows x64、Linux x64 和 Android ARM64 共用代码。默认启用 WAL 和外键检查。游戏可以把二进制存档与关卡进度放在同一个事务里，未处理的异常会让本次操作整体回滚。

```xl
import appdb

func main(...) as int
    auto db = appdb.open("进度")
    try
        db.migrate(["CREATE TABLE levels (id INTEGER PRIMARY KEY, stars INTEGER NOT NULL)"])
        db.transaction(func(appdb.Database tx)
            tx.execute("INSERT OR REPLACE INTO levels VALUES (1, 3)")
            tx.writeSave("自动存档", b"level-1")
        end)
        db.backup("升级前")
    finally
        db.close()
    end
    return 0
end
```

版本升级时保留已发布脚本的顺序，在数组末尾追加迁移。恢复旧数据时先关闭所有语句，再在事务外执行 `db.restore("升级前")` 并重新运行迁移。备份和恢复支持进度回调及取消。它们同步执行，大型数据库应放在工作线程处理。

```powershell
& $xl pm add appdb --project app.xlp --source sdk --target android_arm64 --allow-native
& $xl pm restore --project app.xlp --target android_arm64 --locked --offline --allow-native
& $xl run test/eco/appdb.xl --extlibs release/win_x64/toolchains/packages/common
& $xl build test/eco/appdb_recovery.xl --cc clang --target win_x64 -O0 -o build/eco/example/appdb_recovery.exe
python tools/check_appdb_recovery.py build/eco/example/appdb_recovery.exe
```

[中断测试程序](../test/eco/appdb_recovery.xl) 只通过[测试脚本](../tools/check_appdb_recovery.py)启动。脚本为子进程创建隔离的应用数据目录，分别在写事务和数据库恢复途中结束它，再重启并检查已提交记录、存档和完整性。Linux 原生环境可以向脚本传入相应的 Linux 可执行文件。该用例模拟进程终止，未测试设备断电。

### 已安装的共享源码组

2026-12-21 的[隔离升级验证](../dev/release-materials/provenance/xrt-xhttp-portable-20261221.json)将 HTTP 用例改为直接导入 `xhttp`。原先分开发布的 `xhttp.protocol`、`xhttp.multipart`、`xhttp.form_data`、`xhttp.body`、`xhttp.body_async`、`xhttp.body_stream`、`xhttp.body_codec` 和 `xhttp.body_decode` 已从公共包清单移除。已有的源码仍需修改导入和调用方式。参见[迁移后的完整用例](../test/eco/http.xl)。本次验证使用独立 SDK 副本，保留了 `mobile` 组件。历史报告中的包数量按当时的清单统计。

同日完成 [MQTT 和 Redis 用例迁移](../dev/release-materials/provenance/xrt-xmqtt-xredis-portable-20261221.json)。公共包使用 `import xmqtt as mqtt` 和 `import xredis as redis`。别名让原有的兼容方法保持原来的调用写法。参见[带零字节的发布帧](../lib/bindings/xmqtt/examples/compat_publish.xl)和[连续回复](../lib/bindings/xredis/examples/compat_replies.xl)。

[25 个 XRT 扩展包联合验证](../dev/release-materials/provenance/xrt-all-portable-20261221.json)使用同一份隔离 SDK，在 Windows 和 Linux 运行了下表中涉及这些包的 12 组用例，Android arm64 验证到链接。试用时要同时更新编译器、私有头文件和公共包。下面以邮件组为例，假设 `$xl` 指向更新后的 Windows SDK 中的 `xl.exe`。

```powershell
$common = Join-Path (Split-Path $xl) "toolchains/packages/common"
& $xl run test/eco/mail.xl --extlibs $common
& $xl build test/eco/mail.xl --cc clang --target linux_x64 -O0 -o build/eco/example/mail
```

当前 [锁文件](../dev/extlibs/portable.lock.json) 固定 91 个公开包和 5 个内部依赖的版本、ABI、依赖关系、内容摘要和随包声明。下表按可执行测试分组，`stb_image` 和 `xhttp` 都参与多个测试。安装源依赖本地交付的完整扩展目录或匹配的离线源码包，单独克隆 Git 仓库不包含这些字节。

| 用例 | 直接导入的包 | 主要断言 |
| --- | --- | --- |
| [portable](../test/eco/portable.xl) | `pkg.math`、`sqlite`、`lz4`、`stb_image`、`csv`、`cbor`、`toml`、`zstd`、`crc32`、`xxhash`、`zip` | SQLite 内存建表和写入、压缩回读、CSV 中文字段、TOML、CBOR、校验值和 ZIP 条目数 |
| [markup](../test/eco/markup.xl) | `xml.dom`、`xml.etree`、`xml.sax`、`ini`、`json5`、`json.patch`、`bson`、`msgpack` | 三种 XML 接口、INI 数值、JSON5 解析、JSON 指针读取、BSON 和 MessagePack 往返 |
| [archive](../test/eco/archive.xl) | `tar`、`gzip`、`bz2`、`lzma`、`snappy`、`brotli`、`miniz` | TAR 条目和六种压缩格式的中文文本往返 |
| [media](../test/eco/media.xl) | `stb_image`、`stb_image_resize2`、`stb_image_write`、`stb_truetype`、`color`、`qr` | 缩放像素、BMP 编解码、颜色规范化、二维码版本和拒绝空字体 |
| [http](../test/eco/http.xl) | `xhttp` | Cookie 字段、gzip 解码、同名表单字段往返、异步可读通知、背压与流结束 |
| [identity](../test/eco/identity.xl) | `xacme`、`xjwt`、`xoauth2` | DNS 服务商枚举、用本地测试密钥签发与验证声明、构造登录地址 |
| [mail](../test/eco/mail.xl) | `xmail`、`ximap`、`xpop3`、`xsmtp` | 逐段组装邮件、遍历能力、解析邮箱统计与多行响应 |
| [dispatch](../test/eco/dispatch.xl) | `xcron`、`xrpc` | UTC 日程下一次触发时间、区分批次中的请求和通知 |
| [servers](../test/eco/servers.xl) | `xhttp-server`、`xws-server` | 路由参数捕获、保留转义字符、校验 WebSocket 压缩配置 |
| [transport](../test/eco/transport.xl) | `xssh`、`xrudp`、`xtp` | 计算报文尺寸、合并确认区间、往返含零字节的参数 |
| [agents](../test/eco/agents.xl) | `xllm`、`xllm-session`、`xwork` | 组装会话历史、检查工具批次声明的只读路径 |
| [utility](../test/eco/utility.xl) | `semver`、`units`、`money`、`statistics`、`diff`、`dotenv`、`xregex`、`slugify`、`shellwords`、`geohash`、`fuzzy` | 版本顺序、计量与金额、统计、正则有效性、Unicode 文本和地理编码边界 |
| [storage](../test/eco/storage.xl) | `appstorage` | 数据、配置和缓存的隔离，中文路径、空文件与限量读取 |
| [download](../test/eco/download.xl) | `xhttp-download`、`xhttp-client`、`appstorage` | 回环下载、分块、超时、截断、超限、取消、摘要不匹配与旧文件保护 |
| [transfer](../test/eco/transfer.xl) | `xhttp-transfer`、`xhttp-client`、`appstorage` | 分块读写、断点校验、200 回退、错误范围、取消、PUT 与 POST |
| [appdb](../test/eco/appdb.xl) | `appdb`、`sqlite` | 文件数据库、嵌套事务、迁移、锁冲突、二进制存档、备份与恢复 |
| [network](../test/eco/network.xl) | `xhttp`、`xhttp-policy`、`xhttp-client`、`xws`、`xws-client`、`xws-group` | HTTP 200、重试策略、WebSocket 101 与子协议、握手后紧接首帧、中文双向消息、关闭及分组状态 |
| [wire](../test/eco/wire.xl) | `dns`、`ntp`、`xmqtt`、`coap`、`mdns`、`ftp`、`modbus`、`canbus` | 地址校验、时间偏移、请求报文、名称编解码、响应码与工业协议帧 |
| [services](../test/eco/services.xl) | `xredis`、`memcached`、`nsq`、`prometheus`、`influxdb`、`etcd` | 截断响应、含零字节数据、主题校验、指标与行协议格式、键值编码 |
| [feed](../test/eco/feed.xl) | `rss`、`sitemap`、`html5`、`css`、`plist`、`ical`、`vcard`、`md4c` | 订阅识别、站点地图、文本转义、属性列表、日历和联系人、Markdown 渲染 |
内部依赖为 `_bzip2`、`_expat`、`_libzip`、`_tomlc17` 和 `_zlib`。组装工具在已知版本的 Expat 配置副本中为 Android 启用上游的系统调用实现，以兼容 API 24。Linux 保留 libc 路径，原始宿主包保持不变。未知配置会中止组装。已适配的离线包可直接再次导出。

从宿主源码组装时，25 个 XRT 扩展包以及存储、下载、流式传输和数据库四个包取自 `lib/bindings`。组装工具在副本中将仓库维护的源码与说明统一为 LF，避免 Git 的换行设置改变包摘要。固定版本的上游头文件、许可证和二进制内容保留原字节。安装后仍按文件原始字节校验。即使只改了换行，`verify` 和覆盖更新也会报告差异。[复验记录](../dev/release-materials/provenance/xrt-portable-lines-20261221.json)包含两份干净检出和本地工作区的对照。

另外十个协议包的旧 C 函数签名使用 `long long`，在 LP64 平台上可能与生成的 `int64_t` 声明冲突。[适配规则](../tools/eco_abi.py)只修改已审查版本的副本，并校验修改前后的摘要。

扩展使用 XRT 时，在清单的 `artifact.xrtModules` 中声明需要的模块。Clang 编译生成的 `module.c` 和扩展的 C 文件时会采用与 TCC 相同的模块选择，混编项目需要完整运行库时也沿用同一规则。异步运行库按 SDK 根路径定位错误处理头文件。升级时同时更新编译器、私有头文件与公共包目录。

```powershell
python tools/eco_packages.py verify
python tools/eco_packages.py install --source release/win_x64/extlibs --bindings lib/bindings --sdk build/eco/fresh
python tools/eco_packages.py export --source release/win_x64/toolchains/packages/common --package zip --output build/eco/zip-only
python tools/eco_packages.py verify --source build/eco/zip-only --lock build/eco/zip-only/portable.lock.json
```

第三轮的离线包需搭配当时的 78 包锁文件使用。第三轮在 `build/eco3/xlang-portable-network-20261220.zip` 提供可选离线包，只包含公共组。解压后目录顶层应有 `portable.lock.json` 和 `unavailable.json`。使用配套编译器及 SDK，先对照仓库锁文件校验来源，再安装到选定的 SDK。以下命令使用空目录演示。

```powershell
Expand-Archive -LiteralPath build/eco3/xlang-portable-network-20261220.zip -DestinationPath build/eco3/offline
python tools/eco_packages.py verify --source build/eco3/offline
python tools/eco_packages.py install --source build/eco3/offline --sdk build/eco3/fresh
```

安装时重算依赖闭包并检查摘要。仅在有意更新已有组时传 `--update`。更新会保留独立安装的 `mobile` 包，未知的额外目录会阻止替换。本地改动、循环、版本冲突、来源漂移或私有依赖缺失会阻止替换。维护者用 `lock` 生成候选锁后应审查差异和许可证，再执行矩阵。子集导出自带独立锁文件。

### FreeType 与 YAML 原生扩展

[第四轮](../dev/release-materials/provenance/xlang-ecosystem-native-20261220.json)给三个目标各提供两份独立原生库。每一份包含相同的 xlang 接口、匹配的头文件、对应目标的动态库和许可材料。它们放在 `toolchains/targets/<target>/extlibs`，与公共源码包分开校验。

| 包 | xlang 包版本 | 原生实现 | 验收样例 |
| --- | --- | --- | --- |
| `freetype` | 2.21.0 | FreeType 2.15.0 | [拉丁与汉字字体回退](../lib/bindings/freetype/test/fallback.xl) |
| `yaml` | 2.17.0 | libfyaml 0.9.6 | [中文配置与往返](../test/eco/configuration.xl) |

对已有工程，在 `app.xlp` 所在目录运行以下命令。`$xl` 设为 SDK 中 `xl.exe` 的绝对路径。先确认本地原生包来源，再允许安装。

```powershell
& $xl pm add yaml --project app.xlp --source sdk --target win_x64 --allow-native
& $xl pm add freetype --project app.xlp --source sdk --target win_x64 --allow-native
& $xl pm restore --project app.xlp --target linux_x64 --offline --allow-native
& $xl pm restore --project app.xlp --target android_arm64 --offline --allow-native
& $xl check app.xlp --cc clang --target android_arm64
```

没有配套 SDK 原生包时，把 `build/eco4/sets/freetype.xlset`、`build/eco4/sets/yaml.xlset` 复制到工程目录，分别用 `xl pm add freetype.xlset --project app.xlp --allow-native` 和 `xl pm add yaml.xlset --project app.xlp --allow-native` 安装，然后按目标离线恢复。每个文件覆盖三种目标。

直接运行单文件时，Clang 自动优先选取对应目标版本。本机 TCC 仍保留原有宿主版本。要用新接口，请通过工程安装，或者像下面这样从仓库根目录指定 Windows 目标目录。

```powershell
& $xl run lib/bindings/freetype/test/fallback.xl --extlibs release/win_x64/toolchains/targets/win_x64/extlibs
& $xl build test/eco/configuration.xl --cc clang --target linux_x64 -O0 -o build/eco/example/configuration
```

部署桌面程序时一同分发构建计划 `links` 列出的包动态库和许可。Windows 将 DLL 放在 EXE 旁。Linux 让加载器能找到同版本的 `.so`，例如在独立的测试目录里执行 `LD_LIBRARY_PATH="$PWD" ./configuration`。Android 用 `build_android_apk.py` 收集依赖。已验证 API 24 的调试 APK 含 `libmain.so`、`libxlang_freetype.so`、`libxlang_yaml.so`，尚未上设备运行。

`freetype.fontDirectories()` 返回候选目录，`findFont` 按单个文件名非递归查找。`selectFace(faces, scalar)` 按传入顺序选择第一张覆盖该 Unicode 码点的字体，没有匹配时返回 null。字体由调用者持有并关闭。应用若要求跨设备一致，应随应用提供有分发许可的字体。逐码点回退未处理组合字符、复杂文字塑形或双向排版。

### 离线安装与复验原生组

使用 `build/eco4/xlang-native-font-yaml-20261220.zip` 给其他 SDK 增加原生组。下例从仓库根目录运行。安装默认对照[仓库锁文件](../dev/extlibs/native.lock.json)，会拒绝覆盖不同内容的现有包。已有匹配版本可重复安装，其他目标扩展保持原样。

```powershell
Expand-Archive -LiteralPath build/eco4/xlang-native-font-yaml-20261220.zip -DestinationPath build/eco4/offline
python tools/eco_native.py verify --source build/eco4/offline
python tools/eco_native.py --sdk release/win_x64 install --source build/eco4/offline
python tools/eco_native.py verify
python tools/eco_inventory.py --probe installed --output build/eco4/installed.json
python tools/check_eco_native.py --out build/eco4/acceptance --inventory build/eco4/installed.json --vm build/dap/linux
```

`--vm` 需要本地 Debian 12 与 QEMU 验收环境。没有该环境时省略此参数，Linux 只记录链接。输出目录须为新目录。本轮单独验证这两个原生包，两组均在 Windows TCC、Windows Clang 和 Debian 12 实际运行通过，在 Android ARM64 链接通过。下文的 13 组历史记录包括十组公共包、标准库和两组宿主测试。

维护者可在 Windows x64 上用 Python 3.12 或更新版本和 SDK 自带的交叉工具链重建。首次按固定摘要获取上游源码，已有缓存可去掉 `--download`。构建产生候选锁，分发前应独立比对仓库锁，核对版本、许可和行为测试。以下命令不改动已安装的包。

```powershell
python tools/eco_native.py build --cache build/eco4/cache --download --output build/eco4/new
python tools/eco_native.py verify --source build/eco4/new
```

### 给同一份接口提供多个平台实现

作者在普通 `xlang.package.json` 旁放 `xlang.targets.json`。保持公开的 xl 源码和依赖声明一致，按平台选择原生实现。例如 Linux 桌面库可声明以下实现。

```json
{
  "format": "xlang-targets-1",
  "implementations": [
    {
      "target": "linux_x64",
      "profiles": ["desktop"],
      "requires": ["window.x11"],
      "provides": ["clipboard.text"],
      "cSources": ["native/linux.c"],
      "includeDirs": ["include"],
      "systemLibraries": ["X11"]
    }
  ]
}
```

```powershell
python tools/eco_packages.py select --source mylib --target linux_x64 --profile desktop --capability window.x11 --output build/eco/linux-extlibs/mylib
& $xl pm explain mylib --cc clang --target linux_x64 --profile desktop --extlibs build/eco/linux-extlibs
```

`select` 是组装 SDK 时执行的步骤。生产工程读取生成的普通包清单。必须恰好命中一个实现。静动态变体或单例包继续用平台专用清单。实现文件相对包目录，禁止跳出包根。Android 实现可声明 `minApi`，图形入口支持 `activityProvider` 取值 `xge-v1`。旧版 XGE 仍保留兼容路径。没有目标实现的包应给出清晰的缺失或平台限制诊断。

## 标准库与应用宿主

| 调用 | 行为 |
| --- | --- |
| `app.resourceDir()` | 桌面默认返回可执行文件目录。Android 返回宿主已展开的资源目录 |
| `app.dataDir()` | 返回按程序名称区分的用户数据目录，Android 返回应用私有数据目录 |
| `app.dataDir(true)` | 桌面便携布局，与原来的程序旁存档兼容。Android 仍用私有数据目录 |
| `app.cacheDir()` | 返回缓存目录。缓存可丢弃，不能作为唯一存档位置 |
| `app.configDir()` | 返回当前程序的配置目录。Windows 使用 APPDATA，Linux 使用 XDG_CONFIG_HOME，Android 使用应用私有数据目录 |
| `app.tempDir()` | 返回系统临时目录，Android 与 `cacheDir()` 相同。调用方负责选择不冲突的文件名 |
| `app.hasService(name)` | 按方法名查询当前宿主是否提供服务，例如 `"pickFile"`。服务存在时，具体操作仍可能失败 |
| `app.clipboardText()` | 读取纯文本。Windows 和 Android 无文本时返回空串。服务不可用或读取失败时抛出异常 |
| `app.setClipboardText(text)` | 写入纯文本，返回成功与否。文本包含内嵌 NUL 时抛出异常 |
| `app.pickFile()` | 同步选择单个已有文件。返回绝对路径，取消返回空串。服务不可用或路径无效时抛出异常 |
| `app.hasPermission(name)` | 只查询已授予的权限，例如 `"android.permission.INTERNET"`。无权限或没有查询服务时返回 false |
| `app.lifecycleState()` | 返回宿主当前状态，无生命周期服务时返回 `"unknown"` |
| `app.openUri(uri)` | 接受 http、https 和 mailto 地址。无服务或宿主拒绝时可返回 false，非法地址应处理异常 |

调用方负责按需创建可写目录。Windows 的数据和缓存优先使用 LOCALAPPDATA。Linux 优先使用绝对路径 XDG_DATA_HOME、XDG_CACHE_HOME、XDG_CONFIG_HOME，缺省时使用用户主目录下的 `.local/share`、`.cache`、`.config`。Android 由 Activity 适配器设置资源、数据和缓存路径。

```xl
if app.hasService("pickFile")
    try
        auto selected = app.pickFile()
        if selected != ""
            println(selected)
        end
    catch e
        println("文件选择失败")
    end
else
    println("当前环境没有文件选择器")
end
```

- Windows 使用 Unicode 系统剪贴板和系统打开文件对话框。Linux 需要图形会话，Wayland 使用 `wl-copy`、`wl-paste`，X11 使用 `xclip`，选文件使用 `zenity` 或 `kdialog`。读写分别探测。Linux 仅查找 PATH 中的绝对目录，通过标准输入传递文本，每次最多读取 16 MiB。无桌面时可提供命令行路径输入。
- Android 普通 Activity 支持 `created`、`started`、`active`、`paused`、`stopped`、`destroyed`。XGE 通过自己的启动、挂起、恢复和退出回调更新状态。读取的是调用时的状态，应用可能看不到短暂的中间状态。
- Android 的 `app.openUri` 通过系统 Intent 打开地址。剪贴板受[系统焦点限制](https://developer.android.com/reference/android/content/ClipboardManager#getPrimaryClip())，读到空串也可能是当前窗口无权读取。权限查询不会弹出授权框。默认 Activity 不提供同步文件选择器，普通共享库需要宿主安装服务。使用 [JNI 线程接口](https://developer.android.com/ndk/guides/jni-tips) 时，适配器按调用线程取得环境，并在使用完毕后分离由它附加的线程。

### Android 异步请求与生命周期

需要接收系统回调的应用可以 `import mobile`。扩展支持普通 NativeActivity 和 XGE。SDK 的 APK 工具会从编译计划中识别 `mobile`，检查原生桥接代码、ABI 和配套 DEX，选择 `org.xlang.mobile.MobileActivity`。没有导入该包的工程继续使用 `android.app.NativeActivity`，不附带 DEX。

在仓库根目录用本机 SDK 打包下列样例。输出路径必须尚未使用。

```powershell
$apk = ".\release\win_x64\toolchains\apk\build.cmd"
& $apk .\lib\bindings\mobile\examples\pick_text.xl --application-id org.xlang.picktext --api-level 24 -o .\build\pick-text.apk
& $apk .\lib\bindings\mobile\test\xge_activity.xl --application-id org.xlang.mobilegame --api-level 24 --graphics --permission android.permission.INTERNET -o .\build\mobile-game.apk
```

对于管理依赖的项目，可在工程目录执行 `xl pm add mobile --project app.xlp --target android_arm64 --source sdk --allow-native`。Windows 和 Linux 也能安装同一包，资源接口可用。没有移动端宿主时 `mobile.available()` 返回 false，桌面选文件可用 `app.pickFile()`。

| 用途 | 发起或订阅 | 读取和清理 |
| --- | --- | --- |
| 系统权限 | `mobile.requestPermission("android.permission.CAMERA")` | 查询 `mobile.status(id)`，处理后 `mobile.release(id)` |
| 选择文档 | `mobile.pickFile("text/plain", 1048576)` | `selected` 后通过 `mobile.filePath(id)` 读取。先保存需要的数据，再释放请求 |
| 前后台切换 | `mobile.subscribeLifecycle()` | 每帧调用 `mobile.nextLifecycle(id)` 直到返回空串。结束时调用 `mobile.unsubscribeLifecycle(id)` |
| 打包资源 | 打包时传入 `--assets 资源目录` | `mobile.resourcePath("资料/示例.txt")`、`mobile.readResource(name)`、`mobile.readResourceText(name)` |

正编号表示已受理，0 表示未受理。请求按次轮询，在 `pending` 时把控制权还给帧循环。系统取消、用户拒绝、权限未声明、文档太大和读取失败分别返回不同状态。应用主动取消可调用 `mobile.cancel(id)`，随后释放请求。Activity 重建会取消未完成的请求，订阅保留至主动取消或进程结束。

权限必须通过 `--permission` 显式写入清单。只在用户触发相应功能时请求所需的权限。文件选择使用系统文档选择器，用户选中的内容流在后台复制到私有缓存，默认上限 64 MiB，无需申请整个共享存储的读权限。详细约定见 [mobile 接口](../lib/bindings/mobile/README.md)、[Android 权限指南](https://developer.android.com/training/permissions/requesting)和[系统文档访问指南](https://developer.android.com/training/data-storage/shared/documents-files)。

### 组装和验收 mobile SDK

日常使用已安装的 SDK 即可。重新生成 SDK 时，先组装 Clang 与 APK 工具，再用以下命令生成独立目录。要求本地有 JDK 的 `javac` 或以 `--ecj` 传入 Eclipse 编译器 JAR。开发机上的 `d8.jar` 默认取自 `build/cross/android-sdk/android-15/lib`，也可通过 `--d8` 指定。将输出目录的内容按原有层次合并到对应 SDK。应用打包时只需配套 DEX，无需在用户机器安装 Java 编译器或 D8。

```powershell
python tools/stage_mobile.py --output build/mobile-overlay
python tools/test_eco_android.py
python tools/check_mobile_activity.py
python tools/check_mobile.py --vm build/dap/linux --output reports/mobile-acceptance
```

`check_mobile_activity.py` 在桌面 JVM 上运行实际 Activity 类和 JNI 桥，替换 Android 框架调用。`check_mobile.py` 使用已安装 SDK 创建三目标锁文件、离线恢复、执行 Windows 和 Linux 样例并生成四个 APK。没有 Linux 测试镜像时省略 `--vm`。可重复指定 `--case`，例如 `--case android_arm64 --case assets` 只检查 Android 包依赖和资源打包。每项检查使用独立的临时目录和缓存，结束即删除，包括生成的 APK。请为 `--output` 指定新目录，成功的检查只保留各自的 JSON 摘要。设备验收还应覆盖首次授权、拒绝、取消、选择本地与云端文档、后台恢复、旋转及重建。

### 接入 C 宿主

在应用线程首次调用 `app.*` 前通过 [C 宿主表](../src/runtime/xl_app_host.h) 注册一次，保持上下文有效至程序结束。回调同步执行，宿主负责必要的 UI 线程切换。

- 已有 [V1 混编样例](../test/eco/host.c) 继续使用 `xlAppInstallV1`。新宿主可使用 [V2 混编样例](../test/eco/host2.c) 的 `xlAppInstallV2`，设置 `base.size = sizeof(XL_AppHostV2)` 和 `base.version = 2`。
- `base.directory` 返回绝对目录，`base.hasService` 声明可用的方法。共用 `readText` 回调按名称处理剪贴板读取、选文件和生命周期状态。只实现其中一部分时应通过 `base.hasService` 说明范围。写剪贴板与查询权限使用独立回调。
- 运行时立即复制回调返回的 UTF-8 文本。指针至少保持到同一线程下次回调，空串表示空文本或取消，NULL 表示失败。

在 Windows SDK 开发机执行 `python tools/check_app_services.py --vm build/dap/linux --jni`，验证 TCC、三目标 Clang、Windows 隔离窗口站及无网络 Linux 虚拟机。省略 `--vm` 时只交叉编译 Linux。Linux 桌面工具由受控脚本模拟。可选的 `--jni` 使用 SDK 自带的桌面 JVM 检查 UTF-8、跨线程引用和线程分离。Android 普通 Activity 与 XGE 入口执行编译和链接，设备验收另行进行。

### 平台能力宏

Android 的 `process.open` 在编译期提示使用 `app.openUri`。Clang AOT 下的嵌入式编译器调用、相关类型及导入也会在检查阶段被拒绝。可以用只读宏选择代码分支。

```xl
#ifdef XL_HAS_EMBEDDED_TCC
    import "./modules/runtime.xl" as modules
#else
    import "./modules/precompiled.xl" as modules
#end
```

### Android 部署

```powershell
python tools/build_android_apk.py test/eco/app.xl --application-id org.xlang.services --api-level 24 -o build/eco/example/services-debug.apk
```

使用新的输出文件名。XGE 工程加 `--graphics`，通过 `--assets` 指定资源根。打包器验证编译计划、ARM64 ELF、SONAME、加载段对齐和系统库来源，递归收集非系统依赖。额外库可重复传 `--native-lib`。包的 `native.permissions` 需由应用逐项用 `--permission android.permission.INTERNET` 等参数确认。声明权限后仍需按 Android 运行时规则处理授权结果。此工具生成调试签名 APK。

资源按索引写入私有资源子目录，逐文件临时写入并替换。现阶段仍逐次展开，不做基于资源摘要的差量更新或过期清理。demo2 继续通过已有的 XGE 暂停回调保存进度，桌面保留程序旁的 save 目录。

## 复查与发布边界

```powershell
python -m unittest discover -s tools -p "test_eco*.py"
python tools/eco_inventory.py --probe installed --output build/eco/inventory.json
python tools/check_eco.py --inventory build/eco/inventory.json
python tools/check_eco.py --inventory build/eco/inventory.json --out build/eco/independent --isolate xhttp-client --isolate xws-group
python ide/tools/check_lsp_preprocessor.py
```

重用同一份清单前要确认编译器和包清单未变。检查工具会拒绝不同 SDK 的清单，并检查所有锁定公开包的导入结果。每个 Clang 构建计划必须恰好包含测试组所需的包与传递依赖，逐一匹配来源、版本、ABI 和依赖边。`--isolate` 可重复指定包，附加独立临时工程的原生链接检查，避免组合导入掩盖缺少的依赖。该选项会重新运行矩阵。

结果位于 `build/eco/gate/gate.json` 和 `dashboard.html`。需要 Linux 行为证据时，给 `tools/check_eco.py` 提供 `--linux-environment` 和 `--linux-runner`。后者放在命令末尾，接收可执行文件路径，转发目标输出和失败退出码。缺少运行器时跨目标只记 L3。候选包探测 `--probe candidate` 不可当作已安装范围。

以下为第三、四轮的历史矩阵和导入清单。后续新增的包另列验收记录。

| 环境 | 十个扩展测试组 | [标准库](../test/eco/stdlib.xl) | [默认目录与服务](../test/eco/app.xl) | [自定义宿主](../test/eco/host.xl) |
| --- | --- | --- | --- | --- |
| Windows x64 TCC（扩展组显式使用公共目录） | L5 | L5 | L5 | L5 |
| Windows x64 Clang | L5 | L5 | L5 | L5 |
| Debian 12 x64 虚拟机 | L5 | L5 | L5 | L5 |
| Android ARM64 Activity，API 24 | L3 | L3 | L3 | L3 |

L1 为导入检查，L2 为编译，L3 为链接，L4 为运行，L5 为列明的行为通过。组合测试只证明用例中的行为。网络组使用 TCP 回环，报文和服务组使用离线数据。未验证外部服务、真实网络环境或 Android 设备运行。仪表盘下方的扩展表单独显示导入结果。标准库用例覆盖 UTF-8 偏移与非法序列、内嵌零字节、JSON 与 XLON 往返、位宽与字节序、闰年与单调时钟、内存挂载、中文路径、文件移动、异步原子写入、限量读取和清理。

- 清单包含 213 个对外包、6 个内部包。Linux 和 Android 各有 82 个通过导入检查，含 78 个共享包、XGE、XUI、FreeType 和 YAML。其余公开包中，127 个未安装，4 个明确不支持。另有 6 个内部包未单独探测。标准库登记含重载、常量及生成片段，不能直接换算成 API 支持率。
- Windows 默认 TCC 有 205 个通过，未安装 4 个新包。`xge_shape_ex`、`xhttp.body_file`、`xhttp.client` 和旧 `xws` 未通过。显式选择公共目录时 78 个公开包均可导入。Windows Clang 有 209 个通过，未通过的为 `xge3d`、`xge_shape_ex`、`xhttp.body_file` 和 `xhttp.client`。
- `--require-zip-globals` 额外要求宿主 Clang 通过包内原始全局对象用例。当前 Windows 上该用例打印成功后仍以 1 退出，属于[已登记的原生对象退役问题](../dev/extlib_blockers/global_native_class_aot_fini.md)。需要全局 ZIP 对象的版本应使用这条检查阻止发布。
- 真机验收应使用可重复安装的调试签名，验证首次启动、资源路径、旋转、暂停、恢复、杀进程后重启、升级保留存档、权限拒绝和缺少服务的行为。APK 生成及静态检查不能代替设备端证据。
- Windows COM 与 UI Automation 仍限定 Windows。独立的 `clipboard` 扩展仍缺少 Linux 和 Android 实现。网络、图形交互以及标准库其余未审计项继续逐项登记。
