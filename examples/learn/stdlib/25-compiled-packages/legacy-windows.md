# Windows 原版编译包范例对照

[返回编译包课程](README.md)

路径从 Windows 发布目录的 `examples/embedded_package/` 开始。短课用一个货架源码包，把原版的一次完整部署拆成独立步骤。

| 原版脚本 | 逐课入口 | 原版继续练习 |
| --- | --- | --- |
| `packages/embedded_math/math.xl` | [调用 xlang 函数](01_call_an_exported_source_package_function.xl)、[调用 C 实现](02_call_a_c_function_from_a_source_package.xl) | 在同一包中导出普通函数和原生绑定。 |
| `host.xl` | [注册预编译包](03_register_a_compiled_package_with_a_context.xl)、[观察共享状态](04_share_package_state_between_host_and_script.xl) | 宿主启动时先访问包，执行外部脚本以后再读取包状态。 |
| `external.xl` | [显式导入](07_import_the_registered_package_in_the_script.xl)、[部署外部脚本](08_deploy_a_host_with_an_external_script.xl) | 脚本核对共享计数和由宿主提供的 C 函数结果。 |
