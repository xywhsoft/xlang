# vectordb 1.6.0

按字符串 ID 存储定长向量和标签，支持内存检索和直接扫描逐行快照。适合精确检索和近似索引的对照测试。仅依赖 xlang 标准库。

在仓库根目录用 PowerShell 运行[精确检索](examples/search.xl)和[带标签的商品目录](examples/catalog.xl)。包搜索路径只需对当前测试进程生效。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/vectordb/examples/search.xl
release/win_x64/xl.exe run lib/bindings/vectordb/examples/catalog.xl
```

下面只查找饮料，排除相似度低于 0.8 的结果。查询向量与水果完全相同，水果仍会被过滤掉。

```xlang
import vectordb

auto items = vectordb.Index(2, "cosine")
items.upsert("tea", [1.0, 0.0], {"category":"drink"})
items.upsert("juice", [0.0, 1.0], {"category":"drink"})
items.upsert("apple", [3.0, 1.0], {"category":"fruit"})
assert items.createTagIndex("category")
auto best = items.search([3.0, 1.0], 5, {"category":"drink"}, 0.8)
assert best.length == 1 and best[0].id == "tea"
```

## 写入、读取和删除

| 操作 | 行为 |
| --- | --- |
| `Index(dimensions, measure)` | 正维度，默认 `cosine`。另可选 `dot`、`euclidean`、`manhattan` |
| `upsert(id, values, tags)` | 复制并验证向量和标签，插入或替换整条记录。ID 不能为空。省略标签会清空旧标签 |
| `upsertMany(records)` | 接收 `array<vectordb.Record>`，通过 `vectordb.Record(id, values, tags)` 构造。先检查整批，再更新索引。同批 ID 重复或数据无效时原记录保持不变 |
| `setTags(id, tags)` | 仅替换标签，传入空字典即可清空。ID 必须存在 |
| `get(id)` | 取得独立的记录副本。余弦模式返回单位向量。ID 缺失时抛出 `ValueError` |
| `count()`、`dimensions()`、`metricName()`、`contains(id)` | 读取条数、维度、度量和 ID 是否存在 |
| `remove(id)`、`removeMany(ids)` | 单个删除返回是否存在。批量删除先检查 ID 非空，再返回实际删除条数，重复和缺失的 ID 不多计 |

## 检索与分页

- `search(query, k, filters, threshold)` 返回至多 k 个独立的 `Hit`，含 `id` 和 `score`。余弦相似度和内积降序，欧氏距离和曼哈顿距离升序，得分相等按 ID 升序。可选阈值含边界，相似度及内积指定最小值，距离指定最大值。欧氏距离已开平方。
- `searchMany(queries, k, filters, threshold)` 按查询输入顺序返回多组结果。整批只遍历索引一次，每条记录只检查一次标签。
- `filters` 可省略。标签与筛选条件均为 `dict<string>`，键不能为空。多个条件须全部精确匹配。空字典匹配所有记录，空字符串值只匹配明确存有空值的标签。`countWhere(filters)` 返回匹配条数。
- `scroll(limit, after, filters)` 按 ID 升序返回至多 limit 条记录副本。首批省略 after，下一批传入上一页最后一条记录的 ID，排除该 ID。空数组表示已到末尾。每页重新扫描当前索引，分页期间的增删会影响后续结果。

内积和余弦使用补偿求和，减少大项抵消造成的排名误差。例如 `[1e16, 1, -1e16]` 与 `[1, 1, 1]` 的内积为 1。余弦接近正负 1 时用单位向量差或和的平方长度重算，避免相同向量在阈值 1 时漏检。浮点结果仍会舍入，极小夹角也可能得到 1。不要用相似度判断两条原始记录是否相同。单项乘积或中间和溢出时仍会报错。

维度不符、非有限数、余弦零向量、无效度量、得分超出范围或 k 和页大小非正时会抛出错误。单次无过滤查询使用有界堆，n 条 d 维向量的检索时间为 O(n × d + n × log(k+1))，额外空间为 O(d + min(n, k))。批量查询为每个查询保留各自的堆。多线程访问需要调用方同步。没有后台持久化、事务或远程服务。旧的名称查询和 `recallEstimate` 保留兼容，后者仅为历史估算。

## 按已有记录找相似项

[文章推荐](examples/recommend.xl)展示如何用读者看过的文章查找相关内容，再用负例调整方向。示例中的向量由程序提供，索引不负责从文本生成向量。

- `searchById(id, k, filters=null, threshold=null)` 使用库中现有向量作为查询，自动排除该 ID。
- `recommend(positive, k, negative=null, filters=null, threshold=null)` 接受两个 ID 数组。仅给出正例时用其均值 P 查询。提供负例时，设负例均值为 N，改用 P + (P − N)。余弦模式从已归一化的记录计算均值，查询前再归一化。其他度量使用原始记录。
- 正例至少一个。所有示例 ID 必须存在，组内或跨组重复、查询分量溢出、余弦方向抵消成零都会抛出 `ValueError`。筛选条件只约束返回结果，示例可以来自其他分类。正负例均在打分前排除，其余记录沿用 `search` 的阈值和排序规则。

## 每篇文档保留最相关的片段

分段建索引时，多个高分片段可能来自同一篇文档。[按文档检索](examples/documents.xl)先选出两篇文档，每篇最多保留两个片段。

```xlang
import vectordb

