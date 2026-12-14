# 原生 xlang 语义补全

## 通道与异步结果的成员提示（0.170 至 0.173）

把下面的代码保存为 `channels.xl`。通道可以缓存一个值。等异步发送完成后，`pipe.count()` 会返回 `1`。

```xlang
import concurrent
func main(...) as int
    channel<int> pipe=channel::<int>(1)
    auto sending=pipe.sendAsync(42)
    assert sending.wait()
    println(pipe.count())
    pipe.close()
    return 0
end
```

按 Ctrl+Space 查看候选，按 Ctrl+Shift+Space 查看当前参数。下表用 `▏` 标出光标。

| 编辑位置 | IDE 中可以看到的内容 |
| --- | --- |
| `pipe.co▏` | `count()` 返回 `int`。 |
| `pipe.sendA▏` | `sendAsync` 接受一个 `int`，返回 `future<int>`。删除 `import concurrent` 后，这个候选会消失，同步方法仍然可用。 |
| `pipe.sendAsync(▏` | 提示第一个参数 `int value`。修改通道的元素类型后，提示会跟着更新。 |
| `sending.wa▏` | `wait()` 返回 `bool`，另有带超时和截止时间的等待方法。 |
| `sending.then(▏` | 提示回调类型 `func(int) as U`。这里的 `U` 代表回调的返回类型。传入返回字符串的回调后，下一次 `.then(` 会提示字符串参数。 |

输入 `.catch(` 和 `.finally(` 也能查看各自的回调参数。普通的 `if` 或 `try` 语句中的同名关键字不会触发这些成员提示。取消令牌和接收结果显示为 `CancellationToken` 和 `ChannelReceiveResult<int>`，隐藏编译器内部的句柄类型。

## 字符串和容器的成员提示（0.167 至 0.169）

把下面的代码保存为 `words.xl`。运行后会分两行输出 `MIDDLE` 和 `3`。

```xlang
func main(...) as int
    string line="one,two"
    auto words=line.split(",")
    words.insert(1,"middle")
    println(words[1].toUpper())
    println(words.length.toString())
    return 0
end
```

用 Ctrl+Space 查看候选，按 Tab 或 Enter 接受。用 Ctrl+Shift+Space 查看当前参数。下表用 `▏` 标出光标。

| 编辑位置 | IDE 中可以看到的内容 |
| --- | --- |
| `line.spl▏` | `split` 返回 `array<string>`。 |
| `line.split(▏` | 第一个参数是 `string sep`。调用者已经给出了 `line`，因此不再列出接收者。 |
| `words.insert(1, ▏` | 当前参数是 `string value`。把数组改成 `array<int>` 后，提示会变为 `int value`。 |
| `words[1].toU▏` | 提供 `toUpper`，其返回类型为 `string`。 |
| `words.len▏` | 提供只读属性 `length`，类型为 `int`。 |
| `words.length.toS▏` | 提供无参的 `toString()`，返回 `string`。 |

支持 `array`、`list`、`set` 和 `dict` 的编译器内置方法。数组的 `remove` 接收索引和可选数量，字典的 `remove` 接收字符串键。容器方法仅接受位置参数。服务按接收者的静态类型选择候选，不会猜测 `var` 在运行中的实际容器类型。对可空字符串可写 `value?.length`，返回类型为 `int?`。内置成员没有用户源码中的声明位置。

[长度与转换测试](../tools/check_lsp_builtin_members.py) · [容器方法测试](../tools/check_lsp_container_members.py) · [字符串方法测试](../tools/check_lsp_string_members.py)

## 枚举值、构造项与导入类型（0.164 至 0.166）

把下面的代码保存为 `answers.xl`，运行后会输出 `hello`。

```xlang
enum Status as int32
    ready=1
    done=2
end

enum Answer<T>
    found(int key, T value)
    empty
end

func main(...) as int
    Status state=Status.ready
    Answer<string> result=Answer::<string>.found(int(state), "hello")
    match result
    case found(key, text)
        println(text)
    case empty
        println("empty")
    end
    return 0
end
```

在 IDE 中可用 Ctrl+Space 手动补全，用 Ctrl+Shift+Space 查看参数提示。`▏` 表示光标位置。

