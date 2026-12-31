# xhttp-policy

`import "xhttp-policy" as policy` 载入独立的 HTTP 策略包。重定向和重试规则复用 XRT 上游实现。重定向结果是 `xhttp.HttpRequest`，可以继续准备或发送。

`RetryPolicy.statusDefault(status)` 判断状态是否在默认临时失败集合中。`backoff(base, maximum, retry)` 使用由调用方选定的统一时间单位，序号从零开始。上限必须非零，基数不能大于上限。

先判断 503，再按毫秒计算退避时间。示例使用 100 毫秒基数和 1600 毫秒上限，序号 3 得到 800 毫秒。 [计算重试延迟](examples/choose_retry_delay.xl)

`RedirectPolicy.defaults()` 返回原生标志和十跳默认值。`request(source, status, location, flags, outcome)` 生成独立下一跳请求。显式空 fragment 会阻止继承原片段。跨源跳转按默认规则去掉凭据，HTTPS 降级和无法重放正文的跳转会被拒绝。

`RedirectOutcome` 可在多个调用间复用。它记录上次调用的原生状态和错误，策略拒绝返回 null。需要传播原生错误时调用 `raiseCause()`。输入请求和成功生成的请求分别由各自的调用方关闭。

下一跳可传入字符串或原始字段字节。示例处理 POST 收到的 303，生成独立 GET 请求并继承 fragment。 [准备下一跳请求](examples/prepare_a_redirect.xl)

## Cookie Jar

`CookieJar.storeUrl()` 和 `buildUrl()` 使用当前时间和普通同站 HTTP API 语义。完整的存储和发送入口接受显式标志、URL、分区键与 XRT `xtime` 毫秒值。调用方提供 SameSite、顶层导航和安全方法事实。`set()` 可直接接收由 `xhttp.parseSetCookie()` 解析的对象。策略拒绝通过状态和原因返回，运行时错误沿用 XRT 诊断。 [保存会话 Cookie](examples/remember_a_cookie.xl)

`storeHeaders()` 和 `storeResponse()` 逐条处理 Set-Cookie。`CookieStoreReport` 保留处理失败前已经提交的计数。`apply()` 和 `applyRequest()` 设置当前 Cookie 字段，选不到条目时清除已有字段。给请求或响应对象使用时，字段容器只在调用期间借用。 [从响应接收到下一跳请求](examples/copy_response_cookies_to_a_request.xl)

`writeInto()` 和 `writeUrlInto()` 可以只查询大小，也可写入复用的 Buffer。`CookieWriteSize` 保留原生写入长度，缓冲区不足时仍可读取所需大小。`build()` 和 `buildUrl()` 返回拥有的字节。Jar 按原生规则匹配安全属性、分区和 Path。

用 `writeUrlInto()` 重试时，应先把 Buffer 的可写长度调到 `size.size`。长度不足时原内容保持不变。复用同一缓冲区查询其他路径时，如果这次写入长度为零，旧字节仍可能保留。只消费本次返回的有效长度。见[缓冲区和路径边界测试](test/cookie_jar_contract.xl)。只有实际写出更新访问时间。

`retain()` 取得独立的原生引用。`snapshot(now)` 返回拥有型快照，可以在清空或关闭 Jar 后读取。语言配置可设置限额和时间窗口。需要限制域名范围时，用 `CookieJar.open(config, isPublicSuffix)` 注册公共后缀检查函数。它只在回调期间提供 `CookieDomain`，可用 `text()` 复制规范化后的域名，也可以直接用 `equals(expected)` 按字节比较。传入小写的完整域名，比较时区分大小写。多次匹配同一域名时，可在创建回调前准备好字符串并在闭包中复用。返回 true 会拒绝该域，回调抛出异常时也按公共后缀处理。请在回调内复制需要长期保存的文本。

所有 Jar 引用共享同一个策略，最后一个原生引用释放时才释放闭包。跨线程使用时，请同步回调访问的可变状态。不要在回调中操作同一个 Jar。[离线演示公共后缀检查](examples/public_suffix.xl)使用保留域名，实际策略需由应用提供。