// 每份文档由多个片段组成。按最相关的片段选择文档，并返回该文档的前两个片段。
auto docs = vectordb.Index(2, "dot")
docs.upsert("a1", [1.0, 0.0], {"doc":"茶叶"})
docs.upsert("a2", [0.9, 0.1], {"doc":"茶叶"})
docs.upsert("b1", [0.8, 0.2], {"doc":"奶茶"})
docs.upsert("c1", [0.3, 0.7], {"doc":"咖啡"})
auto groups = docs.searchGroups([1.0, 0.0], "doc", 2, perGroup=2)
assert groups[0].key == "茶叶" and groups[0].hits[1].id == "a2"
assert groups[1].key == "奶茶" and groups[1].hits[0].id == "b1"
```

- `searchGroups(query, groupBy, k, perGroup=1, filters=null, threshold=null)` 返回至多 k 个 `Group`。每组的 `key` 为指定标签的值，`hits` 是按相关性排列的命中数组。每组最多含 perGroup 条。groupBy 不能为空，k 和 perGroup 必须为正数。
- 先按标签条件和分数阈值筛选，再按 groupBy 分组。缺少该标签的记录会跳过，显式空字符串值会进入同一个组。组的顺序取决于该组第一条命中的分数，平分时比较第一条命中的 ID。组内的度量、阈值边界和并列顺序与 `search` 一致。
- 每条符合标签条件的向量只计算一次分数。对 g 个有命中的组，最多暂存 min(命中条数, g × perGroup) 个组内结果，再从组首命中中选前 k 组。分组字段取值很多时需为所有命中组预留内存。

## 加速标签筛选

频繁按相同字段过滤时，可调用 `index.createTagIndex("category")`。建索引时会读取已有标签，之后写入、更新和删除会同步维护。首次创建返回 true，重复创建返回 false。`hasTagIndex` 检查是否已创建，`dropTagIndex` 释放对应索引并返回是否存在。三个方法都拒绝空字段名。

`search`、`searchMany`、`searchById`、`recommend`、`searchGroups`、`scroll` 和 `countWhere` 优先选择命中数最少的已索引字段，再校验其余条件。空字符串是合法标签值，缺少该标签的记录不会匹配它。索引不会改变分数、并列排序和分页规则。单个已索引字段的等值计数直接读取对应条数。

每个索引按标签值保存 ID 和向量引用，会占用额外内存并增加写入成本。建议先选择能大幅缩小结果集的常用筛选字段。快照格式保持不变。重新加载后需要按应用的查询模式重新创建标签索引。

## 快照

- `index.save(filename)` 在没有标签时沿用版本 1 JSON。旧包只支持旧的三种度量。带标签时自动写版本 2，也可用 `index.save(filename, stream=true)` 强制逐行保存。流式保存先写同目录临时文件，关闭成功后替换目标。
- 版本 2 以 `XLVDB2` 和 LF 开头，下一行是含维度、度量和总数的 JSON 对象，之后每行包含 `id`、`values`、`tags`。保留标签需要使用支持版本 2 的读取端。
- `vectordb.load(filename, maxLineBytes=67108864, maxRows=0)` 自动识别格式并创建独立索引。版本 2 的读写可指定每行字节上限，默认 64 MiB，不含 LF。读取时 maxRows 为 0 表示无限制，正数限制总条数。版本 1 会先把整份 JSON 读入内存再检查条数。建议只打开可信的本地快照，按需要限制大小。两个版本都将恢复后的全部向量保存在内存中。

## 逐条写入和直接查询快照

如果向量矩阵装不进内存，可以用 [SnapshotWriter 范例](examples/snapshot.xl) 逐条写入。之后直接扫描文件即可，每组查询只保留最好的 k 条结果。下面的例子只查找饮料，两条查询共用一次文件扫描。

```xlang
import vectordb

