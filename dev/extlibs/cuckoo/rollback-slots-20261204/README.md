# Cuckoo Filter 迁移回滚

只记录每步的桶内槽号，撤销时由被挤出的指纹反推先前桶，交换后继续逆序。
不改变指纹、随机序列、迁移次数或异常接口；回滚增加一次备用桶计算。
Windows x64 GCC `-O2`：旧 `xcuckoo_add` 需要 8,096 字节栈帧，新入口
为 80 字节，迁移助手为 576 字节。Linux x64 GCC `-O2` 新栈帧分别为
32 和 560 字节。以上不含 XRT 子调用栈，也不外推到其他编译器。

整表参照验证 70,528 次操作和 64 次完整回滚。去掉逆向偏移的零偏移回退，
仍能触发槽表比较失败。双语范例验证局部桶冲突拒绝、保留旧键和释放后重试。

`package.patch` 相对 `release/win_x64/extlibs/cuckoo`；`example.patch`
相对 `release/win_x64/examples/extlibs/algo`。先用
`git apply --check --unidiff-zero --directory=<相应目录> <补丁>` 检查。
源码、验收与 Linux 候选见[交付记录](../../../release-materials/provenance/cuckoo-rollback-20261204.json)。
Windows 47/49、Linux 48/50 符合预期；Linux 的原生测试启用 ASan/UBSan。
不以通过局部对照关闭两条模块级 AOT 正例的主线 M2。
