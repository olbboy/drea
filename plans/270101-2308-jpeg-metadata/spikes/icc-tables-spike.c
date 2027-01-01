/* spike: how small do the tables of an ICC profile get? */
#include "codec_cm.h"
#include "cm_num.h"
#include "cm_ols.h"
#include <stdio.h>
#include <stdlib.h>
static uint32_t be(const uint8_t *p,int n){uint32_t v=0;while(n--)v=v<<8|*p++;return v;}
typedef struct{size_t at,n;int w,ch,dims,g;}tab_t;  /* n numbers of w bytes */
static tab_t T[256];static int nt;
static void add(size_t at,size_t n,int w,int ch,int dims,int g){T[nt++]=(tab_t){at,n,w,ch,dims,g};}
static void find(const uint8_t*p,size_t n){
  uint32_t k=be(p+128,4);size_t end=0;
  for(uint32_t i=0;i<k&&132+12*(i+1)<=n;i++){const uint8_t*e=p+132+12*i;size_t o=be(e+4,4),l=be(e+8,4);if(o<end||o+l>n||l<12)continue;const uint8_t*t=p+o;
    if(!memcmp(t,"curv",4)){size_t c=be(t+8,4);if(c>8&&12+2*c<=l){add(o+12,c,2,1,1,(int)c);end=o+l;}}
    else if(!memcmp(t,"mft",3)&&(t[3]=='1'||t[3]=='2')&&l>52){int w=t[3]-'0',in=t[8],out=t[9],g=t[10];size_t a=w==1?256:be(t+48,2),b=w==1?256:be(t+50,2),q=o+(w==1?48:52),c=out;for(int d=0;d<in;d++)c*=g;
      if(q-o+(in*a+out*b+c)*w>l)continue;
      add(q,in*a,w,1,1,(int)a);q+=in*a*w;add(q,c,w,out,in,g);q+=c*w;add(q,out*b,w,1,1,(int)b);end=o+l;}}
}
#define NC 16
#define E(n,d) (getenv(n)?atoi(getenv(n)):d)
static size_t numbers(const uint8_t*p,size_t n,double*per){const int fade=E("FADE",9),fade2=E("FADE2",6),two=E("TWO",0),ridge=E("RIDGE",12),every=E("EVERY",4),lim2=E("LIMIT",250),E2=E("CEN",0),PC=E("PC",4);
  uint8_t*o=malloc(n+65536);cm_num_t*m=cm_num_new(NC,E("BITS",16));cm_enc_init(&m->ac,o,n+65536);
  static cm_ols_t ols[2][16];int32_t *prev=NULL;tab_t pt={0};size_t last=0;
  for(int t=0;t<nt;t++){tab_t a=T[t];int32_t*v=malloc((a.n+1)*4);for(size_t i=0;i<a.n;i++)v[i]=(int32_t)be(p+a.at+i*a.w,a.w);
    const int like=prev&&0;(void)like;static int32_t*old[8];static tab_t ot[8];int j=-1;for(int i=0;i<8;i++)if(old[i]&&ot[i].n==a.n&&ot[i].w==a.w&&ot[i].g==a.g&&ot[i].ch==a.ch){j=i;}
    const int32_t*q=j>=0?old[j]:NULL;const int sh=a.w==2?0:4;  /* units */
    if(a.dims==1){ /* curves */
      for(size_t i=0;i<a.n;i++){size_t x=i%a.g;int64_t w1=x>0?v[i-1]:0,w2=x>1?v[i-2]:w1,w3=x>2?v[i-3]:w2,w4=x>3?v[i-4]:w3;
        int64_t pr=x>1?2*w1-w2:w1,d2=w1-2*w2+w3,d3=d2-(w2-2*w3+w4);int same=i>=(size_t)a.g&&x>0&&v[i-1]==v[i-1-a.g];
        int64_t alt=i>=(size_t)a.g?v[i-a.g]-pr:q?q[i]-pr:0;
        uint32_t c[NC]={1,cm_hash(d2,1),cm_hash(d2,d3),cm_hash(d2,w2-2*w3+w4),cm_hash(alt,same),cm_hash(alt,d2),x<40?x:40,cm_hash(w1-w2,7),cm_hash(num_qsgn(d2),num_qsgn(d3)),cm_hash(pr&255,a.w),cm_hash(x&7,d2),cm_hash(x&3,d2)+1,cm_hash(alt,d3)+3,same,2,3};
        for(int k=0;k<NC;k++)c[k]=cm_hash(c[k],0x777+k);int sel[4]={same,num_qsgn(d2)&255,x<60?x:60,num_qsgn(d3)&255};
        int64_t r=v[i]-pr;cm_num_code(m,NC,c,sel,r,250);}
    } else {
      size_t s[16],u=a.ch;for(int d=a.dims-1;d>=0;d--){s[d]=u;u*=a.g;}
      int D=a.dims,nx=0;int32_t*er=calloc(a.n,4);
      for(int c=0;c<a.ch;c++){memset(&ols[0][c],0,sizeof ols[0][c]);memset(&ols[1][c],0,sizeof ols[1][c]);}
      for(size_t i=0;i<a.n;i++){int c=i%a.ch;size_t pos=i/a.ch;int ix[16];size_t z=pos;for(int d=D-1;d>=0;d--){ix[d]=z%a.g;z/=a.g;}
        int32_t x[OLS_MAX];nx=0;
#define V(k) (v[k]<<sh)
        /* a neighbour that is not there gives way to one that is */
        int32_t nb[16];for(int S=1;S<1<<D&&S<16;S++){size_t b=0;for(int d=0;d<D;d++)if(S>>d&1&&ix[D-1-d]>0)b+=s[D-1-d];
          if(!b){int f=0;for(int d=D-1;d>=0;d--)if(ix[d]>0){b=s[d];f=1;break;}if(!f){nb[S]=q?q[i]<<sh:c?V(i-1):0;continue;}}nb[S]=V(i-b);}
        for(int S=1;S<1<<D&&S<16;S++)if(D<4||__builtin_popcount(S)<PC)x[nx++]=nb[S];
        for(int d=D-1;d>=0;d--){x[nx++]=ix[d]>1?V(i-2*s[d]):ix[d]>0?V(i-s[d]):nb[1];}
        {size_t b=D>1&&ix[D-2]>0&&ix[D-1]+1<a.g?s[D-2]-s[D-1]:0;x[nx++]=b?V(i-b):nb[2];}
        {size_t b=D>2&&ix[D-3]>0&&ix[D-1]+1<a.g?s[D-3]-s[D-1]:0;x[nx++]=b?V(i-b):nb[4];}
        {size_t b=D>2&&ix[D-3]>0&&ix[D-2]+1<a.g?s[D-3]-s[D-2]:0;x[nx++]=b?V(i-b):nb[4];}
        for(int k=1;k<=3&&k<a.ch;k++)x[nx++]=c>=k?er[i-k]:0;
        if(q&&nx<22){x[nx++]=q[i]<<sh;if(nx<23)x[nx++]=ix[D-1]>0?q[i-s[D-1]]<<sh:q[i]<<sh;if(nx<24)x[nx++]=ix[D-2]>0?q[i-s[D-2]]<<sh:q[i]<<sh;}
        cm_ols_t*O=&ols[0][c];O->n=nx;
        int64_t grad=nb[1]+nb[2]-nb[3];const int cen=E2;int32_t base=cen==1?nb[1]:cen==2?(nb[1]+nb[2])/2:cen==3?(nb[1]+nb[2]+(D>2?nb[4]:nb[2]))/3:0;
   {int nc=a.ch-1<3?a.ch-1:3,first=(D<4?7:PC==4?14:10)+D+3;for(int k=0;k<nx;k++)if(k<first||k>=first+nc)x[k]-=base;}
        int64_t pr=O->tick>20?cm_ols_predict(O,x)+base*16:grad*16; /* x16 */
        int64_t top=(int64_t)(a.w==2?65535:255)<<(sh+4);int64_t p2=two&&O->tick>20?cm_ols_predict(&ols[1][c],x)+base*16:grad*16;if(two&&O->tick>20)pr=(pr*3+p2)/4;int64_t avg=(2*(nb[1]+nb[2])-nb[3])*16/3;(void)avg;if(pr<0)pr=0;if(pr>top)pr=top;
        int64_t pi=(pr+(8<<sh))>>(4+sh);int fr=(int)((pr>>(2+sh-0))&3);
        int64_t e1=ix[D-1]>0?er[i-s[D-1]]:0,e2=ix[D-2]>0?er[i-s[D-2]]:0,e3=D>2&&ix[D-3]>0?er[i-s[D-3]]:0,ec=c?er[i-1]:0,ecc=c>1?er[i-2]:0;
#define A(x) ((x)<0?-(x):(x))
        int mag=num_qmag((uint64_t)(A(e1)+A(e2)+A(e3))),mc=num_qmag((uint64_t)A(ec)*2+A(ecc));
        int64_t gd=(grad>>sh)-pi;int lim=pi<2?pi:(top>>(4+sh))-pi<2?3+(top>>(4+sh))-pi:5;
        int64_t qd=q?q[i]-pi:0;int flat=(nb[1]==nb[2])+2*(nb[1]==nb[3])+4*(D>2&&nb[4]==nb[1]);
        uint32_t C[NC]={c,cm_hash(mag,mc),cm_hash(num_qsgn(e1>>sh),num_qsgn(e2>>sh)),cm_hash(num_qsgn(e3>>sh),num_qsgn(ec>>sh)),cm_hash(lim*8+flat,mag),cm_hash(num_qsgn(gd),fr),
          cm_hash(num_qsgn(qd),fr),cm_hash(pi,fr),cm_hash(mag*4+fr,lim),cm_hash(ix[D-1],ix[D-2]),cm_hash(flat*8+lim,num_qsgn(gd)),cm_hash(mc*4+fr,num_qsgn(ec>>sh)),cm_hash((uint32_t)(nb[1]>>sh)-pi,(uint32_t)(nb[2]>>sh)-pi),cm_hash((uint32_t)ec,(uint32_t)ecc),cm_hash(num_qsgn((p2-pr)>>(sh+2)),fr),cm_hash(num_qsgn((p2-pr)>>(sh+2)),mag)};
        for(int k=0;k<NC;k++)C[k]=cm_hash(C[k],0x1000+k*64+c+(a.w==2)*32);
        int sel[4]={c*40+(mag<39?mag:39),lim*32+flat*4+fr,mc*4+fr>255?255:mc*4+fr,64+(num_qsgn(ec>>sh)&127)};if(sel[0]>255)sel[0]=255;
        cm_num_code(m,NC,C,sel,v[i]-pi,lim2);
        er[i]=(int32_t)((v[i]<<sh)-(pr>>4));
        cm_ols_add(O,x,(v[i]<<sh)-base,fade);O->tick++;if(O->tick%every==0||O->tick<64)cm_ols_solve(O,ridge);if(two){cm_ols_t*Q=&ols[1][c];Q->n=nx;cm_ols_add(Q,x,(v[i]<<sh)-base,fade2);if(O->tick%every==0||O->tick<64)cm_ols_solve(Q,ridge);}
      }free(er);}
    per[t]=m->ac.pos-last;last=m->ac.pos;
    int f=-1;if(j>=0)f=j;else for(int i=0;i<8;i++)if(!old[i]){f=i;break;}if(f<0)f=0;free(old[f]);old[f]=v;ot[f]=a;(void)prev;(void)pt;
  }
  return cm_enc_flush(&m->ac);
}
int main(int c,char**v){for(int f=1;f<c;f++){FILE*h=fopen(v[f],"rb");static uint8_t b[1<<21],o[1<<21];size_t n=fread(b,1,sizeof b,h);fclose(h);nt=0;find(b,n);
  cmc_seg_t one={n,4,1},sg[600];int ns=0;size_t at=0,rest=0;static uint8_t rb[1<<21];one.stride=cmc_stride(b,n);if(one.stride<2)one.stride=4;
  size_t A=cmc_encode(b,n,o,sizeof o);
  for(int i=0;i<nt;i++){tab_t t=T[i];if(t.at>at){sg[ns++]=(cmc_seg_t){t.at-at,4,1};memcpy(rb+rest,b+at,t.at-at);rest+=t.at-at;}
    if(t.dims==1)sg[ns++]=(cmc_seg_t){t.n*t.w,t.w==2?4:(t.g<4096?t.g:4),t.w==2?2:1};else sg[ns++]=(cmc_seg_t){t.n*t.w,t.w*t.ch*t.g,t.w*t.ch};at=t.at+t.n*t.w;}
  if(at<n){sg[ns++]=(cmc_seg_t){n-at,4,1};memcpy(rb+rest,b+at,n-at);rest+=n-at;}
  size_t B=cmc_encode_segs(0,0,NULL,0,b,n,sg,ns,o,sizeof o);one=(cmc_seg_t){rest,4,1};size_t Rr=cmc_encode_segs(0,0,NULL,0,rb,rest,&one,1,o,sizeof o);
  static double per[256];size_t N=nt?numbers(b,n,per):0;
  printf("%-28s %7zu | now %6zu | strides %6zu | rest %5zu + numbers %6zu = %6zu",strrchr(v[f],'/')+1,n,A,B,Rr,N,Rr+N);if(getenv("PER"))for(int i=0;i<nt;i++)printf("\n   %zu x%d %dD g%d ch%d: %.0f",T[i].n,T[i].w,T[i].dims,T[i].g,T[i].ch,per[i]);puts("");}}
