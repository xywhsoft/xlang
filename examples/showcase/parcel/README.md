# 泊箱 · 可续传文件中转

在仓库根目录打开 PowerShell，使用带网络标准库的 Windows x64 SDK。启动后在 Chrome 或 Edge 访问 http://127.0.0.1:8102/。选择一份本机演示文件，开始传输，点击暂停。刷新页面，重新选择相同文件继续，完成后下载副本。可用 Ctrl+C 停止服务，使用相同目录重启。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$box = Join-Path $env:TEMP ("parcel-" + [guid]::NewGuid().ToString("N"))
& $xl run .\examples\showcase\parcel\parcel.xlp -- serve 8102 $box
~~~

## 用终端核对偏移和范围

下面使用 6 字节的 abcdef。第一次 PUT 写前三字节，重放同一请求不增加长度。可在两段之间重启。最后返回 206 和 bcd。

~~~powershell
$url = 'http://127.0.0.1:8102/files/bef57ec7f53a6d40beb640a780a639c83bc29ac8a9816f1fc6c5c6dcd93c4721/6'
curl.exe -I $url
curl.exe -X PUT -H "Upload-Offset: 0" --data-binary abc $url
curl.exe -I $url
curl.exe -X PUT -H "Upload-Offset: 3" --data-binary def $url
curl.exe -i -H "Range: bytes=1-3" $url
~~~

[页面](web.xl)以文件的 SHA-256 小写十六进制和十进制字节数构成地址。只接收 1 字节到 2 MiB 的文件。HEAD 通过 Upload-Offset、Upload-Length 和 Upload-Digest 报告已保存的长度、总长及前缀摘要。选择文件后先核对前缀，再从现有偏移续传。若目录内的前缀与原件不符，请保留原件并换一个新的演示目录排查。

[写入](storage.xl)只接受顺序段，每段 1 到 65536 字节，需要 Content-Length 和 Upload-Offset。原样重发已保存的完整区间返回 200，跳段、跨边界或重叠内容不同返回 409。最后一段的整体校验失败返回 422，保留原进度。首次完成返回 201。GET 只下载完整文件，支持单个首尾闭区间、开放尾和后缀，无法满足时返回 416。

## 验收和边界

~~~powershell
& $xl run .\examples\showcase\parcel\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\parcel\check_network.py
~~~

[模型测试](check.xl)和[网络测试](check_network.py)验证重复请求、跨段下载、重启续传与错误数据。另设 SHOWCASE_PLAYWRIGHT 为 Playwright 模块绝对路径、XCDP_BROWSER 为 Chrome 路径时会运行[暂停、刷新和完整下载](check_browser.cjs)。

[主循环](main.xl)串行处理本机 HTTP/1 请求，每次更新都在内存拼接并原子替换一份小文件。一个新目录只供一个服务进程使用。没有账户、总容量限制和自动过期清理，知道地址的本机客户端可以下载完整内容。请使用专用的非敏感测试文件。

## 第五期 · 防止拼接不同版本的下载内容

完整上传后用 HEAD 读取 ETag。把含双引号的原值放进 If-Range，与 Range 一起发起 GET。强标签匹配才返回 206；旧标签、弱标签或日期在本例都会退回 200 全文，客户端应替换旧文件。未传完的对象仅有前缀摘要，没有 ETag。网络测试覆盖匹配、过期、弱标签三种情况。

## 第六期 · 回读副本

续传完成后单击“回读校验”，浏览器会绕过缓存重新 GET 文件，比对长度和原件的 SHA-256。失败可以直接重试，不会重发分片。浏览器验收先替换一次等长响应，再恢复正常传输并比较实际下载字节。
