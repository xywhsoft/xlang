# 转到类型定义

xlang 文档支持通过“编辑 → 转到类型定义”或 `Ctrl+Shift+F12` 跳到当前位置静态类型的声明。普通 `F12` 跳到当前符号的声明。例如，在 `box.value` 的 `value` 上，普通 `F12` 跳到字段，转到类型定义跳到当前泛型实参对应的类型声明。内建类型和缺少可验证源码范围的类型返回空结果。

服务通过 `typeDefinitionProvider` 公布 `textDocument/typeDefinition`，返回标准 `Location` 或 `null`。IDE 在启用目标源码校验的连接上还接收已有的源码摘要及版本，用于处理未保存依赖、磁盘文件和过期回复。协议格式见 [LSP 3.17](https://raw.githubusercontent.com/microsoft/language-server-protocol/gh-pages/_specifications/lsp/3.17/language/typeDefinition.md)。

光标查询复用现有区间索引，随后从同一已确认语义快照读取节点的 TypeId 和类型 ABI。名义类型、泛型实例和泛型参数通过现有类型声明表定位。类型别名是否保留独立身份取决于编译器给出的类型事实。编辑器中的普通输入和检查仍使用原有缓存，只有调用此导航命令时才查询目标类型。
