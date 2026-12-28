# xacme

初次使用可从[八个离线练习](examples/README.md)开始。
以 XRT XACME 为准的类型化 OOP 绑定。旧 `acme` 包、示例和设计稿已删除，不保留兼容接口。
协议、JWS、TLS、五家 DNS provider、Store 和 Obtain 均直接使用上游实现。
快照提交及校验值见 [source.json](upstream/source.json)，43 个公开函数的映射及
38 个业务常量见 [api-map.json](api-map.json)。快照只包含 XACME，没有第二套 XRT 核心。
快照直接使用 Git 对象的原始字节。许可证和依据 XRT 内部头生成的绝对截止时间 UDP 等待声明均随快照记录。

[按名称查询](examples/find_provider.xl)使用 `DnsProvider.IndexOf(name)`。输入当前运行库内置服务商的完整标识，区分大小写。找到时返回从零开始的索引，找不到或输入为空时返回 `-1`。不会访问 DNS、读取凭据或调用自定义回调。索引随构建启用的服务商变化，请保存名称。使用此方法需要包含 `xl6AcmeProviderIndexV1` 的编译器和运行库。仍可用 `Count()` 和 `ProviderId(index)` 枚举服务商。

查询时只借用名称的字节和长度，字符串变量和直接写入的字面量都能使用。内嵌零字节会参与比较，`"cf\0x"` 不会匹配 `"cf"`。如果名称不变且需要反复使用索引，可以在循环前查询一次。

`Store.LoadCertCa` 返回 `string?`：没有 CA 溯源时是正常的 null，文件系统等
真实错误仍通过异常传播；非空返回直接接管 XRT 分配。`test/provenance.xl`
覆盖无溯源、已有溯源和读取错误，不需要 CA 或 DNS 服务。

```xl
import xacme

auto config = xacme.ClientConfig()
config.Account.DirectoryUrl = xacme.XACME_DIRECTORY_LE_STAGING
config.Account.ContactEmail = "admin@example.com"
config.TimeoutMs = 30000
config.IssueTimeoutMs = 120000
auto credentials = xacme.CfConfig()
credentials.ApiToken = env.get("CLOUDFLARE_API_TOKEN") ?? ""
auto dns = xacme.DnsProvider.Cf(credentials)
auto client = xacme.Client.Create(config)
try
    auto chain, key = client.Issue(["example.com", "*.example.com"], dns)
    println(chain)
    xacme.Store.SaveGrant("./cert-store", "example.com", chain, key,
        config.Account.DirectoryUrl)
finally
    assert client.Cleanup()
    assert dns.Unit()
    assert xacme.CleanupPending(5000) == 0
end
```

此示例申请证书并修改 DNS，域名和凭据须由调用者配置。网络操作与 C API 一样同步阻塞。

* `Client.Create/AccountPem/Issue/IssueEx/IssueStored/Revoke/Rollover/Deactivate/Cleanup`
  对应同名 `xrtAcmeClient*`。配置字段去掉 C 字段的 `s/p/u/i` 前缀；
  `Account.Eab.Kid/Hmac` 对应 EAB。三个配置构造器的默认值与上游 Init 的全零语义一致。
* `DnsProvider.Ali/Cf/Tencent/Aws/Huawei(config)` 创建内建 provider，每家均有对应配置类。
  `Add/Remove/Propagate/Validate/Id/Caps/Unit` 提供实例操作，`Count/ProviderId` 提供枚举。
  Endpoint 为空时采用上游默认地址。域名列表保留条目顺序及重复项，16 个不同域名的限制由上游执行。
  Unit 释放本地上下文，不删除云端 TXT 记录。
* `DnsProvider.Custom(id, add, remove[, propagate])` 接受 `func(string,string) as bool`。
  包内完成 xcall 绑定、异常传递和闭包追踪；提供传播回调时自动设置能力位。
  回调同步执行。返回 false 会使操作抛出异常，回调直接抛出的异常会传给调用者。失败后由应用决定是否重试，库不会自动重放 DNS 写操作。
* `Store.SaveAccount/LoadAccount/SaveCert/LoadCert/LoadCertCa/SaveGrant/LoadGrant/ListDomains/NeedRenew`
  直接调用上游存储接口。root 显式传入；原子版本发布、通配符编码和 ListDomains 的
  capacity 语义与 C 一致。
