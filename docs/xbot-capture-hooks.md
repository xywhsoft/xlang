# xbot Windows 图形捕获：本进程 hook fixture（未接线）

## 现状和安全边界

`lib/bindings/xbot.capture/` 现有自建窗口的直接读回 fixture、进程内帧存储原语，以及**独立测试进程内的实际 MinHook detour fixture**。后者在测试中 hook D3D9 `IDirect3DDevice9::Present`、D3D11 `IDXGISwapChain::Present` 和 GDI `SwapBuffers`，在 detour 中读回并比较帧；这不是可复用/生产 hook API，不支持后台捕获。没有注入器、DLL、xlang 包或与 xbot 设备的连接。无 OP 运行/构建依赖；不加载其 DLL。本阶段不操作任何非测试进程、其他窗口或用户软件。图形 API 和驱动本身可能阻塞，外部超时也不证明设备调用安全取消。

## 本机自建 fixture

Windows x64，MinGW-w64 GCC 16.2.0，仓库根目录执行：

```powershell
gcc -std=c11 -Wall -Wextra -Werror -O2 lib/bindings/xbot.capture/test/graphics_fixture.c -o build/xbot-capture-graphics-fixture.exe -ld3d9 -ld3d11 -ldxgi -lopengl32 -lgdi32 -luser32 -luuid
.\build\xbot-capture-graphics-fixture.exe
gcc -std=c11 -Wall -Wextra -Werror -O2 lib/bindings/xbot.capture/test/frame_store_test.c lib/bindings/xbot.capture/native/frame_store.c -o build/xbot-capture-frame-store-test.exe
.\build\xbot-capture-frame-store-test.exe
```

本机两个程序退出 0，分别输出 `D3D9=PASS D3D11-WARP=PASS WGL=PASS` 和 `frame store PASS`。图形 fixture 为每种 API 创建并销毁独立本进程隐藏窗：D3D9 HAL、D3D11 WARP 和 WGL 各画 64×64 红/蓝上下半图，按 API 验证完整像素及读回方向，然后调用一次 Present/SwapBuffers，逐项释放资源。D3D11 需要 Context1/ClearView；不可用时失败而不是跳过或冒充通过。无硬件 D3D11、多 GPU、最小化、遮挡、异常设备、resize 或长时验证；WGL 只测自有全新默认 GL 状态。各窗口和驱动可用性取决于会话。编译产物仅在忽略的 `build/`，不是发布物。

`frame_store` 是独立原型：Windows heap 持有上限 4096×4096、top-down BGRA 紧密副本；输入需要正 pitch、可验证的源字节容量；尺寸/乘法/跨度检查后复制，成功才原子替换（SRW 锁），快照持共享锁复制，序号相同返回 NO_FRAME，失败不改变输出，不使用旧帧冒充新帧。close 幂等并与读写同步；调用者必须保证对象内存及所有源/目标缓冲在调用期间存活，且在销毁对象前 join 全部调用者；不能复制或共享期间重初始化。生成号溢出拒绝发布。并发 publish 的顺序按获得锁的先后，不代表图形时间戳。该原语每帧分配、复制并可能在锁内等待，不适合直接插入实时 hook；关闭后并发调用仍可能短暂分配，结束后释放。测试覆盖边界/短缓冲/输出不变、填充行、重复读取、序号耗尽注入、并发整帧与 close 竞争，但不证明所有调度、内存故障或生产 hook 安全。

## 本进程实际 hook 实验

先按 `lib/bindings/minhook/README.md` 构建其 Windows x64 静态档案，再在仓库根目录运行：

```powershell
python lib/bindings/minhook/build_native.py
gcc -std=c11 -Wall -Wextra -Werror -O2 lib/bindings/xbot.capture/test/hook_fixture.c lib/bindings/xbot.capture/native/frame_store.c lib/bindings/minhook/build/libxlminhook.a -o build/xbot-capture-hook-fixture.exe -ld3d9 -ld3d11 -ldxgi -lopengl32 -lgdi32 -luser32 -luuid
.\build\xbot-capture-hook-fixture.exe
```

本机 Windows x64 / MinGW-w64 GCC 16.2.0 编译成功，另外直接编译当前 minhook 桥接和 vendor 源文件也通过，同样结果；退出 0：`D3D9 hook=PASS D3D11-WARP hook=PASS WGL hook=PASS`。每项新建隐藏窗及设备，绘制上下红蓝 64×64，依次安装一个目标的 detour，在一次真实 Present/SwapBuffers 调用内读回、写入 frame_store，再对快照逐像素比较 RGB、方向、大小及生成号，重复读取必须为 NO_FRAME；alpha 不验。D3D9 使用 HAL 和 X8R8G8B8，D3D11 使用 WARP、BGRA8 单采样及 Context1，WGL 使用新的默认 GL 上下文。捕获器固定仅接受此测试的尺寸/格式；它们不是通用读取实现。callback 源码仅匹配自有 device/swapchain/DC 才捕获；单次成功测试核对一次 trampoline 调用以及返回结果与原函数一致，但不证明重入、异常、其他对象过滤及所有调用路径。

