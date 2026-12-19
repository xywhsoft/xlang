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
