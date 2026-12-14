# xmail 离线邮件练习

这里使用 XRT 的邮件内容模块。源码、静态归档和动态库候选提供相同的 12 个函数。尚未接入网络传输，SMTP、POP3 和 IMAP 将分别作为独立包。旧组合包的调用方还不能切换到这个候选。

## 从邮件字段到附件

使用装有本候选的 `xl`，在仓库根目录按顺序运行。示例只处理内存中的数据，无需邮箱、网络或文件。返回的文本和字节由 xlang 管理。

```powershell
xl run lib/bindings/xmail/examples/compose_header.xl
xl run lib/bindings/xmail/examples/encode_attachment.xl
xl run lib/bindings/xmail/examples/convert_body.xl
```

1. [展开字段](examples/compose_header.xl)先验证名称和值，再把折行还原成一行。输出 `Weekly report`。生成的新字段包含末尾的 CRLF。
2. [编码附件](examples/encode_attachment.xl)用 MIME Base64 保存四个任意字节。输出 `attachment bytes 4 encoded bytes 10`。末尾的两个换行字节计入编码长度。
3. [转换正文](examples/convert_body.xl)分两步处理 `caf=E9`。先按 Quoted-Printable 解码得到字节，再按原字符集 ISO-8859-1 转成 UTF-8。输出 `café`。

## 接口约定

| 调用 | 结果和限制 |
| --- | --- |
| `boundaryValid`、`charsetSupported`、`headerNameValid`、`headerValueValid` | 直接检查字符串视图，返回布尔值。 |
| `crlf(text)`、`headerUnfold(value)`、`header(name, value, lineSize)` | 规范换行、展开折行、写出完整字段。行宽单位是字节，字段行宽传零时使用 78。 |
| `charsetToUtf8(charset, source)` | 按指定字符集转换字节，返回 UTF-8 字符串。 |
| `base64(data, lineSize)`、`base64Decode(text)` | 行宽传零时使用 76，显式行宽须为 4 到 76 之间的 4 的倍数。解码结果为字节。 |
| `qp(data, lineSize, flags)`、`qpDecode(text, flags)` | 行宽传零时使用 76。`XMAIL_QP_BINARY` 保留二进制数据，`XMAIL_QP_TEXT` 在编码时统一换行，`XMAIL_QP_RELAXED_SOFT_BREAK` 允许解码时使用仅含 LF 的软换行。 |

8 个返回新数据的函数通过内联适配将 XRT 返回的指针和长度交给编译器的所有权处理。保留显式长度，失败时由同一运行时清理。解码错误可能来自 `xrt.codec`，邮件字段和字符集错误来自 `xrt.mail`。可查看[异常和分配失败用例](test/content_failures.xl)与[正常用例](test/content_contract.xl)。

## 开发验收

将 `$xl` 指向隔离目录中的编译器，`$xrt` 指向上游 Git 仓库，`$sdk` 指向配套的头文件目录，`$out` 使用新的验收目录。原生包要求编译器旁的 `extlibs/xmail` 尚不存在。不要覆盖旧组合包。

```powershell
python tools/check_xmail_content.py --xl $xl --source --out "$out/source"
python tools/stage_xmail_native.py --xrt $xrt --sdk $sdk --host-include "$(Split-Path $xl)/include" --package-root "$(Split-Path $xl)/extlibs" --out "$out/build"
python tools/check_xmail_content.py --xl $xl --out "$out/native"
python tools/check_xmail_bench.py --xl $xl --linkage static --warm 1000 --out "$out/bench-static"
python tools/check_xmail_bench.py --xl $xl --linkage dynamic --warm 1000 --out "$out/bench-dynamic"
```
