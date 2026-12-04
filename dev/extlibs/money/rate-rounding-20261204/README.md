# money：二进制倍率单次舍入

移除乘积中间的浮点舍入。把实际传入的二进制倍率拆成整数尾数和指数，
复用两段整数乘积，在写回结果前一次取整并检查范围。不增加分配，不改变
公开接口或错误类型；十进制输入仍按传入的二进制值处理。

固定夹具为 801 条记录，独立 Python 分数参照；旧 Windows GCC 实现有四条
半单位边界结果差 1。双语结算例加入同一边界。原有数组相等性正例保留。

`package.patch` 相对包目录，可用 `git apply --check --unidiff-zero` 核对；
证据见[发布收据](../../../release-materials/provenance/money-rate-rounding-20261204.json)。
