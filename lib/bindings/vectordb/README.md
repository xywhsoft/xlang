# vectordb 1.1.0

在本机内存里按字符串 ID 保存向量。适用于小型资料库的精确检索和近似索引的对照测试。仅依赖 xlang 标准库。

在仓库根目录用 PowerShell 运行[检索范例](examples/search.xl)。包搜索路径只需对当前测试进程生效。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/vectordb/examples/search.xl
```

```xlang
import vectordb

auto items = vectordb.Index(2, "cosine")
items.upsert("tea", [1.0, 0.0])
items.upsert("juice", [0.0, 1.0])
items.save("drinks.json")
auto catalog = vectordb.load("drinks.json")
auto best = catalog.search([3.0, 1.0], 1)
println(best[0].id)
```

| 操作 | 行为 |
| --- | --- |
| `Index(dimensions, measure)` | 正维度，默认 `cosine`。另可选 `dot` 或 `euclidean` |
| `upsert(id, values)` | 复制并验证所有分量后，插入或替换非空 ID。余弦模式存单位向量 |
| `count()`、`dimensions()`、`contains(id)` | 读取当前条数、维度和 ID 是否存在 |
| `remove(id)` | 删除成功返回 true，缺失返回 false |
| `search(query, k)` | 返回至多 k 个独立的 `Hit`，含 `id` 和 `score`。相似度及内积降序，欧氏距离升序，得分相等按 ID 升序 |
| `save(filename)`、`load(filename)` | 原子写入版本 1 JSON 快照，加载到独立索引。只用可信的本地文件，快照完整读入内存 |

维度不符、非有限数、余弦零向量、无效度量、得分超出范围或 k 非正会抛出错误。全表扫描使用有界堆，n 条 d 维向量的检索时间为 O(n × d + n × log(k+1))，查询额外空间为 O(d + min(n, k))。多线程访问需要调用方同步。没有后台持久化、事务或远程服务。旧的名称查询和 `recallEstimate` 保留兼容，后者仅为历史估算。

从仓库根目录运行 `python -B tools/check_core_extlibs.py --suite vectors`。脚本通过临时目录执行兼容用例、[增删查改](test/index.xl)、[快照](test/persistence.xl)、范例与独立 Python 排序对照。
