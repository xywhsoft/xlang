# 拾影 · 本地图像整理

用 xlang 在本机生成静态选片页。浏览器负责勾选和下载清单，命令行按清单复制原图。原目录不写入索引，也不删除或重命名照片。

## 三分钟试用

从仓库根目录使用包含 stb_image、stb_image_resize2、stb_image_write 与 imagehash 的 Windows x64 SDK。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$src = ".\examples\showcase\photodesk"
$project = "$src\photodesk.xlp"
$work = Join-Path $env:TEMP ("photo-" + [guid]::NewGuid().ToString("N"))
& $xl run $project -- demo $work
Invoke-Item "$work\index.html"
~~~

演示目录含 originals、选片页、catalog.json 和缩略图。页面显示三张图片和一条跳过记录。用「完全相同」筛出副本，用「相似候选」对照同一画面的另一种编码。勾选想保留的文件，点击「下载选择清单」。筛选只改变显示范围。刷新页面会重置勾选。

~~~powershell
# 按浏览器实际保存位置调整清单路径
$list = Join-Path $HOME "Downloads\picked.json"
& $xl run $project -- collect "$work\originals" $list "$work\精选"
~~~

## 整理自己的照片

用 scan 指定原图目录和新的预览目录。接下来的 collect 仍要指定原图目录。两个命令均要求输出目录尚不存在且其父目录存在。使用本机可信的普通文件目录，处理期间保持源文件不变。

~~~powershell
$photos = "D:\照片\周末"
& $xl run $project -- scan $photos "D:\照片\预览"
# 在新生成的预览页中下载本次清单，再执行下一步
& $xl run $project -- collect $photos $list "D:\照片\精选"
~~~

- [扫描器](library.xl)按文件名排序，只处理当前目录的 PNG、JPG、JPEG、BMP 和 TGA。每批最多 500 个候选文件，每个文件最多 32 MiB、2400 万像素。无法读取的图片列在页尾。没有可用图片时停止。
- 逐字节核对相同摘要的文件，完全相同的一组默认只选第一份。pHash 距离不超过 6 时列出之前最接近的一项，保留勾选。这个距离是选片提示，可能有误判。对照使用最长边 360 像素的预览，未单独处理 EXIF 方向和相机色彩配置。
- [发布器](gallery.xl)在目标旁暂存，完整生成后才交付新目录。清单仅含格式版本、文件名和内容摘要。文件移走、内容改变或条目无效时退出并清理本次暂存。清单用于核对版本，不能证明来源。分享预览时注意文件名、缩略图及演示目录中的 originals。

## 在本机预览选片页

~~~powershell
& $xl run $project -- serve $work 8097
~~~

在浏览器打开 [本机选片台](http://127.0.0.1:8097/)。可把 $work 换成 scan 生成的目录。页面操作、下载清单和 collect 步骤与离线方式一致。选区各自保留在浏览器内，服务不接收或保存勾选。

[预览服务](../preview.xl)只发布 index.html 和目录登记的连续编号 PNG 缩略图。不会提供 originals、catalog.json 或其他目录文件。页面内仍包含文件名和摘要。只使用自己生成、可信的目录。启动时读入的内容最多 192 MiB。文件改变后重启预览即可，按 Ctrl+C 停止。服务只监听 IPv4 回环地址，其他本机进程也可能访问。回归同时检查缩略图字节一致、原图不可访问、HEAD 和 304。

## 验证

~~~powershell
& $xl run "$src\check.xl"
node "$src\check_browser.cjs" (Resolve-Path $xl) "C:\Program Files\Google\Chrome\Application\chrome.exe" playwright
~~~

第一条用本地生成的图片验证识别、坏图跳过与原字节复制。第二条需要 Node.js、Playwright 和 Chrome，末参数可换成模块绝对路径。它编译独立程序，在 1220 和 390 像素宽的离线页面实际选片，回读清单和成品，检查输出冲突、原图变化和错误清单。两条测试均使用自动清理的临时目录。

## 只调整当前筛选结果

先按文件名或类型筛选，再点「勾选当前」「取消当前」或「反选当前」。按钮只改变点击时显示的照片，隐藏的选择仍会写进下载清单。在「已勾选」视图中取消后照片立即离开列表。空结果时三个按钮都会禁用。「每组保留一份」仍重置整个图册。

## 第五期 · 撤销选片

误点取消、反选或「每组保留一份」后，点击「撤销选择」恢复上一份完整勾选清单。手动勾选和批量操作各记一步，保留最近 20 步。搜索、切换范围和对照不会消耗历史。撤销保留当前筛选，刷新页面会清空历史。

## 第六期 · 估算导出容量

勾选或撤销后，页面会按整份选片清单显示原图总字节数和可省下的完全重复副本字节数。只勾选副本但未勾选原件时，该组只占一份；相似图片不会算作副本。筛选只改变显示范围。估算不包括文件系统分配和清单开销。
