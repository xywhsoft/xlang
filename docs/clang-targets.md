# xlang 跨平台构建

`xl` 在 Windows x64 或 Linux x64 上运行。默认的本机构建、脚本运行、调试和性能分析继续使用 TCC。显式选择 `--cc clang`、指定优化选项或构建其他平台时启用 Clang。先在命令行运行 `xl sdk list` 检查本机的工具路径。

## 构建同一个工程

从仓库根目录进入。可将下列命令中的 `xl` 换成 `release\win_x64\xl.exe`。用 [混编测试工程](../test/cross/app.xlp) 可以同时验证目标宏和 C 类型宽度。

```sh
xl sdk list
xl build test/cross/app.xlp --target win_x64 --cc clang -O2 -o app.exe
xl build test/cross/app.xlp --target linux_x64 -O2 -o app-linux
xl build test/cross/app.xlp --target android_arm64 -O2 -o libapp.so
xl build test/cross/app.xlp --target android_arm64 --android-exe -o app-android
```

Windows 版输出 `win_x64` 和 `439`，Linux 版输出 `linux_x64` 和 `870`。Android 版预期输出 `android_arm64` 和 `881`。跨平台传输可执行文件后可能需要在目标设备执行 `chmod +x`。Linux 目标使用 glibc，部署时要检查动态加载器、系统库版本和项目依赖。

- `xl run`、调试和性能分析仅运行宿主程序。使用 `xl build` 生成目标产物，再部署到相应系统。
- `-O0`、`-O1`、`-O2`、`-O3`、`-Os`、`-Oz` 选择优化级别，Clang 默认 `-O2`。`-flto` 启用链接时优化，`--strip` 在最终链接时去掉符号。链接由 Clang 调用 LLD。
- 生成库时使用 `-shared` 或 `--static`。静态库输出名必须以 `.a` 结尾，使用 Clang 同目录的 `llvm-ar`。沿用现有无状态 C ABI 导出限制，例见 [library.xl](../test/cross/library.xl)。示例命令为 `xl build test/cross/library.xl --target linux_x64 --cc clang --static -o libsum.a`。
- 保持 `--inc-path`、`--lib-path`、`--link` 的用法。只传入为目标平台构建的文件。项目中的 C 文件按目标编译。启用跨目标构建时，编译器仍优先读取工程中的包，然后使用指定的目标扩展库目录，跳过宿主全局扩展库。
- 无法在 Clang 构建中使用 `--debug`、`--xrt-cc`、`--loadlib`、TCC 的资源文件、嵌入式编译器和 `--input-report`。依赖宿主 TCC、系统 API 或预编译库的工程需要适配。默认 TCC 路径不依赖 Clang。

## 随 Windows 版携带工具链

复制整个 `release\win_x64` 目录后，在新位置执行 `.\xl.exe sdk list`。未单独登记 SDK 时，`xl.exe` 会从自身所在目录查找以下组件，不需要把它们加到 PATH。

| 相对目录 | 用途 |
| --- | --- |
| `toolchains/llvm` | 三个目标共用的 Clang、LLD、llvm-ar、编译器资源和运行库 |
| `toolchains/targets/win_x64/sysroot` | Windows x64 的 MinGW-w64 头文件、启动对象和导入库 |
| `toolchains/targets/linux_x64/sysroot` | Linux x64 的 glibc 2.36 开发环境和链接运行库 |
| `toolchains/targets/android_arm64/sysroot` | Android ARM64 的 NDK r27d 头文件和平台库 |
| `toolchains/apk` | 可选调试 APK 打包工具，包括 Android SDK 子集、Java 和独立 Python 运行环境 |

只需编译三个平台时，可省去整个 `toolchains/apk`。这些组件为 xlang 的 C 后端选取，未包含完整 NDK 的其他架构、调试器或 Android Studio。需要完整 NDK 的项目可以使用 `--ndk`。复制时保留工具链内的许可文件和组件元数据。

## XGE 与 XUI 目标包

`toolchains/targets/<目标>/extlibs` 内的 `_xge_native`、`xge`、`xui` 是同一份原生档案和绑定。当前静态配置包含 2D、文字、音频和 XUI。Linux x64 需要 glibc、X11、Xi、Xcursor、OpenGL 和可用的显示服务。Android ARM64 图形包按 API 24 和 OpenGL ES 3 构建。

