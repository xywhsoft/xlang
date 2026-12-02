# graph 双平台验收与交付

验收沿用全部九项公开 API 和四个原生 C 编译单元。未修改算法、
所有权、资源限额、ABI 或扩展库声明；工具链、XRT 和 IDE 主线未变。
修正门禁定位平台运行目录的方式，保留原本的严格 C/双语/ABI/宿主/故障
检查，并将旧数组投影最小复现和嵌入 NUL 的名称用例提升为两平台必过项。

从仓库根执行 `tools/check_extlib_graph.ps1` 或 `bash tools/check_extlib_graph.sh`。
Windows 默认选 `release/win_x64`，Linux 选 `release/linux_x64`。需要匹配
的平台发布程序、语言库、头文件、graph 包和 `examples/extlibs/algo/graph*`
范例。快照须包含相同输入；Linux sanitizer 验收使用原生可执行文件系统。
旧 M1 只关闭本包在这两个已验收产物上的路径，不推断其他包或架构。

仓库不跟踪 `release/`。从已归档的原包复原时，在仓库根目录用
`git apply --check --unidiff-zero --directory=release/win_x64/extlibs/graph`
先检查 `package.patch` 的文档及测试入口补丁，无误后去掉 `--check`
应用，再将 `examples-README.md` 安装为包内 `examples/README.md`。
Linux 将路径换成 `release/linux_x64`，算法源保持相同字节。
已验收包的本机归档及文件哈希见
`dev/release-materials/provenance/graph-extension-runtime-20261202.json`；
没有替换其他包或对外发布。

Linux 的完整门禁在原生快照运行。WSL `/mnt/d` 覆盖安装后的双语
范例，第一次限时60秒超时，复验期间观察到进程在 `p9_client_rpc`
等待；各90秒的逐程序验证完成且输出一致。此项不保证挂载盘时延。
