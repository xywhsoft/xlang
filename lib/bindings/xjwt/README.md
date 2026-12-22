# xjwt 源码候选

此目录使用 [XRT 基线](../../../dev/extlibs/xrt-integration/upstream.json) 中未经修改的 `xjwt.h` 和许可证。编译单元只启用 XJWT 实现，XRT Core 的符号由宿主或最终链接提供。当前声明和资源方法覆盖上游 24 个函数，两条解码入口保留可选的算法与 `kid` 输出。

## 运行本地例子

安装配套的扩展包后，从 SDK 根目录运行以下命令。直接测试仓库源码时，将 `XLANG_PACKAGE_PATH` 设为 `lib/bindings` 的绝对路径，使用配套的 `xl` 运行 `lib/bindings/xjwt/examples/` 中的文件。

```sh
./xl run extlibs/xjwt/examples/sign_and_verify.xl
./xl run extlibs/xjwt/examples/require_issuer_and_audience.xl
```

以下范例全部离线运行，签名用的字符串仅为本地演示数据。可以将上方命令末尾的文件名换成任一范例。

| 范例 | 观察内容 | 输出 |
| --- | --- | --- |
| [签名和验证](examples/sign_and_verify.xl) | 验证后读取主体 | `account-42` |
| [检查签发者和受众](examples/require_issuer_and_audience.xl) | 验证时传入预期的签发者和受众 | `example-service` |
| [读取已验证的头部](examples/inspect_verified_header.xl) | 验证后读取算法和密钥编号。单独解码不做签名校验 | `HS256 demo-2026` |
| [重现有效期边界](examples/check_time_window.xl) | 用显式时间检查本地构造的声明，捕获过期错误 | `valid at 1059, expired at 1060` |
| [写入定长缓冲区](examples/read_claim_into_buffer.xl) | 为结尾零字节留出空间，字段缺失时检查返回值，避免读到旧内容 | `department absent` |
| [复用声明模板](examples/reuse_claims_template.xl) | 为同一模板分别设置主体和编号，确认原值保持不变 | `sample-01 sample-02` |
| [读取默认配置](examples/use_config_defaults.xl) | 读取初始化值，签发时明确指定 60 秒有效期，验证后核对时间差 | `HS256 60` |
| [同一声明与两种 HMAC 算法](examples/sign_hmac_variants.xl) | 检查已验证样本的算法，确认输入保持原值 | `HS384 HS512` |
| [按编号选择公钥](examples/verify_key_set.xl) | 两个签发样本共用一组公开测试密钥，按各自的 `kid` 选择并验签 | `oak pine` |
| [复用公钥](examples/reuse_public_key.xl) | 解析一次公钥，验证两份离线样本，关闭后继续读取已验证的声明 | `maple cedar` |

公钥集范例只内含公开测试数据。它显式指定回放时刻，以便演示样本过期后仍能离线复验。正常运行时可省略时间覆盖。`lastError()` 反映当前执行上下文，处理 xlang 异常时使用捕获到的错误域和错误码。四个基于 PEM 的签发入口另由 `test/pem_and_claims.xl` 使用仓库测试数据运行，运行包无需包含测试私钥。

用实际编译器验收可运行 `python tools/check_xjwt.py --xl release/win_x64/xl.exe --out <新的验收目录>`，Linux 将编译器参数改为 `release/linux_x64/xl`。

在带有实际编译器与 SDK 的隔离运行树中执行 `python tools/stage_xrt_source_package.py xjwt --package-root <隔离运行树>/extlibs`。用同一运行树的 `xl` 和 `--default-package` 运行上述验收脚本，验证默认导入。`tools/check_xjwt_artifacts.py` 接受同样的 `--xl` 和 `--out` 参数，使用 GCC 和 `ar` 验证静态归档联接，并通过本地宿主验证使用 `xjwt` 的下游共享模块。 [源码交付候选回执](../../../dev/release-materials/provenance/xrt-xjwt-source-delivery-20261204.json)

## 原生安装包

使用与实际编译器配套的 SDK 构建 DLL 或 DSO 和静态归档。以下命令将 Windows 候选写入隔离运行树，Linux 使用相同的参数结构和该平台的配套 SDK。

```powershell
python tools/stage_xjwt_dynamic.py --with-static --sdk release/win_x64/include --package-root <隔离运行树>/extlibs --out <新的原生构建目录>
python tools/check_xjwt.py --xl <隔离运行树>/xl.exe --default-package --combined-linkage auto --out <新的验收目录>
python tools/check_xjwt_variants.py --xl <隔离运行树>/xl.exe --out <新的切换验收目录>
```