三个 hook 顺序运行，只有 fixture 主线程调用目标；返回 detour 后再 disable、remove，最后释放设备和 frame store。失败的 enable/disable/remove 状态不假定可卸载：直接退出专用测试进程，不释放可能仍被引用的资源。create 失败不安装。禁止将此做法当作多线程卸载协议：渲染线程、在途调用及目标/模块生命周期须在生产设计中另行同步。MinHook 改写的是共享函数入口，不是对象私有入口，实验只可用于独占的自建进程；与其他 patch 冲突未经测试。同步 GPU 读回、逐帧堆分配和锁都可能阻塞，WGL 仅适用于 fixture 的默认 FBO/PBO/pack 状态，读回会消费 GL error，不能用于任意用户上下文。测试未覆盖硬件 D3D11、MSAA、设备丢失、resize、多个设备、失败注入、长时间、竞争和驱动异常。使用的帧存储为已有 Windows SRW/heap 测试原语：已查阅 xrt 同步公开头，xrt 功能需宿主启用和链接，本独立 Windows 图形实验未接入 xrt；未新增通用基础设施或文件操作。

## OP 交付源审阅（只读，未移植）

审阅本机 `release/win_x64/extlibs/op/hooks/{op_d3d9_hook.c,op_d3d11_hook.c,op_wgl_hook.c,op_hook_shared.h,op_hook_bounds.h,build_hooks.bat}`、`op_native.c` 注入/映射路径与包 README，交付物被 Git 忽略且可能更新；它们不是本新增代码的构建依赖。审阅不是完整安全审计或第三方法律意见。

- `op_hook_bounds.h:6-15` 有 4096 及约 64 MiB 上限；`op_hook_shared.h:29-83` 有奇偶序号及读后复查，写端由各回调锁串行化。然而 `op_native.c:574-581` 使用可预测 PID 名、默认安全描述符的命名映射并未检查已存在对象；可能碰撞/伪造或意外跨绑定干扰，序号回绕及不可信映射内容也需单独建模。不能把此协议当认证、隔离或跨进程同步的完整保证。
- D3D9 `:127-177` 成功路径释放 surface、解锁且复用 systemmem surface；只接受两种格式，MSAA、丢设备/Reset、不同设备和 swapchain/PresentEx 等需明确处理。裸 `g_capture_device` 身份与资源缓存、全局锁和同步读回有生命周期、竞争和性能风险。
- D3D11 `:149-221` 检查 BGRA 单采样、获取实际设备并释放临时 COM 对象；同步 Copy/Map 可阻塞渲染，设备/交换链、ResizeBuffers、format、MSAA、线程与立即上下文的协调未被该锁充分证明。`:228-295` 在探针 swapchain 的共享 vtable 上直接写槽，不能保证其他 vtable、并发 patch、页保护恢复失败或完整所有权；也不应假定只影响所需窗口。
- WGL `:43-85` 只保存 read buffer 与 pack alignment；未处理 pack row length/skips、pixel-pack buffer、FBO/read framebuffer、上下文/设备关联以及 GL error 等复杂状态。`glReadPixels` 无成功检查就发布，状态可能污染或影响内存安全，不能直接照搬；其方向转换和 viewport 不等于整窗口合同。
- 三个 DLL 在 `DllMain` 启动线程/处理共享映射，成功后固定模块直至进程退出；初始化、卸载及失败回滚与运行中 detour 的静止并未构成可卸载的完整证明。D3D9/WGL 使用 MinHook，`MH_Uninitialize` 等全局实例操作和其他 hook 冲突需要隔离；启用后 pin 失败的回滚还需要处理在途回调。详见 `op_d3d9_hook.c:184-216`、`op_wgl_hook.c:89-159`。禁止从 loader lock 安装、停止或等待。`op_native.c:583-604` 使用远程内存和远程线程加载；不在本任务执行或复用此路径。

## 来源与许可

OP hook 自身文件没有各自的版权/许可证标识；交付包 README 描述功能及测试，但未在上述 hook 文件中明确其来源和独立授权。项目根 MIT 许可不能自动证明被忽略的外部交付源均由该许可覆盖；移植任何实质代码前应确认作者、来源及再分发许可并保留通知。本阶段独立实现图形读回实验与帧存储，不复制 OP hook 代码。实际 hook fixture 链接 `lib/bindings/minhook/` 的私有实例包装和 vendored MinHook；完整许可证在 `lib/bindings/minhook/vendor/minhook/LICENSE.txt`，含 Tsuda Kageyu 和 HDE 的 BSD 两条款版权及免责声明。源码分发须保留该文件，分发二进制须在文档或随附材料中完整再现许可及版权；当前只本机构建，未制作发行物。无需将 OP 作为依赖。

## 后续接线门禁

1. 本进程单线程 detour fixture 已建立；还须验证重入/多线程/多个设备过滤、原结果及异常路径，确保所有可达回调、模块与 trampoline 在拆除前静止。制定生产状态机（创建、启用、停止接受、等待在途、停用、移除、关闭；失败保留资源并明确不可卸载状态），排除其他 hook 对同一目标 patch 的竞争。不能仅凭关闭捕获锁就释放 trampoline，也不能假设 MinHook 冻结线程等同回调静止。
2. 对各 API 分别验证真实捕获颜色、方向/alpha、尺寸/stride、格式拒绝、MSAA、设备丢失及 reset/resize、多个 swapchain/窗口、GL 状态完整恢复与 PBO/FBO、线程归属和失败注入；严格限制资源与延迟，不在渲染线程无界等待。先明确不支持项，不静默降级或复用旧帧。
3. 如以后需要跨进程，先取得明确授权及隔离测试设计；身份/授权、随机命名与 ACL、版本化容量、生产者所有权、失败和关闭协议都需独立审查与测试。本任务没有跨进程接口。
4. 仅在生命周期和上述测试成立后，设计 xbot 设备所有权、结构化状态、坐标及帧格式，再考虑公开 API、JIT/AOT、打包和许可证；当前只能宣称 D3D9/D3D11/WGL 本进程测试 fixture 实际 hook，不能宣称生产捕获、跨进程捕获或 xbot 已接入。
