# appstorage

把应用文件写入当前宿主的私有目录。配套 SDK 的公共包目录支持 Windows x64、Linux x64、Android ARM64，无需导入 mobile。

```xl
import appstorage

if not appstorage.writeText("玩家/进度.json", "{\"level\":3}")
    throw RuntimeError "Save failed"
end
println(appstorage.readText("玩家/进度.json"))
```

| area | 目录 | 适用场景 |
| --- | --- | --- |
| data（默认） | app.dataDir()/storage-data | 存档和用户数据 |
| config | app.configDir()/storage-config | 设置 |
| cache | app.cacheDir()/storage-cache | 可丢弃的下载与缓存 |

- writeText(name, text, area) 和 writeBytes(name, data, area) 按需创建父目录，通过标准库的原子写入替换目标。写文本使用 UTF-8。请检查返回值并处理异常。多个写者需要自行协调，最后一次成功替换生效。
- readText(name, area, maxBytes) 与 readBytes(name, area, maxBytes) 默认限量 64 MiB。文件缺失、读取失败和超限应处理异常。exists(name, area) 可检查文件，remove(name, area) 只删文件，文件不存在时返回 false。
- pathFor(name, area, createParents) 返回绝对文件路径，默认不创建目录。可用于 SQLite 或标准库异步文件 API。自行用该路径直接写入时，写入语义由调用的 API 决定。
- name 必须是通过 path.isSafeEntry 的相对文件名，目录用正斜杠分隔。路径分量检查会拒绝已存在的符号链接和非普通文件。宿主目录应由应用管理。检查与操作分两步执行，不能用于隔离能并发替换目录的其他写者。
- 桌面目录按程序名区分。直接用 xl run 执行脚本可能共享 xl.exe 的目录，建议加应用专属前缀。Android 清理缓存后应用应能重新下载。
