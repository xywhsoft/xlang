# xs 静态宿主

在一个 NetEngine 上装配 HTTP、HTTPS、TCP 和 UDP。配套程序见 [xs.xl](../../../examples/network/xs.xl) 与 [blog.xl](../../../examples/network/blog.xl)。

Settings 支持 port、workers、maxConnections、maxBody、timeout，均为整数。0 端口由系统分配。timeout 为 HTTP 头、正文、处理与写入的毫秒限制。示例只绑定 127.0.0.1。Sites 选择 HTTP Host，HTTPS 示例为所有主机提供一份课程身份，不做 SNI 多证书选择。

先挂载应用和后台处理器，再启动监听。首个监听冻结路由。HTTP 服务由 Host.close 统一排空和回收。TCP、UDP 的调用者先关闭所持协议对象，再关闭 Host。

现有 C xs3 可以继续在前端反代到本机独立进程。先用独立测试站点验证 Host 转发、请求大小和超时，再决定是否导流。回退时把流量切回旧服务。不要让新旧后台并发写同一份数据库。这里的配置格式专用于 xlang 样例，不直接读取 xs3 生产配置。
