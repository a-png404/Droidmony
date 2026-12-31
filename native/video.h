// Video decoding for HarmonyOS: one connection of drivers/video/omx.cc is one MediaCodec, that is the phone's own video chip. The bitstream comes in shared memory, a finished
// picture is copied into the memory of HarmonyOS' picture (dma-buf).
extern "C" { struct MC; struct MF; struct MInfo{ int off,size; long pts; u32 flags; }; MC*AMediaCodec_createDecoderByType(const char*); MC*AMediaCodec_createEncoderByType(const char*); MF*AMediaCodec_getInputFormat(MC*); int AMediaCodec_setParameters(MC*,const MF*); void AMediaFormat_setFloat(MF*,const char*,float); int AMediaCodec_configure(MC*,const MF*,void*,void*,u32); int AMediaCodec_start(MC*); int AMediaCodec_stop(MC*); int AMediaCodec_flush(MC*); int AMediaCodec_delete(MC*);
ssize_t AMediaCodec_dequeueInputBuffer(MC*,long); u8*AMediaCodec_getInputBuffer(MC*,size_t,size_t*); int AMediaCodec_queueInputBuffer(MC*,size_t,long,size_t,u64,u32); ssize_t AMediaCodec_dequeueOutputBuffer(MC*,MInfo*,long); u8*AMediaCodec_getOutputBuffer(MC*,size_t,size_t*); MF*AMediaCodec_getOutputFormat(MC*); int AMediaCodec_releaseOutputBuffer(MC*,size_t,bool);
MF*AMediaFormat_new(); int AMediaFormat_delete(MF*); void AMediaFormat_setString(MF*,const char*,const char*); void AMediaFormat_setInt32(MF*,const char*,int); bool AMediaFormat_getInt32(MF*,const char*,int*); bool AMediaFormat_getRect(MF*,const char*,int*,int*,int*,int*); int ioctl(int,int,...); }
#include "video_yuv.h"
struct Video{ MC*c; int codec,requestedLayout; u8*shm; size_t cap; struct{ size_t i; MInfo f; Shape s; }q[64]; int qh,qt,flying; Shape s; bool on,end_in,end_out,any,said; int err; u8 csd[4096]; size_t csdn; struct{ u64 ino; u8*p; size_t n; }map[64]; int nmap; };
static bool v_start(Video&v,VMsg&m){ v.c=AMediaCodec_createDecoderByType(v.codec?"video/hevc":"video/avc"); if(!v.c)return false; MF*f=AMediaFormat_new(); AMediaFormat_setString(f,"mime",v.codec?"video/hevc":"video/avc"); AMediaFormat_setInt32(f,"width",m.w>0?m.w:1920); AMediaFormat_setInt32(f,"height",m.h>0?m.h:1080); v.requestedLayout=v_layout(m.color); AMediaFormat_setInt32(f,"color-format",v.requestedLayout); AMediaFormat_setInt32(f,"max-input-size",(int)v.cap); AMediaFormat_setInt32(f,"priority",0);
  int e=AMediaCodec_configure(v.c,f,nullptr,nullptr,0); if(!e)e=AMediaCodec_start(v.c); AMediaFormat_delete(f); v.on=!e; v.err=e; LOG("video: %s %dx%d format %u: %d",v.codec?"HEVC":"H.264",m.w,m.h,m.color,e); return v.on; }
// Keep the size before cropping. A missing or zero slice-height falls back
// to this height, not to the visible height of the picture.
static Shape v_format(MF* o,int requestedLayout){
    Shape g{};
    if(!o)return g;
    AMediaFormat_getInt32(o,"width",&g.codedW);
    AMediaFormat_getInt32(o,"height",&g.codedH);
    if(g.codedW<=0||g.codedH<=0)return {};
    g.w=g.codedW; g.h=g.codedH;
    AMediaFormat_getInt32(o,"stride",&g.stride);
    AMediaFormat_getInt32(o,"slice-height",&g.slice);
    if(!AMediaFormat_getInt32(o,"color-format",&g.fmt)||!g.fmt)g.fmt=requestedLayout;
    int l,t,r,b;
    if(AMediaFormat_getRect(o,"crop",&l,&t,&r,&b)){
        if(l<0||t<0||r<l||b<t||r>=g.codedW||b>=g.codedH)return {};
        g.x=l; g.y=t; g.w=r-l+1; g.h=b-t+1;
    }
    return g;
}
static void v_drain(Video&v,long wait){ for(;;){ if(v.qh-v.qt==64)return; MInfo f; ssize_t i=AMediaCodec_dequeueOutputBuffer(v.c,&f,wait); if(i==-3)continue; if(i==-2){
        MF*o=AMediaCodec_getOutputFormat(v.c);
        v.s=v_format(o,v.requestedLayout);
        if(o)AMediaFormat_delete(o);
        const Shape&g=v.s;
        LOG("video: pictures %dx%d at %d,%d in %dx%d, stride %d, slice %d, layout %d",g.w,g.h,g.x,g.y,g.codedW,g.codedH,g.stride,g.slice,g.fmt);
        continue;
    }
    if(i<0){ if(i!=-1)v.err=(int)i; return; } wait=0; if(f.flags&4)v.end_out=true; if(f.size<=0){ AMediaCodec_releaseOutputBuffer(v.c,(size_t)i,false); continue; } if(v.flying>0)v.flying--; v.any=true; v.q[v.qh%64].i=(size_t)i; v.q[v.qh%64].s=v.s; v.q[v.qh++%64].f=f; } }
