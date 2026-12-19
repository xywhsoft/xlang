#ifndef XL6_TARGET_ABI_H
#define XL6_TARGET_ABI_H
#include "src/backend/xl6_target.h"
#include "src/preprocess/xl6_preprocess.h"

/* Semantic checks and nullable integer layouts must agree with target Clang,
 * even if the compiler process itself uses LLP64. */
static inline int xl6AbiTarget(void)
{
    const XL6_PpOptions *pp=xl6PpCurrent();
    return pp && pp->preview?pp->preview:XL6_HOST_TARGET;
}
static inline int xl6TargetClang(void)
{
    const XL6_PpOptions *pp=xl6PpCurrent();
    return (pp && pp->clang) || xl6AbiTarget()!=XL6_HOST_TARGET;
}

static inline int xl6TargetApiLevel(void)
{
    const XL6_PpOptions *pp=xl6PpCurrent();
    return pp && pp->apiLevel ? pp->apiLevel : 24;
}

static inline int xl6AbiLongBytes(void) { return xl6AbiTarget()==XL6_TARGET_WIN?4:8; }
static inline int xl6AbiWcharBytes(void) { return xl6AbiTarget()==XL6_TARGET_WIN?2:4; }
static inline int xl6AbiWcharSigned(void) { return xl6AbiTarget()==XL6_TARGET_LINUX; }
static inline int xl6AbiCharSigned(void) { return xl6AbiTarget()!=XL6_TARGET_ANDROID; }
#endif
