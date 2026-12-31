// Android decoder output and the two-plane HDI destination. Keep the coded
// size with each queued buffer: the visible crop need not end at the UV plane.
#pragma once
struct Shape { int w,h,x,y,stride,slice,fmt; int codedW=0,codedH=0; };

static constexpr bool v_ten(u32 color){ return color==35||color==36; }
static constexpr bool v_vu(u32 color){ return color==25||color==36; }
static constexpr int v_layout(u32 color){ return v_ten(color)?54:21; }
static_assert(v_layout(35)==54 && v_layout(36)==54 && !v_vu(35) && v_vu(36));
static_assert(v_layout(24)==21 && v_layout(25)==21 && !v_vu(24) && v_vu(25));

struct YuvPlan {
    size_t y,uv,v,stride,chromaStride;
    size_t dstStride,dstUV,yBytes,uvBytes,rows,chromaRows;
    bool planar,swap,ten;
};

// len counts valid bytes from src. Validate the last visible byte of each
// plane, including horizontal crop, without requiring unused last-row padding.
static bool v_plan(const Shape& g,const VMsg& m,size_t len,YuvPlan& p){
    if(g.w<=0||g.h<=0||g.x<0||g.y<0||g.stride<0||g.slice<0||g.codedW<0||g.codedH<0||
       m.w<g.w||m.h<g.h||m.stride<=0||m.uv>m.size)return false;
    const bool ten=v_ten(m.color);
    if(!ten&&m.color!=24&&m.color!=25)return false;
    const int fmt=g.fmt;
    const bool planar=fmt==19||fmt==20;
    // Flexible YUV420 without plane metadata does not identify the UV order
    // or the chroma pixel stride. Only copy explicitly supported layouts.
    if(!planar&&fmt!=21&&fmt!=39&&fmt!=54)return false;
    if(ten!=(fmt==54)||(ten&&(m.stride%2||m.uv%2)))return false;

    const u64 w=g.w,h=g.h,x=g.x,y=g.y,b=ten?2:1;
    const u64 width=g.codedW?g.codedW:x+w,height=g.codedH?g.codedH:y+h;
    if(width>0x7fffffffu||height>0x7fffffffu||x+w>width||y+h>height)return false;
    // Some codecs provide the keys with a zero value. In particular a zero
    // slice height must never cause luma bytes to be sampled as chroma.
    const u64 slice=g.slice?g.slice:height;
    const u64 evenWidth=((width+1)/2)*2;
    u64 stride=g.stride?g.stride:evenWidth*b;
    // Even a one-pixel P010 row has a full U/V pair. Treat the stride as
    // pixels only when it cannot hold that chroma row in bytes.
    if(ten&&stride>=evenWidth&&stride<evenWidth*2)stride*=2;
    if(slice<height||stride<width*b||(ten&&stride%2))return false;

    const u64 yBytes=w*b,uvBytes=((w+1)/2)*2*b,rows=(h+1)/2,ds=m.stride;
    if(ds<uvBytes||ds*h>m.uv||ds*(rows-1)+uvBytes>m.size-m.uv)return false;
    const u64 pitch=planar?(stride+1)/2:stride;
    const u64 left=planar?x/2:(x/2)*2*b;
    const u64 bytes=planar?uvBytes/2:uvBytes;
    if(left+bytes>pitch)return false;
    const u64 Y=stride*y+x*b,U=stride*slice+pitch*(y/2)+left;
    const u64 V=planar?U+pitch*((slice+1)/2):U;
    if(Y+stride*(h-1)+yBytes>len||V+pitch*(rows-1)+bytes>len)return false;
    p={(size_t)Y,(size_t)U,(size_t)V,(size_t)stride,(size_t)pitch,
       (size_t)ds,(size_t)m.uv,(size_t)yBytes,(size_t)uvBytes,(size_t)h,(size_t)rows,
       planar,v_vu(m.color),ten};
    return true;
}

static void v_copy_pixels(const YuvPlan& p,const u8* src,u8* dst){
    for(size_t i=0;i<p.rows;i++)
        memcpy(dst+i*p.dstStride,src+p.y+i*p.stride,p.yBytes);
    for(size_t i=0;i<p.chromaRows;i++){
        u8* d=dst+p.dstUV+i*p.dstStride;
        const u8* u=src+p.uv+i*p.chromaStride;
        if(p.planar){
            const u8* v=src+p.v+i*p.chromaStride;
            for(size_t j=0;j<p.uvBytes/2;j++){
                d[2*j]=p.swap?v[j]:u[j];
                d[2*j+1]=p.swap?u[j]:v[j];
            }
        }else if(!p.swap)memcpy(d,u,p.uvBytes);
        else if(!p.ten){
            for(size_t j=0;j<p.uvBytes;j+=2){d[j]=u[j+1];d[j+1]=u[j];}
        }else{
            for(size_t j=0;j<p.uvBytes;j+=4){
                memcpy(d+j,u+j+2,2);
                memcpy(d+j+2,u+j,2);
            }
        }
    }
}