static int v_put(Video&v,const u8*p,size_t n,u64 pts,u32 flags,long wait){ ssize_t i=AMediaCodec_dequeueInputBuffer(v.c,wait); if(i==-1)return VS_BUSY; if(i<0){ v.err=(int)i; return -1; } size_t cap=0; u8*b=AMediaCodec_getInputBuffer(v.c,(size_t)i,&cap); if(!b||n>cap){ AMediaCodec_queueInputBuffer(v.c,(size_t)i,0,0,pts,0); v.err=-100; return -1; } if(n)memcpy(b,p,n); int e=AMediaCodec_queueInputBuffer(v.c,(size_t)i,0,n,pts,flags); if(e){ v.err=e; return -1; } return 0; }
static u8*v_map(Video&v,int fd,size_t n){ u64 st[32]; if(fd<0||fstat(fd,st))return nullptr; for(int i=0;i<v.nmap;i++)if(v.map[i].ino==st[1])return v.map[i].n>=n?v.map[i].p:nullptr; void*p=mmap(nullptr,n,3,1,fd,0); if(p==(void*)-1)return nullptr; if(v.nmap==64){ munmap(v.map[0].p,v.map[0].n); v.map[0]=v.map[--v.nmap]; } v.map[v.nmap]={st[1],(u8*)p,n}; return v.map[v.nmap++].p; }
static int v_copy(Video&v,VMsg&m,int fd){
    const auto&o=v.q[v.qt%64];
    const Shape&g=o.s;
    size_t len=0;
    const u8*s=AMediaCodec_getOutputBuffer(v.c,o.i,&len);
    // The NDK pointer already addresses the output data. A pooled buffer
    // may have capacity beyond the valid bytes of this particular frame.
    YuvPlan plan;
    if(!s||o.f.size<=0||(size_t)o.f.size>len||!v_plan(g,m,(size_t)o.f.size,plan)){
        LOG("video: invalid picture %dx%d layout %d, stride %d, slice %d, %d of %zu bytes, destination %u stride %d",g.w,g.h,g.fmt,g.stride,g.slice,o.f.size,len,m.color,m.stride);
        return -1;
    }
    u8*d=v_map(v,fd,m.size);
    if(!d)return -1;
    u64 f=2; ioctl(fd,0x40086200,&f);
    v_copy_pixels(plan,s,d);
    f=2|4; ioctl(fd,0x40086200,&f);
    return 0;
}
static size_t v_params(int codec,const u8*p,size_t n){ for(size_t i=0;i+3<n;i++)if(!p[i]&&!p[i+1]&&p[i+2]==1){ int t=codec?p[i+3]>>1&63:p[i+3]&31; if(codec?t<32:t>=1&&t<=5)return i&&!p[i-1]?i-1:i; } return n; } // length of what comes before the first picture
static void v_do(Video&v,VMsg&m,int fd){ m.err=0; int st=0; const Shape*picture=nullptr; if(m.op==V_SHM){ if(v.shm)munmap(v.shm,v.cap); void*p=mmap(nullptr,m.size,1,1,fd,0); v.shm=p==(void*)-1?nullptr:(u8*)p; v.cap=m.size; st=v.shm?0:-1; }
  else if(m.op==V_IN){ if(!v.on&&!v.c)v_start(v,m); bool cfg=false; size_t head=0; if(m.flags&0x80&&v.shm&&m.size<=v.cap){ head=v_params(v.codec,v.shm,m.size); cfg=head==m.size; } if(!v.on||!v.shm||m.size>v.cap)st=-1; else { v_drain(v,0); st=v_put(v,v.shm,m.size,(u64)m.pts,cfg?2:0,2000); if(st==VS_BUSY)v_drain(v,2000); if(!st&&head&&head<=sizeof v.csd){ memcpy(v.csd,v.shm,head); v.csdn=head; } if(!st&&!cfg)v.flying++; } }
  else if(m.op==V_OUT){ if(!v.on)st=m.eos?VS_END:0; else { if(m.eos&&!v.end_in&&!v_put(v,nullptr,0,0,4,5000))v.end_in=true; v_drain(v,v.qh!=v.qt?0:m.wait||m.eos?4000:0); if(v.qh!=v.qt){ picture=&v.q[v.qt%64].s; if(m.w<picture->w||m.h<picture->h){ st=0; } else { MInfo f=v.q[v.qt%64].f; st=v_copy(v,m,fd)?-1:VS_PIC; m.pts=f.pts; AMediaCodec_releaseOutputBuffer(v.c,v.q[v.qt++%64].i,false); } } else st=v.err?-1:v.end_out?VS_END:0; } }
  else if(m.op==V_FLUSH&&v.on){ int e=AMediaCodec_flush(v.c); v.qh=v.qt=v.flying=0; v.end_in=v.end_out=false; if(e){ v.err=e; st=-1; } else if(v.csdn)v_put(v,v.csd,v.csdn,0,2,20000); }
  // Report the delivered or pending frame without changing the current decoder format.
  if(!picture)picture=v.qh!=v.qt?&v.q[v.qt%64].s:&v.s;
  m.status=st; m.err=v.err; m.w=picture->w; m.h=picture->h; m.ready=v.qh-v.qt; m.inflight=v.flying>11-m.ready?(m.ready<11?11-m.ready:0):v.flying; }
