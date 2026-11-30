# currency

`currency` 是有符号的四位十进制定点金额。它的原始值为 64 位整数，单位是万分之一。可表示的范围为 `-922337203685477.5808` 到 `922337203685477.5807`。

```xlang
auto unitPrice = $12.3456
currency discount = 0.25
currency total = unitPrice * 3 - discount
println(total)
```

`$12.3456` 可以在任何期待金额的表达式里使用。显式声明 `currency` 时，初始化位置的十进制数字也按金额解析。编译器直接读取字面量文本，检查范围和小数位数，并生成原始定点常量。计算得到的整数需要通过 `currency.fromInt` 显式转换。

金额之间可以相加、相减和比较。单个金额可取正、取负，或乘以有符号 64 位范围内的整数。算术结果超出表示范围时抛出 `RangeError`。比例操作使用 `currency.mulRatio`。

| 调用 | 用途 |
| --- | --- |
| `currency(text)`、`currency.parse(text)` | 读取十进制金额文本 |
| `currency.format(amount)` | 生成十进制金额文本 |
| `currency.fromInt(value)` | 将整数视为整单位金额 |
| `currency.toInt(amount, mode)` | 舍入到整单位，默认向零舍入 |
| `currency.abs(amount)` | 取绝对值 |
| `currency.round(amount, digits, mode)` | 保留 0 到 4 位小数，默认取最近偶数 |
| `currency.mulRatio(amount, numerator, denominator, mode)` | 乘以有理数，默认取最近偶数 |

`CurrencyRound` 的成员为 `towardZero`、`halfEven` 和 `halfAwayFromZero`。货币值进入 `var` 后保留其类型，`is currency` 可检查类型，`as currency?` 在类型不匹配时返回 `null`。XLON 保留金额类型。JSON 交换可用 `currency.format` 输出字符串，再在读取时解析该字符串。

C 接口按值接收和返回 XRT 声明头中的 `xcurrency`。C 侧的 `123456` 对应 xlang 的 `$12.3456`。调用边界传递原始定点值，业务代码可直接调用 XRT 的检查运算。

验证字面量、语言运算、动态值、容器和 C ABI 可运行 `python test/test_currency.py --xl <xl 可执行文件路径>`。
