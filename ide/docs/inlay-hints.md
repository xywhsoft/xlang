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

行内提示随 XGE 默认构建提供。XUI 的 `xuiCodeEditGetVisibleLineRanges` 查询可见逻辑行，`xuiCodeEditApplyInlayHints` 按文档版本替换提示。IDE 负责请求、取消和过滤语言服务的结果。布局、命中测试、折叠与绘制由 XGE 的 CodeEdit 统一处理。

在仓库根目录准备 Windows 候选版本。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ide/tools/build.ps1 -Configuration Release -PinnedFrontend -CandidateOnly
```

确认 GUI 构建记录含 `-DXIDE_ENABLE_XUI_INLAYS=1`。配套检查由 `check_lsp_paired_gui.py` 自动加入 `inlay_view_test`，覆盖视口滚动、折叠、IME、切换语言、UTF-8 字节偏移、参数名和类型提示。协议回归包括 `check_lsp_inlay_hints.py`、`check_lsp_inlay_bindings.py`、`check_lsp_inlay_types.py` 和 `check_lsp_inlay_parameters.py`。

Windows 交付时同时校验 IDE、匹配的 `xge.dll` 和语言服务。构建直接使用 `ide/third_party/xge_sdk` 的头文件和导入库。更新 SDK 需一起更换头文件、配置、导入库和 DLL，再全量编译 GUI。
