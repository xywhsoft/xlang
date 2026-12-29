# 沿岸 · 多用户博客

沿岸是独立的 xlang 博客，使用 xs、xweb、SQLite 和标准库模板。复用[教学博客](../../network/blog.xl)的安装、账号、附件和存储代码，单独维护会话、文章对象映射、编辑状态和公开版本。前台和编辑部均不依赖外部网站。

## Windows 快速启动

从 xlang 仓库根目录运行。工程使用网络课程已经锁定的 Web 和 SQLite 包。新 SDK 缺少这个目录时，先执行下列安装步骤。

```powershell
$xl = ".\release\win_x64\xl.exe"
$src = ".\examples\showcase\journal"
$packages = ".\release\win_x64\examples\network\.xlang\pm\blog.xlp\win_x64"
if (-not (Test-Path "$packages\xs\xlang.package.json")) {
    & ".\release\win_x64\toolchains\apk\python\python.exe" tools/network_sdk.py
}
& $xl run "$src\journal.xlp" --extlibs $packages
```

访问 [文章首页](http://127.0.0.1:8090/) 和 [编辑部](http://127.0.0.1:8090/admin)。追加 `-- 8091` 可选择其他端口。按 Ctrl+C 停止。首次安装在当前工作目录创建 `journal.sqlite`，终端只显示一次初始管理员和作者的登录密钥。私下保存它们。独立程序直接接受端口参数。保持工作目录不变才能继续访问同一个数据库。

## 发布第一篇文章

1. 使用 author 密钥登录，点「写文章」，填写标题、分类、正文并保存草稿。可以上传一个不超过 32 KiB 的非空附件。点「送审」。
2. 用另一个浏览器或独立用户配置登录 admin，点「审核发布」。管理员也可在「协作者」创建作者或审稿人，将只显示一次的密钥交给该用户。
3. 访问首页，按标题或正文搜索，点分类查看同类文章。公开地址为 `/post/编号`，JSON 列表为 `/api/articles?q=关键词&category=分类&page=1`。每页最多 10 条。中文按字面匹配，拉丁字母按 SQLite 内置 lower 规则处理。
4. 编辑已上线的文章并保存。旧版持续公开，草稿和未通过的修改仅在后台可见。审稿人可退回文章。审核发布会替换公开版本。需要更换已上线附件时请先下架。
5. 管理员可下架及删除未上线的文章，查阅最近 100 条操作记录。删除不可恢复。停用新建的协作者后，其现有会话在下一次请求即被拒绝。

会话按浏览器隔离，30 分钟到期，进程重启后都要重新登录。每次修改都验证会话及 CSRF 令牌。作者仅能管理自己的文章，审稿人可以审核全部投稿，管理员管理全部文稿和账号。两个编辑窗口保存同一版本时，后提交的窗口会收到 409，请先复制自己的修改再重新打开文章合并。

## 验证和构建

沿用上面的 PowerShell 变量。所有自动检查都只使用临时数据。

```powershell
& $xl run "$src\check_posts.xl" --extlibs $packages
& $xl run "$src\journal.xlp" --extlibs $packages -- check
$out = ".\build\showcase\journal"
New-Item -ItemType Directory -Force -Path $out | Out-Null
& $xl build "$src\journal.xlp" --extlibs $packages --cc clang -O0 -o "$out\journal.exe"
& "$out\journal.exe" check
```

[模型检查](check_posts.xl) 预期 `journal editions OK`，覆盖重启、重复安装、版本冲突、越权、退回、重新发布、撤稿与删除。实际 HTTP 回环检查预期 `journal HTTP OK`，覆盖访客、管理员、作者和审稿人的独立会话，验证权限、转义、CSRF 和附件状态。

已安装 Node、Playwright 和 Chromium 的环境还可执行 `node examples/showcase/journal/check_browser.cjs build/showcase/journal/journal.exe`。把命令中的 EXE 路径替换为 `examples/showcase/journal/journal.xlp` 可使用脚本入口。两种方式都可追加浏览器执行文件和 Playwright 模块的绝对路径。脚本仅启动一个使用临时工作目录的本机进程，运行结束后清理自己的测试进程与临时数据库。

## 订阅最新文章

在首页搜索或点击分类后，复制「订阅当前列表」的链接到支持 JSON Feed 的本机阅读器。也可直接打开 [全站订阅](http://127.0.0.1:8090/feed.json)。例如 `/feed.json?category=note&q=public` 同时限定分类和关键词。客户端只需 GET，无需登录。

每次返回最近 10 篇符合条件的公开版本，含稳定的文章链接、标题、纯文本正文、作者、分类与 UTC 更新时间。修改待审核时沿用原有公开版本，撤稿后不再返回。链接使用实际监听的回环地址和端口。修改端口后请重新订阅。Windows 四会话检查验证了草稿、待审修订、分类和撤稿。Chrome 还验证了中文关键词、标题中的尖括号、正文中的 &、订阅地址和文章跳转。

## 从外部阅读器打开文章

请求 GET /api/articles 搜索列表，再用 GET /api/articles/1 获取编号 1 的发布快照。返回 id、title、body、author、category、version 和可直接打开的 url。正文按纯文本处理。后续编辑尚未获批时仍返回原版，撤稿、草稿和不存在的编号统一返回 404 与 not_published。非法编号返回 400 与 invalid_id。响应附带 Cache-Control no-store。用四会话回归可重现从草稿到发布、改稿和下架的整个过程。

## 维护边界

[文章仓储](posts.xl) 在单个 SQLite 事务内检查版本和权限，更新工作稿、发布快照和审计记录。[会话](auth.xl) 存在当前数据库连接的临时表中。[路由](routes.xl) 通过 xweb.Worker 将数据库工作交给应用线程。[页面](pages.xl) 使用转义后的纯文本正文。

本地运行默认仅绑定回环 HTTP，协作者列表显示最多 100 个账号。请在服务停止后备份数据库，恢复时先用独立目录验证副本。本工程未接管任何既有站点，不能直接替换线上 C 版 xadmin 的数据库和插件。

## 按作者追踪公开文章

点击首页文章下方的作者名，在当前搜索和分类范围中只看这位作者。搜索、翻页和「订阅当前列表」会保留作者，点击「取消作者筛选」恢复。`/api/articles` 与 `/feed.json` 都接受 `author` 参数，按完整署名匹配，只读取公开版。后台的稿件范围仍由登录身份决定。

## 第五期 · 浏览公开分类统计

在列表页按作者或关键词搜索，点击分类名旁的篇数可在该范围内切换分类。GET /api/categories?q=关键词&author=作者 返回 name、count，按篇数降序、分类名升序取前 50 项。统计涵盖所有匹配页，依据已发布的文章快照，不计未发布草稿；下架后移除。

## 第六期 · 在文章末尾发现同类内容

打开一篇公开文章，末尾会列出同分类下最近发布的另外三篇文章。没有候选时隐藏该区域。GET /api/articles/{id} 的 related 仅含公开版本的编号和标题。试着修改一篇相关文章但不发布，旧标题仍然可见；下架后链接移除。