| 编辑位置 | 操作结果 |
| --- | --- |
| `Status.▏` | 提供 `ready` 和 `done`，显示类型 `Status`。 |
| `Answer::<string>.▏` | 列出 `found` 和 `empty`，详情显示参数类型和返回类型。 |
| `Answer::<string>.fo▏und(int(state), "hello")` | Tab 或 Enter 只替换名称，保留两边已有的代码。 |
| `Answer::<string>.found(int(state), ▏` | 即使还没输入右括号，也能显示 `string value` 为当前参数。 |

数值枚举成员直接作为值使用。带构造项的枚举需要调用构造项，即使没有参数也要写成 `Answer::<string>.empty()`。构造项只接收位置参数。使用泛型枚举时请显式写出类型参数，服务不会将未确定的 `T` 提示为已解析的类型。

如果另一个文件以 `export enum Answer<T>` 导出这个类型，通过 `import my_dep as reply` 引入，补全详情和参数提示会显示 `reply.Answer<string>`。修改别名或依赖文件中的声明后，无需先保存即可重新查询。导入名称只影响展示，跳转位置仍指向声明所在文件。

[枚举成员测试](../tools/check_lsp_enum_members.py) · [构造参数测试](../tools/check_lsp_enum_signature.py) · [跨文件类型显示测试](../tools/check_lsp_type_display.py)

## 通过协议使用方法和属性（0.161 至 0.163）

将下面的示例保存为 `values.xl`，运行后会打印 `hello`。在 `edit` 函数中输入 `view.` 可以看到 `echo`。这里的 `view` 声明为 `Values<string>`，因此 `echo` 的参数和返回值都是 `string`。只有实现类 `Strings` 声明的 `data` 字段不会出现在协议成员列表里。

```xlang
protocol Values<T>
    func echo(T text) as T
    get cell(int key) as T
    let cell(int key, T value)
end

class Strings
    array<string> data = array["xlang"]
    func echo(string text) as string
        return text
    end
    get cell(int key) as string
        return self.data[key]
    end
    let cell(int key, string value)
        self.data[key] = value
    end
end

func edit(Values<string> view)
    view.cell[0] = view.echo("hello")
    println(view.cell[0])
end

func main(...) as int
    Strings items = Strings()
    edit(items)
    return 0
end
```

在 `edit` 函数中尝试以下操作，`▏` 表示光标位置。

| 编辑位置 | 预期行为 |
| --- | --- |
| `view.ec▏ho("hello")` | 按 Ctrl+Space 查找方法，接受后替换完整名称并保留实参。 |
| `view.ce▏ll[0] = view.echo("hello")` | 选择可写的 `let cell`，检查下标和写入的值。 |
| `println(view.ce▏ll[0])` | 选择可读的 `get cell`。 |
| `view.cell[▏0] = "hello"` | 按 Ctrl+Shift+Space 查看 `view.cell[int key] = string`。 |
| `view.ec▏ho("hello"` | 缺少右括号时仍能补全方法名。按 Tab 接受后，右括号仍需自己补齐。 |

方法重载保留独立的参数列表和协议声明位置。无参属性返回容器时，补全也检查容器接受的下标类型与数量。复合赋值要求候选同时可读、可写，并且运算符与右值类型匹配。接收者和参数仍在编辑时，静态检查会使用当前原文。

恢复未闭合调用时，光标必须位于同一行内紧接调用或下标的名称上，也可以放在成员访问的点号后。括号不匹配、后方另有未闭合调用或下标中完全没有表达式时，服务不会猜测参数。

[方法与重载](../tools/check_lsp_protocol_methods.py) · [属性与下标](../tools/check_lsp_protocol_properties.py) · [未闭合调用](../tools/check_lsp_callee_recovery.py)

## 带下标的实例属性（0.155 至 0.160）

在 IDE 里打开下面的代码。试着只删掉 `cell` 的末尾两个字母，在 `grid.ce` 后按 Ctrl+Space。按 Tab 或 Enter 选中 `cell`，右侧的 `[row, 0] += 2` 会保留。Ctrl+Z 撤销这一步。运行完整示例会打印 `12`。

