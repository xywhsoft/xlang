# 独立程序中原生对象的退出清理

## 适用条件

源代码扩展包可以在 `xlang.package.json` 的 `artifact` 中声明下列字段。仅限 `kind` 为 `source` 且同时提供 `xlSources` 与 `cSources` 的包。

```json
{
  "kind": "source",
  "xlSources": ["probe.xl"],
  "cSources": ["probe.c"],
  "nativeLeafDestructors": ["RetirementProbe.retirement_probe_destroy"]
}
```

```xl
export class RetirementProbe
    native point handle
    extern "retirement_probe_create" create()
    extern "retirement_probe_use" func use()
    extern "retirement_probe_destroy" destroy()
end
```

每项由声明时的类名、点号和 C 析构函数名组成，区分大小写，两部分均须为 ASCII 标识符。绑定在展开导入和改写别名前进行。每项必须唯一匹配本包源文件中的无参原生 `destroy()`。共享同一个 C 函数的多个类须分别审核。解析器拒绝重复项、内嵌 NUL 和格式错误的字段。类名、符号或成员不匹配会导致包导入失败。

## 包作者需要保证的条件

这是由包作者提供的所有权声明。编译器检查声明的来源和形状，无法检查 C 实现内部的全部引用。新增构造路径、字段或异步行为时必须重新审核。

- 逐个检查构造器、工厂、接管原生指针的途径及后续修改。所有可到达的原生负载都不能持有需要沿所有权图继续追踪的脚本值、回调、任务或其他受管对象。可持有自身负责清理的原生缓冲区、文件和编码器状态。
- 析构函数和它需要的代码必须在独立程序退出时仍然有效。清理不得回调已退出的模块。含受管引用的负载需要完整的追踪策略，不能在这里声明。
- 声明不会给其他类、导入的依赖或同名文件授权。已有运行时注册策略保持优先。没有对应声明的外部句柄继续使用原规则。

## 编译与复验

只有使用受管入口的独立程序为实际用到的析构器生成常驻策略。入口在创建所有权目录时登记对应的操作表和叶节点追踪函数。转交句柄时沿用运行时的分阶段释放路径。JIT、宿主和可卸载模块不登记这些局部函数。运行时对未知操作表的拒绝规则保持不变。

使用同一份源码构建公开接口测试驱动并准备生成独立程序所需的运行时源码。以下命令在仓库根目录运行。每个用例完成输出比对后即删除独立程序和中间文件。整组结束后回收本次构建的驱动，即使检查失败也会清理。

```powershell
$temp = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).Path
$name = 'leaf-' + [guid]::NewGuid().ToString('N')
$owned = New-Item -ItemType Directory -Path (Join-Path $temp $name) -ErrorAction Stop
try {
    $dir = Join-Path $owned.FullName 'driver'
    & ./tools/build_xlir_public_source_driver.ps1 -Directory $dir -NoCache
    & ./tools/stage_xlir_artifact_runtime_sources.ps1 -Directory $dir
    python -B -X utf8 dev/extlibs/qualification/check_static_leaf.py --source-driver "$dir/public_source.exe" --jobs 2
    if ($LASTEXITCODE -ne 0) { throw '静态析构检查失败' }
} finally {
    $path = (Resolve-Path -LiteralPath $owned.FullName -ErrorAction Stop).Path
    if ($path -ne (Join-Path $temp $name) -or (Get-Item -LiteralPath $path -Force).LinkType) {
        throw '临时目录已改变，停止清理'
    }
    Remove-Item -LiteralPath $path -Recurse -Force -ErrorAction Stop
}
```

可加 `--fixtures-only` 单独检查编译器，或用 `--packages` 指向包含已更新清单的扩展库目录。可用 `--report` 指定本地 JSON 结果文件。

[回归脚本](../../dev/extlibs/qualification/check_static_leaf.py)复用[原始探针](../../dev/extlib_blockers/native_retirement_trace.c)，检查每个对象只析构一次、多个构造点只登记一次、同名 C 函数不跨类生效、未声明时仍拒绝退出清理，以及错误清单和跨包声明的诊断。它还复测原来的 32 个包内正例、5 个对照和 4 个示例或中央用例，检查实际生成的策略数量、即时运行和独立程序的退出状态及输出。探针能直接观测析构次数，普通包级用例只证明其自身断言和退出行为。
