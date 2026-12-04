# stb_truetype 文件缓冲接管

文件读出后保留同一份 XRT 缓冲供字体使用；错误路径回收缓冲与已分配的字体对象。借用内存入口仍在格式边界验证之后建立自己的副本。去掉未使用的字体长度字段，公开 API、ABI、依赖与第三方源码不变。

固定 8 MiB 夹具覆盖宽预算、单缓冲预算、非法索引、小预算故障，以及删除源文件和覆盖调用方内存后的逐字节字形对照。双语掩码范例同时展示文件与内存入口。原包外构造器负例保持只编译，不执行伪造句柄。

先用 `git -c core.autocrlf=false -c core.whitespace=cr-at-eol apply --check --unidiff-zero <补丁绝对路径>` 核对，再移除 `--check` 应用。`package.patch` 根目录为 `release/<平台>/extlibs/stb_truetype`，`central-example.patch` 根目录为 `release/<平台>`；中央 C 例只修包含路径。[验收收据](../../../release-materials/provenance/stbtt-file-adopt-20261204.json)。
