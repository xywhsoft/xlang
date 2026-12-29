# glad

锁定 GLAD 2.0.8。每个 OpenGL 上下文都有自己的 MX 函数表。Windows 和 Linux 使用各自的 GLFW。包清单记录具体配置。

## 兼容模式与核心模式

| OpenGL 4.6 配置 | 扩展 | 命令 | 常量 | 默认声明 | 按需声明 |
| --- | ---: | ---: | ---: | ---: | ---: |
| core 全扩展 | 619 | 2533 | 5138 | 676 | 1857 |
| compatibility 全扩展 | 619 | 2975 | 5636 | 1067 | 1908 |

`glad.GLAD_COMPATIBILITY` 表示包包含兼容模式的旧命令。新建窗口默认使用核心模式。
[货架信号灯](examples/rack_signal.xl)给 `Context` 的最后一个参数 `compatibility` 传入 `true`，
用固定管线画出红色和绿色的库存指示灯，再核对像素。仅兼容包附带该范例，驱动需支持 3.3 或更高的兼容上下文。

加载时读取当前上下文的 `GL_CONTEXT_PROFILE_MASK`。核心上下文排除 442 个兼容模式专用入口，
即使地址解析器返回非空指针，`gl.hasCommand("glBegin")` 仍返回假，调用会抛出 `RuntimeError`。
已加载的兼容上下文可以与核心窗口交替使用。两次绘图之间可以切换窗口，`glBegin` 到 `glEnd` 之间须保持同一上下文。
在只含核心模式的包中请求兼容窗口会抛出 `ValueError`。缺少所请求的驱动模式或必需命令会导致创建失败。

## 选择命令和检查驱动

完整配置直接提供表中所有常量和默认命令。其余命令按需编译，减少导入时间。
用驱动扩展名去掉前缀 `GL_` 后加 `XL_GLAD_` 作为编译宏，也可一次启用全部。请向编译器传入选项，
入口文件的局部宏不会传给导入包。以下命令分别检查单个扩展和全部扩展。

    xl check my_render.xl -DXL_GLAD_NV_mesh_shader
    xl check my_render.xl -DXL_GLAD_ALL

宏只影响 xlang 函数声明，不能改变驱动能力。调用前查询 `gl.hasCommand("glDrawMeshTasksNV")`。
处理有多个提供方的命令时，启用任意一个对应的扩展宏即可。所有原生指针和外部回调仍需调用方保证生命周期和线程约束。

[渲染模块预检](examples/renderer_plan.xl)只读取本包的注册表，不打开窗口，也不初始化 GLFW。
设置 `XLANG_GLAD_REPORT=1` 可以查看基础管线需要的核心版本和网格着色器模块的编译选项。
完整桌面配置建议为该模块传入 `-DXL_GLAD_NV_mesh_shader`，精简配置则提示省略该模块。
运行时仍需检查当前上下文是否支持所选路径。

- `GLAD_CORE_VERSION` 表示本包生成时选择的最高核心版本。`configuredCommands()` 返回按名称排序的全部命令，包含按需声明的命令。
- `commandProviders("glCreateBuffers")` 在完整配置下返回 `GL_VERSION_4_5` 和 `GL_ARB_direct_state_access`。先列出首次引入命令的核心版本，再列出提供该入口的扩展。未收录的名字返回空数组。
- `commandDefines("glBindProgramARB")` 返回可选的宏名，编译时任选一个并加上 `-D`。默认声明的命令返回空数组，未收录的命令抛出 `ValueError`。这个查询始终描述包的默认配置。
- 两个查询都区分大小写，空名称或内嵌 NUL 会抛出 `ValueError`。返回的数组可以独立修改。

`glad.configuredExtensions()` 返回本包登记的扩展名。`gl.extensions()` 返回当前驱动的字符串快照，关闭窗口后仍可使用。
启用 `XLANG_GLAD_REPORT=1` 后运行 [驱动清单](examples/driver_features.xl)，可查看设备名、两份清单的交集及部分命令是否可用。
[纹理预算](examples/texture_budget.xl)在驱动支持 S3TC 时启用 DXT5，比较 64×64 RGBA 纹理基础层的数据字节数并回读首个像素。
这里不计算对齐、驱动分配开销或多级纹理占用。若缺少压缩扩展，使用 RGBA8。

