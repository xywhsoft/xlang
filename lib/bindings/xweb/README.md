# xweb

通过 xhttp-server 在本机启动 HTTP/1.1 应用。配套工程见 [web.xl](../../../examples/network/web.xl)。在源码树使用 xl run examples/network/web.xlp --extlibs lib/bindings。发布 SDK 直接打开已安装依赖的 web.xlp。

```xl
import xweb
auto app = xweb.App()
app.get("/hello/{name}", func(xweb.Context ctx)
    ctx.text("Hello " + ctx.param("name"))
end)
app.listen(8080)
```

注册顺序决定中间件。use 影响之后注册的路由。before 可以提前应答，after 逆序执行。group 添加前缀。托管程序用 register 注册到已有路由表，由宿主冻结并启动。start 借用现有引擎，停止时先调用 xweb.stop，再关闭引擎。

每个请求有独立的 Context。params 保存原始路径段，param 解码一次。query 支持从零起的同名字段序号。form 读取表单字段。text、json、render 和 send 只设置一次响应，处理器退出后统一提交。ValueError 映射为 400，其他处理错误为 500。同步回调在网络工作线程执行，避免阻塞存储访问或保存借用连接。

## 阻塞工作与文件

Worker.route 为数据库处理器注册有界队列，主线程用 pump 取一项，或用 run 循环到收到 SIGINT。处理器在应用线程串行执行，避免跨线程共享数据库。HTTP 工作线程仅捕获需要的字段，正文经 Base64 编码。队列消息最大 256 KiB，设置正文上限时要计入编码和头字段开销。任务工程限制为 64 KiB。取消会阻止迟到提交，已开始的业务操作仍需自行决定事务边界。

sendFile 接受应用选择的固定文件名和最大读取字节数，支持单区间，多个区间回退到受限的整文件响应。超限时返回 413。示例仅供本机调试。