[同进程对照](bench/guard_workload.xl)分别测量创建带回调的 Jar、复用 Jar 并直接比较域名、复用 Jar 并先复制域名。Windows x64 上，每组执行 128 次，记录到的 XRT 分配次数如下。两种链接方式、JIT 和独立程序的结果一致。计数包含 Cookie 解析等原生操作，不代表耗时。

| 操作 | 手写 C | xlang |
| --- | ---: | ---: |
| 每次创建并关闭 Jar | 128 | 768 |
| 复用 Jar，在回调内用 `equals(expected)` 拒绝指定域名 | 128 | 128 |
| 复用 Jar，先用 `text()` 复制再比较，C 仍直接比较 | 128 | 384 |

频繁检查时可复用同一个 Jar 和预先准备的域名字符串。只有需要在回调结束后继续使用域名时才复制它。

## 缓存保存与复用

`CachePolicy.storeInput()` 以请求方法、响应状态和共享模式初始化原生判断所需的标志。调用 `storePlan()` 时传入同一个方法及所得的 `CacheStoreFacts`，必要时补充授权、完整性或 Range 支持标志。方法字节只在每次原生调用期间借用。

`CachePolicy.usePlan()` 根据已经选中的候选、请求与响应指令、年龄和新鲜期，返回转发、复用、重新验证或 504 的处理决定。`useInput()` 初始化匹配、表示可用、时钟和状态等事实。保存和复用结果都保留原生原因及动作位，由调用方执行相应动作，例如写入 `Age`、移去字段或重新验证。 [决定是否复用缓存响应](examples/decide_whether_to_reuse_response.xl)

## 缓存验证、更新与失效

`CacheValidation.plan()` 接收已经完成请求匹配的候选，按相同下标传入响应头、接收时间和条目标志。接收时间采用 XRT `xtime` 毫秒。完整请求可生成 ETag 和修改时间，部分条目须覆盖所请求范围才能为 Range 请求贡献 ETag。`writeETagsInto()` 可查询大小或把去重后的 `If-None-Match` 值写入 Buffer。候选字段在调用期间借用。 [准备条件缓存请求](examples/prepare_conditional_cache_request.xl)

`evaluate()` 应用缓存侧的条件请求规则，`ifRange()` 返回强 ETag 或原生日期验证器的选择结果。`select304()` 可先查询匹配类型与数量，再用 `count * indexWidth()` 字节的 Buffer 接收零起始下标。通过 `selectedIndex()` 读取已写出的条目。强验证器可选择多个候选，弱验证器选择最新的匹配项。`head()`、`fieldUpdate()` 和 `fieldStore()` 给出更新或保存动作。 [选择 304 后要更新的候选](examples/select_304_cache_entries.xl)

`CacheInvalidation.next()` 按线路顺序给出成功写请求的目标 URI 和可失效的同源位置。返回的引用字节拥有独立存储。`writeInto()` 通过原生 URL 解析把候选转成去除 fragment 的绝对 URI。列表、下标和失效 URI 写入在容量不足时保留 Buffer 原内容。 [列出可失效的缓存 URI](examples/list_cache_invalidation_targets.xl)

从SDK 根目录用已安装 `xhttp` 和 `xhttp-policy` 的 `xl` 运行这些示例。

```sh
./xl run extlibs/xhttp-policy/examples/prepare_conditional_cache_request.xl
./xl run extlibs/xhttp-policy/examples/select_304_cache_entries.xl
./xl run extlibs/xhttp-policy/examples/list_cache_invalidation_targets.xl
```

三个示例分别输出一个去重后的 If-None-Match 值、应更新的候选下标 1，以及两个同源失效 URI。

Windows 和 Linux 的静态与动态候选使用同产物手写 C 对照，各取五组 20,000 次的中位数。生成验证计划为 C 的 4.68–7.71 倍，选出并写入 304 更新下标为 3.30–4.61 倍，两项每组各多 40,001 次分配。缓存侧条件求值为 1.32–1.98 倍，取得独立的首个失效引用为 3.31–3.53 倍，解析相对失效 URI 并写入 Buffer 为 2.30–4.35 倍。这三项每组各多一次 XRT 堆分配，五项重分配次数均与 C 相同。 [缓存验证候选回执](../../../dev/release-materials/provenance/xrt-xhttp-policy-cache-validate-candidate-20261205.json)