```xlang
class Grid
    private array<int> cells = array[0, 0, 0, 0]
    get cell(int row, int column) as int
        return self.cells[row * 2 + column]
    end
    let cell(int row, int column, int value)
        self.cells[row * 2 + column] = value
    end
end

auto grid = Grid()
int row = 1
grid.cell[row, 0] = 10
grid.cell[row, 0] += 2
println(grid.cell[row, 0])
```

| 光标位置 | 补全行为 |
| --- | --- |
| `println(grid.ce▏[row, 0])` | 用两个下标表达式选择可见的 `get`。无参 `get` 返回可索引容器时，也可按编译器规则读取。 |
| `grid.ce▏[row, 0] = 10` | 用两个下标和赋值右侧的类型选择 `let`。 |
| `grid.ce▏[row, 0] += 2` | 先匹配读取，再用读到的值选择 `let`。只读和只写属性都会被排除。 |
| `grid.cell[ro▏, 0]` | 补全局部变量 `row`。即使存在不同下标类型的重载，或者尚未输入右方括号，也可以请求表达式补全。 |

属性名补全使用已经写出的下标。若只输入 `grid.▏`，服务不会猜测要填几个下标。下标里的表达式也可以继续访问成员。接收对象或前面的参数有语义错误时，先修复该错误再请求补全。

### 查看当前参数

在已命名的 `.xl` 文件中，输入 `grid.cell[` 会打开参数提示。继续输入 `row,`，高亮会移到 `int column`。也可以把光标放在已有的方括号内，按 Ctrl+Shift+Space 查看。按 Esc 收起提示，键盘焦点留在编辑器里。

| 光标位置 | 参数提示 |
| --- | --- |
| `println(grid.cell[row, ▏])` | `grid.cell[int row, int column] as int` |
| `grid.cell[row, ▏] = 10` | `grid.cell[int row, int column] = int` |
| `grid.cell[row, ▏] += 2` | 写入类型显示在 `]` 之后。只有两个下标可被高亮。 |

多个重载都可用时，服务根据已填的下标选择签名。对普通赋值，还会参考等号右侧的值。光标位于内层函数调用时优先显示该函数。普通数组下标没有独立签名。IDE 连接支持 `[` 触发的服务时才自动请求下标提示。

函数重载也会考虑光标所在的位置。例如 `choose` 同时接受一个或两个整数时，输入 `choose(1,` 就会选中两个参数的重载。输入命名参数时，按参数名高亮对应位置。

从 0.160 起，回到已经闭合的 `choose(▏1, 2)` 或 `grid.cell[▏row, 0]` 时，服务还会参考后面已有的参数个数。用 Ctrl+Shift+Space 查看时，高亮第一个参数，并优先选中能容纳第二项的重载。对于 `choose(▏choose(1, 2))`，内层调用整体只占外层的一个参数。[回到前面参数的测试](../tools/check_lsp_signature_suffix.py)

[下标签名](../tools/check_lsp_indexed_signature.py)和[函数重载](../tools/check_lsp_signature_overloads.py)覆盖两种参数标签格式，包含未保存的改动。[IDE 参数窗口测试](../tests/signature_view_test.c)检查自动弹出、高亮范围、焦点和关闭行为。

[属性重载](../tools/check_lsp_indexed_property.py)、[下标表达式](../tools/check_lsp_property_arguments.py)和[连续修改前缀](../tools/check_lsp_word_projection.py)都有独立协议测试。

## 成员赋值与类属性补全（0.153 至 0.154）

在实例名称后输入点号，或在已有名称中按 Ctrl+Space。下面用 `▏` 表示光标。

```xlang
class Score
    private int points = 0
    get total() as int
        return self.points
    end
    let total(int value)
        self.points = value
    end
    get doubled() as int
        return self.points * 2
    end
    let resetTo(int value)
        self.points = value
    end
end

auto score = Score()
score.total = 7
score.total += 1
println(score.doubled)
```

| 输入位置 | 本例提供的属性 | 选择依据 |
| --- | --- | --- |
| `println(score.▏)` | `total`、`doubled` | 可访问的无参 `get` |
| `score.▏ = 7` | `total`、`resetTo` | 能接收右侧值的 `let` |
| `score.▏ += 1` | `total` | 有可访问的 `get`，并能将读取的属性值交给匹配的 `let` |
| `score.▏ ?= 1` | 无 | 当前编译器不允许对属性使用 `?=` |

