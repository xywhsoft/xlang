# XACME 范例

前三课只用内存，无需设置环境变量。从安装目录运行 `.\xl.exe run extlibs/xacme/examples/registry.xl`，Linux 下使用 `./xl`。将文件名换成下一课即可继续。

1. [枚举服务商](registry.xl) 输出数量与每个标识。本次完整构建有五个，索引为 0 到 4。只需要第一个标识时，可以把循环改成一次调用。
2. [创建配置](settings.xl) 输出 `30000 120000` 和 `true`。两个以毫秒为单位的时限分别约束普通请求与整个流程。改变第一个配置，观察新配置的嵌套账户对象是否独立。
3. [本地回调](local_callback.xl) 依次输出 `true` 和 `false`。两个闭包共享同一个变量，先添加、后移除。即使发生异常，`finally` 也会执行清理。
4. [读取本地存储](read_account.xl) 需要一份已有的测试存储。准备方式见下文。

## 读取已有账户

`read_account.xl` 只读取已有的本地账户存储，不访问 CA、不修改 DNS，也不输出
私钥。它演示上游 C 函数直接声明为普通 string，返回分配自动进入语言生命周期。

使用与当前源码匹配的运行库，指定创建存储时使用的目录 URL。

```powershell
$env:XACME_STORE_ROOT = Join-Path $env:TEMP 'xlang-cert-store'
$env:XACME_DIRECTORY = 'https://acme-staging-v02.api.letsencrypt.org/directory'
release/win_x64/xl.exe run release/win_x64/extlibs/xacme/examples/read_account.xl
```

Linux 设置相同的环境变量后用 `release/linux_x64/xl` 运行。需要支持 `@owned` 的新编译器
和对应运行库。错误路径由正常语言异常报告。脚本不创建需要删除的文件。

`tools/check_xacme.py` 使用本地模拟 CA 生成独立测试存储，并在 JIT/AOT 中运行
同一范例，无需云凭据。其他签发接口的真实环境范例继续使用包 README 的配置说明。
