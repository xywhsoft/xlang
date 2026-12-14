# xlang 0.8.0

产品版本为 **0.8.0**，版本代号为 **`0x00000800`**（2048）。宿主接口
`XL_API_VERSION` 和 `XLC_API_VERSION` 保持为 1。

编译器和 IDE 共用 [ide/data/version.json](../ide/data/version.json) 中的
`displayVersion`。Windows 和 Linux 构建在编译及打包内置资源之前生成
`include/xl_version.h`。主版本、次版本和修订号分别占 16、8、8 位。

## 本地验证

在仓库根目录运行 `python tools/check_release_version.py` 可核对当前平台的
命令行输出、内置头文件、C SDK 和动态库。Windows 还会检查文件版本资源和
运行目录中的版本数据。

本次更新复用了已交付版本的构建产物，重编了与版本相关的部分。Windows x64 和
Linux x64 的 JIT、AOT 及 C 宿主测试均通过，四个动态库的导出符号保持一致。
Windows IDE 另行验证了关于窗口、工作区、紧凑窗口和单文件启动。

本次仅更新本地运行目录，未发布在线更新。更新迭代号仍为 3。
各文件的 SHA-256 和测试清单见[本地交付记录](../dev/release-materials/provenance/release-0.8.0-20261215.json)。