项目包优先。`--extlibs` 可为单次检查或构建指定目录，随后依次查找 SDK 登记的扩展目录、跨目标登记目录下的 `extlibs` 和随附目标包。包若声明 `native.platform`，与当前目标不符时导入会失败。Clang 静态链接沿用分节和死代码移除约定。Clang 构建不会在宿主进程里加载目标平台的动态库。

```sh
xl check test/cross/graphics.xl --target linux_x64
xl cgen test/cross/graphics.xl --target win_x64 --cc clang
xl build test/cross/graphics.xl --target linux_x64 -o window
xl build test/cross/graphics.xl --target android_arm64 --activity -o libmain.so
python tools/check_cross.py --graphics --bundled
```

在空白的 Clang 工具链副本上追加图形支持时，先运行 `tools/stage_clang_toolchains.py`，再执行以下命令。构建使用 XGE 主线、NDK 的 LLVM 工具及匹配的 XRT 头。Linux 所需开发文件取自 `tools/xge_linux_packages.json` 锁定的 Debian 包，按 SHA-256 校验并保留版权说明。离线时将对应的 `<包名>.deb` 放入工作目录的 `debs` 子目录。工具拒绝覆盖既有图形包。

```powershell
python tools/stage_clang_xge.py build/sdk/toolchains --engine-root D:/git/xge --llvm-bin D:/android-ndk-r27d/toolchains/llvm/prebuilt/windows-x86_64/bin --work build/graphics-sdk
```

## 注册本地 SDK

`xl sdk install` 登记已经解压的工具链，不负责下载。配置写在用户主目录的 `.xlang/toolchains/<宿主>/<目标>/target.json`。设置 `XLANG_SDK_ROOT` 可替换 `.xlang/toolchains` 这一层。重复登记同一目标会覆盖该目标配置。构建命令可传同名参数作本次覆盖。

```sh
xl sdk install win_x64 --clang /opt/llvm-mingw/bin/clang --sysroot /opt/llvm-mingw
xl sdk install linux_x64 --clang /opt/llvm/bin/clang --sysroot /opt/sysroots/linux-x64
xl sdk install android_arm64 --ndk /opt/android-ndk --api-level 24
```

路径按实际主机修改。Windows 需使用 Windows 版工具，例如 `D:\sdk\llvm\bin\clang.exe`。各平台所需内容如下。

| 目标 | 编译目标 | 需要的 SDK |
| --- | --- | --- |
| win_x64 | x86_64-w64-windows-gnu | LLVM-MinGW 或带 Windows compiler-rt、LLD 的 Clang 加 MinGW-w64 头文件、启动对象和导入库 |
| linux_x64 | x86_64-linux-gnu | Clang、LLD、与部署基线匹配的 glibc sysroot、CRT 和工具链运行库 |
| android_arm64 | aarch64-linux-android 加 API 级别 | Android NDK，使用自带的 Clang、LLD 和 sysroot。默认 API 24，可用 `--api-level` 调整 |

命令行指定的工具和已登记的 SDK 优先于随附工具链。未登记 Android SDK 时，`ANDROID_NDK_HOME` 或 `ANDROID_NDK_ROOT` 指定的 NDK 也优先于随附版本。桌面平台缺少随附 Clang 时会查找 `XLANG_CLANG`。在 Windows 上使用外部 Clang 构建 Linux 目标时须提供对应的 sysroot。安装时可附加 `--extlibs <目录>`。登记成功只意味着基础路径有效，需要执行实际链接和运行测试才能确认工具链和平台库匹配。

## 目标选择与 IDE

```xl
#if XL_OS_ANDROID && XL_ARCH_ARM64
    println("Android")
#elseif XL_OS_WINDOWS && XL_ARCH_X64
    println("Windows")
#elseif XL_OS_LINUX && XL_ARCH_X64
    println("Linux")
#end
```

`xl pp test/cross/app.xlp --target android_arm64 --dump-macros` 可在没有 NDK 时预览分支。`check`、`ir` 和 `cgen` 也接受已登记的目标名。编译器按目标选择 C 的 long 和 wchar_t 宽度、char 和 wchar_t 符号规则。预处理预览、语义检查都不能替代目标链接。

在 IDE 的“构建”菜单选择 Windows x64、Linux x64 或 Android ARM64。三个命令只构建，不会自动启动目标。单文件需要已保存的 .xl 文件。默认输出按平台分目录，Windows Clang 使用 win_x64 下的 clang 子目录，避免覆盖普通 F7 的程序。IDE 的 Clang 任务校验工程与直接输入，尚不具备 TCC 的完整输入回执和 DLL 自动收集。目标动态依赖需随产物另行部署。

