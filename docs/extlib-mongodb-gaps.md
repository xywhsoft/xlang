# MongoDB C 驱动接口复核

按 MongoDB C Driver 2.5.10 的当前头文件目录复核。统计单位是不同的函数名，含内联辅助函数。
同一个名称只进入一个分组。下表是 Windows x64 候选包的接口证据，不替代服务、回调或错误语义测试。

| 证据 | 2.55.0 | 2.56.0 | 2.57.0 |
| --- | ---: | ---: | ---: |
| xlang 直接声明或原生适配器导入 | 854 | 855 | 857 |
| 另行编译得到的内联调用路径 | 36 | 36 | 36 |
| 仍有待核事项 | 231 | 230 | 228 |
| 合计 | 1121 | 1121 | 1121 |

2.55.0 与 2.56.0 的差异只有 `mongoc_client_pool_pop`。2.55.0 的报告将它留在 `unclassified`，
2.56.0 的适配器增加了该导入。两个版本都保留 `mongoc_client_pool_try_pop`。
36 项内联证据来自 32 个向量、3 个数值和 1 个 BCON 辅助函数。工具逐组核对路径起点、
终点和剩余名称，避免把同一条声明重复计入。

## 2.57.0 读取回调

新增导入 `bson_reader_set_read_func` 和 `bson_reader_set_destroy_func`。
适配器在读操作结束前撤下对托管输入状态的借用，再次读取时重新绑定。
原生析构函数只释放读取器持有的本地资源。xlang 在原生状态释放后
调用最后登记的清理函数。[交班汇总](../lib/bindings/mongodb/examples/shift_handoff.xl)
演示了两次读取之间切换来源，累计位置为 32 字节。

同一组 Windows 原生用例以两种优化级别运行，各切换输入 64 次，交替测试
完整文档边界和正常末尾。在读回调内尝试切换来源、读到一半截断后切换来源
都会被拒绝。输入切换不会触发用户清理函数，显式关闭时可观察清理异常。

## 2.57.0 待核事项

| 项目 | 名称数 | 下一步要验证的行为 |
| --- | ---: | --- |
| SDK 配置关闭的客户端加密功能 | 105 | 记录 SDK 构建开关。单独检查各平台能否调用以及禁用时返回的状态，不能据此推断符号缺失。 |
| OIDC 回调 | 18 | 调用时机、超时、取消和回调上下文的释放。 |
| 迭代器和对象标识的非检查版 | 19 | Windows 已对照合法输入值、长度和借用关系。Linux 的测试及输入限制复核仍待完成。 |
| 相关操作 | 10 | 对照客户端创建、数据库枚举、文档初始化、数组构造和读取器的参数、错误和资源所有权。 |
| 游标兼容别名 | 2 | 目标函数已有导入，仍需比较旧名称和服务器编号接口的行为。 |
| BCON 类型检查 | 23 | 区分调用宏时的类型约束与可独立调用的函数。 |
| BCON 构造和上下文 | 10 | 比较分段构造、嵌套状态和失败时的回滚。 |
| TLS 流和配置 | 7 | 检查连接状态、超时、握手失败和底层流的归属。 |
| 客户端生命周期与钩子 | 4 | 确认重置、流创建和休眠钩子的作用域。 |
| 内存、断言和字节序 | 13 | 核对进程级设置、编译器替代实现和异常边界。 |
| 时间、字符串、错误等辅助函数 | 17 | 检查平台差异、可选值和缓冲区容量。 |

报告的 `reviewGroups` 列出逐项名称，`relatedCalls` 给出有证据的相关目标。
例如 `bson_iter_utf8_len_unsafe` 可对照 `bson_iter_utf8` 的长度输出。
找到相关操作后仍保留原条目，直到确认其语义及限制。新出现且不符合规则的名称进入
`unclassified`，不会自动标记通过。

## 2.56.0 与 2.57.0 带检查的迭代器和 ObjectId 读取

[原生对照程序](../lib/bindings/mongodb/test/checked_accessors.c)只对经过验证且
类型匹配的值调用免检查版本。Windows x64 分别使用两个候选包原有的 libbson 2.5.10，
分别以 `-O1` 和 `-O2` 编译。每次读取 630 份文档中的 5,670 个字段，
比较 36 对 ObjectId。Linux x64 仍待运行。

| 对照项 | 数量 | 核对范围 |
| --- | ---: | --- |
| 迭代器 | 13 | 键、字段类型、布尔值、有符号整数边界、双精度位型、Decimal128 双字、日期的秒和微秒、代码、UTF-8 长度及借用指针、ObjectId 指针 |
| ObjectId | 6 | 24 位十六进制串的大小写、复制、相等性、顺序、散列、创建时间 |

两个 UTF-8 入口共用 `bson_iter_utf8`，共对应 18 个已有的带检查入口。
文档包含空串、多字节字符及嵌入零字节的值。负毫秒转换按锁定 SDK 的
截断商和带符号余数比较。错误类型只传给带检查的函数。
这 19 项仍归在 `checkedVariant` 组，记录为合法输入上的对照结果，
不增加导入数。上游的免检查入口不会直接暴露给 xlang。

## 复核方法

用同一份 SDK、头文件目录清单、候选包和运行时头文件重做接口检查。以下命令中，
`$sdk` 是包含 `bson-2.5.10` 和 `mongoc-2.5.10` 的 include 目录，
`$packages` 是包含 `mongodb` 的父目录，`$catalog` 是
[头文件扫描工具](../tools/catalog_extlib_header.py)生成的 JSON 文件。

```powershell
python tools/check_mongodb_api.py --sdk-root $sdk --package-root $packages --runtime-include $runtimeInclude --catalog $catalog --receipt api.json
python tools/review_mongodb_api.py --sdk-root $sdk --package-root $packages --catalog $catalog --api api.json --receipt review.json
python tools/check_mongodb_accessors.py --package-root $packages --headers $sdk --api api.json --review review.json --receipt accessors.json
python -m unittest discover -s tools -p "test_check_mongodb_accessors.py"
python -m unittest discover -s tools -p "test_*mongodb_api.py"
```

复核工具校验清单、两份入口头文件和原生库的 SHA-256，记录实际读取的
`mongoc-config.h`、包清单及接口报告的哈希。构建选项来自指定 SDK 的配置头，
报告不据此证明运行库的实际功能。Linux 需使用对应平台的 SDK 和包分别生成报告。
