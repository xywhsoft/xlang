#ifndef XLD_WIRE_H
#define XLD_WIRE_H

/* Shared, bounded DAP byte stream. Values looked up with get/at are borrowed.
 * put/append consume a new value, even on failure. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#define XLD_MAX_PACKET (32u*1024u*1024u)
typedef struct {
    char* data;
    size_t len,cap;
} XldBuffer;

static int xldAppend(XldBuffer* b,const void* p,size_t n)
{
    if (n>XLD_MAX_PACKET-b->len) return 0;
    size_t needed=b->len+n+1;
    if (b->cap<needed) {
        size_t cap=b->cap?b->cap:4096;
        while (cap<needed) cap*=2;
        char* data=(char*)realloc(b->data,cap);
        if (!data) return 0;
        b->data=data; b->cap=cap;
    }
    if (n) memcpy(b->data+b->len,p,n);
    b->len+=n;
    b->data[b->len]=0;
    return 1;
}
static void xldConsume(XldBuffer* b,size_t n)
{
    memmove(b->data,b->data+n,b->len-n+1);
    b->len-=n;
}
static xstrview xdView(const char* text)
{
    return (xstrview){text,text?strlen(text):0};
}
static xvalue* xdGet(const xvalue* object,const char* key)
{
    return object?xrtValueObjectGet(object,xdView(key)):NULL;
}
static xvalue* xdAt(const xvalue* a,size_t i)
{
    return a && i<xrtValueCount(a)?xrtValueArrayGet(a,i):NULL;
}
static const char* xdString(const xvalue* value)
{
    xstrview v={0};
    return value && xrtValueGetString(value,&v) && v.Data && !memchr(v.Data,0,v.Size)?v.Data:"";
}
static const char* xdText(const xvalue* o,const char* k) { return xdString(xdGet(o,k)); }
static int64_t xdNumber(const xvalue* v)
{
    int64 n=0;
    return v && xrtValueGetInt(v,&n)?n:0;
}
static int64_t xdInt(const xvalue* o,const char* k) { return xdNumber(xdGet(o,k)); }
static int xdBool(const xvalue* o,const char* k,int def)
{
    bool b=false; xvalue* v=xdGet(o,k);
    return v && xrtValueGetBool(v,&b)?b:def;
}
static void xdPut(xvalue* o,const char* k,xvalue* v) { xrtValueObjectSetNew(o,xdView(k),v); }
static void xdStr(xvalue* o,const char* k,const char* v) { xdPut(o,k,xrtValueString(xdView(v))); }
static void xdNum(xvalue* o,const char* k,int64_t v) { xdPut(o,k,xrtValueInt(v)); }
static void xdFlag(xvalue* o,const char* k,int v) { xdPut(o,k,xrtValueBool(v!=0)); }
static xvalue* xdChild(xvalue* o,const char* k,xvalue* v) { xdPut(o,k,v); return xdGet(o,k); }
static xvalue* xdList(xvalue* o,const char* k) { return xdChild(o,k,xrtValueArray()); }
static xvalue* xdAdd(xvalue* a)
{
    xvalue* v=xrtValueObject();
    return xrtValueArrayAppendNew(a,v)?v:NULL;
}
static const char* xdBase(const char* path)
{
    const char* base=path;
    for (const char* p=path; *p; ++p) if (*p=='/' || *p=='\\') base=p+1;
    return base;
}
static void xdSource(xvalue* body,const char* path)
{
    xvalue* src=xdChild(body,"source",xrtValueObject());
    xdStr(src,"name",xdBase(path)); xdStr(src,"path",path);
}

/* Return -1 for malformed messages, 0 for incomplete, 1 when consumed. */
static int xdReadPacket(XldBuffer* b,xvalue** result)
{
    if (!b->len) return 0;
    const char* end=strstr(b->data,"\r\n\r\n");
    if (!end) return b->len>8192?-1:0;
    size_t header=(size_t)(end-b->data)+4,bytes=0;
    if (header>8192) return -1;
    for (const char* p=b->data;p<end;) {
        const char* e=strstr(p,"\r\n");
        if (!e || !memchr(p,':',(size_t)(e-p))) return -1;
        if (e-p>=15 && !memcmp(p,"Content-Length:",15)) {
            if (bytes) return -1;
            p+=15;
            while (p<e && (*p==' '||*p=='\t')) ++p;
            for (;p<e;++p) {
                if (*p<'0'||*p>'9') return -1;
                bytes=bytes*10+(size_t)(*p-'0');
                if (bytes>XLD_MAX_PACKET-header) return -1;
            }
            if (!bytes) return -1;
        }
        p=e+2;
    }
    if (!bytes) return -1;
    if (b->len<header+bytes) return 0;
    *result=xrtJsonParse((xstrview){b->data+header,bytes});
    xldConsume(b,header+bytes);
    return *result?1:-1;
}
static int xdEncode(XldBuffer* b,xvalue* msg)
{
    size_t n=0;
    char header[80];
    char* json=xrtJsonStringify(msg,false,&n);
    if (!json) return 0;
    int m=snprintf(header,sizeof(header),"Content-Length: %zu\r\n\r\n",n);
    int ok=m>0 && xldAppend(b,header,(size_t)m) && xldAppend(b,json,n);
    xrtFree(json);
    return ok;
}
#endif
