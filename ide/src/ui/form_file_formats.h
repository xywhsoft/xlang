#ifndef XIDE_FORM_FILE_FORMATS_H
#define XIDE_FORM_FILE_FORMATS_H

#include <ctype.h>

static const char* const xideFileFormatLabels[]={
    "自定义","所有文件","PNG 图片","JPG 图片","JPEG 图片","CSV 表格","文本文件","xlang 源码"
};
static const char* const xideFileFormatPatterns[]={"*.*","*.*","*.png","*.jpg","*.jpeg","*.csv","*.txt","*.xl"};

enum { XIDE_FILE_FORMAT_COUNT=sizeof(xideFileFormatLabels)/sizeof(*xideFileFormatLabels) };

static int xideFileFormatSeparator(unsigned char c)
{
    return c==';' || c==',' || isspace(c);
}

#endif