* `Obtain(config, domains, dns)` 返回链、私钥、是否续签。ObtainConfig 另有 StoreRoot 和 RenewalDays。
* 创建 Client、内建 provider 或调用 Obtain 时，可以增加一个 `NetEngine` 参数借用宿主引擎。
  适配器保留真实运行时拥有者，并在每次调用期间建立引擎使用域。引擎显式 close 后，
  新操作拒绝访问，清理仍可继续；不接受无生命周期保证的裸 point。

`AccountPem/LoadAccount/LoadCert/LoadCertCa` 通过 `@owned` 直接接管为普通 string。
三个 Store 读取方法直接声明上游 C 函数；AccountPem 保留必要的资源检查入口。
接管不复制载荷、不分配 C owner；之后遵循普通 string 的值语义。
Issue、IssueEx、LoadGrant 返回
`(cstring,cstring)`；IssueStored 和 Obtain 返回 `(cstring,cstring,bool)`。产物通过 xrtFree
接管，原指针不会为返回、typed 局部别名、只读比较或输出而复制。双结果使用临时原生拥有者，
任一接管步骤失败时仍会释放其余产物。写入、var、容器和类字段按语言既定规则物化。
传入 C 的普通字符串与 cstring 均检查内嵌 NUL 后借用原字节；配置和域名数组使用显式数据快照。
Provider ID 是普通短 string，具有独立拥有的存储。

普通操作失败会抛出携带原始 xerror 的语言异常，保留 kind/domain/code/cause 和无诊断的失败状态。
Cleanup/Unit 返回 bool：false 保留原生拥有权，实例此后只能继续清理。
自动析构遇到未退休资源时，将拥有者及依赖保留在常驻队列中。
`CleanupPending(timeoutMs)` 返回剩余数量，0 才表示完成；0 毫秒只做一次非阻塞轮询，
-1 表示持续等待。它同时处理上游失败构造/Obtain 的队列与已交付实例析构后的队列。
没有后台清理线程。同一实例的重入或并发操作会被拒绝。

原生适配器通过可选常驻运行时组件接入，具有明确的句柄策略、资源图、准备和完成阶段。
resolver、私有 engine、借用引擎拥有者和语言回调均进入真实依赖图，不会被当成叶子资源。
编译器按实际依赖选入组件；源码更新后须重建 xlang 编译器/运行库。
内置 XRT 与上游 XACME 统一使用毫秒超时合同，直接调用原生接口。

`TimeoutMs` 是单次 HTTP 交换的总预算，`IssueTimeoutMs` 是单次签发工作阶段的总预算。
`TimeoutMs` 的 0 使用上游 30 秒默认值，-1 表示不限时。
`IssueTimeoutMs` 的 0 或 -1 表示不限时。签发工作预算包括内置 DNS 操作和传播探测。
同步宿主回调自行限制阻塞时间，原生库会在回调返回后检查期限。TXT 清理和引擎退场使用各自的预算。

验证使用本地模拟 CA/DNS，无需云凭据：

```powershell
pwsh tools/build_xlir_public_source_driver.ps1 -Directory build/xacme-driver
python tools/check_xacme.py --directory build/xacme-check --xrt "$env:XRT_SOURCE_ROOT" --driver build/xacme-driver/public_source.exe
```

Linux 使用源码构建的 CLI：

```sh
python3 tools/check_xacme.py --directory build/xacme-check --xrt /path/to/xrt --cli release/linux_x64/xl
```

门禁覆盖原生 OOM 回滚、借用引擎、未完成清理重试、指针转移、自定义回调、模拟签发与存储，
以及基础调用、PEM 使用、保留全局资源和回调时的模块退役的 JIT/AOT 路径。
刷新上游使用 `python tools/sync_xacme_upstream.py --xrt /path/to/xrt --ref <XRT-commit>`，随后重新跑全部门禁。

本轮源码验收记录见 [xacme_xrt_binding_acceptance.md](../../../docs/xacme_xrt_binding_acceptance.md)。

隔离重建的 Windows 和 Linux 运行树均通过默认导入、六组 JIT 和独立 AOT 用例及下游共享模块验收。`check_xacme.py` 使用 `--cli` 和 `--default-package` 验证配套运行树。 [Windows 回执](../../../dev/release-materials/provenance/xrt-xacme-default-win-candidate-20261204.json) · [Windows 共享模块回执](../../../dev/release-materials/provenance/xrt-xacme-shared-consumer-win-20261204.json) · [Linux 回执](../../../dev/release-materials/provenance/xrt-xacme-default-linux-candidate-20261204.json)

[循序练习](examples/README.md)涵盖服务商枚举、配置、回调、传播检查、证书来源、成对更新和按目录保存账户。最后一课演示读取已有账户。