使用锁定的生成器和内置注册表，省略扩展参数即可重现完整桌面配置。

    python -m glad --reproducible --api gl:core=4.6 --out-path gl46all c --mx

生成兼容模式时，保留上一步的核心模式头文件用于逐项比对。

    python -m glad --reproducible --api gl:compatibility=4.6 --out-path gl46compat c --mx

打包时使用 `gl46compat/include` 与 `gl46compat/src/gl.c`，为 `tools/stage_service_extlib.py glad` 和
`tools/check_glad_inventory.py` 增加 `--glad-core-reference gl46all/include/glad/gl.h`。
工具核对两个锁定输入的哈希和声明，运行时只需兼容包自己的加载器。

## 选择扩展

`gl.hasExtension(name)` 查询驱动报告的完整扩展列表。
`gl.loadedExtension(name)` 查询当前绑定选中的扩展在本次加载时是否由驱动提供。
某些扩展只定义常量。调用函数前请用 `gl.hasCommand("glCreateBuffers")`
检查入口。即使驱动版本低于 4.5，也可能通过 GL_ARB_direct_state_access
提供同名函数。若驱动宣称支持扩展却缺少可选入口，其他功能仍可用，
调用缺失的入口会抛出 RuntimeError。缺少当前版本必需的核心入口会导致加载失败。

[纹理过滤范例](examples/texture_quality.xl)读取硬件支持的最大各向异性级别，
按目标画质设置并读回参数。不支持此功能时保留三线性过滤。
`test/extensions.xl` 比较扩展标志并在支持时测试并行着色器编译。
`test/residency.xl` 验证无绑定纹理和图像句柄的驻留与取消。
在不提供相应入口的驱动上，它会改为检查调用拒绝行为。
设置 `XLANG_GLAD_REPORT=1` 可显示这些程序实际运行的分支。

使用锁定的 GLAD 2.0.8 生成带 13 个扩展的 MX 配置。以下参数作为一条命令运行。
核心配置不包含依赖扩展的范例。生成器只接受已核对的五组头文件和加载器。

```sh
python -m glad --reproducible --api gl:core=4.6 --extensions GL_ARB_bindless_texture,GL_ARB_buffer_storage,GL_ARB_compute_shader,GL_ARB_direct_state_access,GL_ARB_gl_spirv,GL_ARB_multi_draw_indirect,GL_ARB_parallel_shader_compile,GL_ARB_shader_storage_buffer_object,GL_ARB_texture_filter_anisotropic,GL_ARB_texture_storage,GL_EXT_texture_filter_anisotropic,GL_KHR_debug,GL_KHR_parallel_shader_compile --out-path gl46ext c --mx
```

## Draw with a GLFW window

```xl
import glad

func main(...)
    auto window = glad.Context(64, 64, "OpenGL", false)
    auto gl = window.api()
    gl.glClearColor(1, 0, 0, 1)
    gl.glClear(glad.GL_COLOR_BUFFER_BIT)
    assert window.pixel(0, 0) == 16711680
    window.present()
    window.close()
end
```

Create, use and close GLFW windows on the main GUI thread. Call
`glad.pollEvents()` in the event loop. Pass another live window as
`shared` to the Context constructor to share GL objects. Window state
and dispatch tables remain separate. `window.api()` keeps the context
alive and selects it before commands. Closing a GL view releases just
that view. Explicitly closing the window invalidates all its views.
The last managed window terminates GLFW. Use an external loader when
the host owns GLFW initialization and shutdown.

`gl.version()` reports the driver version. Use `glad.makeVersion`,
`glad.versionMajor` and `glad.versionMinor` for the GLAD version encoding.
`gl.hasVersion(major, minor)` reads the generated feature flags through
the compiled profile (`glad.GLAD_CORE_VERSION`). The default minimum context
is still 3.3. Request a debug context with e.g.
`glad.Context(32, 32, "Debug", false, null, 4, 3, true)`. Unsupported
version numbers raise `ValueError`. A driver that cannot create the requested
context raises `RuntimeError`. Use `gl.hasCommand("glDispatchCompute")`
before calling an optional command. A method requires a core version or
a selected extension that supplies the command, and a valid address. `gl.hasExtension(name)` checks exact driver extension names. Use
`window.procedure(name)` for a raw address with a separately declared ABI.
Keep that window alive and current while using the address.

