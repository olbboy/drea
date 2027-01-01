/* prototype: bf16 weights given those of a base model. delta e base target out | d base in out */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <zlib.h>
enum{LOG=11,M=1<<LOG,CTX=128,TOK=72,BLK=1<<21};       /* 2M weights = 4 MB */
#define LOW (1u<<16)
typedef struct{const uint16_t*b;uint16_t*t;uint8_t*z;size_t n,len;int bad;}job;
static double now(void){struct timespec s;clock_gettime(CLOCK_MONOTONIC,&s);return s.tv_sec+s.tv_nsec*1e-9;}
static inline int ctxof(uint32_t b){int c=(int)((b&32767)>>5)-400;return c<0?0:c>127?127:c;}
static inline int32_t ord(uint32_t u){int32_t m=u&32767;return u>>15?-1-m:m;}      /* one to one: -0 is -1 */
static inline uint32_t zz(uint32_t b,uint32_t t){int32_t d=ord(t)-ord(b);if(b>>15)d=-d;return d<0?(uint32_t)(-d)*2-1:(uint32_t)d*2;}
static inline uint32_t unz(uint32_t b,uint32_t z){int32_t d=z&1?-(int32_t)((z+1)/2):(int32_t)(z/2);if(b>>15)d=-d;int32_t o=ord(b)+d;return (o<0?32768u|(uint32_t)(-1-o):(uint32_t)o)&65535;}
static inline int tok(uint32_t z,int*nb){if(z<16){*nb=0;return z;}int e=31-__builtin_clz(z);*nb=e-2;return 16+(e-4)*4+((z>>(e-2))&3);}
static void norm(const uint32_t*c,uint16_t*f){uint64_t n=0;for(int i=0;i<TOK;i++)n+=c[i];memset(f,0,2*TOK);if(!n)return;int s=0,m=0;
 for(int i=0;i<TOK;i++)if(c[i]){uint32_t x=(uint32_t)((c[i]*(uint64_t)M+n/2)/n);f[i]=x?x:1;s+=f[i];if(f[i]>f[m])m=i;}
 while(s>M){m=0;for(int i=0;i<TOK;i++)if(f[i]>f[m])m=i;f[m]--;s--;}f[m]+=M-s;}
static void enc(job*j){static __thread uint32_t c[CTX][TOK];uint16_t f[CTX][TOK],st[CTX][TOK];memset(c,0,sizeof c);size_t n=j->n,rb=0;
 for(size_t i=0;i<n;i++){int nb;c[ctxof(j->b[i])][tok(zz(j->b[i],j->t[i]),&nb)]++;rb+=nb;}
 uint8_t*o=j->z=malloc(n*6+CTX*TOK*2+99),*p=o+12;
 for(int k=0;k<CTX;k++){norm(c[k],f[k]);int s=0,top=0;for(int i=0;i<TOK;i++){st[k][i]=s;s+=f[k][i];if(f[k][i])top=i+1;}*p++=top;for(int i=0;i<top;i++){if(f[k][i]>127){*p++=128|f[k][i]&127;*p++=f[k][i]>>7;}else *p++=f[k][i];}}
 uint8_t*raw=p;uint64_t a=0;int h=0;
 for(size_t i=0;i<n;i++){int nb;uint32_t z=zz(j->b[i],j->t[i]);tok(z,&nb);a|=(uint64_t)(z&((1u<<nb)-1))<<h;h+=nb;while(h>=8){*p++=(uint8_t)a;a>>=8;h-=8;}}if(h)*p++=(uint8_t)a;
 uint32_t rl=(uint32_t)(p-raw);uint16_t*w=malloc(n*2+64),*e=w+n+32,*q=e;uint32_t x[4]={LOW,LOW,LOW,LOW};
 for(size_t i=n;i-->0;){int nb,k=ctxof(j->b[i]),t=tok(zz(j->b[i],j->t[i]),&nb);uint32_t fr=f[k][t],*y=&x[i&3];if(*y>=(uint64_t)fr<<(32-LOG)){*--q=(uint16_t)*y;*y>>=16;}*y=((*y/fr)<<LOG)+*y%fr+st[k][t];}
 memcpy(p,x,16);p+=16;uint32_t wl=(uint32_t)(e-q)*2;memcpy(p,q,wl);p+=wl;free(w);
 uint32_t hd[3]={(uint32_t)(raw-o),rl,wl};memcpy(o,hd,12);j->len=p-o;}
