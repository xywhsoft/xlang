# daemon：PID 文件绑定取得锁时的路径

相对路径先固定基目录，再打开、取锁并核对文件身份。之后切换工作
目录，释放仍使用原路径。在 POSIX 上保留 `link/..` 的内核解析，
原有身份核对、失败首因和锁语义不变。已是绝对路径时，不增加工作
目录读取或额外的路径分配。

双语交接范例增加切换工作目录，真实文件测试补相对路径分配故障和
POSIX 符号链接父目录。中央 C 范例修正移动后的相对 include。

`package.patch` 相对包目录；`central-example.patch` 相对平台发布
目录。两份补丁都可用 `git apply --check --unidiff-zero` 复验。
见[验收收据](../../../release-materials/provenance/daemon-pid-cwd-20261204.json)。
