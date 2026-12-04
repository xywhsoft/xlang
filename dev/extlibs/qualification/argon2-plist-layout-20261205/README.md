# Argon2 与 plist 复验材料

包归档和输入指纹见[交付回执](../../../release-materials/provenance/argon2-plist-layout-20261205.json)。
归档以平台发布目录为根，保留 `extlibs/` 和 `examples/` 相对路径；恢复时先核对回执中的 SHA-256，不覆盖已有不同内容的文件。plist 依赖同一平台已安装并经核对的 `xml.dom`、`xml.sax` 和 `_expat`。

旧源码复核可在隔离副本使用 `git -c core.autocrlf=false apply --check --unidiff-zero`，再用相同参数去掉 `--check` 应用。`argon2.patch` 和 `plist.patch` 以各自包目录为根；`central-examples.patch` 以 Windows 发布目录为根。联合夹具补丁以旧测试树根目录为基准：`tools/`、`test/` 来自项目旧快照，`examples/` 来自旧 Windows 发布目录。它只为复现 Argon2/Bloom 联合门禁，不更改主工作区的 Bloom。

完整门禁冻结发布工具链和运行时；随后变动的 XRT 源码单头另用 [`check_argon2_plist_native_xrt.py`](../check_argon2_plist_native_xrt.py) 在两平台验证 PHC 和 plist 错误边界。原独立 `plistlib` 对照继续检查同一日期，测试夹具改用 `xrtTimeMake`，生产实现未改。
