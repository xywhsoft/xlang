# faiss 2.1.0

使用 [Faiss 1.10.0](https://github.com/facebookresearch/faiss/tree/v1.10.0) 的 CPU 索引做近邻检索。Flat 遍历全部向量，适合精确查询。IVFFlat 将向量分入倒排表，查询时可减少扫描的分区数，代价是可能漏掉近邻。

## 精确检索

```xlang
import faiss

auto index = faiss.Index(2)
index.addBatch([101, 102, 103], [[1.0, 0.0], [3.0, 4.0], [4.0, 4.0]])
auto hits = index.search([3.0, 4.0], 2)
assert hits[0].id == 102 and hits[0].score == 0.0
assert hits[1].id == 103 and hits[1].score == 1.0
index.close()
```

- `Index(dimensions, metric = "l2", lists = 0)` 创建固定维数的索引。默认的 `l2` 按欧氏距离的平方升序排列，`ip` 按原始内积降序排列。相同分数的次序由 Faiss 决定。
- `add(id, row)` 和 `addBatch(ids, rows)` 复制数据，接受不重复的非负 64 位整数 ID。每一行长度应与维数一致，输入转为 float32，拒绝非有限值和可能造成距离溢出的幅值。重复 ID 在写入前整批拒绝。可用 `remove(id)` 删除后重新写入，删除不存在的 ID 返回 false。
- 用 `contains(id)` 和 `count()` 检查数据，`dimensions()`、`metric()`、`lists()` 查看配置。每个实例按顺序使用。原生变更操作遇到内部异常会关闭实例，避免继续使用部分修改的索引。
- `search(row, k)` 返回最多 k 个独立的 Hit。k 必须为正。空索引返回空数组。批量调用 `searchBatch(queries, k)` 按输入行顺序返回多组结果。查询临时内存与查询行数、维度和命中数有关，大批量时可分段查询。

## 按业务 ID 筛选

[配送门店范例](examples/delivery.xl)先限制配送范围，再排除缺货门店。距离最近的两家都不符合条件时，查询仍能返回其他可用门店。

```xlang
import faiss

auto index = faiss.Index(2)
try
    index.addBatch([8,13,21,34],[[0.0,0.0],[1.0,0.0],[3.0,4.0],[6.0,0.0]])
    auto hits = index.search([0.0,0.0],2,allow=[13,21,34],exclude=[13])
    assert hits[0].id == 21 and hits[1].id == 34
finally
    index.close()
end
```

- `search(query,k,allow=null,exclude=null)` 和 `searchBatch(queries,k,allow=null,exclude=null)` 都按写入时的业务 ID 筛选。单次批量查询共用一组条件。未指定 allow 时考虑全部现有 ID，空数组表示没有候选。exclude 优先于 allow。重复、已删除或未知的 ID 不产生额外结果，负数会抛出 `ValueError`。
- Faiss 在计算近邻时应用标签条件。Flat 搜索所有合格向量。IVFFlat 仍只查 `setProbes` 选定的分区，可能漏掉其他分区的合格记录。查询结束后索引和探测数不变。
- 不足 k 条时只返回实际命中。每个没有候选的查询返回空数组。空查询批次仍检查实例、训练状态、k 和筛选参数。

## 训练和存储

传入正数 `lists` 创建 IVFFlat。先用有代表性的样本调用一次 `train(rows)`，样本数至少为分区数。实际使用建议每个分区准备数十条或更多样本。训练不写入待检索记录，`trained()` 为真后再添加数据。`setProbes(n)` 设置每次查询扫描的分区数，取值从 1 到 lists，扫描的候选不足时返回的命中会少于 k。见[分区、删除和保存范例](test/ivf.xl)。

`save(filename)` 先写入同目录临时文件，成功后替换目标。使用 `Index(filename)` 加载。**仅加载来源可信的 Faiss 二进制文件**。支持 IndexIDMap2 包装的 Flat 以及用 Flat 量化、未启用 DirectMap 的 IVFFlat，度量限定为上述两种。其他布局、负数或重复 ID 不受支持。`close()` 可重复调用，析构也会释放原生资源。

保留旧版的类型名称、量化器名称和逗号分隔的距离函数。`l2Distance` 仍返回开平方后的欧氏距离。名称查询列出的其他索引类型不代表可以构造。当前接口只提供 CPU 版本。

## 构建与验证

在仓库根目录使用 Python 3.10+、带 OpenMP 的 g++ 和本机 x64 的 xlang 运行目录。Windows 使用 MinGW，需可静态链接 gfortran 和 quadmath。验证器在独立临时目录编译 Faiss CPU 源文件，按源文件和编译配置校验重复构建使用的依赖，完成后删除该目录。

```powershell
python -B tools/core_package_store.py --check faiss --store D:/xlang-dev-materials/core-extlibs/packages --fetch
```

Windows 包静态链接 [OpenBLAS 0.3.29](https://github.com/OpenMathLib/OpenBLAS/releases/tag/v0.3.29)，包内含两份上游许可。依赖归档校验 SHA-256，已缓存时可省略 `--fetch`。Linux 构建需要系统 OpenBLAS，尚待实机验证。

验证程序解开候选包，运行旧版兼容测试、[查询范例](examples/nearest.xl)、异常及索引读写测试。另用直接链接 Faiss 的程序双向交换文件，并以独立穷举的前五项核对批量检索的 ID 和分数。[筛选测试](test/subset.xl)覆盖两种度量、两种索引、64 位标签、删除重加、探测数和存盘恢复。另用 Python 对照无筛选、只允许、只排除和二者结合的 384 次查询。候选包与记录保留在外部目录。

使用保留的包运行配送范例。

```powershell
python -B tools/run_core_extlibs.py --store D:/xlang-dev-materials/core-extlibs/packages --packages faiss lib/bindings/faiss/examples/delivery.xl
```

独立 Windows 程序需将 `native/xlang_faiss.dll` 放在 EXE 旁。
