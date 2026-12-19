#ifndef XL6_XGE3_PACKAGE_SHAPE_FACTORY_H
#define XL6_XGE3_PACKAGE_SHAPE_FACTORY_H
#include <xge3_runtime.h>
int shape_cpu_context(xui_context*);
int shape_cpu_font(xui_context,xui_font*);
int shape_cpu_retained(void);
void shape_cpu_arm(int);
int shape_cpu_observed(void);
int shape_cpu_clear_oom(void);
void shape_cpu_ready(void);
int shape_cpu_finish(void);
int shape_cpu_verify(void);
#endif
