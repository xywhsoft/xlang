#ifndef XL6_FOREIGN_RESOURCE_H
#define XL6_FOREIGN_RESOURCE_H
#include "xl6_text_value.h"
#include "xl6_ownership_catalog.h"
#include <xl_foreign_graph.h>
#include <xl_foreign_net.h>

/* Explicit leaf-payload contract: raw owns no hidden language/async graph
 * edges. The callable is an owned, traced dependency, never a raw callback.
 * On success ownership of raw transfers; on failure the caller still owns it.
 * Releaser must carry a verified language point-action contract or an exact
 * native XRT signature (one by-value pointer, no returns or variadics).
 * It executes once, before
 * graph clearing, while its captures and code are alive. NULL raw is refused.
 * Opaque tokens clone by sharing the one finalization owner. They are private
 * resource handles, not mutable data objects or independently cloned raw data. */
XL6_TEXT_API xvalue* xl6ForeignResourceCreateV1(void* raw,const xvalue* releaser);
XL6_TEXT_API void* xl6ForeignResourcePointerV1(const xvalue* token);
XL6_CODE_LEASE_API const XL6_OwnershipDomainV1* xl6OwnershipDomainForeignResourceV1Get(void);
#include "xl6_native_class_abi.h"
/* Call on a managed NetEngine worker after invoking language code. This
 * only schedules a resident host task. No publisher code or data is kept.
 * Worker exit independently handles work left when posting is unavailable. */
struct xnetworker;
XL6_TEXT_API void xl6ForeignNetDeferViewsV1(struct xnetworker*);
XL6_TEXT_API xvalue* xl6ForeignNetEngineOwnerV1(XL6_NativeClassFieldContextV1,const xvalue*);
XL6_TEXT_API xvalue* xl6ForeignTlsClientOwnerV1(XL6_NativeClassFieldContextV1,const xvalue*);
XL6_TEXT_API xvalue* xl6ForeignTcpOwnerV1(XL6_NativeClassFieldContextV1,const xvalue*);

/* Synchronous access only. The owner and execution resource are pinned for
 * the visit. The callback runs on the stream worker and must not enter
 * xlang, block, retain the stream, or transfer its ownership. */
struct xtlsstream;
typedef bool (*XL6_ForeignTlsStreamVisitV1)(struct xtlsstream*,void*);
XL6_TEXT_API bool xl6ForeignTlsStreamVisitV1(xvalue* owner,XL6_ForeignTlsStreamVisitV1 visit,void* data);

#endif
