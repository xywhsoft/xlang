# xlang 代码编辑器的行内提示

Windows IDE 通过 `textDocument/inlayHint` 请求可见行。服务将检查完成的结果映射到当前文档。编辑器在源代码上绘制提示，复制、保存、编译和撤销均使用原文。输入法组字、切换到 C 文档或修改文本会使旧提示失效。

```xl
class Box
 int size=0
end
func make() as (Box,string)
 return Box(),"box"
end
func resize(int width,int height) as int
 return width+height
end
func run() as int
 auto box,name=make()
 string 文本="🙂"; return resize(800, -600)
end
func main(...) as int
 print(run())
 return 0
end
```

在 `auto box,name=make()` 中，两个变量分别显示 `: Box` 和 `: string`。在 `resize(800, -600)` 中，两个实参前出现 `width:` 和 `height:`。删除调用中的一个参数导致检查失败时，编辑器会撤下过期结果。恢复有效代码后可以重新请求。

- 服务 0.174 支持多返回值绑定。只有源码中写了 `auto` 的声明才会显示推断结果。
- 0.175 按当前源文件的导入方式显示类名和泛型。无法得到公开名称时隐藏该条提示。
- 0.176 通过编译器选中的调用目标标注位置字面量，含带正负号的数值。已命名的实参、变量、复杂表达式、动态调用和编译器合成的可变参数不添加参数名。只处理前 256 个位置。一次请求访问超过 32,768 个顶层声明及直接成员时跳过参数名，保留类型提示。

## 构建配套的 Windows IDE

当前仓库固定的 XGE SDK 未提供行内提示。使用支持两个 CodeEdit 接口的配套 SDK 才能启用绘制。已有匹配的 SDK 可直接指定 `-XgeSdkRoot`。

需要重建时，在仓库根目录运行下列 PowerShell 命令。使用 Python 3.10 或以上版本、Git、GCC 和 windres。将示例中的路径换成实际构建目录。输出目录必须为 Git 仓库和运行目录之外的新目录。脚本默认读取父 SDK 的 `xge-source-files.json` 中记录的原始源码位置，源码另存时可加 `--source` 指向副本。

```powershell
$build = 'F:\Builds\xlang-inlays'
python -B ide/tools/prepare_inlay_sdk.py --out $build
if ($LASTEXITCODE) { throw 'XGE build failed' }
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ide/tools/build.ps1 -Configuration Release -PinnedFrontend -CandidateOnly -XgeSdkRoot "$build\sdk"
```

准备工具逐项核对父 SDK 和源码，应用从 XGE 分支提交 `23c313358896be30e8ea2e9795f1f1bdbf99dda6` 移植的两个文件改动，保留父 SDK 的双向文本支持。它使用父 SDK 自带的 XRT 声明建立构建契约。仅检查并准备源码可追加 `--source-only`。工具不会修改原源码、固定 SDK 或发布目录。

确认 GUI 构建记录含 `-DXIDE_ENABLE_XUI_INLAYS=1`。配套检查由 `check_lsp_paired_gui.py` 自动加入 `inlay_view_test`，覆盖视口滚动、折叠、IME、切换语言、UTF-8 字节偏移、参数名和类型提示。协议回归包括 `check_lsp_inlay_hints.py`、`check_lsp_inlay_bindings.py`、`check_lsp_inlay_types.py` 和 `check_lsp_inlay_parameters.py`。

发布时将验证过的 `xlang_ide.exe`、对应的私有 `xlang_ide_xge.dll` 和 `xlang-ls.exe` 一同交付。语言运行时使用的 `xge.dll` 保持独立。仅替换语言服务无法让缺少绘制接口的旧 IDE 显示提示。
