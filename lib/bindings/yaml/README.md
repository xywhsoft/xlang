# YAML 文档

`yaml` 使用 [libfyaml 0.9.6](https://github.com/pantoniou/libfyaml/releases/tag/v0.9.6) 的 YAML 1.2 文档解析器和输出器。`tools/stage_yaml_extlib.py` 固定源码归档的 SHA-256，并保留上游 MIT 许可。

- `yaml.parse(source)` 解析一个文档。解析失败抛出 `ValueError`。
- `yaml.Document(source)` 保留解析结果。`valid()` 为假时可读取 `errorMessage()`、`errorLine()` 和 `errorColumn()`。
- `kind(path)`、`count(path)` 和 `scalar(path)` 按上游路径语法读取节点。空路径表示根节点。`scalar` 返回长度明确的 UTF-8 文本，路径不存在或节点类型不匹配时返回 `null`。
- `emit()` 输出文档。别名留在树中，路径查询不展开别名。输入限 16 MiB，语法深度由上游解析器校验。

原生文档保留一份输入副本，因为上游 token 可以借用输入。读取标量时复制其内容并交给语言管理。输出器分配的文本直接转移给语言管理，释放时调用分配该内存的原生模块。文档对象释放原生树。

旧包的 `get` 和 `listAt` 使用按行查询和共享列表状态。新版入口是 `parse` 和显式节点路径。例如，`yaml.parse(source).scalar("/fruits/0")` 读取第一项。

## 构建和运行范例

需要 Python 3.12、CMake、Ninja 和目标平台的 GCC。下面的 PowerShell 命令为 Windows x64 生成独立的测试包目录。

```powershell
python tools/stage_yaml_extlib.py --build-dir build/yaml-native --package-root build/yaml-packages
$env:XLANG_PACKAGE_PATH = (Resolve-Path build/yaml-packages).Path
release/win_x64/xl.exe run lib/bindings/yaml/examples/document.xl
```

Linux x86_64 使用 `python3` 构建，并通过 `XLANG_PACKAGE_PATH="$PWD/build/yaml-packages" release/linux_x64/xl run lib/bindings/yaml/examples/document.xl` 执行范例。预期输出 `YAML document ok`。

`python tools/check_yaml_extlib.py --cli release/win_x64/xl.exe --package-root build/yaml-packages --native-work build/yaml-native` 运行原生 C 边界和桥接分配失败用例，以及 xlang 语义检查、JIT 和独立 AOT 测试。Linux 将 `--cli` 改为 `release/linux_x64/xl`。AOT 程序随附原生库，Windows 将 DLL 放在程序同级，Linux 通过 `LD_LIBRARY_PATH` 指定同批 `.so` 的目录。
