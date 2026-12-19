# xlpm 试用指南

命令入口是 `xl pm`，帮助见 `xl pm --help`。当前 SDK 需要把 `xlpm.exe` 与 `xl.exe` 放在一起，Linux 对应 `xlpm` 和 `xl`。普通用户无需安装 Go。客户端只连接 XGE 官方目录，工程不能重定向官方源或改写签名公钥。

## 在 Windows IDE 中管理扩展库

1. 打开工程或工作空间，在项目树中选中要修改的项目，保存项目设置。构建和调试结束后，打开 **项目 → 扩展库管理（xlpm）…**。窗口顶部显示项目名和 `.xlp` 文件名。
2. 选择 **本机 SDK** 或 **在线目录**，选择 Windows x64、Linux x64 或 Android ARM64，输入关键词后点 **搜索 / 刷新**。目标默认跟随当前分析平台，窗口里的选择只影响包管理操作。也可以用 **本地安装…** 打开已有的 `.xlpkg` 或 `.xlset`。
3. 选择一个版本，点 **安装**，核对目标上的依赖、版本、来源、ABI 和原生代码提示，再点 **确认应用**。搜索、解析和预览下载可取消。写入或上传开始后请等待操作结束。工程、锁或解析结果在确认前发生变化时，需要重新预览。
4. **项目依赖** 区分直接和间接依赖。**更新** 或 **移除** 只用于直接依赖。本地包换版请重新选择归档。**恢复依赖** 可修复缺失文件或增补新目标。构建、调试和语言服务不会自动下载依赖。
5. 作者可用 **打包…** 选择包含 `xlang.package.json` 的目录和输出文件。**提交审核…** 会先显示归档信息，确认后使用已登录的 xlpm 客户端送审。未登录时点 **创作中心** 走浏览器上传流程。会员权限及命令行登录见下文。

如果列表为空，可先在本机 SDK 中搜索 `zip`。在线目录只列出已审核并支持所选目标的版本。首次安装或更换非 SDK 原生实现时，确认按钮变为 **允许原生代码**。请先查看所有受影响目标的包名、来源、许可声明和 SHA-256。取消不会改动项目。制作平台包集、导出离线包集和严格锁定恢复使用 CLI。

## 用命令行安装扩展库

在已有的单个 `.xlp` 工程目录执行以下命令。多个工程时为每条命令指定 `--project app.xlp`。首次接管工程时要列出使用的外部包，包括已有的 SDK 扩展库。

```text
xl pm search zip --source sdk
xl pm add zip --source sdk --dry-run
xl pm add zip --source sdk
xl pm list
xl pm explain zip --project app.xlp
xl check app.xlp
```

`zip` 会带入 `_libzip` 和 `_zlib`。指定 `--target win_x64`、`--target linux_x64` 或 `--target android_arm64` 可为同一项目解析不同目标。SDK 目录按目标选择，源码兼容性声明不代表实际运行验证。`xl pm explain zip` 仍可在工程外检查本机扩展库。