## 缓存范围与片段

`CacheFragments.input()` 用上游初始化器生成事实记录。补充 HTTP 状态、接收时间、实际收到的正文字节数和完整性标志后，调用 `plan()`。普通 200 和单段 206 传入响应头。multipart 的每个 part 另外传入 part 头，`Content-Range` 从 part 头读取。`STORE` 表示片段结构可保存，调用方先完成缓存键、`Vary` 和缓存资格判断，再按 `Actions` 处理字段。`SKIP` 附带可组合的原因位。

片段计划、裸区间和合并计划都是值记录。`valid()`、`complete()` 和 `combine()` 在调用期间借用与该片段匹配的响应头。`combine()` 接受同一缓存键及 `Vary` 变体的已存片段，按区间起点排序，并行传入响应头与片段记录。结果含零起始替换下标、删除数量、结果数量、完整性和更新动作。`HeaderIndex` 指向储存条目，等于 `incomingHeaderIndex()` 时使用新响应头。合并动作由存储层执行。

`CacheCoverage.valid()` 检查闭区间已排序且互不重叠或相邻。`covers()` 返回 `HIT` 或 `MISS`。`missingNext()` 以 `cursor()` 初始化的值游标依次返回缺口，调用方在迭代期间保持覆盖集和目标区间固定。表示长度未知时传入 `hasLength=false`。

从SDK 根目录用已安装 `xhttp` 和 `xhttp-policy` 的 `xl` 运行两个示例。

```sh
./xl run extlibs/xhttp-policy/examples/find_uncached_bytes.xl
./xl run extlibs/xhttp-policy/examples/combine_cached_fragments.xl
```

第一个示例输出 `request bytes 0 1` 和 `request bytes 5 9`。第二个示例输出 `complete representation 0 9`。缺口迭代和片段合并会投影原生连续记录，合并适配器的栈缓冲区可容纳八个片段。临时数组、堆分配及同版本手写 C 对照记录在回执中。 [缓存范围候选回执](../../../dev/release-materials/provenance/xrt-xhttp-policy-cache-range-candidate-20261205.json)

## 缓存记录与内存存储

`CacheRecord.input()` 验证方法、目标 URI 和最终状态码，并初始化 HTTP/1.1 默认事实。`open()` 按相同下标接收正文片段偏移及载荷，`openSingle()` 用于一个连续片段。创建完成后，原生记录在一个紧凑分配中拥有主键、相关请求字段、响应头、尾字段和正文。输入中的 `ResponseTime` 是 XRT 墙钟毫秒，`RequestClock` 和 `ResponseClock` 必须来自同一单调时钟。用 `HAS_LENGTH` 区分未知长度与已知的零长度，用 `COMPLETE` 声明整段覆盖。

`matches()` 根据方法、URI、分区与 `Vary` 指定的原请求字段判断复用。上游按字段出现顺序比较，忽略每个值两端的可选空白，同时区分缺失字段与空字段值。`keyFieldAt()` 查看实际保存的请求字段。记录读取返回独立的字节值，原生记录关闭后仍可使用。`retain()` 保留一个独立引用，`entryFacts()` 返回缓存验证需要的墙钟与部分响应标志。

`Cache.open()` 使用线程安全的原生内存存储。`defaults()` 提供条目数、总字节数及单条目字节数硬限额。`get()` 命中时返回独立记录引用，未命中返回 `null`。`put()` 按变体替换，`insert()` 仅在不存在对应变体时写入，`replace()` 和 `removeRecord()` 仅在传入的记录仍为当前版本时提交。容量拒绝和并发冲突通过原生状态返回，存储始终保有自己的引用。`remove()` 按完整键和 `Vary` 匹配，`removeUri()` 删除同 URI 和分区的所有方法与变体。`stats()` 读取一致快照。

从SDK 根目录用已安装 `xhttp` 和 `xhttp-policy` 的 `xl` 运行两个示例。

```sh
./xl run extlibs/xhttp-policy/examples/match_vary_cache_record.xl
./xl run extlibs/xhttp-policy/examples/update_cached_version.xl
```