// Making films: HarmonyOS' picture is copied into the chip's memory, what comes out goes into the shared memory
static bool e_start(Video&v,VMsg&m){ const char*mime=v.codec?"video/hevc":"video/avc"; v.c=AMediaCodec_createEncoderByType(mime); if(!v.c)return false; bool ten=v_ten(m.color); MF*f=AMediaFormat_new(); float rate=m.uv?(float)m.uv/65536:30; if(rate<1||rate>240)rate=30; auto I=[&](const char*k,int x){ AMediaFormat_setInt32(f,k,x); };
  AMediaFormat_setString(f,"mime",mime); I("width",m.w); I("height",m.h); I("color-format",v_layout(m.color)); I("bitrate",m.size>200000000?200000000:(int)m.size); I("frame-rate",(int)(rate+.5f)); AMediaFormat_setFloat(f,"i-frame-interval",m.stride>100000?-1.f:(float)m.stride/rate); I("bitrate-mode",m.wait==2?2:1); I("max-bframes",0); I("priority",0); if(ten)I("profile",v.codec?2:0);
  int p=m.ready>>16&255,t=m.ready>>8&255; bool wide=p==9||(ten&&!p); I("color-range",m.ready>>24&1?1:2); I("color-standard",wide?6:1); I("color-transfer",t==16?6:t==18||(ten&&!t)?7:3);
  int e=AMediaCodec_configure(v.c,f,nullptr,nullptr,1); if(!e)e=AMediaCodec_start(v.c); AMediaFormat_delete(f); v.on=!e; v.err=e; v.s={m.w,m.h,0,0,m.w*(ten?2:1),m.h,v_layout(m.color)}; if(v.on)if(MF*o=AMediaCodec_getInputFormat(v.c)){ AMediaFormat_getInt32(o,"stride",&v.s.stride); AMediaFormat_getInt32(o,"slice-height",&v.s.slice); AMediaFormat_delete(o); } LOG("film: %s %dx%d format %u, %llu bits/s, %.0f/s, key every %d, rows of %d, %d rows: %d",v.codec?"HEVC":"H.264",m.w,m.h,m.color,(unsigned long long)m.size,(double)rate,m.stride,v.s.stride,v.s.slice,e); return v.on; }
static int e_put(Video&v,VMsg&m,int fd){ bool ten=v.s.fmt==54,mten=v_ten(m.color),swap=v_vu(m.color); int B=ten?2:1; if(ten!=mten){ v.err=-200; return -1; } int W=m.w<v.s.w?m.w:v.s.w,H=m.h<v.s.h?m.h:v.s.h; size_t ss=(size_t)m.stride,row=(size_t)(W&~1)*B; if(ss<row||m.uv<ss*(size_t)H||m.uv+ss*(size_t)(H/2)>m.size){ v.err=-201; return -1; } u8*s=v_map(v,fd,m.size); if(!s){ v.err=-202; return -1; }
  ssize_t i=AMediaCodec_dequeueInputBuffer(v.c,2000); if(i==-1)return VS_BUSY; if(i<0){ v.err=(int)i; return -1; } size_t cap=0,ds=(size_t)v.s.stride,uv=ds*(size_t)v.s.slice; u8*d=AMediaCodec_getInputBuffer(v.c,(size_t)i,&cap); size_t need=uv+ds*(size_t)(H/2-1)+row; if(!d||need>cap||ds<row){ LOG("film: %zu of %zu bytes",need,cap); AMediaCodec_queueInputBuffer(v.c,(size_t)i,0,0,(u64)m.pts,0); v.err=-203; return -1; }
  u64 f=1; ioctl(fd,0x40086200,&f); for(int y=0;y<H;y++)memcpy(d+ds*(size_t)y,s+ss*(size_t)y,row); const u8*q=s+m.uv; u8*c=d+uv; for(int y=0;y<H/2;y++,q+=ss,c+=ds){ if(!swap)memcpy(c,q,row); else if(B==1)for(size_t x=0;x<row;x+=2){ c[x]=q[x+1]; c[x+1]=q[x]; } else for(size_t x=0;x<row;x+=4){ memcpy(c+x,q+x+2,2); memcpy(c+x+2,q+x,2); } } f=1|4; ioctl(fd,0x40086200,&f);
  int e=AMediaCodec_queueInputBuffer(v.c,(size_t)i,0,uv+ds*(size_t)(H/2)<=cap?uv+ds*(size_t)(H/2):need,(u64)m.pts,0); if(e){ v.err=e; return -1; } return 0; }
