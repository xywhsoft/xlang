#include "onnxruntime_c_api.h"
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "xrt.h"
#include "xort_memory.h"

typedef const OrtApiBase* (ORT_API_CALL *getbase_fn)(void);
struct XOrtSession { HMODULE module; const OrtApi *api; OrtEnv *env; OrtSessionOptions *options; OrtSession *session; };
static void message(char *dst,size_t cap,const char *text) {
 size_t len;if(!dst||!cap)return;if(!text)text="unknown ONNX error";len=strlen(text);if(len>=cap)len=cap-1;memcpy(dst,text,len);dst[len]=0;
}
static int status_ok(const OrtApi *api,OrtStatus *s,char *error,size_t cap) {
 if(!s)return 1;
 message(error,cap,api->GetErrorMessage(s));api->ReleaseStatus(s);return 0;
}
void xort_close(XOrtSession *s) {
 if(!s)return;
 if(s->api){if(s->session)s->api->ReleaseSession(s->session);if(s->options)s->api->ReleaseSessionOptions(s->options);if(s->env)s->api->ReleaseEnv(s->env);}if(s->module)FreeLibrary(s->module);xrtFree(s);
}
XOrtSession *xort_open_ex(const char *dll_path,const char *model_path,char *error,size_t cap) {
 XOrtSession *s;wchar_t *dll=NULL,*model=NULL;getbase_fn getbase;const OrtApiBase *base;size_t n;
 message(error,cap,"");if(!dll_path||!model_path||!*dll_path||!*model_path){message(error,cap,"invalid DLL or model path");return NULL;}
 s=(XOrtSession*)xrtCalloc(1,sizeof(*s));if(!s){message(error,cap,"session allocation failed");return NULL;}
 dll=(wchar_t*)xrtUtf8To16(dll_path,&n);model=(wchar_t*)xrtUtf8To16(model_path,&n);if(!dll||!model){message(error,cap,"path conversion failed");goto fail;}
 s->module=LoadLibraryW(dll);if(!s->module){message(error,cap,"ONNX Runtime DLL load failed");goto fail;}
 getbase=(getbase_fn)(uintptr_t)GetProcAddress(s->module,"OrtGetApiBase");if(!getbase){message(error,cap,"OrtGetApiBase unavailable");goto fail;}
 base=getbase();if(!base||!(s->api=base->GetApi(ORT_API_VERSION))){message(error,cap,"ONNX Runtime API version unsupported");goto fail;}
 if(!status_ok(s->api,s->api->CreateEnv(ORT_LOGGING_LEVEL_ERROR,"xbot-ocr",&s->env),error,cap))goto fail;
 if(!status_ok(s->api,s->api->CreateSessionOptions(&s->options),error,cap))goto fail;
 if(!status_ok(s->api,s->api->SetIntraOpNumThreads(s->options,1),error,cap))goto fail;
 if(!status_ok(s->api,s->api->CreateSession(s->env,model,s->options,&s->session),error,cap))goto fail;
 xrtFree(dll);xrtFree(model);return s;
fail: xrtFree(dll);xrtFree(model);xort_close(s);return NULL;
}
XOrtSession *xort_open(const char *dll,const char *model){return xort_open_ex(dll,model,NULL,0);}
int xort_run_ex(XOrtSession *s,const char *input,const void *bytes,size_t length,
 int64_t n,int64_t c,int64_t h,int64_t w,const char *output,void *dest,size_t capacity,size_t *out_count,
 int64_t *dims,size_t dims_capacity,size_t *out_rank,char *error,size_t error_capacity) {
 OrtMemoryInfo *info=NULL;OrtValue *iv=NULL,*ov=NULL;OrtTensorTypeAndShapeInfo *shape=NULL;
 OrtStatus *st;void *copy=NULL,*data=NULL;int64_t in_dims[4]={n,c,h,w},out_dims[16];size_t count=1,actual=0,rank=0,i;int rc=-1,is_tensor=0;
 message(error,error_capacity,"");if(out_count)*out_count=0;if(out_rank)*out_rank=0;
 if(!s||!input||!*input||!output||!*output||!bytes||!out_count||!out_rank||(!dest&&capacity)||(!dims&&dims_capacity)){message(error,error_capacity,"invalid inference arguments");return -1;}
 for(i=0;i<4;i++){if(in_dims[i]<=0||(uint64_t)in_dims[i]>SIZE_MAX/count){message(error,error_capacity,"invalid input shape");return -1;}count*=(size_t)in_dims[i];}
 if(count>67108864u||count>SIZE_MAX/sizeof(float)||length!=count*sizeof(float)){message(error,error_capacity,"input size mismatch or limit exceeded");return -1;}
 copy=xrtMalloc(length);if(!copy){message(error,error_capacity,"input allocation failed");return -1;}memcpy(copy,bytes,length);
 st=s->api->CreateCpuMemoryInfo(OrtArenaAllocator,OrtMemTypeDefault,&info);if(!status_ok(s->api,st,error,error_capacity))goto done;
 st=s->api->CreateTensorWithDataAsOrtValue(info,copy,length,in_dims,4,ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT,&iv);if(!status_ok(s->api,st,error,error_capacity))goto done;
 {const char *in_names[1]={input};const char *out_names[1]={output};const OrtValue *inputs[1]={iv};st=s->api->Run(s->session,NULL,in_names,inputs,1,out_names,1,&ov);if(!status_ok(s->api,st,error,error_capacity))goto done;}
 st=s->api->IsTensor(ov,&is_tensor);if(!status_ok(s->api,st,error,error_capacity))goto done;if(!is_tensor){message(error,error_capacity,"output is not a tensor");goto done;}
 st=s->api->GetTensorTypeAndShape(ov,&shape);if(!status_ok(s->api,st,error,error_capacity))goto done;
 {ONNXTensorElementDataType type;st=s->api->GetTensorElementType(shape,&type);if(!status_ok(s->api,st,error,error_capacity))goto done;if(type!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT){message(error,error_capacity,"output is not float32");goto done;}}
 st=s->api->GetDimensionsCount(shape,&rank);if(!status_ok(s->api,st,error,error_capacity))goto done;if(rank>16){message(error,error_capacity,"output rank limit exceeded");goto done;}
 st=s->api->GetDimensions(shape,out_dims,rank);if(!status_ok(s->api,st,error,error_capacity))goto done;
 st=s->api->GetTensorShapeElementCount(shape,&actual);if(!status_ok(s->api,st,error,error_capacity))goto done;
 if(actual>67108864u){message(error,error_capacity,"output size limit exceeded");goto done;}
 *out_count=actual;*out_rank=rank;if(dims&&dims_capacity>=rank&&rank)memcpy(dims,out_dims,rank*sizeof(int64_t));
 if(dims_capacity<rank||actual>capacity/sizeof(float)||(!dest&&actual)){message(error,error_capacity,"output buffer too small");rc=-2;goto done;}
 st=s->api->GetTensorMutableData(ov,&data);if(!status_ok(s->api,st,error,error_capacity))goto done;if(!data&&actual){message(error,error_capacity,"output data unavailable");goto done;}
 if(actual)memcpy(dest,data,actual*sizeof(float));
 rc=0;
done:if(shape)s->api->ReleaseTensorTypeAndShapeInfo(shape);if(ov)s->api->ReleaseValue(ov);if(iv)s->api->ReleaseValue(iv);if(info)s->api->ReleaseMemoryInfo(info);xrtFree(copy);return rc;
}
int xort_run(XOrtSession *s,const char *input,const void *bytes,size_t length,int64_t n,int64_t c,int64_t h,int64_t w,const char *output,void *dest,size_t capacity,size_t *out_count){int64_t dims[16];size_t rank;return xort_run_ex(s,input,bytes,length,n,c,h,w,output,dest,capacity,out_count,dims,16,&rank,NULL,0);}