## 按阶段构建着色器程序

[周转箱计数](examples/tote_totals.xl)用一个计算着色器汇总四只箱子里的零件。
它在读取结果前设置缓冲区内存屏障，并逐箱核对。需要 OpenGL 4.3 和带计算命令的 4.6 包。

```xlang
array<glad.ShaderUnit> units = [glad.ShaderUnit(glad.GL_COMPUTE_SHADER, source)]
auto result = gl.buildStages(units, 4096)
if result.ok() then
    try
        gl.glUseProgram(result.program)
        gl.glDispatchCompute(1, 1, 1)
    finally
        gl.glUseProgram(0)
        gl.glDeleteProgram(result.program)
    end
end
```

- 每个 `ShaderUnit(kind, source)` 对应一个独立着色器对象。可按顺序提交同一阶段的多个编译单元。
  支持顶点、片元、几何、细分控制、细分求值和计算阶段。细分要求 4.0 或对应扩展，计算要求 4.3 或对应扩展。
  3.3 包可以使用[几何着色器](test/compute_state.xl)，不声明计算和细分常量。
- `ProgramBuild.stages` 与输入一一对应。`kind` 记录着色器类型，`vertex` 和 `fragment`
  分别指向各自的首份报告。编译出错时，后续单元和链接报告的 `attempted` 为假。
  全部编译成功后由驱动决定能否链接，例如混用计算和图形阶段会产生链接错误。
  日志预算按每个单元和链接步骤单独计算，字节串在关闭窗口后仍可读。
- 空列表、无效阶段或无效预算会抛出 `ValueError`，驱动缺少相应能力时抛出 `RuntimeError`。
  构建过程不绑定新程序。失败时回收已创建的着色器及程序，成功时分离并删除临时着色器。
  调用者负责在有效的上下文中删除成功返回的程序。

## 更换着色器前检查编译和链接

[信号灯预览](examples/program_reload.xl)先用有效程序绘制绿色指示灯，在替换片元着色器时故意引入编译错误。
检查第二次构建失败后继续使用原程序，将窗口中心的像素读回并验证为绿色。需要能创建 OpenGL 3.3 上下文的图形环境。

- `gl.buildProgram(vertexSource, fragmentSource, maxLogBytes=65536)` 先后编译顶点和片元着色器，
  然后链接程序。各阶段的 `vertex`、`fragment`、`link` 分别记录 `attempted`、`passed`、
  `truncated` 和 `data`。失败后跳过后续步骤。驱动的诊断可能为空，也可能在成功时包含警告。
- 日志按阶段分别限制字节数。`data` 是独立字节串，去掉结尾零字节，保留驱动原始编码。
  截断可能发生在多字节字符中间。限制取零可跳过日志复制。上下文或对象创建出错会抛异常。
- `result.ok()` 为真时，`result.program` 是调用者拥有的程序编号。
  构建不会切换当前程序，应用确认后可用 `gl.glUseProgram(result.program)` 启用。
  在可访问它的上下文关闭前调用 `gl.glDeleteProgram`，不再使用时解绑。
  返回的编号不会自动归零。失败返回零，所有中间着色器和失败的程序由封装清理。
- [生命周期测试](test/program_build.xl)核对成功后没有附着的着色器、当前程序保持不变和延迟删除。
  [诊断测试](test/program_errors.xl)检查两个编译阶段、接口不匹配、日志限额及错误后的重新构建。

## 检查链接后的材质输入

[材质预览](examples/material_check.xl)演示热更新时的第二步检查。新旧程序都能链接，
新版把颜色 `tint` 从四分量改成了标量。范例查出类型变化，继续使用旧材质绘制，
再读取中心像素确认画面仍为绿色。运行 `xl run examples/material_check.xl`
需要能创建 OpenGL 3.3 上下文的桌面。

- `gl.activeAttributes(program)` 和 `gl.activeUniforms(program)` 分别返回当前链接的活跃顶点属性和 uniform。
  按名称查找，驱动返回顺序可能改变，未参与计算的声明可能被移除。
- 每个 `ProgramInput` 保留驱动给出的 `index`、`name`、GL 类型 `kind`、活跃元素数 `elements`
  和 `location`。数组名保留驱动的 `[0]`，元素数与分量数含义不同。
  uniform 块中的成员可能有名称但位置为 `-1`，不能用这个值直接更新块数据。
