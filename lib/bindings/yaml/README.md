# YAML 文档

`yaml` 使用 [libfyaml 0.9.6](https://github.com/pantoniou/libfyaml/releases/tag/v0.9.6) 的 YAML 1.2 文档解析器和输出器。`tools/stage_yaml_extlib.py` 固定源码归档的 SHA-256，并保留上游 MIT 许可。

- `yaml.parse(source)` 解析一个文档。解析失败抛出 `ValueError`。
- `yaml.Document(source)` 保留解析结果。`valid()` 为假时可读取 `errorMessage()`、`errorLine()` 和 `errorColumn()`。
- `kind(path)`、`count(path)` 和 `scalar(path)` 按上游路径语法读取节点。空路径表示根节点。`scalar` 返回长度明确的 UTF-8 文本，路径不存在或节点类型不匹配时返回 `null`。
- `emit(flags)` 输出文档。默认保留别名。单文档输入限 16 MiB，语法深度由上游解析器校验。

`Document()` 创建空文档。使用 `replaceRoot`、`insert`、`append` 和
`setEntry` 写入 YAML 片段。映射键也用 YAML 表达，因而支持序列等复合键。
`removeAt` 和 `removeEntry` 删除已有项，项不存在时返回 `false`。
`style`、`tag`、`anchor` 和 `aliasPath` 读取节点元数据。
`setTag` 和 `setAnchor` 设置元数据，`resolve` 展开别名和合并键。

## 节点和路径查询

`yaml.parse(source, parserFlags)`、`yaml.Document(source, parserFlags)` 和
`validate(source, parserFlags)` 接受解析选项。需要读取注释时传入 `yaml.PARSE_COMMENTS`。
`doc.node(path, flags)` 返回借用节点，找不到时返回 `null`。`doc.requireNode()`
取得根节点，也可传入路径，查找失败会抛出 `ValueError`。

```xl
auto doc = yaml.parse("servers: [{host: alpha}, {host: beta}]")
auto hosts = doc.query("/servers/*/host")
assert hosts.length == 2
assert hosts[1].path() == "/servers/1/host"
assert hosts[1].compareText("beta")
doc.close()
```

可运行的 [query.xl](examples/query.xl) 演示了跨文档复用查询。
`PathExpression(source)` 和 `PathParser.compile(source)` 都支持预编译。
表达式持有源文本的副本，可以在解析器重置或关闭后使用。`dump()` 返回诊断文本，
`toDocument()` 返回表达式树。`expression.execute(node)` 和
`executor.execute(expression, node)` 返回全部匹配节点，未命中时返回空数组。
执行器在收集完结果后自动重置。也可以用 `node.query("*/host")` 从当前节点开始查询。
解析失败会抛出 `ValueError`，可继续使用原解析器。

| 用途 | 接口 |
| --- | --- |
| 父节点与路径 | `parent()`、`documentParent()`、`parentAddress()`、`path()`、`shortPath()`、`pathRelativeTo(base)`、`nearestChildOf(base)` |
| 引用和别名 | `reference()`、`relativeReference(base)`、`dereference()`、`resolveAlias()`、`nearestAnchor()` |
| 序列与映射 | `item(index)`、`pairAt(index)` 接受负数索引。`items(reverse)`、`entries(reverse)` 支持正序和逆序，映射项保留原始索引 |
| 查找键值对 | `lookup(keyYaml)` 按 YAML 解析键，`lookupSimple(text)` 按标量文本查询，`lookupKey(node)` 接受节点，`lookupNull()` 查询空键 |
| 标量和注释 | `isNull()`、`byteLength()`、`utf8Length()`、`scalar()`、`scalarToken()`、`tagToken()`、`comment(placement)`、`comments()` |
| 内容与格式 | `compare(other)`、`compareText(text)`、`compareYaml(source)`、`setStyle(style)`、`emit(flags)`。设置样式后返回实际生效的样式 |
| 标记与元数据 | `marked(i)`、`setMarker(i)`、`clearMarker(i)` 使用 0 至 24 的用户标记，后两者返回原状态。`removeTag()`、`removeAnchor()` 移除标签、锚 |
| 文档元数据 | `state()`、`directive(handle)`、`addDirective(tag)`、`removeDirective(handle)`、`findAnchor(name)`、`anchors()` |

`node.find(path, flags)` 调用原生路径查找，默认使用 YAML 路径。指定
`WALK_FOLLOW` 可沿别名查找，`WALK_PTR_YPATH` 仅返回第一个匹配。
原生 0.9.6 的 JSON 指针在数组索引后继续查找子字段时可能丢失分隔符。
对于 `/servers/1/host` 这类路径，用 `doc.jsonPointer(path)` 或
`node.jsonPointer(path)` 逐段读取。相对形式如 `node.jsonPointer("2/1/host", true)`
会先向上两级。可选 `uriEncoded=true` 启用上游映射键的 URI 解码。指针仅返回节点，
不支持相对指针的 `#` 键名结果。

节点保留所属文档。关闭文档或成功增删、替换树节点、展开别名后，之前取得的
全部节点都会失效，访问时抛出 `RuntimeError`，需要重新查询。仅修改样式、标记、
标签或锚不会使节点失效。已取得的标量、路径、令牌和文档状态快照仍可独立使用。

## 事件和令牌

`Reader.nextEvent()` 和 `Reader.nextToken()` 分别读取事件和词法令牌。每个
reader 使用一种读取模式，支持多文档流。返回的快照可以在 reader 关闭后继续
读取。标记使用从 0 开始的行列号和字节偏移。标量文本保留明确的长度。
`formatStream` 使用上游事件发射器格式化整个流。`Writer` 可直接发射事件，
按文档写入版本、标签指令、映射、序列、标量与别名，再用 `finish()` 取得文本。

`Event.token`、`anchorToken`、`tagToken` 给出主令牌、锚和标签的快照。
简写字段 `text`、`anchor`、`tag` 仍然可用。两类快照都有 `styleStartMark` 和
`styleEndMark`，可用来定位引号等语法字符。`Token.scalarNull` 区分省略的标量和
带引号的空串。集合令牌的 `collectionStyle` 用 `COLLECTION_STYLE_*` 对照，
标量令牌的 `scalarStyle` 用 `SCALAR_STYLE_*` 对照，事件的 `style` 用 `STYLE_*` 对照。
指定 `yaml.PARSE_COMMENTS` 后，令牌的 `comments`、`topComment`、`rightComment`
和 `bottomComment` 提供合并或分位置的注释。没有相应注释时返回 `null`。

通过 `tagHandle`、`tagSuffix`、`tagShort` 读取标签组成部分，标签指令另有
`tagPrefix`。文档开始事件的 `documentState` 记录当时的版本、JSON 模式、
指令和隐式标记。用 `directives` 中的 `isDefault` 区分默认与显式指令。
文档结束时的实际隐式标记请读结束事件的 `implicit`，开始快照不会回填。
`defaultVersion()` 返回默认版本，`supportedVersions()` 枚举可用版本。
`Version.supported()` 和 `compare(other)` 使用上游的版本判断，每个分量范围为 0 至 255。

## 回调读写

可运行示例见 [callbacks.xl](examples/callbacks.xl)。`Reader(input=read)` 按需调用
`read(int capacity) as bytes`，返回不超过容量的字节，空字节串表示输入结束。
回调可以返回短块，也可以在 UTF-8 字符中间分块。桥接层检查长度和原始 NUL，
再复制到解析器提供的缓冲区。`nextEvent()`、`nextToken()`、`format()` 和
`formatTo(output, emitterFlags, extraFlags)` 都可用于回调输入。

`formatTo` 和 `Writer(output=write)` 按块调用
`write(c_int kind, yaml.OutputChunk chunk) as c_int`。用 `WRITE_*` 判断块类型。
回调返回实际写出的字节数，少写或多写均会中止输出。视图只在回调中有效，
用 `chunk.copy` 保留数据。缓冲写入用 `finish()` 取得字符串，回调写入用
`finishOutput()` 发射流结束事件。失败前已写出的部分可能保留在接收端。
在回调外用 `close()` 提前关闭并释放回调。请在同一线程串行使用，每次回调内
不能关闭或再次读写同一实例。回调捕获读写器时要显式关闭以断开引用。

解析和发射选项分别使用 `PARSE_*` 和 `EMIT_*`。可将 `emitIndent(n)`、
`emitWidth(n)` 与其他发射标志按位或组合。回调输出还支持 `EXTRA_*`，
例如 `EXTRA_EXTENDED_INDICATORS` 能区分冒号、逗号等标点的输出类型。

原生文档保留一份输入副本，因为上游 token 可以借用输入。读取标量时复制其内容并交给语言管理。输出器分配的文本直接转移给语言管理，释放时调用分配该内存的原生模块。文档对象释放原生树。

旧包的 `get` 和 `listAt` 使用按行查询和共享列表状态。新版入口是 `parse` 和显式节点路径。例如，`yaml.parse(source).scalar("/fruits/0")` 读取第一项。

## 构建和运行范例

需要 Python 3.12、CMake、Ninja、目标平台的 GCC 和 xlang SDK 头文件。默认使用
`release/<平台>/include`，也可指定 `--runtime-include`。下面的 PowerShell 命令为 Windows x64 生成独立的测试包目录。

```powershell
python tools/stage_yaml_extlib.py --build-dir build/yaml-native --package-root build/yaml-packages
$env:XLANG_PACKAGE_PATH = (Resolve-Path build/yaml-packages).Path
release/win_x64/xl.exe run lib/bindings/yaml/examples/document.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/callbacks.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/query.xl
```

Linux x86_64 使用 `python3` 构建，并通过 `XLANG_PACKAGE_PATH="$PWD/build/yaml-packages" release/linux_x64/xl run lib/bindings/yaml/examples/document.xl` 执行范例。预期输出 `YAML document ok`。

`python tools/check_yaml_extlib.py --cli release/win_x64/xl.exe --package-root build/yaml-packages --native-work build/yaml-native` 运行原生 C 边界和桥接分配失败用例，以及 xlang 语义检查、JIT 和独立 AOT 测试。Linux 将 `--cli` 改为 `release/linux_x64/xl`。AOT 程序随附原生库，Windows 将 DLL 放在程序同级，Linux 通过 `LD_LIBRARY_PATH` 指定同批 `.so` 的目录。
