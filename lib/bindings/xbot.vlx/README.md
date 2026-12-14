# xbot.vlx（可选）

`Locate(endpoint, key, image, mediaType, model, prompt, inputWidth, inputHeight, sourceWidth, sourceHeight, timeoutMs)` 显式发起一次 HTTPS POST；调用即授权上传调用方提供的已编码图片和提示词。必须提供 endpoint 和 Bearer key；不内置服务地址或凭据。仅允许 HTTPS、禁止 URL userinfo/fragment，默认系统信任链和主机名校验，禁止代理、重定向、重试、Cookie 和缓存；限制响应体 1 MiB，连接总超时和空闲超时为 1–120000 毫秒，关闭另有最多数秒的有界等待。返回解析后的源图半开像素矩形数组。图片和密钥可能保留在受管内存中，无法保证清零。错误统一为不含数据的 `RuntimeError`，不将超时误报为空框；超时或传输失败的服务端执行结果未知，调用方不应自动重试。包不记录请求、响应和密钥，但调用方不得记录这些敏感数据。

`BuildRequestBody` 只构造 JSON，不联网。图片 1 字节至 8 MiB，仅允许 `image/png`/`image/jpeg`；模型上限 256 字节，提示词上限 16384 字节。图片编码成 data URL；固定 `stream=false`、`max_tokens=4096`、`temperature=0`、`top_p=1`。不检查图片格式或实际尺寸。返回正文含截图，应视为敏感数据。

`ParseHttpResponse` 只接受 HTTP 200；`ParseResponse` 使用标准 JSON 解码 `choices[0].result_bbox_list`，禁止重复键，输入上限 1 MiB，框数上限 1024。类型、状态、坐标或尺寸非法时抛错，成功无框返回空数组。输入尺寸为实际上传图尺寸；结果坐标按源图尺寸缩放、向外取整并去重；置信度可选。请求结构尚未对任何真实服务验收。

## 验证与限制

Windows 仓库根目录：

```bat
set XLANG_PACKAGE_PATH=%CD%\lib\bindings
release\win_x64\xl.exe run lib\bindings\xbot.vlx\test\offline.xl
release\win_x64\xl.exe run lib\bindings\xbot.vlx\test\request_offline.xl
release\win_x64\xl.exe run lib\bindings\xbot.vlx\test\network_compile.xl
python lib\bindings\xbot.vlx\test\run_network_mock.py
```

mock 测试直接拼接生产源代码中的同一个 `_vlxSubmit` 私有实现，用本地测试 CA 替代系统 CA；JIT/AOT 均验证成功响应、证书链和主机名拒绝、302 不跟随、超时后单次接收 POST。测试采用 localhost 回环，不调用外网。系统信任链成功路径及 `Locate` 整体的真实服务互通仍未验收；测试 CA 不可用于生产。异常路径和极端条件下的资源释放、原生依赖自身的超时行为仍须持续验证；关闭等待超时将报告失败，不能保证底层异步资源已即时销毁。
