# Kubernetes 2.0.0

纯 xlang 客户端，直接调用 [Kubernetes API](https://kubernetes.io/docs/reference/using-api/api-concepts/)。支持命名空间内的对象读写、标签和字段筛选、分页、带版本替换、JSON Merge Patch 和带 UID 条件的删除。保留 1.x 的资源编号、状态、API 分组和毫核工具。

## 只读示例

已有授权的本机 Kubernetes HTTPS API 监听在 6443，证书需覆盖 127.0.0.1。在仓库根目录运行下面的示例，按实际情况替换端口、令牌文件、DER 格式 CA 证书、命名空间和标签选择器。示例只列出匹配的 ConfigMap 名称。令牌文件需仅限当前用户读取。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/kubernetes/examples/names.xl -- 6443 D:/private/token.txt D:/private/ca.der demo "app=meter"
```

`kubernetes.Client(host, port, ns="default", tls=null, bearer="", timeoutMs=30000)` 只在回环 IP 且不携带令牌时允许明文。请提供具有信任根和验证策略的 `TlsClientContext`。客户端按 host 校验证书，使用 Bearer 认证，不自动读取 kubeconfig。每次请求独立建连，顺序使用同一客户端，最后用 `close()` 释放资源。请按 [RBAC](https://kubernetes.io/docs/reference/access-authn-authz/rbac/) 授予必要的资源和操作权限。

## 修改和并发

下面的函数接收已经连接的客户端，在保留其他字段的同时修改一项配置。调用者需要 get 和 update 权限。

```xl
import kubernetes

func updateMessage(kubernetes.Client client, string name, string message) as var
    var item = client.get("ConfigMap", name)
    if item == null then throw ValueError "ConfigMap not found" end
    var data = item["data"]
    if data == null then data = {} end
    data["message"] = message
    item["data"] = data
    return client.replaceResource(item)
end
```

- `get(kind, name)` 返回对象字典。仅在 404 正文为对应名称的 NotFound 状态时返回 null。权限拒绝、其他 404 和异常正文会抛出错误。
- `listPage(kind, labels="", limit=100, nextToken="", fields="")` 返回带 `items`、`nextToken` 和 `resourceVersion` 的 `Page`。页大小为 1 至 10000。沿用相同查询条件和服务端的续页令牌，直到返回空令牌。令牌过期返回 HTTP 410，需要重新列举时应丢弃旧快照。
- `createResource(manifest)` 使用字典中的 apiVersion、kind 和 metadata.name。无需重复指定命名空间。若提供 metadata.namespace，必须与客户端一致。`replaceResource(manifest)` 用 PUT 提交完整对象，必须携带已读到的 metadata.resourceVersion。HTTP 409 表示存在冲突，调用者应重新读取并判断是否合并更改。
- `mergePatch(kind, name, patch)` 使用 JSON Merge Patch。传 null 可移除相应属性，数组会整体替换。需要版本约束时在 patch 的 metadata 中保留 resourceVersion。
- `deleteResource(kind, name, uid)` 将来自读取结果的 metadata.uid 作为删除前置条件，避免误删同名重建对象。成功表示已受理，实际移除可能仍需等待终结器。
- 支持 v1 的 ConfigMap、Pod、Service、PersistentVolumeClaim，apps/v1 的 Deployment、StatefulSet、DaemonSet、ReplicaSet，batch/v1 的 Job、CronJob 以及 networking.k8s.io/v1 的 Ingress。名称使用小写 DNS 格式。请求体上限 1 MiB，URL 上限 8 KiB，响应体上限 16 MiB。
- 输入不合法抛 `ValueError`，关闭后调用抛 `RuntimeError`，HTTP 失败或返回格式不符抛 `IOError`。错误信息包含 HTTP 状态码，不回显服务端正文。不会自动跟随重定向或重试写入。应答丢失时请先读取对象状态。
- `parseCpuMilli` 支持整核数、最多三位小数的核数和整数毫核数，例如 0.25 和 250m 都返回 250。暂不处理指数或其他单位。

## 真实服务验证

```powershell
python -B tools/check_kubernetes_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证需要 Windows x64、Python 3.12+、7-Zip、OpenSSL 和 QEMU。默认从 `D:/linux` 读取 `qemu/qemu-system-x86_64.exe`、`qemu/share` 和 CorePure64-16.2.iso，通过 `--vm`、`--seven`、`--openssl` 可替换路径。首次下载上游 [envtest](https://book.kubebuilder.io/reference/envtest) v1.36.2 Linux x64 包并核对 SHA-512，已有缓存时可省略 `--fetch`。

测试在无宿主磁盘、限制外联的 Linux 内存环境中启动 kube-apiserver 与 etcd。使用独立证书和临时身份。客户端仅获授权操作 xl-test 命名空间内的 ConfigMap 和 Deployment。JIT 与 AOT 分别验证分页、资源版本冲突、UID 不匹配、删除、权限拒绝和 Deployment 副本数变更，Python 独立核对保存内容。

覆盖 Windows x64 客户端、真实 API 校验和持久化到临时 etcd 的过程。该环境没有调度器和 kubelet，副本数验证只确认期望状态。其他客户端平台、更多资源类型的端到端验证、watch 流、自动续期和实际部署调度仍需后续工作。
