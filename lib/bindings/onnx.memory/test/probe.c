#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "xort_memory.h"
#define REQUIRE(x) do{if(!(x)){printf("failed line %d: %s\n",__LINE__,error);return 1;}}while(0)
int main(void) {
 float in[3*48*192]={0},out[8]={0};size_t n=0,rank=0;int64_t dims[16];char error[512];XOrtSession *s;
 const char *dll="release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll";
 const char *model="release/win_x64/extlibs/rapidocr/models/ch_ppocr_mobile_v2.0_cls_infer.onnx";
 REQUIRE(!xort_open_ex("missing.dll",model,error,sizeof error)&&error[0]);
 REQUIRE(!xort_open_ex(dll,"missing.onnx",error,sizeof error)&&error[0]);
 s=xort_open_ex(dll,model,error,sizeof error);REQUIRE(s);
 REQUIRE(xort_run_ex(s,"x",in,sizeof in-1,1,3,48,192,"save_infer_model/scale_0.tmp_1",out,sizeof out,&n,dims,16,&rank,error,sizeof error)==-1&&error[0]);
 REQUIRE(xort_run_ex(s,"bad",in,sizeof in,1,3,48,192,"save_infer_model/scale_0.tmp_1",out,sizeof out,&n,dims,16,&rank,error,sizeof error)==-1&&error[0]);
 REQUIRE(xort_run_ex(s,"x",in,sizeof in,1,3,48,192,"save_infer_model/scale_0.tmp_1",out,sizeof(float),&n,dims,16,&rank,error,sizeof error)==-2&&n==2&&rank==2&&dims[0]==1&&dims[1]==2);
 REQUIRE(xort_run_ex(s,"x",in,sizeof in,1,3,48,192,"save_infer_model/scale_0.tmp_1",out,sizeof out,&n,dims,16,&rank,error,sizeof error)==0&&n==2&&rank==2&&dims[0]==1&&dims[1]==2);
 REQUIRE(out[0]>=0&&out[0]<=1&&out[1]>=0&&out[1]<=1);
 xort_close(s);puts("onnx memory classification and failures ok");return 0;
}
