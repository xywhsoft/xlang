# Roaring 密集桶集合运算

两个位图桶直接按 64 位字运算，先按基数选择结果表示，再一次分配最终桶。
单侧位图直接复制；混合桶和稀疏桶仍走既有归并。保持 4096/4097 代表的
切换规则，失败时不会替换原目标，别名输入仍可用。公开接口和 ABI 不变。

两份 8192 元素的测试桶构造并/交/差，固定 C 夹具的单次 XRT 分配分别由
12/11/11 次降为 3/3/3 次。该数字不包含初始集合或 XLang 桥接成本。
补充临界基数、高位桶末位、分配失败与持有原目标的测试。中央双语范例
新增同一组密集桶，验收使用同一份黄金输出。

已有包从对应包路径应用 `package.patch`；中央范例在
`release/win_x64/examples/extlibs/algo` 应用 `example.patch`。两者先运行
`git apply --check --unidiff-zero --directory=<相应路径> <补丁>`。
Linux 隔离候选和 Windows 已安装文件的恢复归档见
[交付记录](../../../release-materials/provenance/roaring-dense-20261204.json)。
两端模块级 AOT 仍打印 PASS 后退出 1，局部对照正常；不签收主线 M2。