第一个示例验证语言字段和分区隔离。第二个示例演示条件替换、旧版本冲突及已借出的记录仍可读取。分配失败、容量拒绝和双线程竞争有独立测试。手写 C 对照测量构建、匹配、复制正文片段、命中及条件替换。 [缓存存储候选回执](../../../dev/release-materials/provenance/xrt-xhttp-policy-cache-store-candidate-20261205.json)

### 共享只读缓存

调用 `Cache.readOnly()` 得到一个独立持有底层存储的只读句柄。读者可以看到写入者之后的更新。关闭写入句柄不会令读者失效。写入、插入和替换返回拒绝状态，删除和清空会抛出状态错误。只读转发使用原生回调表。[关闭写入端后继续读取](examples/read_only_cache.xl)

### 自定义 HTTP 缓存

[按分区决定是否写入](examples/custom_cache.xl) 使用 `Cache.custom(storage, handler)` 包装已有缓存。构造成功后可以关闭原来的句柄。回调调用 `op.forward()` 即可转发原操作，包括条件写入的版本比较。直接实现存储时使用 `Cache.custom(handler)`，此时没有可供转发的底层缓存。

| `op.kind` | 回调要做的事 |
| --- | --- |
| `CACHE_OP_GET` | 用 `matches(record)` 核对变体，调用 `hit(record)` 或 `miss()` |
| `CACHE_OP_PUT`、`CACHE_OP_INSERT`、`CACHE_OP_REPLACE` | 从 `record()` 取得新版本，用 `written(status)` 答复。普通写入不能返回冲突，插入不能返回已替换，替换不能返回首次存入 |
| `CACHE_OP_REMOVE_RECORD` | 比较预期版本并删除，用 `changed(status)` 答复成功或冲突 |
| `CACHE_OP_REMOVE`、`CACHE_OP_REMOVE_URI` | 删除并用 `removed(count)` 报告数量 |
| `CACHE_OP_CLEAR`、`CACHE_OP_STATS` | 分别用 `cleared()`、`report(stats)` 答复 |
| `CACHE_OP_CLOSE` | 最后一个原生引用释放时通知一次，无需应答。关闭通知抛错不会阻止释放 |

`CacheOperation` 只在本次回调里有效。`key()` 的三个值是方法、URI、分区，`fieldAt(i)` 返回请求字段副本。`record()`、`expected()` 返回独立引用，由调用方关闭。`hit()` 会另取一个引用。对有返回值的操作应恰好应答一次，失败时抛出异常。转发已经生效的写入无法撤回。

HTTP 客户端可从不同工作线程调用同一回调。不要在回调里使用绑定到其他线程的句柄，或让闭包持有它所属的缓存。自建存储需同步访问共享数据。插入、替换和按记录删除都要原子执行，替换或删除时用 `expected()` 和 `CacheRecord.sameVersion()` 比较不可变记录的身份。

## Digest

从 [选择协商策略](examples/choose_digest_policy.xl) 开始。用 `xhttp.DigestChallenge.readInto()` 查询长度并解码，带上同一个解码缓冲区调用 `DigestNegotiation.choose()`。检查选择结果后再使用算法和 qop。缓冲区中的偏移量不能用在其他消息上。

[准备请求](examples/prepare_digest_request.xl)演示如何创建 `DigestSession` 和调用 `prepare()`。返回的对象同时持有请求计划和本次交换，`takePlan()` 和 `takeExchange()` 分别移交所有权。两者可在关闭准备对象和会话后独立读取。需要处理响应时，保留会话和本次交换，用 `acceptResponse()` 核对响应。固定输入仅供离线示例。

[验证 nonce](examples/verify_nonce.xl)演示先查询大小再写入调用方的缓冲区。[过期条目清理](examples/expire_guard_entries.xl)演示独立的 `DigestReplay`，其时间参数使用秒。只有通过验证的请求才应提交给重放检查。循环中可复用预先准备的字节值和输出缓冲区，参见[与手写 C 的同进程对照](bench/guard_workload.xl)。

## 本地候选

