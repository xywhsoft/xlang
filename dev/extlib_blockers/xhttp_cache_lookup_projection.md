# HTTP 缓存回调的记录移交

`xhttpcacheops.Get` 用 `XHTTP_CACHE_LOOKUP_HIT`（1）移交一个独立的 `xhttpcacherecord*` 引用，用 `XHTTP_CACHE_LOOKUP_MISS`（0）返回空输出。当前 `@c_callback_owned_output` 会回收非零状态下暂存的引用，同时要求返回零时填满全部输出槽。

这个差异已在 Windows x64 和 Linux x64 上复现。直接调用 C 回调时，命中返回 1 和有效引用，未命中返回 0 和空指针。接入同一原生调用的 xlang 回调时，命中的引用被回收，未命中触发检查错误。两端的 JIT 和独立 AOT 都得到同样结果。

```powershell
xl run dev/extlib_blockers/xhttp_cache_lookup_projection.xl --inc-path dev/extlib_blockers
xl build dev/extlib_blockers/xhttp_cache_lookup_projection.xl --inc-path dev/extlib_blockers -o cache-lookup-repro
```

源码同名的 C 文件由编译器自动发现。程序打印 `owned callback output discards the lookup hit and rejects the normal miss`。

另一个独立约束来自回调所有权。`xrtHttpCacheOpen` 复制回调表并把不透明上下文保留到最后一次 `xrtHttpCacheRelease`。缓存引用可以跨原生调用共享，通用 `TraceRaw` 只允许报告当前根真正独占的拥有边。要把带捕获的语言回调放入共享缓存，必须能在所有权图中把共享上下文记录为独立节点，并让清退等待回调返回尾部。命中与未命中输出的复现只覆盖状态投影；共享节点的跟踪仍需验证。
