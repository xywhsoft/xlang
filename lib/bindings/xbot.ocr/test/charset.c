#include "xbot_ocr_charset.h"
#include <stdio.h>
#include <string.h>
#define CHECK(v) do{if(!(v)){printf("charset failure at line %d\n",__LINE__);return 1;}}while(0)
int main(void){
 const char dict[]="A\r\n\xe4\xb8\xad\n";uint32_t ids[]={2,3,1};char text[16];size_t need=0;XbotOcrCharset *c=xbot_ocr_charset_create(dict,sizeof(dict)-1,4);
 CHECK(c);CHECK(xbot_ocr_charset_text(c,ids,3,text,sizeof(text),&need)==0&&need==6&&!strcmp(text,"\xe4\xb8\xad A"));
 memset(text,'X',sizeof text);CHECK(xbot_ocr_charset_text(c,ids,3,text,5,&need)==-2&&need==6&&text[0]=='X');
 ids[0]=0;CHECK(xbot_ocr_charset_text(c,ids,3,text,sizeof text,&need)==-1);ids[0]=4;CHECK(xbot_ocr_charset_text(c,ids,3,text,sizeof text,&need)==-1);
 xbot_ocr_charset_close(c);CHECK(!xbot_ocr_charset_create("A\n\n",3,3));CHECK(!xbot_ocr_charset_create("\xff",1,2));CHECK(!xbot_ocr_charset_create(dict,sizeof(dict)-1,5));
 puts("charset memory decode ok");return 0;
}