- 可选参数 `maxInputs=4096` 和 `maxNameBytes=65536` 限制条目数量和每个名称的字节数，
  名称预算不含结尾零字节。预算不足、程序失效或未链接时抛出 `ValueError`。
  查询不会调用 `glUseProgram`。关闭窗口后仍可读快照，重新链接后须重新查询位置。

## 按 uniform 块布局填充缓冲区

[工位状态灯](examples/status_palette.xl)从链接程序中取得 `Status` 块，核对 `lights[0]` 是两个
`vec4` 的数组。根据偏移和步幅写入绿色与红色，上传到块当前使用的绑定点，再读回两个工位的像素。
运行时需要支持 OpenGL 3.3 的桌面。

- `gl.activeUniformBlocks(program, maxBlocks=256, maxMembers=4096, maxNameBytes=65536)`
  返回命名块的快照。普通 uniform 仍用 `activeUniforms` 查询。块的 `index` 用于
  `glUniformBlockBinding`，`binding` 是查询时的缓冲区绑定点，`byteSize` 是驱动报告的最小容量。
  修改绑定不会改变旧快照，重新链接后需要重新查询。
- `members` 中每项的 `index` 对应整个程序的活跃 uniform 索引。按 `name` 查找，
  用 `kind`、`elements` 核对 GL 类型和元素数量。名称保留驱动返回的数组下标和限定符。
- `offset` 从块起点算起。数组元素间隔用 `arrayStride`。矩阵的 `rowMajor` 为真时
  `matrixStride` 是相邻行的间隔，否则是相邻列的间隔。以上距离均为字节数。
  非数组成员的数组步幅、非矩阵成员的矩阵步幅均为零。
  详见 [Khronos 对 uniform 缓冲区的规定](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_uniform_buffer_object.txt)。
- 成员数预算按所有块合计，名称长度按每个块名或成员名单独限制，均不包含结尾零字节。
  预算为负、预算不足或程序未链接时抛出 `ValueError`。无命名块时返回空数组。
  [布局测试](test/uniform_blocks.xl)检查两种矩阵排列、数组和绑定变更。
  [边界测试](test/uniform_block_errors.xl)检查恰好够用的预算和错误后再次查询。

## 更新 GPU 缓冲区的一段数据

[通道指示灯](examples/lane_buffer.xl)用一份 12 字节的实例缓冲区绘制三条通道。
中间通道停用时，将偏移 4 处的四个颜色字节从绿改为红。程序再次绘制并核对左、中、右三个像素。

- `gl.mapReadBytes(buffer, offset, count)` 以字节为单位同步读取，返回解除映射后仍有效的独立副本。
  单次复制最多 2147483647 字节。只读需要的区间，映射可能等待此前的 GPU 操作。
- `gl.mapWriteBytes(buffer, offset, data)` 更新已有存储中的一段。写入不改变缓冲区大小。
  长度为零时仍检查对象、映射状态与起始位置，允许从末尾开始。不调用零长度的原生映射。
- 使用已有缓冲区对象的名称。仅调用 `glGenBuffers` 得到的保留名称还不是缓冲区对象。
  无效名称或越界抛出 `ValueError`。已映射的缓冲区抛出 `RuntimeError`，调用者已有的映射保持有效。
  不可变存储须允许相应方向的映射。不要在另一个共享上下文中同时修改、映射或删除同一个缓冲区。
- 两个方法分别暂用 `GL_COPY_READ_BUFFER`、`GL_COPY_WRITE_BUFFER`，操作后恢复原绑定。
  接口发现之前的 GL 错误时会消费一个错误并在绑定前抛出 `RuntimeError`。
  映射失败、解除映射失败或绑定恢复失败均不返回读出的数据。解除映射失败时应重新初始化缓冲区内容，
  写入失败也不保证回滚。直接管理映射和同步对象见[共享缓冲区测试](test/buffers.xl)。
- [复制测试](test/mapped_bytes.xl)在共享上下文间读取，检查写入边界和快照生命周期。
  [异常测试](test/mapped_errors.xl)检查越界、原有映射、待处理的 GL 错误以及关闭后的访问。

## 从 RGBA 像素上传货位图