实例字段和静态字段按接收者及访问权限分别显示。给成员赋值时会过滤方法。读取成员、调用方法和查询签名仍保留方法。多返回值接收位置只列出字段。需要下标的属性不会被当作无参属性插入。

有多个同名 `let` 时，语言服务使用编译器的重载解析规则。例如 `int` 和 `string` 两个重载分别对应整数和字符串右值。没有匹配项时会省略该属性。按 Enter 或 Tab 接受候选只替换光标所在的名称，Ctrl+Z 可撤销。

客户端声明 `completionItemKind.valueSet` 支持 Property（10）后，服务按属性返回候选。未声明这一能力的旧 IDE 将收到 Field（5）。读取项的声明位置指向 `get`，写入项指向选中的 `let`。这两个位置来自当前编辑快照，包含其他已打开但未保存的依赖文件。

[成员赋值测试](../tools/check_lsp_member_assignment.py)和[属性补全测试](../tools/check_lsp_property_completion.py)覆盖逐项与共享编辑范围、访问控制、继承、泛型、重载、修改和撤销。

## 空白语句和赋值左侧（0.150）

在函数体的空行或分号后的语句空位按 Ctrl+Space，可以查看光标处可见的名称。按 Tab 或 Enter 只插入选中的名称，后面的注释仍留在原处。光标在已有标识符中时，补全替换整个标识符。按 Ctrl+Z 可以撤销这一次替换。

下面用 `▏` 表示光标。假设 `total` 已经初始化，`count` 已声明但尚未赋值。

| 光标所在位置 | 可用操作 |
| --- | --- |
| `▏ // 待处理` | 选择 `total`，得到 `total // 待处理` |
| `co▏Old = 1` | 选择 `count`，得到 `count = 1` |
| `to▏Old += 1` | 选择 `total`，得到 `total += 1` |
| `total, co▏Old = both()` | 选择第二个赋值目标 `count` |

赋值左侧会排除常量、函数和隐式的 `self`。普通赋值允许写入尚未初始化的局部变量，复合赋值需要先读出原值。光标移出分支或循环后，分支或循环内声明的名称不再出现。补全不会消除未保存代码中的诊断。

## 大量同名前缀的候选（0.151）

一次最多显示 4,096 项。如果还有其他匹配项，继续输入名称就会重新查找，包括首批没有显示的名称。退格可恢复更宽的匹配范围。空白语句和超长列表需要配套的新版 IDE，Windows 下同时使用同次验证的 `xlang_ide.exe`、`xlang_ide_xge.dll` 和 `xlang-ls.exe`。

## 下标和集合元素补全（0.147）

把光标放在下标、集合元素、字典键或值的位置，按 Ctrl+Space 查看当前作用域中的名称。下表用 `▏` 标出光标，假设已经定义了 `index`、`count` 和 `key`。

| 操作前 | 选中候选后 |
| --- | --- |
| `items[▏]` | `items[index]` |
| `items?[▏]` | `items?[index]` |
| `[7, ▏, 9]` | `[7, count, 9]` |
| `{▏: 7}` | `{key: 7}` |
| `{"total": ▏}` | `{"total": count}` |
| `use(items[ind▏)` | `use(items[index)` |

最后一行中下标还缺少 `]`。服务临时补齐查询所需的分隔符，保留外层原有的 `)`。接受候选只替换名称，仍需自己输入 `]` 才能完成表达式。按 Ctrl+Z 一次即可撤销刚才的补全。

光标落在注释或字符串内、空白右侧已有元素、括号缺失位置无法确定时，服务会跳过空位补全。候选来自当前作用域，具体类型是否适合作为下标、键或值由静态检查判断。详见[集合补全协议测试](../tools/check_lsp_collection_completion.py)。

## 在条件和循环头中补全（0.146）

输入 `if ` 后按 Ctrl+Space，可以选择当前作用域里的变量。假设前面已声明 `bool ready = true`，在 `if ▏ then return 1 end` 中选中 `ready` 后，会得到 `if ready then return 1 end`。这里的 `▏` 表示光标。请在光标与 `then` 之间留出空格，避免名称与关键字连在一起。

