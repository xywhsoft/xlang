# 云 API 查询、签名预览与响应

使用带 `volc.core`、`volc.phone` 与 `volc.sts` 0.1.0 的 Windows x64 发行目录。输入是公开占位值和固定的响应样本。可以在无网环境下逐项检查查询编码、签名预览和响应结构。

## volc.core 的规范化查询和正文摘要

先观察参数排序和百分号编码，再固定 UTC 时间，比较签名预览中的摘要和正文。最后用无效日期观察包返回的诊断。预览课只显示所教的字段。 [火山引擎 API 签名方法](https://docs.volcengine.com/docs/api-signature-call-guide/signature-method?lang=zh)

- [排序并编码规范查询字符串](01_sort_and_encode_the_canonical_query.xl)
- [在签名预览中核对请求正文的摘要](02_inspect_a_signature_previews_body_digest.xl)
- [处理无效的签名日期](03_handle_an_invalid_signing_date.xl)

## volc.phone 的请求正文与响应

从业务和实例的 JSON 字段开始，再分别读取成功响应和服务错误。最后把三份任务响应快照分类为处理中、成功或失败。 [云手机响应结果](https://docs.volcengine.com/docs/cloud-phone/response-result?lang=zh)

- [构造按业务和实例查询的正文](../volc-phone/01_build_a_request_body_for_a_named_instance.xl)
- [从服务应答分别读取结果和错误](../volc-phone/02_distinguish_success_and_service_error_responses.xl)
- [把任务响应读成处理中或已完成](../volc-phone/03_compare_running_and_finished_task_states.xl)

## volc.sts 的会话时长与临时凭证字段

先在 AssumeRole 预览里核对会话时长，再从固定响应读取到期时间。第三课给出缺少会话令牌的应答，观察结构校验。样本课程只输出时长、到期时间或字段检查结果。 [AssumeRole 请求与响应](https://docs.volcengine.com/docs/iam/assume-role?lang=zh)

- [从 AssumeRole 预览读取会话时长](../volc-sts/01_read_the_duration_from_an_assume_role_preview.xl)
- [读取样本凭证的到期时间](../volc-sts/02_read_expiry_from_a_fixture_response.xl)
- [处理临时凭证缺少会话令牌的情形](../volc-sts/03_reject_a_missing_session_token.xl)

当前 Windows 发行目录已实测以上离线接口。在线请求需要独立的服务环境和验收。关于 `xhttp.client` 的历史诊断，请查阅 [HTTP 扩展旧发行包的导入记录](../xhttp/README.md#旧发行包的导入记录)。

下面的命令可在 Windows 发行目录运行。

```powershell
.\xl.exe run examples/learn/extlibs/volc-core/01_sort_and_encode_the_canonical_query.xl
```