在线用 `xl pm search 波形 --target linux_x64` 查询。可以在[公开目录](https://xge.xywhsoft.com/xlpm)复制安装命令。例如作者发布 `aurora.wave` 后，可用 `xl pm info aurora.wave`、`xl pm add aurora.wave@0.1.0`、`xl pm outdated`、`xl pm update aurora.wave` 和 `xl pm remove aurora.wave`。示例名只用于说明。没有显式版本时选可用的最新稳定版，`--pre` 允许预发行版。用 `--json` 获取机器可读结果。

## 给直接依赖指定版本范围

在 PowerShell 中用引号括起整个包名和范围，避免重定向符被外壳解释。下面的示例任选一条添加命令。

```text
xl pm add "aurora.wave@^1.2.3"
xl pm add "aurora.wave@~1.2.3"
xl pm add "aurora.wave@>=1.2.3 <2.0.0" --source ../packages
xl pm outdated --source ../packages
xl pm update aurora.wave --source ../packages
```

- `^1.2.3` 允许同一主版本内从 1.2.3 起的升级。`^0.2.3` 保持在 0.2 系列，`^0.0.3` 只接受 0.0.3。`~1.2.3` 允许从 1.2.3 起的 1.2 系列补丁。
- 比较式支持 `>`、`>=`、`<`、`<=`、`=`。用空格连接最多四个条件，所有条件需同时满足。范围边界使用完整的稳定版本号。默认跳过预发布版。
- 范围保存在项目的直接引用中。包清单中的传递依赖、锁定结果和 ABI 仍为确切值。正常恢复优先沿用符合条件的锁，`update 包名` 在已有范围内更新。若希望改写范围，显式传入 `包名@新范围`。
- 每个平台单独解析，遇到依赖版本冲突可尝试兼容的较早版本，最多组合 256 次。无法满足时根据错误中的两条依赖路径调整约束。校验或来源检查失败时直接停止。

## 锁与离线环境

- 直接依赖记录在 `app.xlp` 的 `packageReferences`，各平台的确切版本、来源、ABI、依赖和摘要写入 `app.xlp.lock.json`。两份文件一起提交。同一个目标的依赖图中只允许同名包的一个版本。
- 安装内容放在 `.xlang/pm/app.xlp/<target>/`，应在工程里忽略 `.xlang/pm/`。缓存默认位于用户缓存目录的 `xlang/xlpm`，可用 `XLPM_CACHE` 指定独立缓存。`xl check`、`xl run` 和 `xl build` 读取本地目录并校验，缺包不会自动联网。
- 如果写入被强制中断，先确认其他客户端已结束，然后执行 `xl pm restore --project app.xlp`。该命令会处理未完成的目录切换和锁文件写入。请保留 `.busy` 中的事务记录和备份。`.mutex` 文件可长期存在，进程退出时系统自动释放写锁。
- 新目标用 `xl pm restore --target linux_x64` 增补锁。CI 使用 `--locked`，缺少目标或直接依赖已变更会失败。确切归档可以来自缓存、SDK、网络或离线包集。首次从本地目录添加可使用 `xl pm add aurora.wave --source ../packages`。明确指定本地原生包需要先检查内容，再传入 `--allow-native`。
- `xl pm sync` 更新隔离清单，`xl pm audit` 联网更新并检查当前目标，`--offline` 只能检查已知撤销。已撤回版本仍支持原锁还原。已隔离版本停止下载。首次信任工程前也应审核本地源码、锁和构建输入。

```text
xl pm export --out deps.xlbundle
xl pm restore --locked --offline --from deps.xlbundle
```

离线包集必须配套完全一致的锁文件。导出包含所有已锁目标的归档，恢复默认针对宿主，可追加 `--target`。每个归档或离线包集目前最多 64 MiB。SDK 公共头和工具链依然由接收机器提供。

## 按平台打包和核对原生代码

独立的源码包沿用 `.xlpkg`。在 `artifact.cSources` 中列出 C 编译单元，在 `targets` 中列出适用目标。需要不同 DLL、SO 或链接配置时，把每个目标的完整包放入 `variants/win_x64/`、`variants/linux_x64/`、`variants/android_arm64/`。可选的 `variants/common/` 存放可移植的公共源码实现。每个目录都要有自己的 `xlang.package.json`，包名、版本、ABI、许可声明、依赖和对外 XL 源码必须一致。各目标可选不同原生文件。

```text
xl pm pack-set variants --out aurora.wave-1.0.0.xlset
xl pm inspect aurora.wave-1.0.0.xlset --target win_x64 --json
xl pm add aurora.wave-1.0.0.xlset --project app.xlp --target win_x64 --preview --json
xl pm add aurora.wave-1.0.0.xlset --project app.xlp --target win_x64 --allow-native
xl pm restore --project app.xlp --target linux_x64 --offline --allow-native
xl pm review --project app.xlp --target linux_x64 --offline --json
```

先匹配精确目标，再考虑声明支持该目标的公共实现。两者都缺失时会报错并保留已有锁。首次安装会缓存整个集合。锁文件同时记录 `setSha256` 和实际所选包的 `sha256`。本地平台实现使用 `.xlset`，跨机器复现已有工程锁使用 `.xlbundle`。

只对可信代码使用 `--allow-native`。自动化任务可把预览中的 `data.fingerprint` 传给同一命令的 `--expect`，把确认限定在已看过的工程、锁、目标和归档上。`nativeChanges` 列出所有目标需要授权的变更。SDK 内部包随 SDK 受信，仍会进入审阅清单。

`review` 先检查安装树和锁，再逐包显示传递依赖、原生文件摘要、链接参数和许可材料。`missing` 表示未找到材料，`notice-only` 表示只有随包文件，`declared` 表示只有清单声明，`declared-with-notice` 表示两者都有。这些标记用于人工核对，不代表许可兼容性结论。

## 制作与投稿

在应用工程外执行 `xl pm init aurora.wave`。编辑 `aurora.wave/xlang.package.json` 中的 `license`、`description`、`version` 和 `targets`。将源文件列入 `artifact.xlSources`，依赖使用 `dependencies` 数组，每项提供 `name`、`version` 和 `abiVersion`。然后执行以下命令。

```text
xl pm pack aurora.wave
xl pm add aurora.wave-0.1.0.xlpkg --project ../app/app.xlp
```

在 `main.xl` 中用 `import aurora.wave as wave` 和 `println(wave.answer())` 试运行初始示例，预期打印 `42`。同名包源码目录不能放在消费工程根目录下，以免遮蔽已锁依赖。

1. 管理员在 [XGE 后台](https://xge.xywhsoft.com/admin) 建立状态为启用的会员，在 [xlpm 扩展库中心](https://xge.xywhsoft.com/admin/xlpm) 的“创作者与配额”给会员 ID 分配如 `aurora` 的命名空间。站点默认不开放自助注册。
2. 作者[登录会员账号](https://xge.xywhsoft.com/account/index.html)，再到[创作中心](https://xge.xywhsoft.com/xlpm/creator)上传、保存草稿或送审。名称使用小写的 `命名空间.包名`。使用 `xl pm pack` 生成归档，文件限 128 个，总量限 1 MiB。公开站点本阶段未更新，仍按纯 xlang 源码投稿使用。
3. 已有 XGE 短期会员访问令牌的自动化任务可以通过 `XLPM_TOKEN` 提交，或从标准输入传给 `xl pm login --token-stdin`，随后执行 `xl pm publish aurora.wave-0.1.0.xlpkg --submit`。默认存为草稿。不要将令牌写进工程、命令参数或日志。`xl pm logout` 清除本地登录文件。尚未接入浏览器授权回调或自动续期。
4. 审核员检查源代码、许可证与平台声明，选择退回或签名发布。已发布的归档不可覆盖，修订必须使用新版本。撤回与隔离操作会记录在审计列表中。

本地插件从 1.1 起还支持自带 C 源码的独立包。最多声明 32 个 .c 文件，需随附非空 LICENSE 或 LICENSE.md。暂不接收包依赖、链接参数、外部二进制和 `.xlset`。在提交前可先用 `xl pm publish 包文件.xlpkg --submit --dry-run --offline` 检查清单。审核员需要核对许可并导入覆盖全部声明目标的[隔离链接报告](xlpm-verification.md)，再单独签名发布。退回、换包后必须重新核验。

## 构建与验收

Windows IDE 和语言服务需配套更新。使用 `python ide/tools/check_xlpm.py --output ide/build/Release/xlpm-check-01` 在**新目录**中运行安装、CLI 锁对比、送审预览取消、恢复、补全、跳转、运行和调试回归。测试只操作临时工程，不向线上提交。可用 `--protocol-only --server <xlangs.exe>` 单独检查语言服务与工程快照。

维护客户端使用 Go 1.23 或更高版本，仅用标准库。Windows 构建调用 `tools/build_xlpm.bat release\win_x64`，Linux 使用 `build_linux.sh`。没有 Go 时脚本保留原有客户端。`cmd/xlpm` 内执行 `go test ./...`，仓库根目录执行 `python tools/test_xlpm.py`。与网站联合验收见 home 仓库的 `docs/xge-xlpm-2026-12-20.md`。

原生矩阵用下列命令生成，输出必须选择新目录。Windows 运行公共库行为测试，Linux 使用已准备的 Debian 虚拟机运行同一程序，Android 只检查链接和架构。图形组测试 SDK 绑定和链接。YAML 测试要求组装目录下已有两个平台的 `extlibs/yaml`。

```text
python tools/check_xlpm_native.py --output build/xlpm-core
python tools/check_xlpm_native.py --graphics --output build/xlpm-graphics
python tools/xlpm_linux_guest.py --vm build/dap/linux --output build/xlpm-guest build/xlpm-core/linux_x64/app
python tools/check_xlpm_variants.py --assemblies build/ext15/candidates-20261220-08 --output build/xlpm-variants --vm build/dap/linux
python tools/test_xlpm_verify_node.py -v
```

YAML 测试加上 `--vm` 时，会运行可信 SDK 的文档解析与回写示例。Windows 用默认编译器，测试将已锁定的 DLL 放入可执行程序目录。Linux 用 Clang，测试仅在虚拟机中提供对应的 SO。ELF 链接不再将构建机上的绝对路径作为缺少 SONAME 的共享库名称。应用分发仍需提供运行库并配置目标系统的加载路径。此版本的 YAML 只有 Windows DLL 和 Linux SO，未包含 Windows Clang 所需的导入库和 Android 实现。

如需在断网虚拟机中同时验证 Linux 版客户端，可给上面的 `xlpm_linux_guest.py` 命令追加 `--client <Linux版xlpm路径> --variants build/xlpm-variants/yaml.xlset`。先制作 YAML 平台包集，并使用新的 `--output` 目录。此项会核对拒绝未授权安装、首次授权安装、锁定恢复和 Linux 实现摘要。

## 团队和镜像

xlpm 1.2 插件可在创作中心的“协作者与权限”按会员 ID 管理命名空间。替换草稿时，先读取当前修订号，再执行 `xl pm publish aurora.wave-0.1.0.xlpkg --revision 2 --submit`。如果修订已变化，重新打开草稿确认内容。已发布版本继续保持只读。

在联网机器上执行 `xl pm mirror --out D:\xlpm-mirror`，将完整目录复制到使用方。设置绝对路径 `XLPM_MIRROR` 后，运行 `xl pm sync` 并用 `xl pm search --offline` 检查目录。镜像生成需要支持签名索引的站点，索引有效期 24 小时。长期断网的固定工程可使用上文的锁文件和离线包集。来源限制、工作密钥轮换、站点恢复演练和 SDK 检查见[运营和回归](xlpm-operations.md)。
