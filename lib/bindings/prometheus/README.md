# prometheus 2.2.0

纯 xlang 指标库。应用用注册表保存观测值，通过内置的本机 HTTP 端点提供抓取，或把 `render()` 返回的文本交给自己的 HTTP 服务。运行应用不需要安装 Prometheus 或 Go。

## 记录指标

包内运行 `xl run examples/metrics.xl` 可查看文本格式。以下程序启动一个本机端点，等待一次抓取。启动后可在另一终端执行 `curl http://127.0.0.1:9464/metrics`。

```xl
import prometheus

auto registry = prometheus.Registry()
auto jobs = registry.counter("jobs_total", "Completed jobs.", ["queue"])
auto pending = registry.gauge("pending_jobs", "Pending jobs.")
auto latency = registry.histogram("job_duration_seconds", "Processing time.", [0.1, 0.5, 1.0])
auto tea = jobs.labels(["茶"])
tea.inc()
pending.set(2.0)
latency.observe(0.25)

auto server = prometheus.Exporter(registry, port=9464)
try
    println(server.serveOnce(30000))
finally
    server.close()
end
```

- `counter(name, help, labels=[])` 支持 `inc(amount=1.0)`，增量必须有限且非负。建议使用 `_total` 后缀。
- `gauge(name, help, labels=[])` 支持 `set(value)`、`inc(amount=1.0)` 和 `dec(amount=1.0)`。`set` 可以输出 NaN、+Inf 和 -Inf。要在非有限值后继续累加，先设回有限值。
- `histogram(name, help, bounds, labels=[])` 的上界须有限且严格递增。调用 `observe(value)` 记录有限值。恰好等于上界的值计入该桶。自动附加 +Inf 桶，导出累积的 `_bucket` 以及 `_sum` 和 `_count`。每次观测二分查找一个桶，抓取时才累加各桶。
- `summary(name, help, labels=[], quantiles=[], window=1024)` 使用 `observe(value)` 记录有限值。默认只记录总和和数量。指定分位数后，还会按照每组标签最近的观测值导出相应样本。

## 最近 N 次观测的分位数

```xl
auto requests = registry.summary("recent_bytes", "Response size.", ["route"], [0.5, 0.95], 1000)
auto reports = requests.labels(["reports"])
for size in [160.0, 320.0, 180.0]
    reports.observe(size)
end
assert reports.quantile(0.5) == 180.0
```

- `quantiles` 是严格递增的概率数组，范围为 0 到 1，分别在最左端和最右端得到最小值与最大值。可用 `Series.quantile(q)` 查询窗口内的任意概率。没有启用窗口的序列拒绝该操作。尚未收到观测值时分位数为 NaN。
- `window` 为每组标签保留的样本数，取值 1 到 65536。窗口满后每次覆盖最早的一个样本。排序后在从零开始的 `q × (样本数 − 1)` 位置线性插值。窗口按观测次数推进，空闲期间不会过期。两次更新之间的多次抓取共享同一份排序结果。
- `_sum` 和 `_count` 始终包含上一次重置后的全部观测，`reset()` 会同时清空窗口和累计值。跨实例合并分位数时建议使用直方图和 `histogram_quantile`，各实例的分位数不能直接取平均。
- [可运行范例](examples/recent.xl)用 31 个响应大小计算五个分位数。每个启用窗口的序列保留一份环形缓冲区和一份排序副本，窗口更新为常数时间，更新后的首次查询需要排序。高基数标签应选取较小的窗口。

## 使用 OpenMetrics

