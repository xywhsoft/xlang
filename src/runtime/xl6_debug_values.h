#ifndef XL6_DEBUG_VALUES_H
#define XL6_DEBUG_VALUES_H
/* Snapshot expansion never invokes user code. Only built-in scalar layouts
 * are dereferenced. An unsupported handle is deliberately opaque. */
#ifdef XLD_OBJECTS
#ifdef XLD_ARRAYS
#include "xl6_sequence.h"
#endif
static void xld_child(const xvalue* value,const xvalue** path,unsigned depth,unsigned* remaining);

static void xld_item(size_t i)
{
    char name[32];
    snprintf(name,sizeof(name),"[%u]",(unsigned)i);
    xld_put("{\"name\":"); xld_quote(name);
}
static void xld_scalar(int kind,const char* type,const void* ptr,size_t size)
{
    xld_var v={0};
    v.bound=1; v.kind=kind; v.address=(void*)ptr; v.size=size;
    xld_put(",\"kind\":"); xld_number(kind); xld_put(",\"type\":"); xld_quote(type);
    xld_put(",\"value\":"); xld_display(&v);
}
#ifdef XLD_ARRAYS
static int xld_native_array(const xvalue* value,unsigned* remaining)
{
    XL6_Sequence* pin=NULL;
    XL6_SequenceLayoutV1 layout;
    const xvalueconverter* converter=NULL;
    if (xl6SequenceBeginErasedReadRoleV1(value,XL6_SEQUENCE_ARRAY_V1,&pin,&layout,&converter)!=1) return 0;
    xtypedarray* storage=xl6SequenceStorageV1(pin);
    size_t count=xrtTypedArrayCount(storage);
    int kind=0;
    const char* type="?";
    if (layout.transfer==1) {
        if (layout.type==xrtTypeInt64() && layout.size==8) {kind=2;type="int";}
        if (layout.type==xrtTypeBool() && layout.size==sizeof(bool)) {kind=1;type="bool";}
        if (layout.type==xrtTypeFloat64() && layout.size==8) {kind=4;type="float";}
    }
    xld_put(",\"indexed\":"); xld_number(count);
    xld_put(",\"children\":[");
    size_t i=0;
    for (;i<count && i<1024 && *remaining && kind;++i) {
        const void* item=xrtTypedArrayConstGet(storage,i);
        if (!item) break;
        if (i) xld_put(",");
        --*remaining;
        xld_item(i);
        xld_scalar(kind,type,item,layout.size);
        xld_put("}");
    }
    xl6SequenceEndV1(pin);
    xld_put("]");
    if (i<count) xld_put(",\"truncated\":true");
    return 1;
}
#endif
static void xld_children(const xvalue* value,const xvalue** path,unsigned depth,unsigned* remaining)
{
    if (!value) return;
    for (unsigned i=0;i<depth;++i)
        if (path[i]==value) { xld_put(",\"cycle\":true");return; }
    if (depth>=5 || !*remaining) { xld_put(",\"truncated\":true");return; }
    path[depth]=value;
    int type=xrtValueType(value);
#ifdef XLD_ARRAYS
    if (type==XVALUE_HANDLE && xld_native_array(value,remaining)) return;
#endif
    if (type!=XVALUE_ARRAY && type!=XVALUE_OBJECT) return;
    size_t count=xrtValueCount(value),i=0;
    if (type==XVALUE_ARRAY) { xld_put(",\"indexed\":"); xld_number(count); }
    xld_put(",\"children\":[");
    int comma=0;
    for (;i<count && i<1024 && *remaining;++i) {
        xstrview k={0};
        const xvalue* item=type==XVALUE_ARRAY?xrtValueArrayGet(value,i):xrtValueObjectAt(value,i,&k);
        if (!item || k.Size>1024 || (k.Size && k.Data[0]=='$')) continue;
        if (comma++) xld_put(",");
        --*remaining;
        if (type==XVALUE_ARRAY) xld_item(i);
        else { xld_put("{\"name\":");xld_string(k.Data,k.Size); }
        xld_child(item,path,depth+1,remaining);
        xld_put("}");
    }
    xld_put("]");
    if (i<count) xld_put(",\"truncated\":true");
}
static void xld_child(const xvalue* value,const xvalue** path,unsigned depth,unsigned* remaining)
{
    int type=xrtValueType(value);
    bool flag; int64 n; uint64 u; double d; xstrview str;
    if (type==XVALUE_BOOL && xrtValueGetBool(value,&flag)) xld_scalar(1,"bool",&flag,sizeof(flag));
    else if (type==XVALUE_INT && xrtValueGetInt(value,&n)) xld_scalar(2,"int",&n,sizeof(n));
    else if (type==XVALUE_UINT && xrtValueGetUInt(value,&u)) xld_scalar(3,"uint",&u,sizeof(u));
    else if (type==XVALUE_FLOAT && xrtValueGetFloat(value,&d)) xld_scalar(4,"float",&d,sizeof(d));
    else if (type==XVALUE_STRING && xrtValueGetString(value,&str)) xld_scalar(5,"string",&str,sizeof(str));
    else {
        xld_put(",\"kind\":6,\"value\":"); xld_quote(type==XVALUE_NULL?"null":"<object>");
        xld_put(",\"type\":"); xld_quote(xrtValueTypeName(type));
        xld_children(value,path,depth,remaining);
    }
}
#endif
#endif