[拣货格](examples/pick_grid.xl)按从上到下的顺序写入四个货位，把纹理接到读取帧缓冲，
再用最近邻放大到窗口。范例从后缓冲读回四个色块，核对两个就绪、一个暂停、一个空位。
需要可创建 OpenGL 3.3 上下文的桌面环境。

`window.uploadRgba8(width, height, data, rowBytes=0, topDown=true)` 接收连续的
8 位 RGBA 字节。每行至少 `width * 4` 个字节，行跨度为零表示紧密排列。
行末允许填充，最后一行可省去填充。默认把第一行放在图像上方。
若数据来自 OpenGL 自下而上的读取，可传 `topDown=false`。方法不修改输入，
不转换颜色或预乘透明度。使用兼容模式时应保留默认像素传输设置。

- 成功返回当前共享组内的二维纹理名。像素存入第零级，初始采样为最近邻、边缘钳制。
  调用方须在共享组仍有效时调用 `glDeleteTextures`。范例用 `finally` 释放帧缓冲和纹理。
- 上传使用窗口自己的上下文。方法保持当前纹理单元不变，恢复其二维纹理绑定、
  像素解包缓冲、对齐、行长度和行列偏移。上传失败时会删除刚创建的纹理。
- 尺寸必须为正，紧密数据不超过 2147483647 字节，且每边不超过驱动的
  `GL_MAX_TEXTURE_SIZE`。无效尺寸、行跨度或字节数抛出 `ValueError`。
  进入前请检查并清空已有的 OpenGL 错误。检测到旧错误时方法会读取一个错误、
  中止上传并抛出 `RuntimeError`。内存分配或驱动操作失败也会抛出 `RuntimeError`。

## 局部更新状态板

[泊位指示灯](examples/dock_lights.xl)把八个泊位存到一张纹理中。扫码后只更新
上排中间的两个像素，读回整张图核对 A2 就绪、A3 暂停，其余六个泊位保持原样。
运行需要能创建 OpenGL 3.3 上下文的桌面环境。

`window.updateRgba8(texture, x, y, width, height, data, rowBytes=0, topDown=true, level=0)`
在现有 `GL_TEXTURE_2D` 的指定 `GL_RGBA8` 层级写入一个矩形。坐标以该层级
**左下角**为原点，`topDown` 只影响输入行的排列。跨度和末行填充规则与上传相同。
例如高度为 2 时，上排的 y 为 1。方法保留纹理名、采样参数、其他像素和其他层级，
需要同步较小层级时，请自行重新生成 mipmap。

调用方持有纹理并负责删除。方法使用窗口的上下文，恢复与上传相同的绑定和解包状态。
无效纹理名、未定义层级、格式不符、矩形越界或数据长度不符会在写入前抛出
`ValueError`。已有错误、驱动操作失败或临时分配失败抛出 `RuntimeError`，
方法不会删除原纹理，也不保证回滚驱动已经执行的写入。

## 按预算读取纹理层级

[货架缩略图](examples/atlas_preview.xl)先上传四列两行的货位图，再让 OpenGL
生成较小的纹理层级。读取第一级只需要 8 字节。范例核对左右两个色块和实际尺寸，
输出 `Shelf preview 2 bins, 8 bytes`。需要能创建 OpenGL 3.3 上下文的桌面环境。

`window.readTextureRgba8(texture, maxBytes, level=0, topDown=true)` 在窗口所属上下文
中借用一个已定义的 `GL_TEXTURE_2D` 纹理。它从驱动查询指定层级的宽、高和内部格式，
接受 `GL_RGBA8`，返回宽、高和独立的紧密排列像素副本。默认从顶行开始，传入
`topDown=false` 可保留原始行序。销毁纹理或关闭窗口后仍可使用该副本。
调用期间请保持纹理定义和上下文有效。兼容模式下请保留默认像素传输设置。

- `maxBytes` 是单份像素数据的字节上限，最大为 2147483647。将原生缓冲复制为 `bytes` 时会短暂同时持有两份像素数据。无效名称、
  未定义的层级、不符合要求的格式和预算不足会抛出 `ValueError`。
- 绑定目标错误、分配失败和驱动错误会抛出 `RuntimeError`。请事先处理已有的
  OpenGL 错误。发现旧错误时会读取一个错误并中止读取。
