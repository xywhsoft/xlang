#include "xort_memory.h"
#include "ximage_tensor.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#define CHECK(x) do { if(!(x)){printf("image classifier failed at %d: %s\n",__LINE__,error);return 1;} }while(0)
int main(void) {
 static unsigned char rgb[48*192*3];static float tensor[48*192*3];float out[2];int64_t dims[8];size_t count,rank,i;char error[512]={0};XOrtSession *s;
 for(i=0;i<sizeof(rgb);i+=3){rgb[i]=255;rgb[i+1]=127;rgb[i+2]=0;}
 CHECK(ximage_tensor_rgb(rgb,sizeof(rgb),192,48,192*3,tensor,sizeof(tensor),1,1.0/255.0,0.5,0.5,0.5,0.5,0.5,0.5)==0);
 CHECK(fabsf(tensor[0]+1.0f)<1e-5f&&fabsf(tensor[48*192*2]-1.0f)<1e-5f);
 s=xort_open_ex("release/win_x64/extlibs/onnxruntime/bin/onnxruntime.dll","release/win_x64/extlibs/rapidocr/models/ch_ppocr_mobile_v2.0_cls_infer.onnx",error,sizeof(error));CHECK(s);
 CHECK(xort_run_ex(s,"x",tensor,sizeof(tensor),1,3,48,192,"save_infer_model/scale_0.tmp_1",out,sizeof(out),&count,dims,8,&rank,error,sizeof(error))==0);
 CHECK(count==2&&rank==2&&dims[0]==1&&dims[1]==2&&isfinite(out[0])&&isfinite(out[1]));
 xort_close(s);puts("ximage tensor to onnx classifier ok");return 0;
}
