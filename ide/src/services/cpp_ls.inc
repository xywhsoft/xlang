/* Included by c_language.c. cpp_ls reads the compilation database at its
   workspace root. Keep this root private, even for a single loose .c file. */
char* xideCppLsRuntime(void)
{
 wchar_t module[32768];
 char path[131072];
 DWORD n=GetModuleFileNameW(NULL,module,32768);
 if(!n || n>=32768 || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,
     xideStartupResourceModule(module),-1,path,sizeof(path),NULL,NULL)) return NULL;
 return xidePathDirectory(path);
}

static int cppCache(xide_c_session* s,const char* directory)
{
 wchar_t local[32768]; char root[131072],key[96]; unsigned char digest[32];
 DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
 if(!n || n>=32768 || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,local,-1,root,sizeof(root),NULL,NULL)
    || !xrtSha256(directory,strlen(directory),digest)) return 0;
 /* A second IDE must never replace the database under a live reader. */
 for(unsigned slot=0;slot<16;++slot) {
  int used=snprintf(key,sizeof(key),"xlang-ide/cpp_ls/v1/");
  for(int i=0;i<16;++i) used+=snprintf(key+used,sizeof(key)-used,"%02x",digest[i]);
  snprintf(key+used,sizeof(key)-used,"-%u",slot);
  char* path=xidePathResolveLexical(root,key);
  if(!path || !xideIoCreateDirectories(path)) { free(path); return 0; }
  char* lock=xidePathResolveLexical(path,"session.lock");
  wchar_t* file=lock ? xidePathNativeWide(lock) : NULL;
  HANDLE h=file ? CreateFileW(file,GENERIC_WRITE|DELETE,0,NULL,OPEN_ALWAYS,
                FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL) : INVALID_HANDLE_VALUE;
  DWORD error=GetLastError(); free(file); free(lock);
  if(h!=INVALID_HANDLE_VALUE) { s->cache=path; s->lease=h; return 1; }
  free(path);
  if(error!=ERROR_SHARING_VIOLATION && error!=ERROR_ACCESS_DENIED) break;
 }
 return 0;
}

static int cppArg(xvalue* args,const char* text)
{ return text && xrtValueArrayAppendNew(args,xrtValueString(csv(text))); }

/* 0.6.1 misses forced headers in C mode. Prefix only the server copy, and
   translate its UTF-16 line positions at the protocol boundary. */
static int cppForce(c_input* doc,const char* directory,const char* file)
{
 if(!file || strpbrk(file,"\"\r\n")) return 0;
 if(!doc) return 1;
 char* path=xidePathResolveLexical(directory,file);
 if(!path) return 0;
 size_t used=doc->prefix ? strlen(doc->prefix) : 0, size=used+strlen(path)+14;
 char* next=size<=1024*1024 ? realloc(doc->prefix,size) : NULL;
 if(!next) { free(path); return 0; }
 doc->prefix=next; snprintf(next+used,size-used,"#include \"%s\"\n",path);
 ++doc->lines; free(path); return 1;
}
static int cppDatabase(xide_c_session* s,const char* directory,const xvalue* db)
{
 char* runtime=xideCppLsRuntime();
 xvalue* rows=xrtValueDeepClone(db);
 int ok=runtime && rows && cppCache(s,directory);
 const char* roots[]={"include/cpp_ls","include/cpp_ls/winapi","include","extlibs/_xge_native/include"};
 for(size_t i=0;ok && i<xrtValueCount(rows);++i) {
  xvalue *row=xrtValueArrayGet(rows,i),*args=xrtValueArray();
  const xvalue* original=cget(row,"arguments");
  const char* dir=cstring(cget(row,"directory"));
  int index=cdocument(s,cstring(cget(row,"file")));
  c_input* doc=index<0 ? NULL : &s->documents[index];
  ok=args && cppArg(args,"tcc") && cppArg(args,"-D_WIN32") && cppArg(args,"-D_WIN64") &&
     cppArg(args,"-D__x86_64__") && cppArg(args,"-D__TINYC__=928");
  for(size_t j=1;ok && j<xrtValueCount(original);++j) {
   const char* arg=cstring(xrtValueArrayGet(original,j));
   if(!strcmp(arg,"-include") || !strcmp(arg,"-imacros")) {
    ok=++j<xrtValueCount(original) && cppForce(doc,dir,cstring(xrtValueArrayGet(original,j)));
    continue;
   }
   if(!strcmp(arg,"-target")) { ok=++j<xrtValueCount(original); continue; }
   if(!strcmp(arg,"-c") || !strcmp(arg,"--")) continue;
   if(j+1==xrtValueCount(original) && xidePathLexicalEqual(arg,cstring(cget(row,"file")))) break;
   ok=cppArg(args,arg);
  }
  for(size_t k=0;ok && k<sizeof(roots)/sizeof(*roots);++k) {
   char* path=xidePathResolveLexical(runtime,roots[k]);
   ok=path && cppArg(args,"-I") && cppArg(args,path); free(path);
  }
  if(ok) ok=cppArg(args,"-c") && cppArg(args,cstring(cget(row,"file"))) &&
            xrtValueObjectSet(row,csv("arguments"),args);
  xrtValueRelease(args);
 }
 size_t size=0; char* text=ok ? xrtJsonStringify(rows,false,&size) : NULL;
 char* path=text ? xidePathResolveLexical(s->cache,"compile_commands.json") : NULL;
 size_t oldSize=0; unsigned char* old=path && xideIoExists(path) ? xideIoReadAllLimit(path,8*1024*1024,&oldSize) : NULL;
 ok=path && size && size<=8*1024*1024 && ((old && size==oldSize && !memcmp(old,text,size)) ||
       xideIoWriteAtomic(path,(xbytesview){(unsigned char*)text,size}));
 free(path); free(runtime); xrtFree(old); xrtFree(text); xrtValueRelease(rows);
 return ok;
}

static xvalue* cppText(const c_input* d,const char* text)
{
 if(!d->prefix) return xrtValueString(csv(text));
 size_t n=strlen(d->prefix),m=strlen(text);
 char* buffer=malloc(n+m+1); if(!buffer) return NULL;
 memcpy(buffer,d->prefix,n); memcpy(buffer+n,text,m+1);
 xvalue* result=xrtValueString((xstrview){buffer,n+m}); free(buffer); return result;
}

/* Only translate ranges in open buffers. A definition/related location
   can name an on-disk header which never received a synthetic prefix. */
static int cppRanges(xide_c_session* s,xvalue* node,int index,int depth)
{
 if(depth>72) return 0;
 if(xrtValueType(node)==XVALUE_ARRAY) {
  for(size_t i=0;i<xrtValueCount(node);++i)
   if(!cppRanges(s,xrtValueArrayGet(node,i),index,depth+1)) return 0;
 } else if(xrtValueType(node)==XVALUE_OBJECT) {
  const char* uri=cstring(cget(node,"uri"));
  if(!uri) uri=cstring(cget(node,"targetUri"));
  if(uri) {
   char* path=xideLspUriToPath(uri,NULL);
   index=path ? cdocument(s,path) : -1; free(path);
  }
  int line=0;
  if(index>=0 && s->documents[index].lines && cget(node,"character") && cint(cget(node,"line"),&line)) {
   int delta=s->documents[index].lines;
   return line>=delta && cput(node,"line",xrtValueInt(line-delta));
  }
  for(size_t i=0;i<xrtValueCount(node);++i) {
   xstrview name={0}; xvalue* child=xrtValueObjectAt(node,i,&name);
   if(!cppRanges(s,child,index,depth+1)) return 0;
  }
 }
 return 1;
}
