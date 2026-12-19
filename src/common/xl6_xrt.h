#ifndef XL6_XRT_H
#define XL6_XRT_H

/* xlang 宿主使用完整 XRT/xruntime；生成程序仍按语言能力选择产品和模块。 */
#define XRT_MODULE_ALL
#define XRUNTIME_MODULE_ALL
#include "include/xrt_decl.h"
#include "include/xruntime_decl.h"
#include "include/xl_clock.h"

/* The XCRON provider shares the host's absolute timer and event waiter.
 * Core declares these two entry points in the implementation section. */
XRT_API xtime __xrtNowWithSubMs(uint32* pSubNs);
XRT_API xwaitresult __xrtEventWaiterWaitUntil(xeventwaiter* pWaiter, double iDeadline);

/* Absolute-deadline operations used by the matched XMail transport. */
XRT_API xnetstream* __xrtNetConnect(
	xnetengine* pEngine,
	xnetresolver* pResolver,
	cstr sHost,
	uint16 iPort,
	const xnetdialconfig* pConfig,
	const xnetstreamevents* pStreamEvents,
	ptr pStreamData,
	double iDeadline,
	xcancel* pCancel
);
XRT_API xnetbytes* __xrtNetStreamRecv(
	xnetstream* pStream,
	size_t iMaxBytes,
	double iDeadline,
	xcancel* pCancel
);
XRT_API bool __xrtNetStreamWait(
	xnetstream* pStream,
	xnetstreamwait Wait,
	double iDeadline,
	xcancel* pCancel
);

#endif
