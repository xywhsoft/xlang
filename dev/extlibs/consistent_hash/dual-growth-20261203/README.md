# 一致性哈希双表扩容回滚

节点添加要同时扩容时，把物理节点表准备在临时缓冲，虚拟节点表
扩容成功后才复制旧指针并提交。旧实现最后一步分配失败时提前
保留了较大的物理节点表，虽然旧映射仍正确。此次不改哈希结果、
接口、返回所有权、线程契约或使用顺序。

Windows/Linux 使用同一原生夹具。四个真实分配故障、四次成功、
每次失败核对 32 个已分派键和七项内存指标。旧实现在第 4 个故障点
均多保留 32 字节，新实现四点均没有变化；每次失败均原地重试成功。
分配调用数不变；双表一起增长时，旧表额外保留到虚拟环完成扩容，
仅成功才复制旧表的指针。

双语例从四节点扩到五节点，128 键中 25 个移到新节点，移除后恢复。
Win 54 项中 51 项、Linux 53 项中 50 项符合；双语和各 9 个普通 AOT、
七个生成原型、线程、Linux ASan/UBSan 通过。原 boundaries、
allocations、layout 三个顶层用例仍打印后退出 1，保持 M2。
仅更新 Windows 现有包，Linux 原生目录的候选归档。

`package.patch` 相对于原平台发布目录。可使用
`git -c core.autocrlf=false apply --check --unidiff-zero <patch>` 核对。
源码归档、离线官网和原始报告见
[交付收据](../../../release-materials/provenance/consistent-hash-dual-growth-runtime-20261203.json)。
