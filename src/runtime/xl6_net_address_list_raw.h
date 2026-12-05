#ifndef XL6_NET_ADDRESS_LIST_RAW_H
#define XL6_NET_ADDRESS_LIST_RAW_H

/* A foreign error scope records failure even if the diagnostic could not
 * be allocated. */
static inline const xnetaddr* xl6NetAddressListAtRaw(const void* raw, int64_t index)
{
    const xnetaddr* address = NULL;
    if (index < 0) xrtSetErrorKind(XERR_RANGE);
    else address = xrtNetAddrListGet(raw, (size_t)index);
    if (!address) xl6ErrorScopePropagateFailure((xl6_error_result){false, xrtTakeError()});
    return address;
}

#endif
