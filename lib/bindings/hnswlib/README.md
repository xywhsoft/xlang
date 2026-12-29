# hnswlib 2.2.0

使用 [hnswlib 0.8.0](https://github.com/nmslib/hnswlib/tree/v0.8.0) 构建本地内存图索引。支持更新、逻辑删除、扩容、保存、重载和按标签筛选的批量近邻查询。包内保留上游 LICENSE。

## 构建与验证

在 xlang 仓库根目录使用 Python 3、支持 C++17 的 g++ 和本机 x64 运行目录执行。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check hnswlib --fetch
```

已有上游源码时，可将 `--fetch` 换成 `--input D:/xlang-dev-materials/core-extlibs/downloads/hnswlib-v0.8.0.tar.gz`。脚本独立构建两次，比较归档后回收编译目录。按最后打印的 JSON 记录中的 `retainedArchive` 找到候选包。解压到独立目录，将其中的 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH`，用 `xl run` 运行[附近地点范例](examples/nearby.xl)。在 Windows 部署独立程序时将包内 `native/xlang_hnswlib.dll` 放在 EXE 旁。

```xlang
import hnswlib

auto index = hnswlib.Index(2, 100, "cosine")
index.upsert(10, [1.0, 0.0])
index.upsert(11, [0.0, 1.0])
auto best = index.search([0.9, 0.1], 1)
assert best[0].id == 10
index.close()
```

## 接口

- `Index(dimensions, capacity, space = "l2", m = 16, construction = 200, ef = 50)` 预分配容量。m 为图连接参数，取 2 到 10000，构建候选规模 construction 至少为 m。先按实际数据量设置容量。
- `upsert(id, values)` 写入非负整数标签及定长浮点向量，已有标签更新原记录。输入转换为 float32，拒绝非有限值。余弦向量先归一化，拒绝零向量。其他度量限制幅值以避免距离溢出。
- `contains(id)`、`count()` 只计算有效记录。`remove(id)` 做逻辑删除，标签缺失或已删除返回 false。原标签可通过 upsert 恢复。已删除的槽位保留给原标签，其他新标签需要可用空间。用 `grow(newCapacity)` 增大容量。
- `search(values, k, allow=null, exclude=null)` 返回最多 k 个独立的 Hit，按距离升序排列。每个元素提供 id 和 distance。k 必须为正数。
- `setEf(ef)` 调整查询候选规模，推荐从大于 k 的值开始比较召回率和耗时。单个实例按顺序使用。`close()` 可以重复调用，析构也会释放图和距离计算对象。发生原生变更异常时关闭实例，避免使用部分写入的图。

| space | distance 的含义 |
| --- | --- |
| `l2` | 欧氏距离的平方 |
| `ip` | 1 减内积，可能为负 |
| `cosine` | 1 减余弦相似度 |

保留旧版参数估算和平方距离辅助函数。估算值不参与图构建。

## 按候选范围批量检索

[地点筛选范例](examples/catalog.xl)为两处位置各查找一个可用地点。离第一处最近的两个地点都不符合条件，仍能查出第三个。筛选条件在 HNSW 搜索过程中生效，被排除的节点仍可用于在图中寻路。

```xlang
import hnswlib

// 一次查询两处位置，只考虑当前可选的地点，排除已预约的地点。
auto places = hnswlib.Index(2, 5)
try
    places.upsert(11, [0.0,0.0])
    places.upsert(12, [1.0,0.0])
    places.upsert(23, [3.0,0.0])
    places.upsert(27, [8.0,0.0])
    places.upsert(35, [10.0,0.0])
    auto results = places.searchBatch([[0.0,0.0],[10.0,0.0]], 1, allow=[12,23,27], exclude=[12])
    assert results[0][0].id == 23 and results[1][0].id == 27
    assert places.search([0.0,0.0], 1, exclude=[11,12])[0].id == 23
finally
    places.close()
end
```

- `searchBatch(queries, k, allow=null, exclude=null)` 一次接收多条向量，返回 `array<array<hnswlib.Hit>>`。每行对应原位置的查询，单独按距离升序排列。单条 `search` 和批量查询使用相同的筛选规则。
- 省略 allow 表示考虑全部有效标签，`allow=[]` 表示没有候选。传入 exclude 会从候选中去掉这些标签。重复标签只算一次，未知或已删除的标签会跳过，负数标签会报错。没有命中时保留该行的空数组。空批次返回空数组，仍会检查实例、k 及标签参数。
- 同批所有查询共用标签条件。输入按行转成 float32，每条向量都要通过维度和数值检查。条件只在本次调用生效，结果是独立副本，可在关闭后读取。
- 批量接口在一次原生调用中按序检索多个查询，临时内存随查询数、向量维度、筛选标签数和命中总数增长。大批次请分段传入。符合条件的记录越稀疏，搜索时可能需要访问更多节点。仍为近似检索，不能保证找到所有符合条件的近邻。

## 保存和重载索引

[保存商品索引并重新查询](examples/snapshot.xl)可直接用 `xl run` 运行。把上面代码的最后一行换成下面的片段，即可关闭索引后从磁盘恢复。

```xlang
index.save("products.hnsw")
index.close()
auto restored = hnswlib.load("products.hnsw", 2, "cosine", ef=64)
assert restored.search([0.9, 0.1], 1)[0].id == 10
restored.close()
```

- `index.save(filename)` 在目标目录写临时文件，确认写入和关闭成功后替换目标，允许中文路径。写入时请预留完整快照所需空间。调用者负责并发访问控制。
- `hnswlib.load(filename, dimensions, space, ef=50, maxBytes=536870912)` 读取上游 0.8.0 x64 原生格式。只用于来源可信的本地索引。上游格式没有度量名称和搜索 ef，调用者要另行记住建库时的维度和 space。会校验维度，无法区分同维度的 l2 和 ip。用 cosine 打开时还会校验每行已经归一化。
- 快照保留图的连接、容量、标签、逻辑删除、m 和 construction。新插入时的随机数状态不随文件保存。已删除的向量仍在文件中。
- maxBytes 分别限制文件大小和按原容量估算的底层图存储，默认各为 512 MiB。加载还要分配文件副本、上层邻接表、标签表和搜索辅助空间，进程峰值可能更高。读取失败、文件结构不兼容或超过预算会抛出 `IOError`。
- 构建脚本在独立工作目录中适配上游头文件的流读写，支持 UTF-8 路径并让上游直接读取校验过的同一份字节。原始归档保持不变。

## 对照范围

[保存与重载](test/persistence.xl)检查三种度量、空索引、错误文件、扩容及重开后的写入。[互操作测试](test/interop.xl)读入由独立上游程序（仓库内 `lib/bindings/hnswlib/native/interop.cc`）生成的 257 点图，比较重存后的完整字节。再更新数据，由同一个上游程序检查容量、删除标记、向量和最近邻。验证脚本会为互操作测试提供输入和输出路径。

[变更用例](test/mutations.xl)覆盖重复标签、删除和恢复、容量用尽、扩容、64 位标签、三种度量和结果生命周期。[错误用例](test/errors.xl)验证无效参数和错误写入不影响原数据。独立 Python 对照在 96 条 8 维向量中删除一条，每种度量执行 4 次查询，核对前 5 个标签。[批量及筛选测试](test/batch.xl)另测条件交集、无候选、逻辑删除、标签恢复和非法输入。保存并重载后再对每种度量用五组筛选条件共执行 60 次查询，与 Python 穷举结果对照 264 个标签和距离。小数据集使用 ef = 96，高召回配置的结果不能推断为其他数据集上的精确检索保证。
