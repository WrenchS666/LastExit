// Fast helpers for make_zombies.py: UV rasteriser and 3D noise. gcc -O3 -march=native -shared -fPIC cnoise.c -o cnoise.so -lm
#include <math.h>
#include <stdint.h>
#include <string.h>
static inline uint32_t H(int x,int y,int z,uint32_t s){uint32_t h=(uint32_t)x*374761393u+(uint32_t)y*668265263u+(uint32_t)z*2147483647u+s*1274126177u;h=(h^(h>>13))*1274126177u;h^=h>>16;h*=2654435761u;return h^(h>>15);}
static inline float R(int x,int y,int z,uint32_t s){return (H(x,y,z,s)&0xffffff)/16777215.0f;}
static inline float vn(float x,float y,float z,uint32_t s){int i=(int)floorf(x),j=(int)floorf(y),k=(int)floorf(z);float a=x-i,b=y-j,c=z-k;a=a*a*a*(a*(a*6-15)+10);b=b*b*b*(b*(b*6-15)+10);c=c*c*c*(c*(c*6-15)+10);
 #define L(p,q,t) ((p)+((q)-(p))*(t))
 return L(L(L(R(i,j,k,s),R(i+1,j,k,s),a),L(R(i,j+1,k,s),R(i+1,j+1,k,s),a),b),L(L(R(i,j,k+1,s),R(i+1,j,k+1,s),a),L(R(i,j+1,k+1,s),R(i+1,j+1,k+1,s),a),b),c);}
// kind 0: fbm 0..1, 1: ridged 0..1
void fbm(const float*p,float*o,long n,float f,int oct,int kind,uint32_t s){
 #pragma omp parallel for
 for(long i=0;i<n;i++){float x=p[3*i]*f,y=p[3*i+1]*f,z=p[3*i+2]*f,a=1,t=0,w=0;for(int q=0;q<oct;q++){float v=vn(x,y,z,s+q*17);if(kind)v=1-fabsf(2*v-1);t+=a*v;w+=a;a*=.5f;x=x*2.03f+11.3f;y=y*2.03f+5.7f;z=z*2.03f+3.1f;}o[i]=t/w;}}
// distance to nearest and second nearest cell point
void cell(const float*p,float*o1,float*o2,long n,float f,uint32_t s){
 #pragma omp parallel for
 for(long i=0;i<n;i++){float x=p[3*i]*f,y=p[3*i+1]*f,z=p[3*i+2]*f;int X=(int)floorf(x),Y=(int)floorf(y),Z=(int)floorf(z);float a=9,b=9;for(int k=-1;k<2;k++)for(int j=-1;j<2;j++)for(int q=-1;q<2;q++){float dx=X+q+R(X+q,Y+j,Z+k,s)-x,dy=Y+j+R(X+q,Y+j,Z+k,s+1)-y,dz=Z+k+R(X+q,Y+j,Z+k,s+2)-z,d=dx*dx+dy*dy+dz*dz;if(d<a){b=a;a=d;}else if(d<b)b=d;}o1[i]=sqrtf(a);o2[i]=sqrtf(b);}}
// uv: nt*3*2 (texels), attr: nt*3*c, out: h*w*c, mask: h*w (1 inside)
void raster(const float*uv,const float*at,int nt,int c,float*out,uint8_t*mask,int w,int h){
 for(int t=0;t<nt;t++){const float*u=uv+6*t;float x0=u[0],y0=u[1],x1=u[2],y1=u[3],x2=u[4],y2=u[5],d=(x1-x0)*(y2-y0)-(x2-x0)*(y1-y0);if(fabsf(d)<1e-9f)continue;
  int ax=(int)floorf(fminf(x0,fminf(x1,x2)))-1,bx=(int)ceilf(fmaxf(x0,fmaxf(x1,x2)))+1,ay=(int)floorf(fminf(y0,fminf(y1,y2)))-1,by=(int)ceilf(fmaxf(y0,fmaxf(y1,y2)))+1;
  if(ax<0)ax=0;if(ay<0)ay=0;if(bx>w)bx=w;if(by>h)by=h;
  for(int y=ay;y<by;y++)for(int x=ax;x<bx;x++){float px=x+.5f,py=y+.5f;float b=((px-x0)*(y2-y0)-(x2-x0)*(py-y0))/d,g=((x1-x0)*(py-y0)-(px-x0)*(y1-y0))/d,a=1-b-g;
   if(a<-.02f||b<-.02f||g<-.02f)continue;long i=(long)y*w+x;const float*q=at+3*c*t;for(int k=0;k<c;k++)out[i*c+k]=a*q[k]+b*q[c+k]+g*q[2*c+k];mask[i]=1;}}}
