# 写入调用方缓冲区时的返回值与错误

本目录只用于复现 C 互操作问题。运行时指向已安装离线 `xmail` 候选的编译器，输出目录必须尚未创建。

```powershell
python dev/extlibs/xrt-integration/xmail-write-output-20261214/probe.py --xl $xl --out "$out/write-projection"
```

以 `xrtMailBase64Write` 编码一个字节 `A`。XRT 的输出长度不包含末尾的零字节，写入文本时必须为它保留空间。`Buffer(7)` 预留容量，`resize` 设定本次交给 C 的可写长度。

| 传给 C 的缓冲区 | 原生返回值 | 输出长度 | 结果 |
| --- | --- | ---: | --- |
| 空指针 | true | 6 | 只查询长度 |
| 6 字节 | false | 6 | 原缓冲区不变，产生 `xrt.mail` 的范围错误 |
| 7 字节 | true | 6 | 写入 `QQ==\r\n\0` |

[原始对照](check.py)直接运行 C 并检查 xlang 的 `@c_outputs(-1,5)` 声明。当前编译器只接受 `c_int` 作为第一个返回项。将声明改为 `c_int` 会与原生 `bool` 签名不符。

[双输出实验](pair.xl)通过[独立测试头](project.h)把布尔值放到输出参数。原生诊断仍在时，生成代码清空输出并抛出 `RangeError`。因此即使 C 设置了所需长度，调用方也无法取得它。[三输出实验](triple.xl)尝试把诊断的所有权和另外两项一起返回，语义阶段会拒绝非平凡的 `error` 输出。

验收需要同时观察短写时的布尔值、长度和完整诊断，并验证失败回滚、分配失败、正常重试和诊断释放。已使用异常的调用需要维持现有行为。两种实验都不进入正式扩展包。诊断工具检验的是当前限制，编译器行为改变后应重新核对并替换对应断言。

[Windows 实跑记录](../../../release-materials/provenance/xrt-xmail-write-projection-20261214.json)
