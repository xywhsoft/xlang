/* Compiled once in the Android XGE activity adapter, separate from the
 * portable module. Sokol owns the Activity and graphics callbacks. */
#include <android/asset_manager.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern int xl_android_finalize(int ok);
extern void xl_android_shutdown(void) __attribute__((weak));
#ifdef XL_ANDROID_ARGV
extern int xl_android_main(int, char**);
#else
extern int xl_android_main(void);
#endif

static int entered, success;

static int xlAssetDir(int parent, const char* leaf)
{
    if (mkdirat(parent,leaf,0700) && errno!=EEXIST) return -1;
    return openat(parent,leaf,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
}

/* Only indexed assets are extracted. Never traverse symlinks, allow "..",
 * write a partial file in place, or touch the application's writable tree. */
static int xlAssetCopy(AAssetManager* manager, int root, char* path)
{
    AAsset* asset=AAssetManager_open(manager,path,AASSET_MODE_STREAMING);
    if (!asset) return 0;
    int parent=dup(root), fd=-1, ok=0;
    char* rest=path;
    char* leaf;
    while ((leaf=strsep(&rest,"/"))) {
        if (parent<0 || !*leaf || !strcmp(leaf,".") || !strcmp(leaf,"..") ||
            strchr(leaf,'\\') || !strcmp(leaf,".xl-part")) goto done;
        if (!rest) break;
        int next=xlAssetDir(parent,leaf);
        close(parent);
        parent=next;
    }
    if (!leaf) goto done;
    unlinkat(parent,".xl-part",0);
    fd=openat(parent,".xl-part",O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0) goto done;
    char buffer[16384];
    int n;
    while ((n=AAsset_read(asset,buffer,sizeof(buffer)))>0) {
        for (int pos=0;pos<n;) {
            ssize_t wrote=write(fd,buffer+pos,(size_t)(n-pos));
            if (wrote<0 && errno==EINTR) continue;
            if (wrote<=0) goto done;
            pos+=(int)wrote;
        }
    }
    ok=close(fd)==0 && n==0 && renameat(parent,".xl-part",parent,leaf)==0;
    fd=-1;
done:
    if (fd>=0) close(fd);
    if (parent>=0) close(parent);
    AAsset_close(asset);
    return ok;
}

static int xlAssetSetup(ANativeActivity* a)
{
    const char* dir=a->internalDataPath;
    if (!dir || *dir!='/' || !a->assetManager) return 0;
    int data=xlAssetDir(AT_FDCWD,dir);
    if (data<0) return 0;
    int root=xlAssetDir(data,"xl-resources");
    close(data);
    if (root<0) return 0;
    char path[4096];
    int length=snprintf(path,sizeof(path),"%s/xl-resources",dir);
    int ok=length>0 && length<(int)sizeof(path) &&
        !setenv("XLANG_RESOURCE_DIR",path,1) && !setenv("XLANG_DATA_DIR",dir,1);
    AAsset* index=AAssetManager_open(a->assetManager,"xl-assets-v1.txt",AASSET_MODE_STREAMING);
    if (index) {
        size_t pos=0;
        char block[4096];
        int n=0;
        while (ok && (n=AAsset_read(index,block,sizeof(block)))>0) {
            for (int i=0;i<n && ok;i++) {
                if (block[i]=='\n') {
                    path[pos]=0;
                    ok=xlAssetCopy(a->assetManager,root,path);
                    pos=0;
                } else if (!block[i] || pos>=sizeof(path)-1) ok=0;
                else path[pos++]=block[i];
            }
        }
        ok=ok && n==0 && !pos;
        AAsset_close(index);
    }
    close(root);
    return ok;
}

int xgeAndroidStartV1(ANativeActivity* a)
{
    if (!xlAssetSetup(a)) return 1;
    entered=1;
#ifdef XL_ANDROID_ARGV
    char name[]="xlang";
    char* argv[]={name,NULL};
    int result=xl_android_main(1,argv);
#else
    int result=xl_android_main();
#endif
    success=result==0;
    return result;
}

void xgeAndroidStopV1(void)
{
    if (success && xl_android_shutdown) xl_android_shutdown();
}

void xgeAndroidFinalizeV1(void)
{
    if (entered && xl_android_finalize(success))
        __android_log_write(ANDROID_LOG_ERROR,"xlang","Activity entry or shutdown failed");
    entered=success=0;
}
