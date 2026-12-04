# ZIP 安全提取：尚未接入根句柄事务

## 2026-12-04 复核

`xrtRootFileRename` 已进入仓库单头和两个平台的发布声明。固定当前
发布运行时，使用 [独立 C 夹具](../extlibs/zip/platform-layout-20261204/root_probe.c)
在新建空工作目录中创建锚定子目录和两个空文件：原子不覆盖拒绝已存在
目标并返回 `XERR_EXISTS`，显式覆盖后根内删除成功。Windows/Linux
TCC JIT 与独立 AOT 共四次输出一致，见
[交付收据](../release-materials/provenance/zip-platform-layout-20261204.json)。
这只证明供 ZIP 使用的原语可用，并不证明 ZIP 提取已改为根句柄事务。

后续应把根打开、目录逐级确认、排他创建临时文件、提交及清理作为一条链
替换；仅替换最后的改名不够。当前公开 `xrtRootOpen` 可以跟随传入根路径
上的链接，`xrtRootOpenIn` 也允许根内可解析链接。接入前须确认如何在
锚定状态下满足 ZIP 现有的拒绝链接约束，尤其不能用一次独立路径检查
代替打开时的策略。并发目录边界 RFS 仍开放。

### 拒绝链接的原语缺口

新增 [公开接口探针](zip_root_link_policy_probe.c)：从一个独占空目录用
`xl run` 运行该源的绝对路径，或 `xl build` 后在同一空工作目录启动，
只创建根内普通目录及指向它的相对链接，不向根外传递路径。Linux 发布版
两种方式都打开了这个别名，退出 0；Windows 两种方式都在创建根相对链接时
报告不支持、退出 1，未测试到打开别名。Linux 结果是公开 API 允许的行为，
不是越界证据。原始输出为
`F:/xlang-validation/dotenv-pair-storage-20261204/zip-root-{linux,windows}.{jit,aot}`。

当前签名不能要求 `xrtRootOpenIn` 在取得子目录句柄时拒绝任何链接；
`xrtRootStat(..., false)` 不能替代这一能力。`xrtRootFileOpen` 的
`XFILE_NOFOLLOW` 不是为取得目录句柄提供的逐段策略。XRT 自己的磁盘 VFS
已有拒链解析策略，但公开 VFS 不提供包装完整 ZIP 提交所需的根内改名/清理。

建议 XRT 先提供带逐段拒链语义的公开根/子目录打开方式，不改变现有公开
接口的可跟随合同。ZIP 再用同一父目录句柄排他创建、写入、提交或清理；
最终覆盖和同一父级更名时的行为也要单独验收。在此之前不接入内部
`__xrtRootOpenInPolicy` 或按平台重写半套文件系统。

下文记录 API 尚未同步时的历史定位。

## 当前边界

`release/extlibs/zip/xrt_zip_extract.c` 的 `xrtZipArchiveExtractAll` 会检查
目标根及目录分量，随后通过 `xrtFileTemp` 创建临时文件，并以
`xrtPathRename` 按路径提交。检查与提交之间，其他进程若替换目录分量，
提交可能重新解析到另一个目录。已有符号链接负例只验证检查时已经存在
的链接，不能证明并发替换安全。不要将当前接口宣称为不可信目录的
安全解压沙箱。

独立 XRT 仓库 `D:\GIT\xrt\include\xrt\file.h` 已声明
`xrtRootFileRename(xroot, source, target, replace)`，并有 Windows/Linux
定向测试；DEMO6 当前 `lib/xrt/xrt.h` 尚无该声明。直接让 ZIP 包调用
新 API 会使当前发布物不能构建，不能在包内复制 XRT 实现或添加弱符号
回退。

## 最小复现

1. 对照 `D:\GIT\xrt\include\xrt\file.h` 中的 `xrtRootFileRename`
   与 `lib/xrt/xrt.h` 的 `xrtRootFileOpen`/`xrtRootRemove` 声明段：
   后者没有锚定改名入口。
2. 查看 `release/extlibs/zip/xrt_zip_extract.c` 的
   `__xrtZipPrepareOutput` 与 `xrtZipArchiveExtractAll`：前者按路径
   `xrtPathStat`，后者按路径 `xrtFileTemp`、`xrtPathRename`。
3. `bash release/extlibs/zip/test/check_symlink.sh` 仅检查预先放好的
   符号链接；通过不消除步骤 2 的检查后替换窗口。

确定性竞争复现可在 Linux 测试构建中包装 `xrtPathRename`：准备归档
`sub/a.txt`、目标根 `dest/sub` 与根外目录 `outside`。包装器在原调用前
把已创建临时文件的 `dest/sub` 移到 `outside/sub`，再把 `dest/sub`
替换成指向 `outside/sub` 的链接，然后调用原始 `xrtPathRename`。
旧的临时文件和目标名称都会沿该链接在根外重新解析；断言根外不能出现
`a.txt`。这套注入尚未执行，不能把静态调用链当成已测得的越界写入结果。

## 收口路线

1. 由维护 XRT 同步的线程更新 DEMO6 单头文件并验证新 API 的实际链接，
   同时确认运行版/编译版资源选择均使用同一版本。
2. ZIP 包把提取目标固定为 `xroot`，相对条目路径逐级通过根句柄验证与
   创建；临时文件也必须通过同一锚定根排他创建，不能只把最后的 rename
   换成新 API。
3. 用锚定改名提交、根内删除失败临时文件；增加在检查与提交之间替换
   目录分量的确定性竞争测试，分别覆盖覆盖/不覆盖模式、Windows 重解析点
   与 Linux 符号链接。完成后复跑 C/XLang、sanitizer、互操作及 AOT 门禁。

本任务不修改 xlang 主线或独立 XRT 仓库；API 同步前暂停 ZIP 的发布级
安全签收，继续处理其他普通扩展包。
