#ifndef XL6_NET_ADDRESS_RAW_H
#define XL6_NET_ADDRESS_RAW_H
#include <string.h>

static inline bool xl6NetAddressValidFamily(const xnetaddr* address)
{
    if (address && (address->Family == XNET_FAMILY_IPV4 || address->Family == XNET_FAMILY_IPV6)) return true;
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

static inline bool xl6NetAddressPortValue(int64_t value,uint16* output)
{
    if(value<0 || value>UINT16_MAX){xrtSetErrorKind(XERR_RANGE);return false;}
    *output=(uint16)value;return true;
}
static inline bool xl6NetAddressFamilyValue(int64_t value,xnetfamily* output)
{
    if(value!=XNET_FAMILY_IPV4 && value!=XNET_FAMILY_IPV6){xrtSetErrorKind(XERR_VALUE);return false;}
    *output=(xnetfamily)value;return true;
}
static inline bool xl6NetLocalAddressFamilyValue(int64_t value, xnetfamily* output)
{
    if (value != XNET_FAMILY_UNSPEC && value != XNET_FAMILY_IPV4 && value != XNET_FAMILY_IPV6) {
        xrtSetErrorKind(XERR_VALUE);
        return false;
    }
    *output = (xnetfamily)value;
    return true;
}

static inline bool xl6NetLocalAddressRaw(int64_t family, xnetaddr* address)
{
    xnetfamily selected;
    return xl6NetLocalAddressFamilyValue(family, &selected) && xrtNetLocalAddress(address, selected);
}

/* Longest numeric IPv6 (including mixed IPv4), numeric zone and endpoint fit
 * in 80 bytes. Copy a bounded view to stack; never read Data[Size] or allocate
 * a temporary heap C string. Numeric parsing cannot invoke DNS/interface-name
 * lookup, irrespective of other XRT features present in the executable. */
static inline bool xl6NetAddressNumericText(xstrview input,char output[80])
{
    if(!input.Data || !input.Size || input.Size>=80 || memchr(input.Data,0,input.Size)){
        xrtSetErrorKind(XERR_VALUE);return false;
    }
    const char* zone=memchr(input.Data,'%',input.Size);
    if(zone){
        size_t at=(size_t)(zone-input.Data)+1;
        size_t first=at;
        for(;at<input.Size && input.Data[at]!=']';++at)
            if(input.Data[at]<'0' || input.Data[at]>'9'){xrtSetErrorKind(XERR_VALUE);return false;}
        if(at==first){xrtSetErrorKind(XERR_VALUE);return false;}
        if(at<input.Size){
            ++at;
            if(at<input.Size){
                if(input.Data[at++]!=':' || at==input.Size){xrtSetErrorKind(XERR_VALUE);return false;}
                for(;at<input.Size;++at)
                    if(input.Data[at]<'0' || input.Data[at]>'9'){xrtSetErrorKind(XERR_VALUE);return false;}
            }
        }
    }
    memcpy(output,input.Data,input.Size);output[input.Size]=0;return true;
}
/* Keep validation and its order identical for the resident factory and the
 * compiler's private stack value. XRT owns parsing and error construction. */
static inline bool xl6NetAddressParseRaw(xstrview text, int64_t port, xnetaddr* address)
{
    char input[80];
    uint16 number;
    return xl6NetAddressPortValue(port, &number) && xl6NetAddressNumericText(text, input) &&
        xrtNetAddrParse(address, input, number);
}

static inline bool xl6NetAddressEndpointRaw(xstrview text, int64_t port, xnetaddr* address)
{
    char input[80];
    uint16 number;
    return xl6NetAddressPortValue(port, &number) && xl6NetAddressNumericText(text, input) &&
        xrtNetAddrParseEndpoint(address, input, number);
}

static inline bool xl6NetAddressAnyRaw(int64_t family, int64_t port, xnetaddr* address)
{
    xnetfamily selected;
    uint16 number;
    return xl6NetAddressFamilyValue(family, &selected) && xl6NetAddressPortValue(port, &number) &&
        xrtNetAddrAny(address, selected, number);
}

static inline bool xl6NetAddressLoopbackRaw(int64_t family, int64_t port, xnetaddr* address)
{
    xnetfamily selected;
    uint16 number;
    return xl6NetAddressFamilyValue(family, &selected) && xl6NetAddressPortValue(port, &number) &&
        xrtNetAddrLoopback(address, selected, number);
}

static inline bool xl6NetAddressDefaultRaw(xnetaddr* address)
{
    return xrtNetAddrAny(address, XNET_FAMILY_IPV4, 0);
}

static inline bool xl6NetAddressWithPortRaw(const xnetaddr* source, int64_t port, xnetaddr* output)
{
    uint16 number;
    if (!xl6NetAddressPortValue(port, &number)) return false;
    *output = *source;
    output->Port = number;
    return true;
}

static inline bool xl6NetAddressWithScopeRaw(const xnetaddr* source, int64_t scope, xnetaddr* output)
{
    if (scope < 0 || (uint64_t)scope > UINT32_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (source->Family != XNET_FAMILY_IPV6 && scope) {
        xrtSetErrorKind(XERR_VALUE);
        return false;
    }
    *output = *source;
    output->Scope = (uint32)scope;
    return true;
}

static inline xstrview xl6NetAddressFormatRaw(const xnetaddr* raw,bool endpoint)
{
    if(!raw){xrtSetErrorKind(XERR_ARGUMENT);return (xstrview){NULL,0};}
    char text[80];size_t size=endpoint?xrtNetAddrEndpointText(raw,text,sizeof(text)):xrtNetAddrText(raw,text,sizeof(text));
    if(!size || size>=sizeof(text)){if(!xrtGetError())xrtSetErrorKind(XERR_INTERNAL);return (xstrview){NULL,0};}
    char* data=xrtMalloc(size+1);
    if(!data)return (xstrview){0};
    memcpy(data,text,size+1);
    return (xstrview){data,size};
}
#endif
