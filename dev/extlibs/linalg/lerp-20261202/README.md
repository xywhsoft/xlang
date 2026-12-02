# linalg 同号极值外推修复

`lerp(2^1023, 2^1022, 4)` 的数学结果是 `-2^1023`，旧版先计算
`(b-a)*t`，中间得到负无穷大，导致可表示的结果也变为无穷大。
仅在同号有限输入且原乘积可能溢出时，用半幅乘加后恢复量级。
不依赖额外的 CRT 或硬件指令；普通路径仍用原算术。最终结果超出
范围仍可能是无穷大。本修复不承诺任意输入下正确舍入或零开销。

一次 `fma` 方案在 Linux 和 Windows 内嵌 TCC 的样本中通过，但同机
Windows GCC 链接的 `fma` 仍中间溢出，因此没有采用。最终方案不改
13 项公开 API、ABI、XRT 模块，不新增生产分配或文本复制。正常区间
只新增放缩条件判断；接近溢出的外推付出阈值除法和半幅运算成本。

## 验证和恢复

运行下列命令需要当前 checkout、可用 GCC 和对应运行产品；请使用
有足够空间的独占测试目录。`--package` 指向尚未应用补丁的 `linalg`
内容，可来自原发行包。Linux 可使用相同的平台无关源码，`--runtime`
改为 Linux 发行物，临时目录选原生可执行文件系统以启用 sanitizer。

```powershell
python -B dev/extlibs/linalg/lerp-20261202/check.py --runtime release/win_x64 --package release/win_x64/extlibs/linalg --work build/test
```

脚本复制当前产品与包，先验证旧代码确实失败，再应用补丁执行严格 C、
单文件 C 和 XLang 的 JIT/AOT、成对范例和既有边界。不重写输入目录。
测试中的二次幂组合要求精确结果；`DBL_MAX` 的非二次幂取消场景
要求有限且误差不超过一 ULP。还验证真溢出、有符号零、NaN/Inf 与
旧错误槽清理。`--receipt` 可将报告写到临时盘之外。

`release/` 受本仓库忽略。复用此变更时，从仓库根用 `git apply`
先对 `lerp.patch` 和 `package-notes.patch` 执行 `--check`，再指定
`--directory=release/win_x64/extlibs/linalg` 应用到匹配源码；从本目录的
`test/` 和 `examples/` 安装新增文件。Linux 如已安装匹配的源码包，
对其做同样处理；若没有，验证通过的完整包目录可以跨平台使用。
本地同名目录如有未验证的变化，不能覆盖。发布归档和更新通道另行交付，
本提交不重新跟踪运行物或给已有发行包补造正式签名。
