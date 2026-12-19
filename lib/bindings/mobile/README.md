# mobile

从 Android Activity 请求权限、选择文档、订阅生命周期。普通 Activity 和 XGE 入口共用同一套回调。Windows 和 Linux 可导入同一份源码并使用资源接口。

```xl
import mobile

func main(...) as int
    if not mobile.available()
        return 0
    end
    auto ticket = mobile.requestPermission("android.permission.CAMERA")
    if ticket == 0
        return 1
    end
    while mobile.status(ticket) == "pending"
        time.sleep(30)
    end
    println(mobile.status(ticket))
    assert mobile.release(ticket)
    return 0
end
```

示例使用普通 Activity 的工作线程。应当在用户选择使用相机功能时再申请相机权限。打包时显式传入 `--permission android.permission.CAMERA`。XGE 在帧回调里每帧查询一次结果，保持渲染和事件处理畅通。参见 [XGE 示例](test/xge_activity.xl) 和 [文本选择示例](examples/pick_text.xl)。

## 请求

- `available()` 表示 Activity 已连接。未连接、请求繁忙、参数不符合平台要求或已达到 32 张未释放请求单的上限时，新请求返回 0。正整数只在当前进程有效。
- `requestPermission(name)` 使用单个系统权限全名。Android 23 以下仅检查权限。查询已授权状态可直接调用 `app.hasPermission(name)`。
- `pickFile(mime = "*/*", maxBytes = 67108864)` 异步选择一个可打开的文档。上限为 1 至 67108864 字节。系统返回的内容 URI 由后台线程读取，文档原名不会用作路径。
- `status(ticket)` 返回 `pending`、`granted`、`denied`、`undeclared`、`selected`、`tooLarge`、`cancelled` 或 `failed`。无效或已释放的编号返回 `unknown`。
- `filePath(ticket)` 仅在 `selected` 时返回私有缓存副本的绝对路径，其他情况返回空串。系统可能清理缓存。需要长期保存时，在释放前复制到应用数据目录。
- `cancel(ticket)` 使待处理请求失效，系统对话框仍可能可见。迟到的回调不会覆盖下一张请求。Activity 销毁时，未完成的请求转为 `cancelled`。
- `release(ticket)` 释放已结束的请求并删除缓存副本。待处理或未知编号返回 false。删除失败时保留编号以便重试。一次只接受一个待处理请求。

## 生命周期与资源

`subscribeLifecycle()` 返回独立订阅编号，未连接或已有 32 个订阅时返回 0。`nextLifecycle(id)` 先返回订阅时的状态，再按顺序消费 `created`、`started`、`active`、`paused`、`stopped`、`destroyed`。无事件或编号无效时返回空串。每个订阅保留最近 32 条事件，丢失旧事件时先返回一次 `overflow`。使用完调用 `unsubscribeLifecycle(id)`。回调不直接进入 xlang 用户代码。

`resourcePath(name)` 从 `app.resourceDir()` 查找普通文件。Android 同时检查当前 APK 中的资源，避免读到旧版残留文件。使用 `资料/示例.txt` 这样的相对名称，空组件、绝对路径、反斜杠和上级路径均不允许。找不到时返回空串。资源根应由应用管理。

`readResource(name, maxBytes = 67108864)` 和 `readResourceText(name, maxBytes = 67108864)` 分别读取字节或文本。名称非法、资源缺失、读取失败或超过限制时抛出异常。
