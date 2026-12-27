# treesitter 2.0.0

用 [Tree-sitter 0.25.10](https://github.com/tree-sitter/tree-sitter/releases/tag/v0.25.10) 对 UTF-8 源码做增量解析、定位节点和结构查询。当前绑定内置 [C 0.24.1](https://github.com/tree-sitter/tree-sitter-c/releases/tag/v0.24.1) 和 [JSON 0.24.8](https://github.com/tree-sitter/tree-sitter-json/releases/tag/v0.24.8) 两套语法。

## 读取与编辑

```xl
import treesitter

func main(...) as int
    auto tree = treesitter.Tree("json", "{\"茶\":1}")
    try
        auto value = tree.query("(number) @value")[0]
        tree.edit(value.span.startByte, value.span.endByte, "[2, 3]")
        println(tree.source())
        println(value.text)
    finally
        tree.close()
    end
    return 0
end
```

第一行输出修改后的 JSON，第二行仍是修改前的数字 1。节点和范围都是独立快照。编辑后应重新查询以获取新位置。另见 [C 函数重命名](examples/rename.xl) 和 [缺失分号修复](test/nodes.xl)。

- `Tree(language, source)` 接受 `"c"` 或 `"json"`。语法错误仍产生可检查的树，可以用 `hasError()` 判断。每棵树独占解析器，同一棵树应串行使用。`close()` 可重复调用。
- `root()` 返回根节点。`descendant(startByte, endByte, named=true)` 返回覆盖范围的最小具名节点。传入 false 也可定位标点。节点有 `kind`、`text`、`span`、`named`、`hasError`、`isError`、`missing`。缺失节点的文本可为空。
- `edit(startByte, endByte, replacement)` 替换左闭右开的字节区间。相同起止位置为插入，空替换为删除。位置从 0 开始，列和偏移量均按 UTF-8 字节计数，换行以 LF 为准。切开多字节字符会抛出 `ValueError`，原树保持不变。源码上限 8 MiB，不接受 NUL。
- 编辑时先在共享副本上调用 `ts_tree_edit`，再把它传回解析器[增量解析](https://tree-sitter.github.io/tree-sitter/using-parsers/3-advanced-parsing.html)。返回新版本中语法结构发生变化的 `array<Span>`。只改名称时结构可能不变，返回空数组是正常情况。每个范围有 startByte、endByte、startRow、startColumn、endRow、endColumn。源码拼接和编辑位置换算仍可能扫描整段文本。
- `query(pattern, limit=10000)` 按[捕获顺序](https://tree-sitter.github.io/tree-sitter/using-parsers/queries/4-api.html)返回节点数组。模式中的 `@name` 对应节点的 `capture == "name"`。可用 `patternIndex` 和 `matchId` 区分同次查询的模式和匹配。查询语法错误会报告字节位置。暂不执行谓词或指令，遇到它们会报错。
- 查询文本上限 64 KiB，同时进行的匹配上限 4096，捕获数上限可在 1 至 100000 内指定。单次捕获名和文本合计最多 16 MiB。超限抛出异常，不返回截断结果。
- 原有 `language`、`nodeType`、`editType`、`queryCapture`、`inputEncoding`、`logType` 保留名称映射。名称映射未反映语法安装状态。`maxDepth` 仍逐字符计括号，包括引号内的括号。

## 构建和验证

在仓库根目录使用 Python 3.12 以上和 GCC、G++ 运行。工作目录放在仓库外。

```powershell
python -B tools/check_treesitter_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验上游源码包 SHA-256，把两套语法和运行库编入同一动态库，在扩展内保留上游许可。解压后使用 xlang 做静态检查、JIT 和 AOT 测试。独立 C 程序在每次修改后重新解析完整输入，直接遍历节点，核对查询得到的文本、字节偏移、行列和错误状态。第二次构建使用另一目录并逐字节核对归档。缓存齐全后可省略 `--fetch`。

源码目录没有预编译的动态库。试用时将 `XLANG_PACKAGE_PATH` 指向验证目录下的 `unpacked/extlibs`。AOT 运行时还要让操作系统能在程序旁或动态库搜索路径中找到包内的动态库。
