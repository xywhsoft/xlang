# 留席 · 阅览室预约服务

用 xs 监听本机 HTTP，xweb 负责把请求交给一个应用线程，SQLite 保存座位与取消记录。适合学习 HTTP 状态、多个客户端并发、重复提交和事务边界。只适用于可信本机值班人员，所有窗口共享同一份预约，均可取消。请使用示例姓名。

## 运行

在仓库根目录按[沿岸的依赖准备说明](../journal/README.md)安装锁定的网络包。使用同一套 Windows x64 SDK。以下命令把预约表单独放在一个新的临时目录中。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$deps = ".\release\win_x64\examples\network\.xlang\pm\blog.xlp\win_x64"
$src = ".\examples\showcase\seat"
$file = Join-Path $env:TEMP ("seat-" + [guid]::NewGuid().ToString("N") + ".sqlite")
& $xl run "$src\seat.xlp" --extlibs $deps -- 8094 $file
~~~

打开 [阅览室](http://127.0.0.1:8094/)，选择同一天的上午，在两个窗口输入不同姓名。先后预约 A1，后提交的窗口会收到冲突提示并重新加载。改为下午可以再次预约。取消后名额立即释放。按 Ctrl+C 停止，用相同 $file 重新启动可继续工作。端口传 0 时按控制台给出的网址访问。

## HTTP 契约

| 操作 | 请求 | 返回 |
| --- | --- | --- |
| 查询 | GET /api/day?date=2028-02-29 | 200，bookings 只含当天有效预约 |
| 预约 | POST /api/reserve | 201 新建，200 相同请求重试，409 时间冲突或单号被其他内容使用，410 单号已取消 |
| 取消 | POST /api/cancel | 200 成功或已取消，404 单号不存在 |

写请求使用 application/json，正文最多 4096 字节。格式或日期错误返回 400，错误媒体类型返回 415。日期支持 1900 至 2199 年，时段为 am、pm，座位为 A1 至 A3、B1 至 B3。单号区分大小写，使用 1 至 48 位英文字母、数字、下划线或连字符。姓名最多 24 个字符。

~~~powershell
$base = "http://127.0.0.1:8094/api"
$body = '{"ref":"visit-14","day":"2028-02-29","slot":"am","desk":"B2","guest":"Lin"}'
Invoke-RestMethod "$base/reserve" -Method Post -ContentType application/json -Body $body
Invoke-RestMethod "$base/day?date=2028-02-29"
Invoke-RestMethod "$base/cancel" -Method Post -ContentType application/json -Body '{"ref":"visit-14"}'
~~~

[路由](main.xl)限制请求大小，应用队列容量 32。[日历](reservations.xl)在同一写事务检查单号并申请座位。只为有效记录建立唯一索引。取消后保留原单号，延迟重发的旧预约无法重新占座。[页面](web.xl)在窗口内保留结果未知的请求单号，刷新页面后先查询余位。示例未提供账户、跨机器访问和旧记录归档。

## 验证

~~~powershell
& $xl run "$src\check.xl" --extlibs $deps
node "$src\check_browser.cjs" (Resolve-Path $xl) "C:\Program Files\Google\Chrome\Application\chrome.exe" playwright
~~~

首条检查事务回滚、重开、重复取消和座位复用。第二条用 Node.js、Playwright 和 Chrome 在独立目录启动真实服务，两客户端同时申请同一座位，验证恰好一个 201 和一个 409。继续检查错误输入、同单重试、取消后的重复提交和 390/1200 像素宽的浏览器交互。末参数可填 Playwright 模块绝对路径。

## 同一时段换座

在已预约的卡片点「换座」，再选一个空位。选择期间原座位保留。新座位被抢先预订时返回 409，原预约仍有效。`POST /api/move` 发送 `{"from":"visit-14","ref":"visit-15","desk":"A3"}`，旧单号和新单号须不同。预约人、日期及时段沿用原单。新建成功返回 201，同单重试返回 200，目标已取消或旧单被其他操作替换后返回 410。服务用一个 SQLite 事务申请新座、登记换座关系并释放旧座。

## 第五期 · 查询上下午都有空的座位

在空位图上方查看「上下午均空闲」。GET /api/day 的 freeBoth 字段与 bookings 由同一次查询生成，只要任一时段已被占用，该座位就不在列表中。刷新、换座或取消后重新计算。该信息只作选座参考，仍需按时段分别预约，最终结果以事务返回为准。

## 第六期 · 同日改签

在已有预约上点「改到下午」或「改到上午」。成功后自动切换到新时段，原姓名和座位保持不变；目标已占用时保留原预约。POST /api/move 增加可选的 slot，省略时仍按原时段换座。重发同一新单号须保持原单号、目标座位和目标时段一致。