`pp`、`check`、`ir`、`cgen` 支持 `--cc clang` 以检查宿主平台的 Clang 分支。跨目标分析与 Clang 构建自动定义 `XL_BACKEND_CLANG`。默认宿主 TCC 保持原有分支。

工程中的 `nativeLinkage` 提供通用设置，`clangNativeLinkage` 可为 Clang 指定另一种链接方式。`--native-linkage` 优先。`targetOptions` 下的 `linkLibraries` 仅作用于当前目标，命令行传入的优化级别优先。

```json
{
  "nativeLinkage": "dynamic",
  "clangNativeLinkage": "static",
  "targetOptions": {
    "win_x64": {"linkLibraries": ["user32", "gdi32"]},
    "linux_x64": {"xlDefines": ["WORKERS=8"], "cSources": ["linux.c"], "optimization": "-O3"},
    "android_arm64": {"activity": true, "xlDefines": ["WORKERS=2"], "cSources": ["android.c"], "optimization": "-Oz"}
  }
}
```

## Android 调试 APK

Android 默认生成共享库。带程序入口时导出 `xl_android_main`。自有 Android 宿主可自行调用这个入口或显式导出的 C 接口。用 `--android-exe` 可生成命令行 ELF。用 `--activity` 或工程字段 `targetOptions.android_arm64.activity` 选择 NativeActivity。普通脚本首次创建时在独立线程执行一次，退出码写入 logcat。导入 XGE 时由 Sokol 唯一提供 `ANativeActivity_onCreate`，xlang 在渲染线程初始化。

带有 `toolchains/apk` 的 Windows 版可直接从仓库根目录执行下列命令。输出路径必须是新文件。

```powershell
.\release\win_x64\toolchains\apk\build.cmd test/cross/app.xlp --application-id org.example.xlangprobe -o probe.apk
```

也可以使用 Python 3.10+ 运行仓库脚本。脚本优先使用显式参数或环境变量 `JAVA_HOME`、`ANDROID_HOME`、`ANDROID_SDK_ROOT`，否则查找 xl 同目录下的随附工具。外部 SDK 需提供 Java、Android SDK Platform 35 和 Build Tools 35.0.1。

```sh
python tools/build_android_apk.py test/cross/app.xlp --application-id org.example.xlangprobe -o probe.apk
```

可传 `--assets`、`--label`、`--ndk`、`--android-jar`、`--build-tools`、`--java-home`。脚本只生成调试 APK，验证对齐和签名。默认临时调试证书每次不同。若需要覆盖安装，请通过 `--debug-keystore` 指定同一份专用 Android 调试密钥库。不要提供发布密钥。

XGE 应用打包时传 `--graphics --assets <资源根>`。APK 在 `assets/xl-assets-v1.txt` 中记录资源相对路径，启动时复制到应用私有的 `XLANG_RESOURCE_DIR`。从 `XLANG_DATA_DIR` 拼接存档和其他可写路径。两个目录都可通过 `os.env` 读取。

在 Android 上 `xge.run` 注册回调后立即返回。把释放帧回调和场景资源的操作放入 `export "xl_android_shutdown" func shutdownActivity()`。宿主随后关闭渲染器并回收模块。可选导出 `xgeAndroidSuspendV1` 和 `xgeAndroidResumeV1` 两个无参函数。暂停时宜写入存档，系统终止进程时可能没有销毁通知。返回键映射为 Escape。APK 签名与 ELF 检查之外，仍需在设备验证触控、旋转、前后台切换及重新进入。

## 验证

`python tools/check_cross.py --bundled` 忽略个人 SDK 登记和外部 Clang、NDK 配置，在 Windows 上将子进程 PATH 限制为系统目录，检查每个目标都使用 xl 旁边的编译器和 sysroot。可追加 `--xl <新位置的 xl.exe>` 测试搬移后的副本。

`python tools/check_cross.py` 测试三个 SDK 的预处理、错误路径、产物格式、C 混编、静态库、LTO、strip 和本机执行。可使用 `--target linux_x64` 限定平台，`--quick` 跳过较慢的完整构建。开发树构建会运行 `tools/stage_clang_headers.py`，让磁盘头文件匹配编译器内置的运行库源文件。生产部署应将 xl、xlc、include 和工具链版本一起校验。
