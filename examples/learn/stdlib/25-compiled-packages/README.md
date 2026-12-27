# 源码包、预编译包和独立部署

使用 Windows 或 Linux x64 的 xlang 0.6.2，从平台发布目录运行下列命令。课程配套的 `packages/lesson_shelf` 包含清单、xlang 源码和 C 源码。它是本章的构建输入，无需安装到发布目录的 `extlibs/`。

## 从源码包导入

1. [从源码包调用导出的 xlang 函数](01_call_an_exported_source_package_function.xl)
1. [从源码包调用 C 实现](02_call_a_c_function_from_a_source_package.xl)

清单声明包名和源码文件。xlang 文件导出 `next`，以及与 C 实现同签名的 `cells`。下面的命令运行第一课，换成第二课的文件名即可改用 C 实现。

```powershell
$course = (Resolve-Path 'examples/learn/stdlib/25-compiled-packages').Path
$oldPackagePath = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = Join-Path $course 'packages'
    ./xl.exe run (Join-Path $course '01_call_an_exported_source_package_function.xl')
} finally {
    $env:XLANG_PACKAGE_PATH = $oldPackagePath
}
```

```sh
course="$PWD/examples/learn/stdlib/25-compiled-packages"
XLANG_PACKAGE_PATH="$course/packages" ./xl run "$course/01_call_an_exported_source_package_function.xl"
```

## 把已经编译的包交给脚本

第 3 至 8 课还需要脚本上下文。若前两课已能正常导入包，而这里的检查报告 `xl6_xlang_context_destroy` 的 ABI 不匹配，可先[单独检查脚本上下文](../23-embedding/README.md#先检查脚本上下文)，再回到本节。

1. [注册预编译包并在脚本中导入](03_register_a_compiled_package_with_a_context.xl)
1. [观察宿主和脚本共享包状态](04_share_package_state_between_host_and_script.xl)
1. [在不同 Context 中分别注册包](05_register_a_package_in_each_context.xl)
1. [重复注册同一个预编译包](06_register_the_same_compiled_package_again.xl)
1. [在脚本中显式导入已注册包](07_import_the_registered_package_in_the_script.xl)
1. [只部署宿主程序和外部脚本](08_deploy_a_host_with_an_external_script.xl)

第 3 至 8 课使用 `xl build` 生成的独立可执行程序。`xlang.compiledPackage` 使用编译时能解析的包名常量，`importPackage` 把包注册到当前 `Context`。脚本用普通的 `import` 访问包。`xl run` 会拒绝以即时运行模式提供预编译包。仓库的课程验收使用 `--aot` 包含这六课。

下面构建第八课，并从一个新目录部署。第 3 至 7 课可以替换 `build` 命令中的源码文件名，省去复制脚本这一步。部署时只需要宿主可执行文件和本课用到的外部脚本。

```powershell
$course = (Resolve-Path 'examples/learn/stdlib/25-compiled-packages').Path
$deploy = Join-Path ([IO.Path]::GetTempPath()) ('xlang-shelf-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $deploy | Out-Null
$oldPackagePath = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = Join-Path $course 'packages'
    ./xl.exe build (Join-Path $course '08_deploy_a_host_with_an_external_script.xl') -o (Join-Path $deploy 'host.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
    Copy-Item -LiteralPath (Join-Path $course 'read_shelf.xl') -Destination $deploy
    $env:XLANG_PACKAGE_PATH = $null
    Push-Location -LiteralPath $deploy
    try { ./host.exe } finally { Pop-Location }
} finally {
    $env:XLANG_PACKAGE_PATH = $oldPackagePath
}
```

```sh
course="$PWD/examples/learn/stdlib/25-compiled-packages"
deploy=$(mktemp -d) &&
XLANG_PACKAGE_PATH="$course/packages" ./xl build "$course/08_deploy_a_host_with_an_external_script.xl" -o "$deploy/host" &&
cp "$course/read_shelf.xl" "$deploy/" &&
(unset XLANG_PACKAGE_PATH; cd "$deploy" && ./host)
```

运行第八课时会看到 `cells=42`。改动部署目录中的 `read_shelf.xl` 并重新启动即可试验脚本输入。`Context` 在宿主进程内执行配套源码。

[在运行中执行 xlang 和 C](../23-embedding/README.md) · [Windows 原版编译包范例对照](legacy-windows.md)