typedef struct{uint16_t f,s;}cell; 
static void dec(job*j){size_t n=j->n;j->bad=1;uint32_t hd[3];if(j->len<12)return;memcpy(hd,j->z,12);if((uint64_t)hd[0]+hd[1]+16+hd[2]!=j->len||hd[0]<12)return;
 uint32_t*T=malloc(CTX*M*4);const uint8_t*p=j->z+12,*pe=j->z+hd[0];int live[CTX];
 for(int k=0;k<CTX;k++){if(p>=pe)goto out;int top=*p++,s=0;live[k]=top;if(top>TOK)goto out;for(int i=0;i<top;i++){if(p>=pe)goto out;uint32_t f=*p++;if(f>127){if(p>=pe)goto out;f=(f&127)|(uint32_t)*p++<<7;}if(s+f>M)goto out;for(uint32_t u=0;u<f;u++)T[k*M+s+u]=i|(f-1)<<8|u<<20;s+=f;}if(top&&s!=M)goto out;if(!top)memset(T+k*M,0,M*4);}
 {const uint8_t*r=pe,*re=r+hd[1];uint32_t x[4];memcpy(x,re,16);const uint8_t*w=re+16,*we=w+hd[2];uint64_t bitpos=0,rbits=(uint64_t)hd[1]*8;
 for(size_t i=0;i<n;i++){uint32_t b=j->b[i],*y=&x[i&3];int k=ctxof(b);uint32_t c=T[k*M+(*y&(M-1))],t=c&255;*y=(((c>>8)&4095)+1)*(*y>>LOG)+(c>>20);
  if(*y<LOW){if(w>=we)goto out;uint16_t v;memcpy(&v,w,2);*y=*y<<16|v;w+=2;}
  if(t>=16){int nb=(t-16)/4+2;if(bitpos+nb>rbits)goto out;uint32_t v=0;size_t at=bitpos>>3;memcpy(&v,r+at,4);v=v>>(bitpos&7)&((1u<<nb)-1);bitpos+=nb;t=(4|(t&3))<<nb|v;}
  j->t[i]=(uint16_t)unz(b,t);}
 for(int k=0;k<4;k++)if(x[k]!=LOW)goto out;if(w!=we||rbits-bitpos>7)goto out;(void)live;j->bad=0;}
out:free(T);}
static job*J;static size_t NJ;static size_t at;static int E;
static void*run(void*u){(void)u;for(size_t i;(i=__sync_fetch_and_add(&at,1))<NJ;)(E?enc:dec)(J+i);return 0;}
static void all(int th){pthread_t t[64];at=0;for(int i=0;i<th;i++)pthread_create(t+i,0,run,0);for(int i=0;i<th;i++)pthread_join(t[i],0);}
static uint8_t*rd(const char*f,size_t*n){FILE*h=fopen(f,"rb");if(!h){perror(f);exit(2);}fseek(h,0,2);*n=ftell(h);rewind(h);uint8_t*p=malloc(*n+8);if(fread(p,1,*n,h)!=*n)exit(2);fclose(h);return p;}
int main(int c,char**v){if(c<5)return 2;int th=c>5?atoi(v[5]):18;size_t bn,n;uint8_t*b=rd(v[2],&bn),*s=rd(v[3],&n);E=*v[1]=='e';uint32_t H[4];
 size_t W=bn/2;NJ=(W+BLK-1)/BLK;J=calloc(NJ,sizeof*J);uint8_t*o=0;uint32_t cb=(uint32_t)crc32_z(0,b,bn);
 if(E){if(n!=bn)return 2;}else{memcpy(H,s,16);if(n<16+NJ*4||H[0]!=0x31544c44||H[1]!=(uint32_t)W){puts("not one");return 1;}if(H[2]!=cb){puts("WRONG BASE, refused");return 1;}o=malloc(bn+8);}
 size_t q=16+NJ*4;for(size_t i=0;i<NJ;i++){J[i].b=(uint16_t*)b+i*BLK;J[i].t=(uint16_t*)(E?s:o)+i*BLK;J[i].n=W-i*BLK<BLK?W-i*BLK:BLK;if(!E){uint32_t l;memcpy(&l,s+16+4*i,4);if(l>n-q){puts("corrupt");return 1;}J[i].z=s+q;J[i].len=l;q+=l;}}
 double t=now();all(th);t=now()-t;fprintf(stderr,"%s %d threads %.3f s, %.2f GB/s\n",E?"enc":"dec",th,t,bn/t/1e9);
 FILE*f=fopen(v[4],"wb");if(E){uint32_t h[4]={0x31544c44,(uint32_t)W,cb,(uint32_t)crc32_z(0,s,n)};fwrite(h,1,16,f);size_t sum=16+NJ*4;for(size_t i=0;i<NJ;i++){uint32_t l=J[i].len;fwrite(&l,1,4,f);sum+=l;}for(size_t i=0;i<NJ;i++)fwrite(J[i].z,1,J[i].len,f);fprintf(stderr,"%zu -> %zu, %.3f bit\n",bn,sum,sum*8.0/W);}
 else{for(size_t i=0;i<NJ;i++)if(J[i].bad){puts("corrupt");return 1;}if((uint32_t)crc32_z(0,o,bn)!=H[3]){puts("CRC mismatch");return 1;}fwrite(o,1,bn,f);}
 fclose(f);return 0;}
