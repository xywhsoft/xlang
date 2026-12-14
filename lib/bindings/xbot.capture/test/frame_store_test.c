#include "../native/frame_store.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
typedef struct { xbc_store *s; volatile LONG done; volatile LONG error; } work;
static DWORD WINAPI writer(void *arg) {
    work *w=(work*)arg; unsigned char pixels[32*32*4]; unsigned i; int r;
    for (i=1;i<=5000;++i) {
        memset(pixels,(int)(i%251+1),sizeof(pixels));
        r=xbc_publish(w->s,32,32,128,pixels,sizeof(pixels));
        if (r==XBC_CLOSED) break;
        if (r!=XBC_OK) { InterlockedExchange(&w->error,1); break; }
    }
    InterlockedExchange(&w->done,1); return 0;
}
int main(void) {
    xbc_store s; unsigned char src[24], dst[4096]; unsigned w=77,h=88; uint64_t seen=0; HANDLE t; work job; unsigned i;
    xbc_init(&s); memset(src,0,sizeof(src)); memset(dst,0xcc,sizeof(dst));
    REQUIRE(xbc_snapshot(&s,dst,sizeof(dst),&seen,&w,&h)==XBC_NO_FRAME && w==77 && h==88 && seen==0);
    REQUIRE(xbc_publish(&s,0,1,4,src,sizeof(src))==XBC_INVALID);
    REQUIRE(xbc_publish(&s,4097,1,16388,src,sizeof(src))==XBC_INVALID);
    REQUIRE(xbc_publish(&s,2,2,7,src,sizeof(src))==XBC_INVALID);
    REQUIRE(xbc_publish(&s,2,2,SIZE_MAX,src,sizeof(src))==XBC_INVALID);
    REQUIRE(xbc_publish(&s,2,2,12,src,19)==XBC_INVALID);
    memset(src,42,8); memset(src+12,93,8);
    REQUIRE(xbc_publish(&s,2,2,12,src,20)==XBC_OK);
    REQUIRE(xbc_snapshot(&s,dst,15,&seen,&w,&h)==XBC_SMALL && seen==0 && w==77 && h==88 && dst[0]==0xcc);
    REQUIRE(xbc_snapshot(&s,dst,sizeof(dst),&seen,&w,&h)==XBC_OK && seen==1 && w==2 && h==2);
    for (i=0;i<16;++i) REQUIRE(dst[i]==(i<8?42:93));
    REQUIRE(xbc_snapshot(&s,dst,sizeof(dst),&seen,&w,&h)==XBC_NO_FRAME);
    job.s=&s; job.done=0; job.error=0; t=CreateThread(NULL,0,writer,&job,0,NULL); REQUIRE(t);
    while (!InterlockedCompareExchange(&job.done,0,0)) {
        int r=xbc_snapshot(&s,dst,sizeof(dst),&seen,&w,&h);
        REQUIRE(r==XBC_NO_FRAME || r==XBC_OK);
        if (r==XBC_OK && w==32 && h==32) for (i=1;i<sizeof(dst);++i) REQUIRE(dst[i]==dst[0]);
    }
    REQUIRE(WaitForSingleObject(t,5000)==WAIT_OBJECT_0); CloseHandle(t); REQUIRE(!job.error);
    s.generation=UINT64_MAX; /* fault injection with no concurrent access */
    REQUIRE(xbc_publish(&s,2,2,12,src,20)==XBC_EXHAUSTED);
    s.generation=1;
    job.done=0; job.error=0; t=CreateThread(NULL,0,writer,&job,0,NULL); REQUIRE(t);
    xbc_close(&s); xbc_close(&s);
    REQUIRE(WaitForSingleObject(t,5000)==WAIT_OBJECT_0); CloseHandle(t); REQUIRE(!job.error);
    REQUIRE(xbc_publish(&s,2,2,12,src,20)==XBC_CLOSED);
    REQUIRE(xbc_snapshot(&s,dst,sizeof(dst),&seen,&w,&h)==XBC_CLOSED);
    puts("frame store PASS"); return 0;
}
