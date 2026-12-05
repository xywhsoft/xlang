# xhttp-policy

`import "xhttp-policy" as policy` 载入独立的 HTTP 策略包。重定向和重试规则复用 XRT 上游实现。重定向结果是 `xhttp.HttpRequest`，可以继续准备或发送。

`RetryPolicy.statusDefault(status)` 判断状态是否在默认临时失败集合中。`backoff(base, maximum, retry)` 使用由调用方选定的统一时间单位，序号从零开始。上限必须非零，基数不能大于上限。

先判断 503，再按毫秒计算退避时间。示例使用 100 毫秒基数和 1600 毫秒上限，序号 3 得到 800 毫秒。 [计算重试延迟](examples/choose_retry_delay.xl)

`RedirectPolicy.defaults()` 返回原生标志和十跳默认值。`request(source, status, location, flags, outcome)` 生成独立下一跳请求。显式空 fragment 会阻止继承原片段。跨源跳转按默认规则去掉凭据，HTTPS 降级和无法重放正文的跳转会被拒绝。

`RedirectOutcome` 可在多个调用间复用。它记录上次调用的原生状态和错误，策略拒绝返回 null。需要传播原生错误时调用 `raiseCause()`。输入请求和成功生成的请求分别由各自的调用方关闭。

下一跳可传入字符串或原始字段字节。示例处理 POST 收到的 303，生成独立 GET 请求并继承 fragment。 [准备下一跳请求](examples/prepare_a_redirect.xl)

## 本地候选

候选覆盖上游 `http_redirect_policy` 和 `http_retry_policy` 的五个原生函数。源码包依赖 `xhttp` 1.0.0、ABI 1。静态变体使用同一个链接图，动态变体在初始化时绑定当前程序加载的 XRT 和 `xhttp`。Windows 和 Linux 均使用同一组类型化 ABI 见证，拒绝不一致的版本契约、缺失依赖和不同地址的重复绑定。

`tools/stage_xhttp_policy_native.py` 接受匹配的 SDK、已放入同一包根的 `xhttp` 双变体候选和独立构建目录。`tools/check_xhttp_policy.py` 从隔离编译器的默认扩展目录验证 JIT 与独立 AOT，以及实际采用的两个原生产物。

同一二进制内与手写 C 对照，取静态和动态候选各五组、每组 20,000 次的中位数。重定向复用结果槽时为 C 的 2.11–2.37 倍，每组多 40,001 次堆分配。每次新建并关闭结果槽时为 2.63–3.03 倍，每组多 100,002 次堆分配。两种重定向对照中，原生 URL 扩展的重分配次数均与 C 相同。两次重试状态判断的循环耗时在 xlang 为 224–783 纳秒，在 C 为 3.38–5.42 纳秒。生成的 C 直接调用状态判断函数，计时包含各自的循环和校验和累加。 [双平台验收与对照数据](../../../dev/release-materials/provenance/xrt-xhttp-policy-transfer-candidate-20261205.json)

缓存、Cookie Jar、Digest 等策略模块继续接入。`Retry-After` 字段属于 `xhttp` 消息层，实际重试计时、重连和响应排空属于 `xhttp-client`。
