#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "platform/path.h"
#include "app_xrt.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static char* copy(const char* text,size_t size)
{
    char* result=malloc(size+1);
    if(result) {memcpy(result,text,size);result[size]=0;}
    return result;
}
static char* copyXrt(char* text)
{
    char* result=text ? copy(text,strlen(text)) : NULL;
    xrtFree(text);
    return result;
}
static int valid(const char* path)
{ return path && *path && xrtUtf8Valid(xrtStrView(path),NULL); }
static char* resolve(const char* base,const char* path,int physical)
{
    if(!valid(path))return NULL;
    char* input=NULL;
    if(*path!='/' && base && *base) {
        if(!valid(base))return NULL;
        if(!physical && *base=='/')return copyXrt(xrtPathJoin(base,path));
        input=xrtFormat("%s/%s",base,path);
        if(!input)return NULL;
        path=input;
    }
    char* result=physical ? xrtPathReal(path) : NULL;
    if(result && !valid(result)){xrtFree(result);result=NULL;}
    if(!result)result=xrtPathAbs(path);
    xrtFree(input);
    return copyXrt(result);
}
char* xidePathResolve(const char* base,const char* path)
{ return resolve(base,path,1); }
char* xidePathResolveLexical(const char* base,const char* path)
{ return resolve(base,path,0); }
char* xidePathNativeUtf8(const char* path)
{ return xidePathResolveLexical(NULL,path); }
xide_path_key* xidePathNativeKey(const char* path)
{ return xidePathResolveLexical(NULL,path); }
xide_path_key* xidePathLexicalKey(const char* path)
{ return xidePathResolveLexical(NULL,path); }
int xidePathNativeKeyCompare(const xide_path_key* left,const xide_path_key* right)
{
    if(!left || !right)return (left!=NULL)-(right!=NULL);
    return strcmp(left,right);
}
int xidePathKeyPrefixEqual(const xide_path_key* key,const xide_path_key* prefix,size_t length)
{ return !memcmp(key,prefix,length); }
int xidePathLexicalEqual(const char* left,const char* right)
{
    char* a=xidePathResolveLexical(NULL,left);
    char* b=xidePathResolveLexical(NULL,right);
    int equal=a && b && !strcmp(a,b);
    free(a);
    free(b);
    return equal;
}
const char* xidePathFilename(const char* path)
{
    if(!path)return "";
    const char* slash=strrchr(path,'/');
    return slash ? slash+1 : path;
}
char* xidePathDirectory(const char* path)
{
    if(!path)return NULL;
    const char* slash=strrchr(path,'/');
    if(!slash)return copy(".",1);
    return copy(path,slash==path ? 1 : (size_t)(slash-path));
}
char* xidePathRelative(const char* base,const char* path)
{
    char* a=xidePathResolve(NULL,base);
    char* b=xidePathResolve(NULL,path);
    char* result=a && b ? xrtPathRelative(xrtStrView(a),xrtStrView(b),XPATH_POSIX) : NULL;
    free(a);
    free(b);
    return copyXrt(result);
}
int xidePathHasExtension(const char* path,const char* extension)
{
    const char* dot=strrchr(xidePathFilename(path),'.');
    return dot && extension && xrtStrCaseEqual(xrtStrView(dot),xrtStrView(extension));
}
int xidePathExists(const char* path)
{ return valid(path) && xrtPathExists(path); }
int xidePathIsDirectory(const char* path)
{
    xfileinfo info;
    return valid(path) && xrtPathStat(path,true,&info) && info.Type==XFILE_TYPE_DIRECTORY;
}
static int sameIdentity(const struct stat* a,const struct stat* b)
{ return a->st_dev==b->st_dev && a->st_ino==b->st_ino; }
int xidePathEqual(const char* left,const char* right)
{
    struct stat a,b;
    return left && right && (!strcmp(left,right) ||
        (stat(left,&a)==0 && stat(right,&b)==0 && sameIdentity(&a,&b)));
}