同样的操作适用于 `elseif ▏`、`while ▏`、`for item in ▏` 和 `match ▏`。也可以在括号内或运算符后补全，例如 `if (▏)` 和 `if count > ▏ then`。按 Enter 或 Tab 接受候选，按 Ctrl+Z 撤销这次插入。

在函数末尾新写一行 `if `、`while ` 或 `for item in `，还没写语句体和对应的 `end` 时也可以请求补全。服务会检查下一处有效内容。如果遇到外层的 `end`、`else`、`elseif` 或文件末尾，服务会临时补齐这个块，重新解析成功后才返回候选。保存、编译与静态检查继续使用编辑器原文，缺少 `end` 的报错会保留到代码补齐为止。

两种协议编辑范围的用例见 [条件补全测试](../tools/check_lsp_condition_completion.py)，插入和撤销操作见 [IDE 补全测试](../tests/completion_view_test.c)。

## 空表达式位置的手动补全（0.142）

在返回值、赋值右侧或运算符后按 Ctrl+Space，可查看当前位置能用的名称。下表用 `▏` 标出光标。假设函数中已经声明了 `int count = 7`，选中 `count` 后按 Enter 或 Tab 会得到以下结果。

| 操作前 | 接受候选后 |
| --- | --- |
| `return ▏` | `return count` |
| `int copy = ▏ // 份数` | `int copy = count // 份数` |
| `total += ▏` | `total += count` |
| `return plus(5 + ▏, 1)` | `return plus(5 + count, 1)` |

空位置只插入选中的名称，保留右侧的注释、逗号和括号。按 Esc 取消，按 Ctrl+Z 可一次撤销插入。如果光标在已有标识符开头或内部，仍替换整个标识符。

关键字后需要留出分隔，例如 `return ▏`。如果空白之后已有一个值，或光标在注释、字符串内，服务不会在这里补入新值。输入分隔符不会自动弹出空前缀列表。补全仍要求编译器能够解析当前上下文，候选是否符合目标类型由静态检查判断。

单次查询只在补全用的 token 流中加入占位符。语义检查、编译与保存继续使用原文。[协议回归](../tools/check_lsp_empty_expression.py)同时验证客户端接收逐项编辑范围和共享编辑范围时的行为。

## 空参数位置的手动补全（0.140）

在函数调用的左括号或逗号后按 Ctrl+Space，可以直接列出当前位置可见的名称。假设已有局部变量 `zzLocal`，下表中的 `▏` 表示光标。选中它再按 Tab 或 Enter，撤销一次即可恢复原文。

| 操作前 | 接受候选后 |
| --- | --- |
| `plus(▏)` | `plus(zzLocal)` |
| `plus(▏, 8)` | `plus(zzLocal, 8)` |
| `plus(7, ▏` | `plus(7, zzLocal` |

仅键入左括号或逗号时仍显示签名提示。空参数补全保留空白、注释和右侧已有的标点。光标落在标识符开头或内部时仍替换完整标识符。若空白后已经有实参、光标在字面量或注释内，或当前括号用于分组，服务不会在这里插入空参数候选。

服务复用编译器词法器确认插入点，在本次补全解析中加入临时标识符。普通检查和保存使用原文。候选来自当前可见符号，参数类型不匹配仍由静态检查报告。协议测试覆盖逐项返回编辑范围和共享编辑范围两种客户端，见 [check_lsp_empty_argument.py](../tools/check_lsp_empty_argument.py)。

## 调用参数补全（0.139）

在已命名的 `.xl` 文件里输入 `plus(z` 时，签名提示刚打开也可以继续输入首个参数。例如作用域内有 `zzLocal`，选中后按 Tab 只把 `z` 替换为 `zzLocal`。如果右侧已有 `)`，它会保留。如果右侧没有 `)`，补全也不会写入这个字符。输入 `plus(box.` 可查询成员，包括来自未保存依赖的成员。

自动查询跟随标识符和成员点号。空格、左括号、逗号等分隔符会结束上一段自动查询，数字开头的前缀也不会发起自动查询。Ctrl+Space 仍可主动查询，左括号和逗号仍可触发签名提示。

