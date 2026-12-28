# hnswlib 2.1.0

使用 [hnswlib 0.8.0](https://github.com/nmslib/hnswlib/tree/v0.8.0) 构建本地内存图索引。支持更新、逻辑删除、扩容、保存、重载和近似近邻查询。包内保留上游 LICENSE。

## 构建与验证

在 xlang 仓库根目录使用 Python 3、支持 C++17 的 g++ 和本机 x64 运行目录执行。

```powershell
python -B tools/check_ml_extlibs.py hnswlib --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

已有对应的源码归档时可省略 `--fetch`。每次在独立目录生成原生库、源码包和验证记录。将最后打印的包路径的父目录 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH`，用 `xl run` 运行[附近地点范例](examples/nearby.xl)。在 Windows 部署独立程序时将包内 `native/xlang_hnswlib.dll` 放在 EXE 旁。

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
- `search(values, k)` 返回最多 k 个独立的 Hit，按距离升序排列。每个元素提供 id 和 distance。k 必须为正数。
- `setEf(ef)` 调整查询候选规模，推荐从大于 k 的值开始比较召回率和耗时。单个实例按顺序使用。`close()` 可以重复调用，析构也会释放图和距离计算对象。发生原生变更异常时关闭实例，避免使用部分写入的图。

| space | distance 的含义 |
| --- | --- |
| `l2` | 欧氏距离的平方 |
| `ip` | 1 减内积，可能为负 |
| `cosine` | 1 减余弦相似度 |

保留旧版参数估算和平方距离辅助函数。估算值不参与图构建。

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

[变更用例](test/mutations.xl)覆盖重复标签、删除和恢复、容量用尽、扩容、64 位标签、三种度量和结果生命周期。[错误用例](test/errors.xl)验证无效参数和错误写入不影响原数据。独立 Python 对照在 96 条 8 维向量中删除一条，每种度量执行 4 次查询，核对前 5 个标签。小数据集使用 ef = 96，高召回配置的结果不能推断为其他数据集上的精确检索保证。
