/* 安装到 SDK 的 examples/http_apps 后直接运行相邻的 .c 文件。 */
#ifndef XL_HTTP_EXAMPLE_H
#define XL_HTTP_EXAMPLE_H

#define XRT_MODULE_ALL
#include "xrt.h"
#define XHTTP_MODULE_ALL
#define XHTTP_IMPLEMENTATION
#include "../../extlibs/xhttp/vendor/xhttp.h"

#ifdef XL_HTTP_LOOPBACK
#define XHTTP_POLICY_MODULE_ALL
#define XHTTP_POLICY_IMPLEMENTATION
#include "../../extlibs/xhttp-policy/vendor/xhttp-policy.h"
#define XHTTP_CLIENT_MODULE_ALL
#define XHTTP_CLIENT_IMPLEMENTATION
#include "../../extlibs/xhttp-client/vendor/xhttp-client.h"
#define XHTTP_SERVER_MODULE_ALL
#define XHTTP_SERVER_IMPLEMENTATION
#include "../../extlibs/xhttp-server/vendor/xhttp-server.h"

/* 主线程保留创建者引用，等最后的连接与工作线程退出。只有 READY 会消费该引用。 */
static bool close_engine(xnetengine* engine)
{
	for (int attempt = 0; attempt < 5000; ++attempt) {
		xnetretireresult result = xrtNetEngineTryDestroy(engine);
		if (result != XNET_RETIRE_BUSY) return result == XNET_RETIRE_READY;
		xrtSleep(1);
	}
	return false;
}
#endif
#endif
