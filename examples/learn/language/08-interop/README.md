# 从 C 使用 xlang 共享库

先在 xlang 中为函数指定一个 C 符号。用 `xl build -shared --emit-header` 同时生成共享库和 C 头文件，再由 GCC 编译与链接宿主。三个例子依次演示普通返回值、多返回值和导出数据。

- [用生成的头文件从 C 调用 xlang](02_export_function.xl)
- [从 C 接收 xlang 的多个返回值](03_export_pair.xl)
- [从 C 读取导出常量并更新变量](04_export_data.xl)

下列命令从当前平台的发行目录运行。需要匹配的 xlang 0.6.2 和可从命令行调用的 GCC。Windows 使用 MinGW GCC。

## Windows PowerShell

```powershell
$xl = (Resolve-Path './xl.exe').Path
$chapter = (Resolve-Path './examples/learn/language/08-interop').Path
$work = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))
Push-Location $work.FullName
try {
    & $xl build (Join-Path $chapter '02_export_function.xl') -shared --emit-header lesson.h -o lesson.dll
    if ($LASTEXITCODE -ne 0) { throw 'xlang build failed' }
    & gcc -std=c11 -DXL6_USE_SHARED -I. (Join-Path $chapter 'call_function.c') lesson.dll -o host.exe
    if ($LASTEXITCODE -ne 0) { throw 'C host build failed' }
    & ./host.exe
    if ($LASTEXITCODE -ne 0) { throw 'C host failed' }
} finally {
    Pop-Location
}
$work.FullName
```

## Linux

```sh
xl="$PWD/xl"
chapter="$PWD/examples/learn/language/08-interop"
work=$(mktemp -d)
(
    set -e
    cd "$work"
    "$xl" build "$chapter/02_export_function.xl" -shared --emit-header lesson.h -o liblesson.so
    gcc -std=c11 -I. "$chapter/call_function.c" -L. -l:liblesson.so '-Wl,-rpath,$ORIGIN' -o host
    ./host
)
printf '%s\n' "$work"
```

宿主输出 `42`。最后一行是生成文件所在的临时目录，检查头文件后即可删除该目录。Linux 的 `$ORIGIN` 让加载器在宿主程序的同一目录查找共享库。Windows 使用 `XL6_USE_SHARED` 声明 DLL 导入，导出变量也使用该声明。

将两条编译命令中的文件名一起换成对应一组，即可运行后两课。

| xlang 源码 | C 宿主 | 预期输出 |
| --- | --- | --- |
| `03_export_pair.xl` | `call_pair.c` | 8 和 2，各占一行 |
| `04_export_data.xl` | `access_data.c` | 两行 42 |

多返回值由生成的头文件声明成一个结构体，本例读取其中的 `e0` 和 `e1`。结构体类型名由编译器为当前模块生成。修改模块后以重新生成的 `lesson.h` 为准。