// An encoder is created on its first picture. Before that point there is
// nothing to flush, even after the component has entered Executing.
static int e_flush(Video&v){
    if(!v.c)return 0;
    if(!v.on)return -1;
    v.err=AMediaCodec_flush(v.c);
    if(v.err)return -1;
    v.end_in=v.end_out=false;
    return 0;
}
static void e_do(Video&v,VMsg&m,int fd){ m.err=0; int st=0;
  if(m.op==V_SET){ if(!v.c)st=e_start(v,m)?0:-1; else if(v.on){ MF*f=AMediaFormat_new(); AMediaFormat_setInt32(f,"video-bitrate",(int)m.size); if(m.flags&1)AMediaFormat_setInt32(f,"request-sync",0); AMediaCodec_setParameters(v.c,f); AMediaFormat_delete(f); } }
  else if(m.op==V_FLUSH)st=e_flush(v);
  else if(!v.on)st=-1; else if(m.op==V_IN)st=e_put(v,m,fd);
  else if(m.op==V_OUT){ if(m.eos&&!v.end_in){ ssize_t i=AMediaCodec_dequeueInputBuffer(v.c,5000); if(i>=0&&!AMediaCodec_queueInputBuffer(v.c,(size_t)i,0,0,0,4))v.end_in=true; } for(;;){ MInfo f; ssize_t i=AMediaCodec_dequeueOutputBuffer(v.c,&f,m.wait||m.eos?4000:0); if(i==-2||i==-3)continue; if(i==-1){ st=v.end_out?VS_END:0; break; } if(i<0){ v.err=(int)i; st=-1; break; } if(f.flags&4)v.end_out=true; if(f.size<=0){ AMediaCodec_releaseOutputBuffer(v.c,(size_t)i,false); if(v.end_out){ st=VS_END; break; } continue; } size_t cap=0; u8*b=AMediaCodec_getOutputBuffer(v.c,(size_t)i,&cap); if(!b||(size_t)f.size>v.cap){ st=-1; v.err=-204; } else { memcpy(v.shm,b+f.off,(size_t)f.size); m.size=(u64)f.size; m.pts=f.pts; m.flags=(f.flags&1?1u:0u)|(f.flags&2?2u:0u); st=VS_PIC; } AMediaCodec_releaseOutputBuffer(v.c,(size_t)i,false); break; } }
  m.status=st; m.err=v.err; }
static void video(int s,DMsg&d,int fd){ Video*v=new Video; v->codec=(int)d.fmt&1; const bool enc=d.fmt&2; void*p=fd>=0?mmap(nullptr,d.size,enc?3:1,1,fd,0):(void*)-1; v->shm=p==(void*)-1?nullptr:(u8*)p; v->cap=d.size; d.n=!v->shm; put(s,d,D_HEAD,-1);
  while(v->shm){ VMsg m; iovec io={&m,sizeof m}; alignas(8) u8 c[24]; msghdr h; memset(&h,0,sizeof h); h.iov=&io; h.iovlen=1; h.control=c; h.controllen=sizeof c; ssize_t r=recvmsg(s,&h,0x40000000); if(r!=(ssize_t)sizeof m)break; int f=-1; if(h.controllen>=20)memcpy(&f,c+16,4); bool last=m.op==V_CLOSE; if(!last){ if(enc)e_do(*v,m,f); else v_do(*v,m,f); } else m.status=0; if(f>=0)close(f); io={&m,sizeof m}; memset(&h,0,sizeof h); h.iov=&io; h.iovlen=1; if(sendmsg(s,&h,0x4000)!=(ssize_t)sizeof m||last)break; }
  if(v->c){ if(v->on)AMediaCodec_stop(v->c); AMediaCodec_delete(v->c); LOG("video: closed"); } for(int i=0;i<v->nmap;i++)munmap(v->map[i].p,v->map[i].n); if(v->shm)munmap(v->shm,v->cap); delete v; }
