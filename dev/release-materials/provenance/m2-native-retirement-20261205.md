# M2 双平台复验回执（2026-12-05）

- Windows x64：当前发布宿主复制到隔离目录；Linux x64：使用当前发布 ELF
  和 SO，在 WSL 原生文件系统运行。两端均使用同一批 Windows 发布目录
  包源码，不声称这些包已同步安装到 Linux。
- 每端 26 个受影响包，32 条原包用例、5 条既有最小顶层用例、9 条对照。
  37 条顶层用例 JIT 0、构建 0、独立运行 1；9 条对照全为 0。
  初跑两个缺依赖的结果被第二批结果替代：BZip2 复制 `_bzip2`，
  ZIP 复制 `_libzip` 和其 `_zlib` 依赖，不修改包描述。
- 所有分批报告均保留用例命令、状态、stdout、stderr 和输入 SHA-256，
  执行前后指纹一致。新增无包 C 轨迹有单独结果；不是整包发布验收。
- 未改主线、IDE、扩展包或公开 ABI。M2 及总体验收计数不变。

原始材料在 `F:/xlang-validation/m2-native-retirement-20261205`：

| 相对路径 | SHA-256 |
| --- | --- |
| `windows.json` | `a44e12d55388d94029c34b40de7d9608f34558fcced317413c616b1d3f7f6cb0` |
| `linux.json` | `49422117e261351c8a4490ec07dc1f24a82ab619fbb308985f37395c28b18187` |
| `windows-closure.json` | `7bf2d8ef54235a315b0e5ed3f87942cdde9efb5aadbc0aa5f5dd5bb0df1ea68a` |
| `linux-closure.json` | `7681a6c6d81b43758fa7ed24967791d62cf85c3063f2956df4513df5076978dd` |
| `trace-windows.json` | `ecb2165fb29abfd0c1ee0d7dd21cab574e9ec19b9ef0259e245fb09a2ce0b4a9` |
| `trace-linux-status.txt` | `4043cf62737fc6e18148f3ddcf952c8bad437946816afb99c2540d2af41777cc` |
| `windows/release/win_x64/tmp/xl6_build_7600_1410998412_0/module.c` | `fa7d531506a17218bd94fce51b6dbabaa5120d62f510f87ada188a986d2348fa` |

Linux 轨迹的原始标准输出及标准错误另在 `*-trace-linux-*.out` 和
`*-trace-linux-*.err`。报告来源与复现命令见
[M2 阻断说明](../../extlib_blockers/global_native_class_aot_fini.md)。

复验：将 `python -B dev/extlibs/qualification/check_native_retirement.py --packages`
列出的包放入隔离根目录的 `release/<平台>/extlibs`。从同一发布基线复制
宿主三件套、`include`、`static` 和仓库 `dev/extlib_blockers` 中的
既有 XLang 探针。在目标平台运行（Python 3.11 以上）：

```text
python -B dev/extlibs/qualification/check_native_retirement.py --root <隔离根目录> --output <绝对报告路径>
```

报告路径应是新的位置。脚本退出 1 表示有待恢复的正例，退出 2 表示
对照或输入完整性检查失败；均不得视作验收通过。