未闭合调用的恢复仅适用于原生补全。词法器到达文件末尾时若仍有未配对的左括号，服务会核对光标与调用的关系，在查询的 token 流中临时闭合调用，复用前端词法器恢复后续语句分隔符。检查、保存和编译都使用原文。括号错配、未闭合注释、无关的后续调用或超过 256 层的嵌套不会触发该恢复。协议回归见 [check_lsp_open_call.py](../tools/check_lsp_open_call.py)。

## 早期实现记录

2026-10-22 服务 0.9：原生补全请求捕获不可变正文引用，使用行索引验证位置，物理别名验证留在工作线程。光标查询与常驻后台检查分开执行；后台完整 IR 检查不会占用光标查询的任务队列。当前补全仍按查询构建私有语义上下文，函数级复用与修改后的增量补全继续开发，不能把后台检查会话的命中计数当作补全命中计数。

2026-10-22 开发更新：服务 0.7 默认在进程内组合共享 xlang 前端完成语义补全，移除每次查询的能力探测进程、临时覆盖文件和分析进程。保留局部作用域、成员类型、未保存依赖、来源／导入候选守卫以及 IDE 的过期结果校验。协议 owner 同时等待输入和旧查询线程的真实完成信号，避免回收轮询延迟下一次补全。已发布候选保持原版本，开发版本的验收记录见 [长期实施计划](lsp-development.md)。

补全及诊断客户端保留文档镜像，按 `textDocumentSync` 协商增量或全文变化。重复查询复用未变正文，不关闭并重新打开全部文档；单字修改按 UTF-16 范围发送最小连续差异。原生语义查询当前仍新建私有 AST，尚未实现函数级语义增量。服务 0.8 的默认快照诊断和导航也已接入原生检查／索引，保存后兼容模式和 C 桥接仍有 CLI 路径。独立编译器 XRT 与 IDE 的 XGE/XRT 按进程隔离，详见 [分析核心](lsp-analysis-core.md)。

2026-10-07，原生 CodeEdit 已接入真实光标补全查询。命名的 `.xl` 文档在 xlang 模式下，以当前正文和全部已打开命名 `.xl` 的未保存内容查询候选。无需先成功检查，也不把候选当作整份编译成功。

## 使用

开发服务 0.7 的原生补全使用自身构建绑定的共享前端，不再要求所选执行编译器支持 `--completion-at`。服务启动仍保留 `--compiler` 配置，供诊断／导航及显式 CLI 兼容后端使用。已发布旧服务和显式 CLI 后端仍要求编译器支持 `check --json --source-overlay --source-report --completion-at`。编辑器保留 C/xlang 双语法；未命名文档继续提供目录补全。命名 C/header 可单独配置 clangd，见 [C 原生补全](c-language-service.md)。

`initialize.initializationOptions.completionBackend` 可选 `native`（默认）或 `cli`；其他值返回无效参数。`capabilities.experimental.nativeCursorCompletion` 和 `completionBackend` 明确返回实际后端。CLI 是兼容／对照路径，原生分析失败时不会静默改用 CLI。CLI 恶意响应测试显式选择此路径，不能将它们当作原生语义路径的验证。

本轮验证使用[固定补全工具链](../build/toolchains/demo6-completion-a96b23d8-16c9-4eae-9da7-6d082d45f5a7/xl.exe)。在 `ide` 目录启动本地验证版本：

```powershell
.\release\xlang_ide.exe --compiler .\build\toolchains\demo6-completion-a96b23d8-16c9-4eae-9da7-6d082d45f5a7\xl.exe
```

- Ctrl+Space 主动查询；点号输入触发成员查询，已有候选期间继续输入会查询当前版本。
- 使用上下键选择，Enter 或 Tab 提交，Esc 关闭。取消后晚到回复不会重新打开窗格。
- 显示编译器返回的名称与规范类型；真实重载保留不同签名和身份。语义候选与静态目录组合，相同名称优先使用语义候选。
- 当前输入未保存时照常查询。字符串、注释、只读文档、多选区、外部冲突和模态窗口不发起语义请求。

例如：

```xlang
func main(...) as int
    int result = 7
    return reOther
end
```

