# 纸舟 · 离线文档发布

把一个目录里的 Markdown 文件编成可携带的单文件手册。生成后只需分发 index.html，接收人用本机浏览器打开即可阅读、搜索和打印。无需运行服务器、安装 xlang 或联网。

## 试用与修改

从仓库根目录使用带 md4c 的 Windows x64 SDK 运行。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$src = ".\examples\showcase\press"
$project = "$src\press.xlp"
$work = Join-Path $env:TEMP ("press-" + [guid]::NewGuid().ToString("N"))
& $xl run $project -- demo $work
Invoke-Item "$work\index.html"
~~~

打开《河口观察手册》，从第一章的「清单」进入装备表。搜索「退潮」，按回车直达观察日志。浏览器后退可回到上一处，刷新后保留当前章。选择「打印全册」可在浏览器里打印或另存 PDF。关闭脚本后可连续阅读所有章节。

编辑 chapters 中的样章，或改用自己的原稿目录。每次发布指定一个新目录，便于同时保存多版手册。

~~~powershell
$draft = "$work\chapters"
& $xl run $project -- check $draft
if ($LASTEXITCODE -ne 0) { throw "请先修复原稿" }
& $xl run $project -- build $draft "$work\第二版"
Invoke-Item "$work\第二版\index.html"
~~~

## 写作约定

- [编排器](book.xl)只读当前目录的 UTF-8 .md 文件，按文件名升序编排。建议用 01.md、02-装备.md 等补零前缀。首个非空行使用一级标题，章名 1 至 100 个字符。单章最多 512 KiB、500 条链接，全册最多 120 章、8 MiB。
- 用 `[装备清单](./02-装备.md)` 的 Markdown 写法引用同目录的另一章，文件名大小写要一致。可以使用表格、列表、引用和代码围栏。原始 HTML 会显示为文字。为使手册能整体搬移，不支持图片、外部网址、子目录和小节锚点。自动识别的网址也会按链接检查。
- check 不生成文件，失败时报告首个有问题的章节和原因。把示例中的 03.md 临时改名即可复现断链。build 全部处理成功后才交付新目录，拒绝覆盖已有目录。目标的上级目录需已存在。
- [阅读器](reader.xl)把正文直接写入页面。搜索按可读文本匹配，每章显示首个匹配片段。浏览器页内查找可继续定位本章其他结果。章节地址按顺序生成，调整文件顺序后旧书签可能指向其他章节。

## 用 HTTP 预览成品

~~~powershell
& $xl run $project -- serve $work 8098
~~~

打开 [本机阅读器](http://127.0.0.1:8098/)，或在网址后加 #p3 跳到第三章。可把 $work 换成发布目录。只提供 index.html，章节原稿不通过 HTTP 发布。浏览器可以用 HEAD 获取长度和 ETag，再发送 If-None-Match 检查内容是否改变。相同版本返回 304。

[预览服务](../preview.xl)启动时固定当前内容，最多 192 MiB，逐块发送。重新发布后需重启预览。按 Ctrl+C 停止。只监听 IPv4 回环地址，本机其他进程也可能访问。仅使用自己生成的可信手册。回归另检查超过 64 KiB 的传输、修改磁盘文件后的快照一致性、请求方式与原稿不可见性。

## 验证

~~~powershell
& $xl run "$src\check.xl"
node "$src\check_browser.cjs" (Resolve-Path $xl) "C:\Program Files\Google\Chrome\Application\chrome.exe" playwright
~~~

第一条检查中文链接、表格、坏标题、断链、图片、外部链接、代码块和原始标签。第二条需要 Node.js、Playwright 及 Chrome，末参数可指定模块绝对路径。它构建独立程序，实测重复发布和错误处理，将 HTML 单独复制到新位置，以 1200 和 390 像素宽离线浏览，核对搜索、跳转、刷新、打印范围和 PDF 生成。验收临时目录自动清理。

## 本地章节书签

在目录上方选择「收藏本章」，再用「只看书签」和全文搜索缩小范围。取消最后一条收藏时正文仍保留。书签保存在当前浏览器的本地存储中，按生成内容区分版本。重新发布、换路径或换端口时可能看不到旧书签。无法写入存储时仅在本页保留，界面会提示。下载和打印不携带收藏。

## 第五期 · 只在匹配章节间翻页

收藏首章和第三章，打开「只看书签」，在第一章点「下一结果」可直接到第三章。搜索与书签可叠加，点击目录后仍保留检索词，当前章被过滤时也可按原书顺序前后跳转。清空搜索并关闭书签筛选恢复全书翻页，打印始终包含全部章节。
