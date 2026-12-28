# XACME 范例

前八课可以直接运行，不访问网络，无需设置环境变量。前四课只用内存，第五至七课使用各自的临时目录，在退出时清理。第八课只查询当前运行库。从安装目录运行 `.\xl.exe run extlibs/xacme/examples/registry.xl`，Linux 下使用 `./xl`。将文件名换成下一课即可继续。

1. [枚举服务商](registry.xl) 输出数量与每个标识。本次完整构建有五个，索引为 0 到 4。只需要第一个标识时，可以把循环改成一次调用。
2. [创建配置](settings.xl) 输出 `30000 120000` 和 `true`。两个以毫秒为单位的时限分别约束普通请求与整个流程。改变第一个配置，观察新配置的嵌套账户对象是否独立。
3. [本地回调](local_callback.xl) 依次输出 `true` 和 `false`。两个闭包共享同一个变量，先添加、后移除。即使发生异常，`finally` 也会执行清理。
4. [检查传播结果](propagation.xl) 输出两行 `true`。第一个结果表示内存中的记录与预期值相符，第二个表示记录已经移除。试着把传给 Propagate 的值改掉，回调返回 false 会引发异常，清理代码仍会执行。
5. [查询证书来源](cert_origin.xl) 先输出 `unknown`，再输出更新后的链和签发目录。证书存在且来源未知时，LoadCertCa 返回 null。读取不存在的证书会抛出异常。
6. [更新一对证书材料](update_grant.xl) 输出 `chain 1`、`chain 2` 和 `*.example.test`。前一次读取的内容在更新后仍然可用。ListDomains 的容量按不同域名计数，不够时会报错。
7. [按签发目录保存账户](account_store.xl) 输出两行 `true`。更新第一个目录的账户不会改变第二个目录的记录。这里用普通文字演示存储，不生成或显示真实密钥。
8. [按名称查找服务商](find_provider.xl) 输出 `tencent 2` 和 `local-only unavailable`。用 `IndexOf(name)` 查找内置服务商，找不到时返回 `-1`。可把第一个标识改成 `cf` 再运行。
9. [读取本地存储](read_account.xl) 需要一份已有的测试存储。准备方式见下文。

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
