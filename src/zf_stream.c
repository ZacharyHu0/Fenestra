#include "fenestra_zf_stream.h"
#include "fenestra_memory.h"
#ifdef FX_ZF_STREAM_ENABLED
enum { ZLINE=64u, ZSECTOR=512u, ZWINDOW=65536u, POOL_BYTES=ZWINDOW+2u*ZLINE };
#ifdef FX_ZF_STREAM_TEST
#include "zf_test_backend.h"
#else
#include "platform/common/port_state.h"
#include "fenestra_port_card_shim.h"
extern int fx_card_port_card_mounted(void);
static int zf_profile(FxZfRead read, uint32_t *limit) {
    const FxPortBoardProfile *b=fx_port_board();
    static const uint8_t fw[32]={104,145,237,210,45,154,64,4,46,71,24,72,13,41,8,38,130,187,209,42,234,23,44,81,244,241,100,185,127,116,254,8};
    if(!b || b->card_read_max!=511u || memcmp(b->application_sha256,fw,sizeof fw))return 0;
    *limit=511u;
    return fx_port_active_drive()=='A' && b->card_open==0x402e661cu && b->card_close==0x402e667cu &&
        b->card_read==0x402e67ecu && (uintptr_t)read==b->card_read;
}
static int zf_active(void) {
    FxPortState *st=fx_port_state();
    FxStartupService *svc=st?fx_port_core_startup(st):0;
    return svc && !fx_startup_service_shutting_down(svc) && fx_port_active_drive()=='A' && fx_card_port_card_mounted();
}
static uint8_t *zf_pool_get(uint32_t n){return ((void *(*)(uint32_t))(uintptr_t)0x40ca0b24u)(n);}
static void zf_pool_put(uint8_t *p){((void (*)(void *))(uintptr_t)0x40ca0cd4u)(p);}
static int zf_pool_range(uintptr_t p){return p>=UINT64_C(0xa14c00000) && p<=UINT64_C(0xa15bff000)-POOL_BYTES;}
static void zf_cache(uintptr_t op,uint8_t *p,uint32_t n){((void (*)(void *,uint32_t))op)(p,n);}
#endif
void fxi_zf_begin(FxZfStream *s,FxZfRead read,uint32_t limit,uint32_t extent){
    *s=(FxZfStream){.read=read,.limit=limit,.extent=extent};
    s->enabled=zf_profile(read,&s->limit)?1u:0u;
}
void fxi_zf_end(FxZfStream *s){
    if(s->window)zf_pool_put(s->window-ZLINE);
    *s=(FxZfStream){0};
}
static uint32_t stop_read(FxZfStream *s,uint32_t err){s->failed=1u;return err?err:1u;}
static uint32_t zf_refill_window(FxZfStream *s,int32_t fd,uint32_t pos){
    if(!zf_active())return stop_read(s,1u);
    if(!s->window){
        uint8_t *raw=zf_pool_get(POOL_BYTES);
        if(!raw)s->enabled=0u;
        else if(!zf_pool_range((uintptr_t)raw) || ((uintptr_t)raw&(ZLINE-1u)))return stop_read(s,1u);
        else s->window=raw+ZLINE;
    }
    if(!s->window)return 0u;
    uint32_t take=(s->extent-pos)&~(ZSECTOR-1u),actual=0u;
    if(take>ZWINDOW)take=ZWINDOW;
    uint8_t *p=s->window;
    volatile uint8_t *lo=p-ZLINE,*hi=p+take;
    for(uint32_t i=0;i<ZLINE;++i){lo[i]=0x35u;hi[i]=0xcau;}
    zf_cache(0x40d30e58u,p-ZLINE,ZLINE);zf_cache(0x40d30e58u,p+take,ZLINE);
    zf_cache(0x40d30dd0u,p,take);
    uint32_t err=s->read(fd,p,take,&actual);
    if(err || actual!=take)return stop_read(s,err);
    zf_cache(0x40d30d48u,p,take);
    for(uint32_t i=0;i<ZLINE;++i)if(lo[i]!=0x35u || hi[i]!=0xcau)return stop_read(s,1u);
    if(!zf_active())return stop_read(s,1u);
    s->offset=0u;s->ready=take;
    return 0u;
}
/* Tiny NOR entries may share a final, partial sector. Read it once, still
 * through the small-read path, and never pull the trailing EOF probe in. */
static uint32_t zf_refill_tail(FxZfStream *s,int32_t fd,uint32_t pos){
    if(!zf_active())return stop_read(s,1u);
    uint32_t actual=0u,take=s->extent-pos;
    uint32_t err=s->read(fd,s->window,take,&actual);
    if(err || !actual || actual>take)return stop_read(s,err);
    s->offset=0u;s->ready=actual;
    return 0u;
}
/* Keep header bytes on the original small read path. Inside a buffered region
 * the physical cursor is consumed+ready. Never resume a failed refill there. */
uint32_t fxi_zf_read(FxZfStream *s,int32_t fd,void *dst,uint32_t n,uint32_t *got){
    if(!got)return 1u;
    *got=0u;
    if(!s || s->failed || !s->read || !dst || !n || fd<0)return 1u;
    const uint32_t pos=s->consumed;
    if(!s->ready && s->enabled && s->extent>=1024u && pos>=ZSECTOR && !(pos&(ZSECTOR-1u)) &&
       pos<s->extent && s->extent-pos>=ZSECTOR){
        uint32_t err=zf_refill_window(s,fd,pos);
        if(err)return err;
    }
    if(!s->ready && s->window && pos<s->extent && s->extent-pos<ZSECTOR){
        uint32_t err=zf_refill_tail(s,fd,pos);
        if(err)return err;
    }
    if(s->ready){
        if(n>s->ready)n=s->ready;
        memcpy(dst,s->window+s->offset,n);s->offset+=n;s->ready-=n;
        *got=n;s->consumed+=n;return 0u;
    }
    if(s->window && !zf_active())return stop_read(s,1u);
    if(s->limit && n>s->limit)n=s->limit;
    if(s->enabled && pos<s->extent){
        uint32_t left=ZSECTOR-(pos&(ZSECTOR-1u));
        if(n>left)n=left;
        if(n>s->extent-pos)n=s->extent-pos;
    }
    uint32_t actual=0u,err=s->read(fd,dst,n,&actual);
    if(err || actual>n || actual>UINT32_MAX-pos)return stop_read(s,err);
    *got=actual;s->consumed+=actual;return 0u;
}
uint32_t fxi_zf_read_all(FxZfRead read,uint32_t limit,uint32_t extent,int32_t fd,uint8_t *out,
                         uint32_t target,uint32_t *bytes,uint32_t max_calls){
    FxZfStream stream;
    fxi_zf_begin(&stream,read,limit,extent);
    uint32_t err=0u;
    for(uint32_t calls=0u;*bytes<target;){
        if(++calls>max_calls){err=1u;break;}
        uint32_t done=0u,room=target-*bytes;
        err=fxi_zf_read(&stream,fd,out+*bytes,room,&done);
        if(err || done>room){err=1u;break;}
        *bytes+=done;if(!done)break;
    }
    fxi_zf_end(&stream);
    return err;
}
#endif
