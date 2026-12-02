# 读取本地 Terraform 状态文件

[返回扩展库路线](../README.md)

需要 Windows 或 Linux x64 发行目录中的 `terraform_state` 1.0.0（ABI 1）。四门课读取同目录的 `sample-state.json`，练习从状态快照中提取数据。文件是教学样本，可以复制后随意修改。

从当前平台的发行目录运行第一课，`--` 后传入样本文件路径。

Windows

```powershell
.\xl.exe run examples/learn/extlibs/terraform_state/01_read_state_header.xl -- examples/learn/extlibs/terraform_state/sample-state.json
```

Linux

```sh
./xl run examples/learn/extlibs/terraform_state/01_read_state_header.xl -- examples/learn/extlibs/terraform_state/sample-state.json
```

1. [读取版本、序列和沿袭字段](01_read_state_header.xl)。改动序列号，再用同一个入口核对输出。
2. [列出资源地址](02_list_resource_addresses.xl)。比较根资源与模块中的数据源名称。[Terraform 资源地址](https://developer.hashicorp.com/terraform/cli/state/resource-addressing)
3. [按位置读取实例属性](03_select_instance_attributes.xl)。用资源地址定位数组，再选择第一个或第二个实例。
4. [读取输出值并处理缺失名称](04_handle_missing_output.xl)。从输出记录取 `value`，同时检查查找是否成功。