#ifdef XLS_COMPILER_XRT
static int distinctPairs(const char* const* paths,size_t count,int (*cancelled)(void*),void* user)
{
    for(size_t i=0;i<count;++i) {
        if(!paths[i] || (cancelled && cancelled(user)))return 0;
        for(size_t j=0;j<i;++j)
            if((cancelled && cancelled(user)) || xidePathEqual(paths[i],paths[j]))return 0;
    }
    return !(cancelled && cancelled(user));
}
static int distinctPeers(const char* path,const char* const* peers,size_t count)
{
    for(size_t i=0;i<count;++i)
        if(!peers[i] || xidePathEqual(path,peers[i]))return 0;
    return 1;
}
#ifdef O_PATH
typedef struct path_identity { int fd; struct stat info; } path_identity;
static int missing(void) { return errno==ENOENT || errno==ENOTDIR; }
static int pin(const char* path,path_identity* identity)
{
    identity->fd=open(path,O_PATH|O_CLOEXEC);
    return identity->fd<0 ? missing() : fstat(identity->fd,&identity->info)==0;
}
static int current(const char* path,const path_identity* original)
{
    struct stat info;
    if(stat(path,&info)<0)return original->fd<0 && missing();
    return original->fd>=0 && sameIdentity(&info,&original->info);
}
#endif
int xidePathsDistinct(const char* const* paths,size_t count,int (*cancelled)(void*),void* user)
{
    if(!paths && count)return 0;
#ifdef O_PATH
    if(count<=64) {
        path_identity rows[64];
        size_t captured=0;
        int distinct=0,fallback=0;
        for(size_t i=0;i<count;++i) {
            if(!paths[i] || (cancelled && cancelled(user)))goto done;
            ++captured;
            if(!pin(paths[i],rows+i)){fallback=1;goto done;}
        }
        for(size_t i=0;i<count;++i)for(size_t j=0;j<i;++j) {
            if((cancelled && cancelled(user)) || !strcmp(paths[i],paths[j]) ||
               (rows[i].fd>=0 && rows[j].fd>=0 && sameIdentity(&rows[i].info,&rows[j].info)))goto done;
        }
        for(size_t i=0;i<count;++i) {
            if(cancelled && cancelled(user))goto done;
            if(!current(paths[i],rows+i)){fallback=1;goto done;}
        }
        distinct=!(cancelled && cancelled(user));
done:
        for(size_t i=0;i<captured;++i)if(rows[i].fd>=0)close(rows[i].fd);
        if(!fallback)return distinct;
    }
#endif
    return distinctPairs(paths,count,cancelled,user);
}
int xidePathDistinctFrom(const char* path,const char* const* peers,size_t count)
{
    if(!path || (!peers && count))return 0;
#ifdef O_PATH
    if(count>1) {
        path_identity source;
        int pinned=pin(path,&source),distinct=1;
        for(size_t i=0;pinned && distinct && i<count;++i) {
            struct stat info;
            distinct=peers[i] && strcmp(path,peers[i]) &&
                (source.fd<0 || stat(peers[i],&info)<0 || !sameIdentity(&source.info,&info));
        }
        if(pinned && distinct)pinned=current(path,&source);
        if(source.fd>=0)close(source.fd);
        if(pinned)return distinct;
    }
#endif
    return distinctPeers(path,peers,count);
}
#endif

char* xideCreateId(const char* prefix)
{
    unsigned char random[16];
    if(!prefix || !xrtSecureRandom(random,sizeof(random)))return NULL;
    random[6]=(random[6]&15u)|64u;
    random[8]=(random[8]&63u)|128u;
    const char digits[]="0123456789abcdef";
    char hex[33];
    for(size_t i=0;i<sizeof(random);++i) {
        hex[2*i]=digits[random[i]>>4];
        hex[2*i+1]=digits[random[i]&15];
    }
    hex[32]=0;
    return copyXrt(xrtFormat("%s-%.8s-%.4s-%.4s-%.4s-%.12s",prefix,hex,hex+8,hex+12,hex+16,hex+20));
}