string work = dir.temp(prefix="catalog-")
try
    string filename = path.join(work,"products.vdb")
    auto writer = vectordb.SnapshotWriter(filename,2,3,"dot")
    try
        writer.append("茶",[1.0,0.0],{"类型":"饮料"})
        writer.append("梨",[1.0,2.0],{"类型":"水果"})
        writer.append("牛奶",[0.0,1.0],{"类型":"饮料"})
        writer.finish()
    finally
        writer.close()
    end
    auto hits = vectordb.searchSnapshotMany(filename,[[3.0,0.0],[0.0,2.0]],1,{"类型":"饮料"})
    assert hits[0][0].id == "茶" and hits[1][0].id == "牛奶"
    assert file.delete(filename)
finally
    assert dir.delete(work)
end
```

- `SnapshotWriter(filename, dimensions, count, measure="cosine", maxLineBytes=67108864)` 创建同目录临时文件。需要预先给出记录总数，可为零。始终写版本 2，四种度量、维度和有限数检查与 `Index` 相同。
- `append(id, values, tags=null)` 写入一条，ID 须非空且唯一。追加失败会放弃本次写入并关闭文件。只有 `finish()` 成功才会替换目标。条数不足、追加超量、标签或向量无效、单行过长时，原文件不变。用 `finally` 调用 `close()` 取消未完成的写入，可以重复关闭。
- `searchSnapshot(filename, query, k, filters=null, threshold=null, maxLineBytes=67108864, maxRows=0)` 返回一组命中。`searchSnapshotMany` 的第二个参数是查询向量数组，按输入顺序返回多组命中。两者的筛选、阈值和同分排序与内存检索一致。
- 文件扫描只接受版本 2。旧版文件可以用 `vectordb.load(oldFile).save(newFile, stream=true)` 转换，转换时需要一次完整加载。搜索会检查全部记录，包括被过滤掉的行，损坏、重复或缺失的行会使整次查询失败。
- 写入和扫描都要保留 ID 集合以检测重复。峰值内存随 ID 总长度、最长单行以及批次中的查询向量和结果堆增长。每次查询都要读完整个文件并解析 JSON。对同一份数据进行大量重复查询时，可用 `load` 常驻内存并建立标签索引。

## 验证

在仓库根目录运行 `python -B tools/check_core_extlibs.py --suite vectors`，覆盖兼容用例、[索引](test/index.xl)、[标签与批处理](test/records.xl)、[正负样本和极端数值](test/neighbors.xl)、[内积抵消与余弦端点](test/precision.xl)、[分组和同分顺序](test/groups.xl)、[标签索引与全表扫描对照](test/tag_index.xl)、[旧快照](test/persistence.xl)、[流式快照及错误恢复](test/stream.xl)、范例与独立排序对照。

运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check vectordb` 可在仓库外解包复测并自动清理编译目录。单独用 Python `math.fsum` 核对 72 组内积，用 80 位十进制精度核对 96 组接近正负 1 的余弦。脚本使用 Python 逐条核对四种度量的快照、分页、命中 ID 和分数，分组检索用独立的全量排序核对 60 个组的 240 条命中，按 ID 和正负样本查询另核对 240 条命中。另记录单独 AOT 进程完成批量写入、保存、恢复和检索的耗时及峰值内存。报告的 tagIndexAot 项对同一组 4,097 条记录先扫描再建索引，记录 96 次筛选的耗时，逐一核对两种路径的 480 个命中。计时只反映本次环境，未作为通过条件。

[直接扫描测试](test/snapshot_scan.xl)检查四种度量、复合标签、同分、精确阈值、空快照、损坏尾行和失败后保留原文件。单包验证还会分三个独立进程写入、扫描和加载同一份 8,193 行、256 维的快照。Python 逐行校验写出的值，并以完整排序核对两种查询的结果。报告中的 snapshotAot 给出各阶段峰值内存与耗时。
