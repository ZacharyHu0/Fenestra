#include "fenestra_zf_stream.h"
#include "fenestra_memory.h"
#include "fxi_zf_dma_clean.h"
#ifdef FX_ZF_STREAM_ENABLED
enum { ZLINE=64u, ZSECTOR=512u, ZWINDOW=65536u, POOL_BYTES=ZWINDOW+2u*ZLINE };
#ifdef FX_ZF_STREAM_TEST
#include "zf_test_backend.h"
static int zf_write_profile(FxZfWrite write) { (void)write; uint32_t limit = 0u; return zf_profile((FxZfRead)0, &limit); }
static int zf_io_active(void) { return zf_active(); }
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
static int zf_write_profile(FxZfWrite write) {
    const FxPortBoardProfile *b=fx_port_board();
    return b && b->card_write==0x402e68b0u && (uintptr_t)write==b->card_write;
}
static int zf_io_active(void) { return fx_port_active_drive()=='A' && fx_card_port_card_mounted(); }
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
static int zf_io_pool_get(uint8_t **raw) {
    uint8_t *r=zf_pool_get(POOL_BYTES);
    if(!r)return 0;
    if(!zf_pool_range((uintptr_t)r) || ((uintptr_t)r&(ZLINE-1u)))return -1;
    *raw=r;return 1;
}
static uint32_t zf_io_small_read(FxZfIo *io,int32_t fd,void *dst,uint32_t n,uint32_t *got) {
    if(io->limit && n>io->limit)n=io->limit;
    uint32_t err=io->read(fd,dst,n,got);
    if(*got>n){*got=0u;return err?err:1u;}
    return err;
}
static uint32_t zf_io_small_write(FxZfIo *io,int32_t fd,const void *src,uint32_t n,uint32_t *done) {
    if(io->limit && n>io->limit)n=io->limit;
    fxi_zf_dma_clean_buf(src,n);
    uint32_t err=io->write(fd,src,n,done,0);
    if(*done>n){*done=0u;return err?err:1u;}
    return err;
}
void fxi_zf_io_begin(FxZfIo *io,FxZfRead read,FxZfWrite write,uint32_t limit){
    *io=(FxZfIo){.read=read,.write=write,.limit=limit};
    io->enabled=zf_profile(read,&io->limit)?1u:0u;
    io->write_ok=io->enabled && write && zf_write_profile(write)?1u:0u;
}
uint32_t fxi_zf_io_read(FxZfIo *io,int32_t fd,uint32_t pos,void *dst,uint32_t n,uint32_t *got){
    if(!got)return 1u;
    *got=0u;
    if(!io || !io->read || !dst || !n || fd<0)return 1u;
    if(!io->enabled || !zf_io_active())return zf_io_small_read(io,fd,dst,n,got);
    if(pos&(ZSECTOR-1u)){
        uint32_t take=ZSECTOR-(pos&(ZSECTOR-1u));
        if(take>n)take=n;
        return zf_io_small_read(io,fd,dst,take,got);
    }
    if(n<ZSECTOR)return zf_io_small_read(io,fd,dst,n,got);
    uint32_t take=n&~(ZSECTOR-1u);
    if(take>ZWINDOW)take=ZWINDOW;
    uint8_t *raw=0;
    int have=zf_io_pool_get(&raw);
    if(have==0)return zf_io_small_read(io,fd,dst,n,got);
    if(have<0)return 1u;
    uint8_t *p=raw+ZLINE;
    volatile uint8_t *lo=p-ZLINE,*hi=p+take;
    for(uint32_t i=0;i<ZLINE;++i){lo[i]=0x35u;hi[i]=0xcau;}
    zf_cache(0x40d30e58u,p-ZLINE,ZLINE);zf_cache(0x40d30e58u,p+take,ZLINE);
    zf_cache(0x40d30dd0u,p,take);
    uint32_t actual=0u;
    uint32_t err=io->read(fd,p,take,&actual);
    if(err || actual>take){zf_pool_put(raw);return err?err:1u;}
    zf_cache(0x40d30d48u,p,take);
    int ok=zf_io_active();
    for(uint32_t i=0;i<ZLINE && ok;++i)if(lo[i]!=0x35u || hi[i]!=0xcau)ok=0;
    if(ok && actual)memcpy(dst,p,actual);
    zf_pool_put(raw);
    if(!ok)return 1u;
    *got=actual;
    return 0u;
}
uint32_t fxi_zf_io_write(FxZfIo *io,int32_t fd,uint32_t pos,const void *src,uint32_t n,uint32_t *done){
    if(!done)return 1u;
    *done=0u;
    if(!io || !io->write || !src || !n || fd<0)return 1u;
    if(!io->enabled || !io->write_ok || !zf_io_active())return zf_io_small_write(io,fd,src,n,done);
    if(pos&(ZSECTOR-1u)){
        uint32_t take=ZSECTOR-(pos&(ZSECTOR-1u));
        if(take>n)take=n;
        return zf_io_small_write(io,fd,src,take,done);
    }
    if(n<ZSECTOR)return zf_io_small_write(io,fd,src,n,done);
    uint32_t take=n&~(ZSECTOR-1u);
    if(take>ZWINDOW)take=ZWINDOW;
    uint8_t *raw=0;
    int have=zf_io_pool_get(&raw);
    if(have==0)return zf_io_small_write(io,fd,src,n,done);
    if(have<0)return 1u;
    uint8_t *p=raw+ZLINE;
    volatile uint8_t *lo=p-ZLINE,*hi=p+take;
    for(uint32_t i=0;i<ZLINE;++i){lo[i]=0x35u;hi[i]=0xcau;}
    memcpy(p,src,take);
    zf_cache(0x40d30e58u,p-ZLINE,ZLINE);zf_cache(0x40d30e58u,p+take,ZLINE);
    zf_cache(0x40d30d48u,p,take);
    uint32_t actual=0u;
    uint32_t err=io->write(fd,p,take,&actual,0);
    if(err || actual>take){zf_pool_put(raw);return err?err:1u;}
    int ok=1;
    for(uint32_t i=0;i<ZLINE;++i)if(lo[i]!=0x35u || hi[i]!=0xcau){ok=0;break;}
    zf_pool_put(raw);
    if(!ok)return 1u;
    *done=actual;
    return 0u;
}
#endif
