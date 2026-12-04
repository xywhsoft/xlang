# Windows 发布物不接受 C 静态 TLS 直接声明

检查 `floatEnv` 的线程归属时，在 2026-12-04 的 Windows x64 发布物中同时以 `xl run` 和 `xl build` 编译带 `__thread` 声明的 C 探针。核心声明和访问形态如下：

```c
static __thread volatile unsigned owner;
int main(void) { owner = 17; return owner != 17; }
```

带两条真实工作线程的验收探针见本轮 [floatEnv 收据](../release-materials/provenance/floatenv-thread-lifetime-20261204.json) 的 `staticTlsSource` 和 `staticTlsProbe`；两种编译方式均退出 1，TCC 诊断 `ELF TLS access is incompatible with Windows static TLS`。这不是浮点快照语义问题。主线可从 Windows 目标上 `__thread` 声明选择的对象/访问模型入手，分别验证 in-memory 模式与 PE 独立程序的初值、线程隔离和卸载；不要为了单个包降低 TLS 检查。`floatEnv` 使用原生动态线程槽，不依赖这条链路，未修改主线。