平台动态库导出上游 24 个 JWT 入口和一个版本化的宿主绑定入口。动态库初次使用时解析实际宿主的 XRT 地址，校验目标 ABI、布局和配套头文件指纹。绑定失败不会发布部分结果，重复绑定必须解析到同一批地址。所有对象、诊断和分配仍由宿主 XRT 管理。动态库内部的 XRT 调用多一次间接调用，已有的结果和资源适配仍由语言包编译。Windows 独立程序使用同目录的 DLL，Linux 验收通过 `LD_LIBRARY_PATH` 指定同目录的 DSO。 [动态交付候选回执](../../../dev/release-materials/provenance/xrt-xjwt-dynamic-candidate-20261204.json)

统一安装包使用同一份 xlang 声明。默认 JIT 选择动态库，默认 AOT 选择静态归档。`--native-linkage dynamic` 和 `--native-linkage static` 可以显式切换。静态归档直接调用程序的 XRT，并启用链接节回收；它的初始化调用只返回成功状态。产物缺失或变体身份不匹配时，编译器会报错。完整验收可以分别使用 `--combined-linkage static` 和 `--dynamic-package`。 [统一安装包回执](../../../dev/release-materials/provenance/xrt-xjwt-unified-native-candidate-20261204.json)

验收覆盖七种签发算法、配置字段覆盖、错误密钥、输入不变、时钟容差、缺失和显式空 `kid`、精确选钥、解码输出回滚以及调用方缓冲区截断。公钥和 JWKS 测试还覆盖工作线程的共享验签和关闭。专用分配失败测试逐点覆盖配置签发、header 解码及两种资源工厂，并核对存活分配和无效释放计数。PEM 和 JWKS 测试数据来自本基线的 `extlibs/xjwt/tests/test_keys.h` 中的 `K_RSA_PRIV`、`K_RSA_PUB`、`K_EC_PRIV`、`K_EC_PUB` 和 `K_JWKS`。

## 当前合同与待验收项

- 签发的 claims 使用 `json.parse` 生成的 XRT JSON 对象。一步式签发结果由 `@owned` 接管同一份 XRT 分配，并读到 NUL 来取得长度。`sign` 在栈上准备 `xjwtconfig`，原生适配函数传出原 token 和长度，再由语言接管。上游只输出 Base64url ASCII 和点，采用现有的可信 UTF-8 接管。
- 默认验签传入 C 的空 `xjwtcheck*`。显式校验参数由编译器在栈上构造同一个原生结构，借用字符串贯穿调用期。头文件别名让默认调用与栈上描述结构使用各自的编译期映射，最终链接到同一个上游符号。验签成功接管 `xvalue*`。失败沿 xlang 的外部调用错误路径传播，`catch` 的异常对象保留原始域 `xrt.jwt` 和错误码。`lastError()` 直接读取当前 XRT 槽。异常接管诊断后应读取捕获的异常对象。
- `decodeHeaderDetails` 让上游校验并输出 `kid`，释放上游为 C 调用者分配的字符串，并保留 header 中已经存在的 XRT 字符串引用。返回的 `kid` 是承载字符串或 null 的 `var`，独立于 header 引用的生命周期。该路径增加一次字段查找和引用保留。
- `claimString` 使用 `Buffer.len()` 作为可写范围，保留上游的截断、补 NUL 和正常 false 返回。传入空缓冲区得到 false。
- `Key` 和 `Jwks` 由各自的工厂接管原生指针，受 xlang 资源控制记录管理。复制语言句柄共享同一个原生资源，调用 `close()` 后现有别名无法再验签。工厂将原生指针返回映射为状态和输出，验签直接调用上游函数并使用外部资源调用作用域。
- `algName` 将原生借用字符串复制给 xlang，未知算法编号返回 null。