默认继续输出 Prometheus 文本 0.0.4。需要 [OpenMetrics 1.0 文本](https://prometheus.io/docs/specs/om/open_metrics_spec/) 时，在创建注册表时指定格式。内置导出器按此设置返回正文及响应头，不根据请求切换格式。使用自己的 HTTP 服务时，响应头取 `registry.mimeType()`，正文取 `registry.render()`。

```xl
import prometheus

auto registry = prometheus.Registry(openMetrics=true)
registry.counter("jobs_total", "已完成任务").inc(3.0)
print(registry.render())
```

输出以单独一行 `# EOF` 和一个换行符结束。请直接发送返回的文本，避免再加空行。

```text
# TYPE jobs counter
# HELP jobs 已完成任务
jobs_total 3
# EOF
```

- 计数器注册为 `jobs` 或 `jobs_total` 时都生成上述名称。同一注册表不能同时注册这两个名称，也不能再注册 `jobs_created`。注销时传入最初注册的名称。
- 直方图和摘要导出累计总和，因此这个模式只接受非负的观测值及直方图边界。仪表可以为负数。非法观测不改变计数、分桶和分位数窗口。
- [完整范例](examples/openmetrics.xl)还展示了标签和直方图。可运行 `xl run examples/openmetrics.xl -- jobs.om` 将 UTF-8 快照写入文件。当前支持上述四种指标，未实现示例追踪数据（exemplar）、创建时间和原生直方图。

## 标签和容量

无标签的指标可以直接更新。有标签时，按注册顺序调用 `family.labels(["value1", "value2"])`，返回对应序列，重复调用复用原序列。高频更新可像示例一样保留该对象。序列支持 `value()`、`count()` 和 `reset()`。对直方图和摘要，前两个方法返回总和与观测次数。计数器重置会影响下游速率的解读。

指标名和标签名采用传统 ASCII 标识符，指标名还可包含冒号。标签不可使用双下划线前缀。直方图保留 `le`，摘要保留 `quantile`。注册时检查同名、派生名称冲突、重复标签和非法分桶。说明与标签值支持中文、换行及反斜杠，标签值还会转义双引号。拒绝 NUL 和回车。无效参数、操作或数值溢出抛出 ValueError。

`Registry(maxSeries=10000)` 限制实际导出的样本数。`seriesCount()` 返回当前用量。每组标签的计数器或仪表占 1 条，导出 Q 个分位数的摘要占 Q+2 条，带 N 个有限上界的直方图占 N+3 条。超过上限时拒绝新序列，已有序列仍可更新。标签内容和说明的字节数需要由调用方控制，避免把每个请求 ID 当作标签。

`family.remove(values)` 删除一组标签，`family.clear()` 清空该指标的序列，`registry.unregister(name)` 删除整个指标并释放派生名称。旧序列对象不再参与导出，重新加入时需再次取得序列。

## 抓取与边界

从 2.0.1 起，`serveOnce` 将坏请求的 HTTP 解析错误和连接读写错误传给调用方。可捕获 `IOError` 记录错误后继续服务下一条连接。正常超时仍返回 0。关闭后的导出器拒绝继续接受请求。

`Exporter(registry, port=0, timeoutMs=5000, maxBytes=16777216)` 仅监听 127.0.0.1。端口 0 由系统分配，使用 `port()` 读取。调用 `serveOnce(waitMs=1000)` 处理一个连接，空闲超时或未读到请求返回 0。抓取成功返回 200，路径或方法错误返回 404 或 405。渲染后的正文超过配置上限时返回 503。这个限制只控制 HTTP 输出大小。支持 GET 和 HEAD，响应后关闭连接。结束时调用 `close()`，可重复关闭。

使用同一线程顺序更新和抓取。连续服务可以在事件循环中重复调用 `serveOnce`。已有服务器可在 `/metrics` 路由中使用 `registry.render()` 与 `registry.mimeType()`，自行安排同步、访问控制和加密。`prometheus.contentType()` 保留原有用途，始终返回默认格式的类型。未实现远程写入。

兼容 1.0 的 7 个辅助入口。旧 `formatMetric` 接受已格式化且可信的标签列表，新代码使用 `labels` 传原始值以便自动转义。数值按可读回的精度输出，不再使用固定长度的 C 字符数组。

## 复核

两种复核方式都用同一组观测值先后抓取默认格式和 OpenMetrics，核对更新前后的 17 条样本、响应类型与结束标记。两种格式分别比较 JIT 和独立程序的输出摘要。

仓库根目录运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check prometheus --fetch`。脚本校验[官方发行包](https://github.com/prometheus/prometheus/releases/tag/v3.13.7)摘要，仅在仓库外解压 Prometheus 和 promtool。实际服务在回环地址的临时端口抓取，分别核对更新前后的样本及 PromQL 聚合与分位数。另用 Python 逐次校验 257 次更新后的 1285 个分位数、累计总和与计数，复查一万条带标签的计数器。已有缓存时用 `--input` 指定发行包完整路径可替换 `--fetch`。验证结束后自动清理验证目录。脚本不安装候选包。Windows x64 为本轮验收平台，Linux 仍待实测。

也可显式提供 [Prometheus Python 客户端](https://pypi.org/project/prometheus-client/0.22.1/) 的 `prometheus_client-0.22.1-py3-none-any.whl` 进行独立 HTTP 验证。将完整路径作为唯一的 `--input` 参数，不加 `--fetch`。脚本核对客户端 SHA-256 后从该文件加载解析器，无需安装。它会抓取本机运行的 xlang 导出端，核对标签、所有指标、窗口更新、状态码和响应长度。该模式不运行 PromQL 或 promtool，验证记录明确注明采用的方式。默认的服务端检查失败时不会自动切换模式。
