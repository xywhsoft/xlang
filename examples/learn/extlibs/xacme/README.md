# DER 编码、认证数据与账号存储

PKCS、TOTP、Passkey 和 Vault 课使用 Windows x64 发行目录。XACME 课使用 Windows 或 Linux x64 的 XRT 版 `xacme` 1.0.0。先读字节和固定字段，再看时间窗、请求结构和本地存储。课例使用公开输入或临时目录，无需服务账号、认证器或网络连接。

## PKCS 的 DER 构件

十六进制文本方便逐字节查看标记、长度和值。先看整数在 127 到 128 的边界，再从点分编号写出 OID。接着用字节偏移读取序列，最后用同类型整数核对 SET OF 子项的排列。 [ITU-T X.690](https://www.itu.int/rec/T-REC-X.690/en)

- [观察 DER 整数在 127 和 128 的编码边界](../pkcs/01_encode_a_der_integer.xl)
- [用 OID 标识算法](../pkcs/02_read_an_algorithm_oid.xl)
- [按字节偏移遍历两个 DER 子项](../pkcs/03_walk_two_der_children.xl)
- [识别 DER SET OF 子项顺序错误](../pkcs/04_keep_der_set_children_in_order.xl)

## TOTP 的时间步与验证

每课使用公开测试密钥和确定的 Unix 秒数。验证码按字符串处理，以保留前导零。最后一课在同一份验证码上比较严格时间步和相邻时间步。实际服务还须记录已接受的验证码并拒绝同一时间步中的重用。 [RFC 6238](https://www.rfc-editor.org/rfc/rfc6238.html) · [RFC 4226](https://www.rfc-editor.org/rfc/rfc4226.html)

- [用公开测试向量核对八位验证码](../totp/01_check_a_public_totp_test_vector.xl)
- [观察验证码跨过时间步边界](../totp/02_compare_codes_across_a_step_boundary.xl)
- [比较严格验证和允许一步偏差](../totp/03_compare_strict_and_one_step_verification.xl)

## Passkey 的字段与选项

先读 COSE 编号，再看认证器标志与 WebAuthn 配置。当前包的 `flagsStr` 显示用户在场、用户验证、证明凭据数据和扩展数据四个标志。真实的注册与登录还需要验证挑战、来源、签名和认证器数据。 [W3C Web Authentication](https://www.w3.org/TR/webauthn-3/)

- [读出 COSE 算法和密钥类型名称](../passkey/01_read_cose_algorithm_and_key_type.xl)
- [比较用户在场和用户验证两个标志](../passkey/02_compare_presence_and_verification_flags.xl)
- [读取用户验证偏好的名称](../passkey/03_read_user_verification_preference.xl)

## Vault KV 的路径与正文

两版 KV 的 HTTP API 都使用 `/v1/` 前缀。先比较数据路径，再区分条目内容和版本元数据，最后把 JSON 对象放入 v2 写入正文。课程只构造并读取短小的固定请求。 [Vault KV v2 API](https://developer.hashicorp.com/vault/api-docs/secret/kv/kv-v2)

- [比较 Vault KV v1 和 v2 的读取路径](../vault/01_compare_kv_version_read_paths.xl)
- [为数据和版本元数据选择不同路径](../vault/02_choose_a_kv2_data_or_metadata_path.xl)
- [把已编码的字段放进 KV v2 写入正文](../vault/03_wrap_encoded_fields_for_a_kv2_write.xl)

## XACME 的账号存储与 DNS 回调

本地练习用公开的占位文本确认不同 CA 目录对应的账号记录，随后处理查找失败，并用回调保存和移除一条内存 TXT 记录。包内的 `examples/read_account.xl` 演示从已有目录读取账号 PEM 并仅显示长度。 [RFC 8555](https://www.rfc-editor.org/rfc/rfc8555.html)

- [按 CA 目录地址分开存放账号记录](../xacme/01_keep_account_records_per_ca_directory.xl)
- [处理本地账号记录尚未保存的情形](../xacme/02_handle_a_missing_account_record.xl)
- [在内存提供方中添加和移除 DNS TXT 记录](../xacme/03_publish_and_remove_a_mock_dns_record.xl)

Windows 发行包 1.0.0 中，从空证书目录调用 `Store.NeedRenew` 会抛出 `LookupError`，消息为 `acme store cert not found`。对空目录初始化和已有证书续期分别处理。

## 运行方法

从 Windows 发行目录运行，例如：

```powershell
.\xl.exe run examples/learn/extlibs/totp/01_check_a_public_totp_test_vector.xl
```

每课源码开头给出运行命令、预期结果和一项可以修改的输入。
