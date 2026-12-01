# xlang 开发入口

仓库根目录是 xlang 的当前实现目录。DEMO6 的设计目标是把已讨论并落盘的语言基础、C 混编、XRT 集成、标准库、source import/package、DLL 嵌入式运行等能力压实到发布候选质量。

## 入口文档

- `docs/README.md`：DEMO6 唯一设计口径入口。后续设计、重构和实现默认只参考 `docs`。
- `cgenrule/README.md`：代码生成规则对照表入口，用于追踪 xlang 写法到 C 代码的生成路径。
- [从范例学 xlang](examples/learn/README.md)：跨平台的语言、标准库和扩展库学习入口。学习顺序、验收与迁移见 [范例重构说明](docs/example-curriculum.md)。
- `release/win_x64/examples/README.md`：发布树的范例导航与现有专题。
- `test/README.md`：测试资产入口，说明主回归、用例前缀、测试数据和 C fixture 守门。
- `release/win_x64/extlibs/README.md`：package/import 入口，说明扩展库系统发布资产。
- `EXTLIB_NATIVE_TODO.md`：多 C 源扩展库和后续 native artifact 管理清单。
- `tools/README.md`：工具链配置和守门脚本入口。
- `src/README.md`：编译器源码分片说明。
- `release/win_x64/include/README.md`：对外 C API 头文件说明。
- `lib/README.md`：随 demo6 使用的 XRT 单头文件和 package fixture 库说明。
- `release/README.md`：构建产物目录说明。
- `docs/Linux兼容性设计.md`：Linux x86_64 构建、内嵌资源与验收口径。

## 常用命令

```bat
cd /d D:\GIT\x-lang
build.bat
build.sh
test_smoke.bat
test.bat
test_all.bat
build_dll.bat
test_dll.bat
```

Linux / WSL2：

```bash
cd /mnt/d/GIT/x-lang
bash build.sh
bash test_linux.sh
```

轻量发布候选守门：

```bat
cd /d D:\GIT\x-lang
rc0_guard.bat -SkipFullTests
```

## 维护原则

- 语言、ABI、标准库、扩展库、DLL API 等设计变更必须先进入 `docs`。
- 代码生成行为变更必须同步维护 `cgenrule`。
- 新增测试、范例或 fixture 后，应同步维护对应 README 和守门脚本。
- XRT 能提供的能力优先使用 XRT；发现 XRT 缺口时优先在 `D:\GIT\xrt` 修复，再同步 `lib/xrt/xrt.h`。
- `release` 是构建产物目录，不作为源码真相来源。
