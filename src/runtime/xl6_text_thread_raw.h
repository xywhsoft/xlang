#ifndef XL6_TEXT_THREAD_RAW_H
#define XL6_TEXT_THREAD_RAW_H

#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_THREAD)
/* Keep managed creator identity alive rather than trusting recyclable OS IDs.
 * External host threads must remain alive while their mutable resource is used.
 * This is an identity check, not a mutex or permission for reentrant mutation. */
typedef struct XL6_TextThreadOwner {
    xthread* managed;
    uint64_t external;
} XL6_TextThreadOwner;
static inline bool xl6TextThreadCheck(const XL6_TextThreadOwner* owner)
{
    xthread* current=xrtThreadCurrent();
    if (owner->managed ? current==owner->managed : !current && owner->external==xrtThreadCurrentId()) return true;
    xrtSetErrorKind(XERR_STATE);return false;
}
#endif
#endif
