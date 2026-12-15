/* Each process measures both libraries and both C controls. */
#include <windows.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error This test needs assertions enabled
#endif
#ifndef XGE_EXTENT_PATHS
#define XGE_EXTENT_PATHS 24
#endif
typedef int64_t (*Batch)(int64_t,int64_t,int64_t);
typedef int (*Retire)(void);

int main(int argc,char** argv)
{
    assert(argc==3);
    HMODULE lib[]={LoadLibraryA(argv[1]),LoadLibraryA(argv[2])};
    Batch call[2];
    Retire retire[2];
    LARGE_INTEGER frequency;
    assert(QueryPerformanceFrequency(&frequency));
    printf("clock %lld\n",(long long)frequency.QuadPart);
    for (unsigned i=0;i<2;++i) {
        assert(lib[i]);
        FARPROC f=GetProcAddress(lib[i],"array_extent_batch");
        assert(f);
        memcpy(&call[i],&f,sizeof(f));
        f=GetProcAddress(lib[i],"xl_script_runtime_retire_checked");
        assert(f);
        memcpy(&retire[i],&f,sizeof(f));
    }
    for (unsigned i=0;i<2;++i) assert(call[i](383,XGE_EXTENT_PATHS,1)>0);
    for (unsigned pass=0;pass<18;++pass) {
        for (unsigned j=0;j<6;++j) {
            unsigned lane=(pass+j)%6;
            int64_t ticks=call[lane%2](383,XGE_EXTENT_PATHS,lane/2);
            assert(ticks>0);
            if (pass>=3) printf("sample 383 %u %d %lld\n",lane,XGE_EXTENT_PATHS,(long long)ticks);
        }
    }
    for (unsigned i=0;i<2;++i) {
        MEMORY_BASIC_INFORMATION image;
        assert(retire[i]() && retire[i]());
        assert(FreeLibrary(lib[i]));
        assert(VirtualQuery(lib[i],&image,sizeof(image)) && image.State==MEM_FREE);
    }
    puts("DLLs unloaded");
    return 0;
}