- 读取不依赖当前帧缓冲。方法保持纹理单元不变，恢复二维纹理绑定、打包缓冲、
  对齐、行长度、图像高度、行列和图像偏移，以及驱动支持的 MESA 行反转设置。

## 绘制到已有 RGBA8 纹理

[货架通道预览](examples/aisle_preview.xl)把三条通道的状态画进一张小纹理。
程序读回绿色、绿色、红色三个像素，并检查原窗口仍然为蓝色。
运行 `xl run examples/aisle_preview.xl` 会输出
`2 aisles open, 1 reserved, window unchanged`。

```xlang
window.renderToRgba8(texture, func(glad.GL draw, int width, int height)
    draw.glClearColor(0, 1, 0, 1)
    draw.glClear(glad.GL_COLOR_BUFFER_BIT)
end)
```

- `renderToRgba8(texture, draw, level=0)` 需要窗口所属的 GUI 线程。
  传入同一共享组中已经分配的 `GL_TEXTURE_2D` 和有效的 RGBA8 层级。
  纹理仍归调用者所有，回调接收绘制接口、该层的实际像素宽高。
  使用 `readTextureRgba8` 可在绘制结束后取回独立的像素副本。
- 方法创建临时帧缓冲，把这一级作为唯一颜色附件，将视口设为整个层级。
  不额外分配深度或模板附件。调用者负责裁剪、混合、颜色写掩码、着色器等其他 GL 状态。
  回调不要删除或重建目标纹理、临时帧缓冲或进入前绑定的帧缓冲，也不要用着色器同时采样目标层。
- 回调可以嵌套绘制其他纹理。退出时重新选择所属上下文，恢复进入前各自的读、写帧缓冲绑定和视口，
  再删除临时帧缓冲。回调内关闭该窗口会抛出异常。回调抛错时仍执行清理，已经绘制的内容保留。
  进入时检测到此前的 GL 错误，会消费一个错误并拒绝绘制。返回时发现驱动错误或恢复失败也会抛出异常。
- [读写绑定测试](test/render_texture.xl)分别绑定不同的读、写帧缓冲，验证像素顺序和临时对象释放。
  [嵌套测试](test/render_texture_nesting.xl)验证切换上下文和异常后的 mip 层级。
  [错误测试](test/render_texture_errors.xl)检查无效名称、未定义层级以及出错后的重试。

## 从纹理中只读取一个矩形

[检查货位](examples/inspect_slot.xl)把 C1 标记为已装箱，再用 4 字节预算读取一个像素。
整张状态图有 48 字节。程序将从上向下编号的货架行换算成纹理坐标。
运行 `xl run examples/inspect_slot.xl` 会输出 `C1 packed, 4 bytes read from a 48-byte shelf`。

```xlang
auto slot = window.readTextureRegionRgba8(shelf, 2, 2, 1, 1, 4)
```

- `readTextureRegionRgba8(texture, x, y, width, height, maxBytes, level=0, topDown=true)`
  读取二维 RGBA8 纹理的一个 mip 层级。坐标以该层级左下角为原点。默认先返回所选区域的顶行，
  `topDown=false` 先返回底行。行与行之间没有填充。结果为独立的 `cbytes`，关闭窗口后仍可读取。
- 预算约束返回的像素数，每像素 4 字节，最多 2147483647 字节。只分配矩形所需的读取缓冲区。
  矩形必须完整落在该层级内，宽高均为正。预算不足、没有定义层级或格式不符时抛出 `ValueError`。
  操作开始前已有的 OpenGL 错误、驱动错误和内存不足会导致 `RuntimeError`。
- 支持时使用 [glGetTextureSubImage](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_get_texture_sub_image.txt)。
  缺少该入口时临时创建读取帧缓冲并调用 `glReadPixels`。两条路径都借用纹理，
  恢复之前的绑定、像素打包参数和打包缓冲区。读取过程不切换绘制帧缓冲。
- [区域和层级](test/texture_region.xl)验证行方向和数据寿命。
  [状态检查](test/texture_region_state.xl)分别绑定读写帧缓冲和像素缓冲区，
  [边界测试](test/texture_region_errors.xl)覆盖预算、越界、已删除的纹理以及错误后的重试。

