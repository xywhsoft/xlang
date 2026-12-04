# XRT 扩展接入 xlang

首批接入以 2026-12-04 核对的远端 XRT `6e0bc21385900fb65de37a00012e2a8673c80d60` 为起点。当前基线是本地 XRT 主线的 `8ff3dda72a75c44a2b47b8305e894cd1989cade3`，含 `xjwt` 的 PEM 格式回退修复和 `xoauth2` 的成功响应诊断修复。范围为 `extlibs` 中的 25 个独立产品。宿主使用的 XRT Core 和 `xruntime` 不计入接入数量。

[上游基线](../dev/extlibs/xrt-integration/upstream.json) 记录产品源码树 ID、模块清单、实现及声明头、许可证的 SHA-256，以及依赖和非 `implemented` 模块。校验读取 Git 对象里的原始字节，工作区未提交改动和换行设置不影响结果。接入某个产品前和交付前分别复核上游增量。

```powershell
python tools/snapshot_xrt_extlibs.py --xrt D:/GIT/xrt --ref 8ff3dda72a75c44a2b47b8305e894cd1989cade3 --check
```

## 产品与首轮工作顺序

依赖列表示上游声明的产品清单关系。构建时按所选模块的 `depends` 求实际闭包。例如 `xoauth2` 的 OIDC 模块使用 `xjwt`，`xtp` 的 WebSocket 和 XRUDP 传输模块各有自己的依赖。

| 批次 | 产品 | 上游扩展依赖 | xlang 起点 |
| --- | --- | --- | --- |
| 1 | `xjwt` | | 候选覆盖 24 个函数，有分配失败与手写 C 对照证据。隔离运行树的默认导入、静态归档联接和下游共享模块通过验证。正式交付待完成 |
| 1 | `xoauth2` | `xjwt` | 基础源码候选覆盖 PKCE、授权码、刷新、用户资料及与 `xjwt` 的 OIDC 组合。预设、回调、完整的传输生命周期及交付待验收 |
| 1 | `xacme` | | 最新快照在隔离目录匹配 43 个公开函数及 38 个常量。双端通过宿主适配器编译探针。更新绑定、联接、行为和成本待验收 |
| 2 | `xhttp` | | 核对现有核心包与 `xhttp.*` 导入 |
| 2 | `xhttp-policy` | `xhttp` | 建独立包，核对策略覆盖 |
| 2 | `xhttp-client` | `xhttp`, `xhttp-policy` | 核对旧 `xhttp.client` 导入和兼容迁移 |
| 2 | `xhttp-server` | `xhttp` | 建独立包，核对宿主服务端能力 |
| 2 | `xws` | | 核对旧 `xws` 的核心、连接及组功能归属 |
| 2 | `xws-client` | `xws`, `xhttp-client` | 接入拆分后的客户端 |
| 2 | `xws-group` | `xws` | 接入拆分后的组管理 |
| 2 | `xws-server` | `xws`, `xhttp-server`, `xws-client` | 接入拆分后的服务端 |
| 3 | `xmail` | | 核对旧 `xmail` 的 MIME 与协议边界 |
| 3 | `ximap` | `xmail` | 从旧组合包迁移 IMAP |
| 3 | `xpop3` | `xmail` | 从旧组合包迁移 POP3 |
| 3 | `xsmtp` | `xmail` | 从旧组合包迁移 SMTP |
| 4 | `xcron` | | 核对并替换旧 `crontab` |
| 4 | `xmqtt` | | 核对并替换旧 `mqtt` |
| 4 | `xredis` | | 核对并替换旧 `redis` |
| 4 | `xrpc` | | 按模块核对客户端和双向通信 |
| 4 | `xrudp` | | 独立验证可靠传输和资源退场 |
| 4 | `xssh` | | 升级现有源码绑定并补齐接口 |
| 4 | `xtp` | `xws`, `xrudp` | 按传输模块验证，覆盖 TCP、TLS、WS 和 XRUDP |
| 5 | `xllm` | | 独立语言包和离线 provider 测试 |
| 5 | `xllm-session` | `xllm` | 独立会话 API 与生命周期验收 |
| 5 | `xwork` | `xllm-session`, `xhttp-client` | 验证工作流与依赖组合 |

`xjwt` 已在 Windows 和 Linux 的隔离运行树从源码归档解包，经默认导入运行五组 JIT、独立 AOT 验收和两个教学示例。两端另验证了静态原生归档版和使用 `xjwt` 的下游共享模块。独立的原生动态扩展以及正式运行树安装仍待验收。 [接口及成本回执](../dev/release-materials/provenance/xrt-xjwt-api-and-cost-candidate-20261204.json) · [源码交付候选回执](../dev/release-materials/provenance/xrt-xjwt-source-delivery-20261204.json) · [xjwt 候选说明](../lib/bindings/xjwt/README.md)

`xoauth2` 的 Windows、Linux 源码候选验证覆盖授权码交换、刷新、Bearer 用户资料及与 `xjwt` 组合的 JWKS 验签。测试使用回环 HTTP，无外部账户和凭据。正式交付前需要补齐服务商预设、回调与传输合同、故障、成本和联接验收。 [回环候选回执](../dev/release-materials/provenance/xrt-xoauth2-loopback-candidate-20261204.json) · [xoauth2 候选说明](../lib/bindings/xoauth2/README.md)

现有 Windows `xacme` 包记录的是 `2d1c55d7`。把旧包复制到隔离目录后，`tools/sync_xacme_upstream.py --xrt D:/GIT/xrt --ref 8ff3dda72a75c44a2b47b8305e894cd1989cade3 --package <隔离包目录>` 可恢复最新提交的头、模块清单及许可证。`tools/check_xacme_api.py --package <隔离包目录> --write` 更新隔离包的映射，去掉 `--write` 再检查。新版的 DNS 等待使用 `__xrtNetUdpReceiveWait` 接受原生绝对截止时间。编译探针向隔离包引入从 XRT 内部声明读取的签名，在 Windows 和 Linux 编译了宿主适配器。独立联接和期限语义待验收。

## 验收

每个产品沿用 [XGE3 验收状态](xge3-xui3-full-coverage-plan.md) 从合同审查、声明、ABI 和运行验证推进到实际交付。候选包和已有版本分别记录。只有更新到基线并通过适用验收的包计入交付。

1. 逐项比对权威头文件。覆盖函数、类型和结构布局、字段、常量、回调，以及可选模块和平台声明。保留空指针、空值、错误、时限单位以及所有权约定。
2. 接入复用权威实现并与宿主共用一份 XRT Core。优先直接声明和编译期映射。决定公开类型、对象方法、释放方式及旧包的对应关系后，再切换默认发布包和文档。
3. 用相同版本、工作负载和运行条件的手写 C 比较冷热路径。核对额外分配、拷贝、扫描、函数调用、同步、所有权记账和失败清理。签名通过或数据未拷贝只证明对应路径。
4. 用实际 Windows 和 Linux 编译器分别验证 JIT 与独立 AOT、适用的静态或动态链接、错误和资源生命周期。记录测试二进制、来源与哈希。每个扩展提供由浅入深的可运行示例，错误、分配失败和性能测试放在独立目录。
5. 默认运行树的交付证据写入 `dev/release-materials/provenance/`。候选验证在独立目录执行。旧包的更新、移除或名称迁移随对应产品验收一起进行。