候选提供包括重定向、重试、Cookie Jar、缓存与 Digest 在内的 135 个原生函数。静态追踪包含清理和原生回调路径，无法据此推断所有行为已验收。源码包依赖 `xhttp` 1.0.0、ABI 1。静态变体使用同一个链接图，动态变体在初始化时绑定当前程序加载的 XRT 和 `xhttp`。Windows 和 Linux 均使用同一组类型化 ABI 见证，拒绝不一致的版本契约、缺失依赖和不同地址的重复绑定。

`tools/stage_xhttp_policy_native.py` 接受匹配的 SDK、已放入同一包根的 `xhttp` 双变体候选和独立构建目录。`tools/check_xhttp_policy.py` 从隔离编译器的默认扩展目录验证 JIT 与独立 AOT，以及实际采用的两个原生产物。

同一二进制内与手写 C 对照，取静态和动态候选各五组、每组 20,000 次的中位数。重定向复用结果槽时为 C 的 2.11–2.37 倍，每组多 40,001 次堆分配。每次新建并关闭结果槽时为 2.63–3.03 倍，每组多 100,002 次堆分配。两种重定向对照中，原生 URL 扩展的重分配次数均与 C 相同。两次重试状态判断的循环耗时在 xlang 为 224–783 纳秒，在 C 为 3.38–5.42 纳秒。生成的 C 直接调用状态判断函数，计时包含各自的循环和校验和累加。 [双平台验收与对照数据](../../../dev/release-materials/provenance/xrt-xhttp-policy-transfer-candidate-20261205.json)

Cookie Jar 沿用同产物对照。创建并关闭 Jar 为 C 的 6.96–11.03 倍，快照创建并关闭为 8.11–9.07 倍，两项每组均多 40,001 次分配。复用输出 Buffer 写入两个 Cookie 为 3.87–4.67 倍，构建独立 Cookie 字节为 1.78–2.07 倍，两项每组均多 20,001 次分配。生成代码接管原生构建出的字节缓冲，额外开销包含字节值外壳和受管调用。 [Cookie Jar 候选验收与对照](../../../dev/release-materials/provenance/xrt-xhttp-policy-cookie-jar-candidate-20261205.json)

缓存决策的同产物对照覆盖 Windows、Linux 的静态与动态候选，取五组各 20,000 次的中位数。初始化存储事实为 C 的 5.28–6.89 倍，复用事实生成保存计划为 1.73–2.41 倍，生成复用计划为 3.27–3.56 倍。每项整组比 C 多一次分配，重分配计数相同。保存计划调用借用原方法字节，并在栈上构造原生输入记录。 [缓存决策候选验收与对照](../../../dev/release-materials/provenance/xrt-xhttp-policy-cache-decisions-candidate-20261205.json)

使用原生包时请配套构建启用了 Digest SHA-2 的 `xhttp`。独立请求与响应的组装还需结合消息层验证。`Retry-After` 字段属于 `xhttp` 消息层，实际重试计时、重连和响应排空属于 `xhttp-client`。

## 离线检查 Cookie 和缓存

在 SDK 根目录运行 `./xl run extlibs/xhttp-policy/examples/cookie_snapshot.xl`。以下程序只使用本地构造的字段和正文。

| 范例 | 需要观察的行为 | 预期输出 |
|---|---|---|
| [Cookie 快照](examples/cookie_snapshot.xl) | 保留的引用仍可检查公共后缀。清理过期项并关闭容器后，快照仍可读 | `0 1 color blue` |
| [复用缓冲区](examples/cookie_buffer.xl) | 先查询所需长度，再用两种请求参数写入同一个 Buffer | `theme=dark` |
| [分段缓存](examples/cache_parts.xl) | 读取实际缓存字节数、资源总长度、Vary 字段数和尾部字段，区分空字段与缺失字段 | `4 8 1 done` |
| [移除记录](examples/cache_remove.xl) | 按键移除、按 URI 移除、清空缓存，检查前两次移除量与最终条数 | `1 1 0` |
| [条件请求](examples/cache_preconditions.xl) | 提取可用作 If-Range 的强标签，判断 GET 请求的弱标签是否匹配 | `v1 not modified` |
| [HEAD 更新](examples/cache_head_update.xl) | 确定可更新的响应字段，检查长度改变对原有缓存的影响 | `update then stale` |

[缺失区间](examples/find_uncached_bytes.xl)还会在枚举缺口前确认已有区间命中、完整区间未命中。
