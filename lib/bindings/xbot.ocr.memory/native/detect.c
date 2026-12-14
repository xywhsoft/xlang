#include "xbot_ocr_detect.h"
#include "xrt.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define PIXEL_LIMIT 4194304u
#define COMPONENT_LIMIT 262144u
#define HULL_LIMIT 4096u
#define BOX_LIMIT 256u
typedef struct Point { double x,y; } Point;
static float value_at(const unsigned char *m,size_t i){float v;memcpy(&v,m+i*sizeof v,sizeof v);return v;}
static int compare_point(const void *a,const void *b){const Point *x=(const Point*)a,*y=(const Point*)b;if(x->x<y->x)return -1;if(x->x>y->x)return 1;if(x->y<y->y)return -1;if(x->y>y->y)return 1;return 0;}
static double cross(Point a,Point b,Point c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);}
static size_t hull_build(Point *p,size_t n,Point *h){size_t i,k=0,t;qsort(p,n,sizeof *p,compare_point);for(i=0;i<n;i++){if(i&&p[i].x==p[i-1].x&&p[i].y==p[i-1].y)continue;while(k>=2&&cross(h[k-2],h[k-1],p[i])<=0)k--;h[k++]=p[i];}if(k<2)return k;t=k+1;for(i=n-1;i>0;i--){Point v=p[i-1];while(k>=t&&cross(h[k-2],h[k-1],v)<=0)k--;h[k++]=v;}return k>1?k-1:k;}
static double bound(double n,double max){if(n<0)return 0;if(n>max)return max;return n;}
static int quad(const size_t *q,size_t n,int mw,int mh,int iw,int ih,double ratio,int minsize,XbotOcrQuad *box){
 Point *pts=NULL,*hull=NULL;size_t i,j,hn;double best=1e300,bux=0,buy=0,bminu=0,bmaxu=0,bminv=0,bmaxv=0;int rc=-3;
 if(n>COMPONENT_LIMIT||n>SIZE_MAX/(4*sizeof(Point)))return -3;
 pts=(Point*)xrtMalloc(n*4*sizeof(Point));hull=(Point*)xrtMalloc((n*8+1)*sizeof(Point));if(!pts||!hull)goto done;
 for(i=0;i<n;i++){double x=(double)(q[i]%(size_t)mw),y=(double)(q[i]/(size_t)mw);pts[i*4]=(Point){x,y};pts[i*4+1]=(Point){x+1,y};pts[i*4+2]=(Point){x+1,y+1};pts[i*4+3]=(Point){x,y+1};}
 hn=hull_build(pts,n*4,hull);if(hn<3){rc=0;goto done;}if(hn>HULL_LIMIT)goto done;
 for(i=0;i<hn;i++){Point a=hull[i],b=hull[(i+1)%hn];double ex=b.x-a.x,ey=b.y-a.y,len=sqrt(ex*ex+ey*ey),ux,uy,minu=1e300,maxu=-1e300,minv=1e300,maxv=-1e300,area;
  if(len<1e-12)continue;
  ux=ex/len;uy=ey/len;
  for(j=0;j<hn;j++){double u=hull[j].x*ux+hull[j].y*uy,v=-hull[j].x*uy+hull[j].y*ux;if(u<minu)minu=u;if(u>maxu)maxu=u;if(v<minv)minv=v;if(v>maxv)maxv=v;}
  area=(maxu-minu)*(maxv-minv);if(area<best){best=area;bux=ux;buy=uy;bminu=minu;bmaxu=maxu;bminv=minv;bmaxv=maxv;}}
 if(best==1e300){rc=0;goto done;}
 {double w=bmaxu-bminu,h=bmaxv-bminv,d,u[4],v[4],x[4],y[4];int first=0;
  if(w<minsize||h<minsize){rc=0;goto done;}d=ratio*w*h/(2*(w+h));bminu-=d;bmaxu+=d;bminv-=d;bmaxv+=d;
  u[0]=bminu;v[0]=bminv;u[1]=bmaxu;v[1]=bminv;u[2]=bmaxu;v[2]=bmaxv;u[3]=bminu;v[3]=bmaxv;
  for(i=0;i<4;i++){x[i]=bound((u[i]*bux-v[i]*buy)*iw/mw,iw-1.0);y[i]=bound((u[i]*buy+v[i]*bux)*ih/mh,ih-1.0);if(x[i]+y[i]<x[first]+y[first])first=(int)i;}
  for(i=0;i<4;i++){size_t k=((size_t)first+i)%4;box->xy[2*i]=x[k];box->xy[2*i+1]=y[k];}
 }
 rc=1;
done:xrtFree(pts);xrtFree(hull);return rc;
}
int xbot_ocr_detect(const void *data,size_t bytes,int mw,int mh,int iw,int ih,double threshold,double box_threshold,double unclip,int min_size,XbotOcrQuad *boxes,size_t capacity,size_t *count){
 const unsigned char *map=(const unsigned char*)data;unsigned char *visited=NULL;size_t *queue=NULL,total,i,nbox=0;XbotOcrQuad tmp[BOX_LIMIT];int rc=-1;
 if(!map||!count||mw<=0||mh<=0||iw<2||ih<2||mw>16384||mh>16384||iw>16384||ih>16384||!isfinite(threshold)||threshold<0||threshold>1||!isfinite(box_threshold)||box_threshold<0||box_threshold>1||!isfinite(unclip)||unclip<0||unclip>10||min_size<1||(!boxes&&capacity))return -1;
 total=(size_t)mw*(size_t)mh;if(total>PIXEL_LIMIT||bytes!=total*sizeof(float)||capacity>SIZE_MAX/sizeof(*boxes))return -1;
 {uintptr_t m=(uintptr_t)map,b=(uintptr_t)boxes,c=(uintptr_t)count;size_t span=capacity*sizeof(*boxes);if(m>UINTPTR_MAX-bytes||b>UINTPTR_MAX-span||c>UINTPTR_MAX-sizeof(*count))return -1;if((span&&m<b+span&&b<m+bytes)||(m<c+sizeof(*count)&&c<m+bytes)||(span&&b<c+sizeof(*count)&&c<b+span))return -1;}
 for(i=0;i<total;i++){float v=value_at(map,i);if(!isfinite(v)||v<0||v>1)return -1;}
 visited=(unsigned char*)xrtCalloc(total,1);queue=(size_t*)xrtMalloc(total*sizeof(size_t));if(!visited||!queue){rc=-3;goto done;}
 for(i=0;i<total;i++)if(!visited[i]&&value_at(map,i)>(float)threshold){size_t head=0,tail=0;double sum=0;visited[i]=1;queue[tail++]=i;
  while(head<tail){size_t p=queue[head++];int x=(int)(p%(size_t)mw),y=(int)(p/(size_t)mw),dx,dy;sum+=value_at(map,p);
   for(dy=-1;dy<=1;dy++)for(dx=-1;dx<=1;dx++){int nx=x+dx,ny=y+dy;size_t at;if((!dx&&!dy)||nx<0||ny<0||nx>=mw||ny>=mh)continue;at=(size_t)ny*(size_t)mw+(size_t)nx;if(!visited[at]&&value_at(map,at)>(float)threshold){visited[at]=1;queue[tail++]=at;}}}
  if(sum/(double)tail>=box_threshold){int qrc;if(nbox==BOX_LIMIT){rc=-3;goto done;}qrc=quad(queue,tail,mw,mh,iw,ih,unclip,min_size,&tmp[nbox]);if(qrc<0){rc=qrc;goto done;}if(qrc){tmp[nbox].score=sum/(double)tail;nbox++;}}}
 for(i=1;i<nbox;i++){size_t j=i;while(j>0&&(tmp[j].xy[1]<tmp[j-1].xy[1]-10||(fabs(tmp[j].xy[1]-tmp[j-1].xy[1])<10&&tmp[j].xy[0]<tmp[j-1].xy[0]))){XbotOcrQuad t=tmp[j];tmp[j]=tmp[j-1];tmp[j-1]=t;j--;}}
 *count=nbox;if(nbox>capacity){rc=-2;goto done;}if(nbox)memcpy(boxes,tmp,nbox*sizeof(*boxes));rc=0;
done:xrtFree(visited);xrtFree(queue);return rc;
}