[驱动分支测试](test/texture_region_native.c)需使用构建候选包时同一份 GLAD MX 头文件，
并链接该包的 `xlang_glad` 适配器。测试独占一个隐藏上下文，在有直接读取入口时先验证它，
再暂时移除这个上下文中的入口，核对帧缓冲读取的结果和状态，最后恢复入口。
该操作只用于单线程验证。不要修改其他上下文或共享的函数表。

## 读取窗口图像

[标签预览](examples/label_preview.xl)先画出十段黑白条纹，再截取一行，逐像素核对扫描结果。窗口可以隐藏，仍需要可用的 OpenGL 显示环境。

- `window.framebufferSize()` 返回实际像素宽高。高密度显示器的帧缓冲尺寸可能与窗口尺寸不同。
- 在 `present()` 前调用 `window.readBackRgba8(x, y, width, height, maxBytes, topDown=true)`。坐标原点在左下角。默认先返回最上面的一行，传入 `false` 保留 OpenGL 原生行序。结果为紧密排列的 RGBA 字节，窗口关闭后仍然有效。
- 只读取窗口默认帧缓冲的后缓冲区。临时切换读取目标，恢复原先的读取帧缓冲、窗口读取源、像素打包缓冲、行宽、对齐和跳过的位置。支持 Mesa 的行倒置状态。兼容模式的颜色变换仍由当前驱动应用。
- 矩形必须在窗口内，输出不得超过调用者指定的字节数和 2147483647 字节。无效参数抛出 `ValueError`。该方法同步等待像素，使用 `glGetError` 检查错误。遇到已有错误时取出一个错误并抛出 `RuntimeError`，需要自行管理错误状态时可使用原始 GL 命令。请在窗口所属线程调用，避开 `glBegin` 与 `glEnd` 之间的绘制过程。

## 工作线程与窗口释放

运行 [货架占用图](examples/shelf_map.xl)，工作线程在 CPU 上生成 64×64 像素的图像。
主线程等待计算完成后上传纹理，读回两个角的颜色并核对。绿色表示已占用，浅灰色表示空闲。
256 个格子中有 136 个已占用。范例使用隐藏的 OpenGL 3.3 窗口。

请在应用主线程创建首个 `Context`。从创建到最后一个窗口真正销毁，绑定在同一线程
处理窗口、事件和这些窗口的 GL 命令。此时其他线程调用 `Context.close()`、
`pollEvents()`、创建窗口或使用窗口的 GL 表会抛出 `RuntimeError`。
绑定无法判断第一个调用者是否是应用主线程。通过外部解析器加载的表仍由宿主管理。

建议在主线程显式关闭窗口。若工作线程释放了固定窗口的最后一个 GL 表引用，
绑定把窗口交还给主线程。主线程可在等待工作线程结束后调用 `glad.collectWindows()`，
它返回本次销毁的窗口数。`glad.pollEvents()` 也会在处理事件前清理待释放窗口。
主线程退出前必须完成清理。请勿在使用同一个 GL 表的同时从另一线程关闭这张表。

## Use a host context

Make the host context current before loading and before every use.
`glad.loadGL(resolver)` calls an xlang `func(string) as point` synchronously.
The resolver must return a matching procedure address or null and leave
the host context current and alive. Callback exceptions propagate.
`glad.loadGLNative(address)` accepts GLADloadfunc and
`glad.loadGLUserPtr(address, user)` accepts GLADuserptrloadfunc.
The loader retains the resolved function pointers. It releases callback
state when loading returns. A missing entry required by
both the driver version and the selected core profile rejects the table.
Closing an external table leaves the host context untouched. The separate
`setUserPtr` and `userPtr` methods store a borrowed pointer in GladGLContext.

## Data and ownership

Commands use the C argument order and scalar widths from `include/glad/gl.h`.
Pointer parameters and results use `point`. The caller controls buffer size,
packing, alignment and lifetime. `glad.Memory(n)` owns zeroed CPU storage.
Offsets are in bytes. Its read and write methods check ranges, including
unaligned values. A pointer returned by `pointer(offset)` expires on close.
Keep the allocation alive whenever GL may refer to it. For GL parameters
interpreted relative to a bound buffer, use `glad.bufferOffset(byteOffset)`.
Mapped buffers, GLsync handles, shader objects and other driver resources
follow the OpenGL unmap or deletion rules.

