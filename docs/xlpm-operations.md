# xlpm 运营和回归

本页对应 xlpm 1.2 插件和第五阶段客户端。服务端改动在 `home` 仓库的 `host/xge/plugin/xlpm`。命令示例在 x-lang 根目录执行，运行环境为 Windows x64 SDK。生产部署、验证机镜像和站点数据单独管理。

## 站点升级和协作

1. 升级前先按 `home/host/xge/README.md` 将私有数据库备份到受保护的站外目录。用 `python tools/xlpm-backup.py drill <数据库> <新快照目录>` 做一致性备份和试恢复。这里的工具位于 home 仓库。备份含签名私钥，勿上传到公开站点、构建报告或版本库。
2. 先升级客户端，再升级站点。插件首次载入事务迁移到 schema 2。站点根公钥保持不变。管理端可以轮换工作密钥，老版本继续用签发时的公钥凭证验签。确认用户客户端具备新签名支持，再开始轮换。根密钥变更仍需单独升级客户端。
3. 在“创作者与配额”给所有者授予命名空间。所有者或管理员可在“协作者与权限”中按会员 ID 增删成员。成员共享空间配额，能上传、替换和送审，不能授权其他人或代替所有者撤回。离开团队时移除成员。对同一修订同时写入时仅一个请求成功，另一方需重新检查草稿和摘要。
4. 维护前后各做一次恢复演练。用 `python tools/xlpm-backup.py restore <快照目录> <全新数据库路径>` 在隔离站点复核签名公钥、最近游标、版本状态与审计。校验收据需独立保管。回退旧插件使用升级前对应的快照，先处理快照之后的新数据。客户端会拒绝倒退的索引。

后台统计按包、版本、下载响应、归档字节和链接报告分别计数。发布审核中的链接证据和直接行为测试分开记录。投稿的 C 源码继续在[独立验证节点](xlpm-verification.md)验证，不在站点或 SDK 回归主机上执行。

## 约束来源

在用户配置目录的 `xlang/xlpm/policy.json` 设置可选策略。也可用环境变量 `XLPM_POLICY` 指向受管理的绝对路径。显式指定的文件不存在、JSON 解析失败或出现未知字段时，命令会停止。工程文件不能增加可信源或替换签名公钥。

```json
{
  "sources": ["sdk", "xlang-official"],
  "namespaces": {"aurora": "xlang-official", "aurora.internal": "sdk"},
  "denyNative": true,
  "requireSignedIndex": true
}
```

- `sources` 可包含 `local`、`sdk` 和 `xlang-official`。省略时允许这三种来源，空数组拒绝全部。命名空间按点分段，最具体的前缀优先。间接引用和已安装包验证也会检查来源。
- `denyNative` 拒绝安装 SDK 以外的原生包，显式传入 `--allow-native` 也不会覆盖它。策略用于管理依赖安装和校验，下载归档后仍需审阅源码和许可。
- `requireSignedIndex` 要求目录服务支持签名索引。升级过渡期，未启用此项且本地从未缓存签名索引时，索引接口返回 404 才兼容旧版目录。镜像始终要求签名索引。

## 增量目录和镜像

```powershell
xl pm sync --json
xl pm mirror --out D:\xlpm-mirror --dry-run --json
xl pm mirror --out D:\xlpm-mirror --json
```

在可联网机器上定期执行镜像命令。首次从游标 0 拉取，后续按增量读取。服务端每页最多 256 项，客户端验证整条分页链后才写入索引。镜像包含 `signed-index.json` 和按内容摘要命名的 `objects`。重复同步会复用已校验的归档，JSON 记录下载数、下载字节、复用数、游标和过期时间。撤回后停止推荐，仍可恢复旧锁。隔离后删除镜像中的对应对象，客户端同步后阻止继续使用。同步整个快照到使用方，避免复制过程中的半成品供用户读取。

```powershell
$env:XLPM_MIRROR = 'D:\xlpm-mirror'
xl pm sync --json
xl pm search --offline --target linux_x64
xl pm restore --project app.xlp --locked --offline
Remove-Item Env:XLPM_MIRROR
```

镜像路径必须是绝对路径。目录查询和读取归档走本地文件，投稿和登录仍使用内置官方服务地址。新版本发现需有效索引，建议每 12 小时刷新，签发 24 小时后失效。已知隔离记录在本地持久化。完全离线时无法发现新的撤销，固定项目可移除镜像环境变量并通过[已锁包集](xlpm-guide.md)恢复。

## SDK 发布检查

仓库 CI 的 `xlpm` 任务在 Windows 和 Linux 上运行 Go 单元测试和报告测试，无需发布目录。真实三平台矩阵使用完整 SDK，在自有可信构建机上为每次候选版运行下列任务，输出目录须为新路径。也可按周期调用同一命令。`--jobs` 允许 1 到 3 个用例同时运行。`--vm` 指向准备好的 Linux 离线虚拟机材料，缺省时 Linux 只做链接检查。

```powershell
python tools/xlpm_release_check.py --output build/pm-run-1 --jobs 2 --vm build/dap/linux
python tools/xlpm_release_check.py --output build/pm-run-2 --previous build/pm-run-1/report.json --vm build/dap/linux
python tools/xlpm_release_check.py --output build/pm-replay --replay build/pm-run-1 --skip-registry --vm build/dap/linux
```

- `--sdk` 默认使用 `release/win_x64`。`--target` 可重复选择目标。每组在独立缓存和新工程中恢复、审阅并用 Clang 构建，核对锁、安装路径、二进制类型和构建计划。再次使用同一缓存将原锁恢复到另一空工程。检查期间工具发生更换会使本轮失败。
- `--previous` 比较之前的报告。丢失目标、随附包、文档、已知目录覆盖、恢复、链接或行为验证会返回非零状态。已撤回的公开版本允许消失。`--replay` 只接收可信的旧 SDK 测试目录，核对旧锁和逐包摘要，使用 xlpm 导出原包集，再从空缓存严格恢复并重建。回放需要保留原用例的证据文件、锁、缓存以及 `.xlang` 下已安装的共享头文件。请勿把用户投稿目录作为回放输入。
- 默认匿名读取官方目录，配置镜像时读取镜像。`--skip-registry` 跳过查询。无法查询时单独标为未知，`--require-registry` 会使任务失败。回归只执行受信的 SDK 样例。若同时指定 `--linux-client` 和 `--linux-set`，Linux 客体还会检查包管理器和可信的 YAML 平台包集。
- `report.html` 展示目标汇总和逐包明细。`report.json` 保存程序摘要、包版本、各步骤耗时和失败记录。保留产物及日志在构建目录。冷恢复、构建和二次恢复按用例统计。缓存命中按二次恢复前通过摘要校验的包对象统计，离线样例下载量为零。实际首次下载字节查看镜像命令输出。
- SDK 文档取非空 `README.md` 或 `docs/*.md`，上架包按可见包名与版本分别计数。链接计入整个闭包。运行只计直接测试的 SQLite、LZ4、stb_image 可用性和 ZIP。Windows 在宿主执行，Linux 在无网络的 QEMU 客体执行，Android 仅验证 ARM64 共享库链接。XGE/XUI 各平台只验证链接。