| 上游入口 | 绑定状态与待核对合同 |
| --- | --- |
| `xjwtHs256`、`xjwtHs384`、`xjwtHs512` | 已验证直接调用和 token 所有权承接 |
| `xjwtVerify` | 已验证默认检查、带 `xjwtcheck` 的调用、成功结果和错误域 |
| `xjwtAlgName`、`xjwtAlgParse` | 已验证有效和未知算法的结果 |
| `xjwtRs256`、`xjwtRs384`、`xjwtRs512`、`xjwtEs256` | 已验证 PEM 签发和验签 |
| `xjwtCheckInit`、`xjwtConfigInit`、`xjwtSign` | 精确 C 记录默认初始化，栈上配置签发及失败回滚 |
| `xjwtKeyParse`、`xjwtKeyFree`、`xjwtVerifyKey` | 解析、验签、分配失败回滚、共享和关闭 |
| `xjwtDecode`、`xjwtDecodeHeader` | 可选算法和 `kid` 输出，缺失与空值，附加输出的所有权和失败回滚。解码结果只用于查看内容 |
| `xjwtClaimsValid`、`xjwtClaimString` | 已验证条件与时间边界、错误传播，以及调用方缓冲区和正常 false |
| `xjwtLastError` | 直接读取当前 XRT 错误槽，语言异常对象提供调用失败的原诊断 |
| `xjwtJwksParse`、`xjwtJwksFree`、`xjwtVerifyJwks` | 解析、匹配显式 `kid`、分配失败回滚、共享和关闭 |

`xjwtcheck` 的字段是 `Issuer`、`Audience`、`NowOverride`、`ClockLeeway`。时间单位是秒。`xjwtconfig` 的字段是 `Alg`、`KeyPem`、`KeyId`、`Issuer`、`Audience`、`Subject`、`ExpireSeconds`、`Jti`。验收程序会核对全部 22 个版本、算法和错误码常量。当前上游头无回调声明。

## 手写 C 对照

在实际编译器上执行 `python tools/check_xjwt_bench.py --xl release/win_x64/xl.exe --out <新的基准目录>`。Linux 将编译器参数改为 `release/linux_x64/xl`。每个模式在同一进程中对照同一份 XRT、相同输入和结果的配置签发、HMAC 验签、header 解码、公钥解析与释放。每对热测量交替执行顺序，另外记录各路径的首次测量和 128 次调用的堆分配。首次测量发生在准备共享 token 之后，测到的是该调用路径的首次使用。

| 工作负载 | xlang / 手写 C 热路径中位数范围 | 128 次调用的额外分配 |
| --- | ---: | ---: |
| 配置签发 | 1.01–1.16 倍 | 1，语言循环在批次入口准备可空密钥 |
| HMAC 验签 | 0.95–1.15 倍 | 0 |
| header、算法和 `kid` | 1.05–1.29 倍 | 0 |
| 公钥解析与关闭 | 1.25–1.60 倍 | 256 |

公钥解析与关闭保留原生工厂适配、控制记录、句柄准入和关闭作用域。带附加输出的解码保留一次状态和输出适配，以及结果引用接管。现有 `@c_pack` 与 `@owned` 的组合和带输出参数的拥有指针返回仍有通用互操作限制。表中的测量对应源码包。 [接口及成本回执](../../../dev/release-materials/provenance/xrt-xjwt-api-and-cost-candidate-20261204.json)

用基准脚本的 `--dynamic-package` 或 `--static-package` 选项可以核对统一包中的对应产物。两端均让手写 C 和 xlang 调用同一份原生实现。动态包公钥解析与关闭在热路径为手写 C 的 1.06–1.64 倍，每 128 次额外分配 256 次。测量从包初始化之后开始，首次动态绑定的 62 次符号查询另行记录。正式运行树安装仍待验收。 [动态交付候选回执](../../../dev/release-materials/provenance/xrt-xjwt-dynamic-candidate-20261204.json) · [统一安装包回执](../../../dev/release-materials/provenance/xrt-xjwt-unified-native-candidate-20261204.json)

### 复用时的分配和释放

对照程序使用测试目录里的离线样本。用下面的命令分别测量签发前准备好可空参数、复用已解析的公钥、复用已解析的密钥集。传入 `--static-package` 或 `--dynamic-package` 可以测试配套的原生包，每次使用新输出目录。

```powershell
python tools/check_xjwt_bench.py --reuse --xl release/win_x64/xl.exe --out build/xjwt-reuse
```

测试会比较两端 128 次调用的分配、释放及重新分配次数，检查热循环结束时没有遗留对象。另在解析、显式关闭及离开函数后分别读取内存计数。公钥与密钥集可在一批验证中反复使用，最后一次验证后再关闭。关闭将使所有别名失效。示例的固定时间只为重复演示离线数据，实际请求使用默认时间。