`gl.shaderSource(id, text)` supplies a counted shader string.
`getString` and `getStringi` return nullable string copies. The raw
`glGetString` and `glGetStringi` methods return borrowed pointers.
Check `glGetError()` and the relevant info log after driver errors.

The 4.6 profile exposes `glDebugMessageCallback` with a native GLDEBUGPROC
address and a borrowed user pointer. The driver may invoke it from another
thread. Keep both valid until it is unregistered and outstanding calls finish.
For xlang code use the pull model in `examples/debug_log.xl`. It retrieves
counted messages from a debug context on the calling thread without retaining
any xlang callback.

## Debug messages

The 4.6 package can capture messages from a GLFW `Context` with loaded
OpenGL 4.3, GL_KHR_debug or [GL_ARB_debug_output](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_debug_output.txt).
Core and KHR take precedence. On an ARB-only driver the queue requires
`glDebugMessageCallbackARB` and the ability to query the existing callback
through `glGetPointerv`. Request a debug context and use `glDebugMessageControl`
(or `glDebugMessageControlARB` on an ARB-only driver) to
choose the sources, kinds and severities. See [frame markers](examples/debug_events.xl).

`window.startDebug(capacity=128, bytesPerMessage=4096, synchronous=true)`
installs a native callback. It enables GL_DEBUG_OUTPUT only on core or KHR
and controls the synchronous flag on either path. It rejects an existing
callback. The queue holds at most 65,536 records and 64 MiB of payload space,
with a limit of 1 MiB per message. A full queue discards newly arriving
messages and increments `debugDropped()`. `debugPending()` counts unread
records. Each `DebugMessage` owns its bytes, original length, source, kind,
ID and severity. Check `truncated()` before decoding a partial message.

Only the context owner should call these operations. `readDebug()` returns
one message or null. `drainDebug(handler, limit=128)` removes messages
before calling the handler and returns the count. At most the initial
pending count is processed. A handler may make GL calls, close the window,
or raise an error. An error propagates without replaying that message.
With asynchronous delivery the driver decides when messages arrive.
The native callback never invokes xlang on driver threads.

Use `window.debugNote(id, data)` for application diagnostics while the queue
is active. The ID is unsigned and the bytes must be shorter than the driver
message limit. This uses the selected backend's insert command with source
APPLICATION, type OTHER and severity MEDIUM. Filters still apply. Messages can
be delayed or dropped. [Frame budget](examples/frame_budget.xl) uses OpenGL 4.3
to replay four recorded frame times and identify the two that exceeded 16 ms.

`stopDebug()` discards queued messages and restores the flags changed at startup
if the registration is still owned by this queue. The window also detaches
it on close. Message filters remain under caller control. Do not mix
manual callback replacement with managed capture. After activation,
the native provider remains mapped until process exit to tolerate delayed
driver calls. A detached registration cannot deliver to a replacement.

The development fixture `native/debug_queue_test.c` builds separately with
the 4.6 header and C11 (add `-pthread` on Linux). It simulates installation
failures and concurrent delivery during teardown and re-registration. With
the full extension header it also emulates a driver with only ARB debug output
and rejects attempts to query or modify the core-only output switch.

## Build and verify

Generate GLAD from the pinned archive with
`python -m glad --reproducible --api=gl:core=4.6 --extensions="" --out-path <sdk> c --mx`.
For the smaller profile replace `4.6` with `3.3`. Use LF line endings.
Run `tools/stage_service_extlib.py glad` with the generated include root,
the GLFW headers, `--source <sdk>/src/gl.c`, one GLFW library and both
license notices. The staging tool verifies the generated SDK hashes and
derives the methods and constants from the same table as the C compiler.

Run `examples/context.xl` and `examples/triangle.xl` with an OpenGL 3.3
display. The latter compiles and links shaders and checks rendered pixels.
For the 4.6 package, `examples/compute.xl` uses a compute shader to square
integers in a storage buffer and verifies the readback after a memory barrier.
The compute and debug log examples require a 4.3-capable driver.
`tools/check_native_extlib.py glad` exercises the examples and tests.
Linux can use Mesa with `xvfb-run -a`.
`tools/check_glad_api.py --cli <xl> --package-root <root> --receipt <json>`
checks every command against typed test functions in a temporary library.
The test library is kept out of the delivered package.
