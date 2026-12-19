#ifndef XL6_DEBUG_WRITE_H
#define XL6_DEBUG_WRITE_H
#include <errno.h>
#include <float.h>
#include "xl6_slot.h"

/* Edits address a compiler-provided frame and symbol ID. Reject an
 * uninitialized slot, a borrowed string parameter or an unknown ABI. */
static int xld_edit_slot(const xld_var* v,char* literal)
{
    unsigned long long bits=0;
    char* end=NULL;
    if (v->read_only || !v->bound || !v->address || !v->size || !v->kind || v->kind>5) return 0;
    if (v->kind==5) {
        if (v->size!=sizeof(xlir_string) || v->scope!=0) return 0;
        size_t n=strlen(literal);
        if (n%2) return 0;
        for (size_t i=0;i<n;i+=2) {
            char digit[3]={literal[i],literal[i+1],0};
            long value=strtol(digit,&end,16);
            if (*end || value<=0 || value>255) return 0;
            literal[i/2]=(char)value;
        }
        xerror* prior=xrtTakeError();
        xlir_string text={xrtStrDupN(literal,n/2),n/2},old;
        if (text.Data) {
            memcpy(&old,v->address,sizeof(old));
            XL6_SlotWrite write={v->address,&text,sizeof(text)};
            (xl6SlotRuntimeV1Get()->Apply)(&write,1);
            xrtFree((void*)old.Data);
        }
        xrtClearError();
        if (prior) xrtSetErrorTake(prior);
        return text.Data!=NULL;
    }
    if (!*literal || v->size>sizeof(bits)) return 0;
    errno=0;
    if (v->kind==1) {
        if (!strcmp(literal,"true")) bits=1;
        else if (strcmp(literal,"false")) return 0;
    } else if (v->kind==2 || v->kind==3) {
        if (v->kind==2) {
            long long n=strtoll(literal,&end,10);
            if ((v->size==1 && n!=(signed char)n) || (v->size==2 && n!=(short)n) ||
                (v->size==4 && n!=(int)n)) return 0;
            bits=(unsigned long long)n;
        } else {
            if (*literal=='-') return 0;
            bits=strtoull(literal,&end,10);
            if (v->size<8 && bits>=(1ULL<<(8*v->size))) return 0;
        }
        if (*end || errno==ERANGE) return 0;
    } else {
        double n=strtod(literal,&end);
        if (*end || errno==ERANGE || !(n<=DBL_MAX && n>=-DBL_MAX)) return 0;
        if (v->size==sizeof(float)) {
            if (n>FLT_MAX || n< -FLT_MAX) return 0;
            float f=(float)n; memcpy(&bits,&f,sizeof(f));
        } else if (v->size==sizeof(double)) memcpy(&bits,&n,sizeof(n));
        else return 0;
    }
    XL6_SlotWrite write={v->address,&bits,v->size};
    (xl6SlotRuntimeV1Get()->Apply)(&write,1);
    return 1;
}
static int xld_edit(xld_frame* top,char* command)
{
    char* end;
    unsigned long frame=strtoul(command,&end,10);
    if (*end!=' ' || frame>=256) return 0;
    unsigned long symbol=strtoul(end+1,&end,10);
    if (*end!=' ' || !symbol) return 0;
    while (frame-- && top) top=top->parent;
    if (!top) return 0;
    for (size_t i=0;i<top->count;++i) {
        xld_var* v=top->vars+i;
        if (v->symbol==symbol) return xld_edit_slot(v,end+1);
    }
    return 0;
}
#endif
