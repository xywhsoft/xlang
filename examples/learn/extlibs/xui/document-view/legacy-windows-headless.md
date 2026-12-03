# Windows 无窗口 XUI 原版范例

[文档视图课程](README.md) · [几何、自定义绘制与表面课程](../painting-and-surfaces/README.md)

本页对应 Windows 发行目录下的 `examples/xui/headless/`。

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `document_ui_headless.xl` | [从视图取得它正在显示的文档](01_read_the_document_that_a_view_displays.xl)、[切换视图文档后继续读取旧句柄](02_switch_the_document_without_invalidating_an_old_handle.xl)、[只读时查询删除和全选命令](06_query_edit_commands_in_read_only_mode.xl) | 该脚本核对同一份文档的标识和只读状态。 |
| `headless_path.xl` | [建立一条无窗口路径](../01_headless_path.xl)、[闭合一条路径并清空命令](../painting-and-surfaces/01_close_and_clear_a_vector_path.xl) | 在命令行计数并清空路径。 |