光标在 `re` 后选择 `result`，替换整段 `reOther`，包含光标右侧后缀。点号后的成员使用零宽度插入。一次撤销恢复提交前的编辑器正文；SDK 原生撤销后的光标位置由现有编辑器行为管理。UTF-16 范围按当前 UTF-8 正文映射，中文、非 BMP 字符及 BOM 坐标受验证；编辑器内部换行规范化与磁盘 EOL/BOM 元数据仍由文档层保存。

## 独立同步与提交

[原生适配](../src/ui/completion_view.c) 使用独立后台客户端，查询不关闭诊断连接中的文档或替换诊断批次。补全进行时后台诊断更新问题数据，不切换底栏页夺取输入焦点；取消检查不撤销独立候选。每次捕获稳定文档 ID、路径、显示语言、外部状态和 CodeDocument 版本，最多 64 份、每份 8 MiB、总计 32 MiB。compiler、入口目录及包搜索环境改变后重建连接；崩溃或停止后的新主动查询重新同步当前全文。

GUI owner 按当前标签、单一插入光标和焦点核对回复，拒绝错请求、错版本、坏 UTF-16 位置、不完整 token 范围、不同 textEdit、非普通文本、非法身份和错误来源合同。所有列表字符串由保留的独占 JSON 结果拥有。提供者组合期间只验证批次一次，静态名称用排序索引查重，避免两个大列表逐项交叉扫描。全部候选共用已验证的替换范围，逐项只核对四个 LSP 数值，避免反复扫描长正文。

SDK 负责候选过滤、导航和弹窗。异步语义列表刷新后通过公开 ListView API 重置旧滚动偏移并确保选中行可见；单行窗格高度包含边框。词中替换时清除与右侧后缀重叠的内联提示。在完成输入的预览回调中，再检查当前文档/依赖/环境并处理已到达的守护通知；通过公共编辑动作替换整个 token、设置选区并消费默认插入，形成一次编辑事务。输入回调发生在 SDK 事务内，下一次查询在 owner 帧中取事务结束后的真实版本。取消候选后才释放借用文本，提交文本独立保留至本次事务结束。

Esc、失焦、光标移动、标签切换、改名/关闭/槽复用、正文/依赖/显示模式/外部状态变化会取消旧请求并关闭结果。新的 Ctrl+Space 或输入请求使用当前状态；候选不会用于另一个文档。

服务的 `background-poll` 持续守护按一秒加扫描耗时复核磁盘来源、候选、包描述和工具链身份。GUI 收到通知即撤销候选，提交前先排空已到达的通知；这不是即时文件变化检测。打开文档的本地版本/身份变化直接在提交前校验。服务协议、容量及编译器语法支持范围见 [补全服务](semantic-completion-service.md) 和 [编译器查询](compiler-completion.md)。

## 验收与边界

[真实原生测试](../tests/completion_view_test.c) 验证 Ctrl+Space、点号、Enter/Tab、整段后缀替换、一次撤销/重做、中文/BOM/换行规范化、未保存依赖与类型、遮蔽/重载、目录去重、连续输入、恶意响应、取消/焦点/标签/文档复用、模态/环境变化、来源守护、重启与旧工具链后备。完整回归使用固定 SDK 和不可变编译器副本，保留严格构建、输入指纹及新鲜原生截图。

```powershell
.\tools\test.ps1 -Configuration Release -CompilerPath <索引兼容的 xl.exe> -CompletionCompilerPath <支持光标查询的 xl.exe>
```

定版左侧命令、右侧上工作空间/下项目属性、中央编辑器下方底栏及单栏帮助保持。补全直接在原生编辑器候选窗格显示，不新增 Dock。

固定 SDK 前缀缓冲区为 255 字节；更长的当前前缀不发起 GUI 语义查询，服务的 512 字节名称合同保持。无支持能力、查询不可用或来源验证失败时继续显示目录候选。C 原生补全已另接 clangd；C 诊断/定义/大纲/悬停 GUI、完整工程输入、显式文件覆盖/失败包探测、资源创建/新 XLON、全局修复、性能、实体输入/DPI 与发布继续实施。

最终构建、完整回归、当前输入和改动证据见 [本轮核验](../build/native-completion-final-verification.json) 与 [进度](progress.md)。

![原生语义候选与英文后缀替换](assets/native-semantic-completion-light.png)

![深色主题与中文候选](assets/native-semantic-completion-dark.png)
