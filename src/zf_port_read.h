/* Nikon Zf C 3.01 boot Port direct reader. Included by src/core_port.c only.
 * Original mount/open/close/accept flow and Port validators stay in control. */
#ifndef FENESTRA_ZF_PORT_READ_H
#define FENESTRA_ZF_PORT_READ_H
#if defined(FX_UNIVERSAL_CORE)
#include "fenestra_card_payload.h"
#include "fenestra_load_sequence.h"
#include "zf_blocks.h"
#ifndef FX_BOOT_READ_CHUNK
#define FX_BOOT_READ_CHUNK 524288u
#endif
#define ZF_PORT_PATH "A:\\FENESTRA\\PORTS\\P_6891ED.BIN"
#define ZF_PORT_SIZE 21284u
enum { ZF_POLL_MS=5u, ZF_HARD_CAP_MS=60000u, ZF_BUF_CAP=512u*1024u };
static const uint8_t zfport_sha[32]={109,15,145,33,101,220,163,217,138,211,51,165,63,202,27,149,37,111,34,194,224,58,200,224,93,196,195,35,170,234,35,119};
static const uint8_t zfport_app[32]={0x68,0x91,0xed,0xd2,0x2d,0x9a,0x40,0x04,0x2e,0x47,0x18,0x48,0x0d,0x29,0x08,0x26,0x82,0xbb,0xd1,0x2a,0xea,0x17,0x2c,0x51,0xf4,0xf1,0x64,0xb9,0x7f,0x74,0xfe,0x08};
typedef struct {const FxCardBootIO *io;int32_t fd;uint64_t began;} ZfPortRead;
typedef void (*ZfPortCache)(void *,uint32_t);
static int zfport_ready(const FxCardBootIO *io){return io->mount_state(io->context)==FX_CARD_MOUNT_READY;}
static uint64_t zf_elapsed(const FxCardBootIO *io,uint64_t began){
    const uint64_t now=io->clock_ms(io->context);
    return now<began?0u:now-began;
}
static int zfport_active(void *arg){
    ZfPortRead *v=arg;
    return zfport_ready(v->io) && zf_elapsed(v->io,v->began)<3000u;
}
static uint32_t zfport_fetch(void *arg,uint8_t *dst,uint32_t n,uint32_t *got,int bulk){
    ZfPortRead *v=arg;const FxTextFiles *f=&v->io->files;
    if(bulk){
        if(n!=20992u || !zfport_active(v))return 1u;
        ((ZfPortCache)(uintptr_t)0x40d30e58u)(dst-64,64);((ZfPortCache)(uintptr_t)0x40d30e58u)(dst+n,64);
        ((ZfPortCache)(uintptr_t)0x40d30dd0u)(dst,n);
    }else if(n>511u)return 1u;
    uint32_t e=f->read(f->context,v->fd,dst,n,got);
    if(!e && *got<=n){
        if(bulk && *got==n)((ZfPortCache)(uintptr_t)0x40d30d48u)(dst,n);
        if(*got && v->io->progress)v->io->progress(v->io->context);
    }
    return e;
}
static int zfport_digest(const uint8_t *buf,uint32_t n){
    if(n!=ZF_PORT_SIZE)return 0;
    uint8_t hash[32];fx_sha256(buf,n,hash);
    return !memcmp(hash,zfport_sha,32);
}
static int zf_read_expired(uint64_t now,uint64_t began,uint64_t last_progress,uint32_t timeout,uint32_t hard_cap){
    return (now>=last_progress && now-last_progress>=timeout) ||
           (now>=began && now-began>=hard_cap);
}
static FxResult zf_wait_mount(const FxCardBootIO *io,uint32_t timeout){
    const uint64_t began=io->clock_ms(io->context);
    /* Also bound polling if the native clock stops advancing. */
    const uint32_t attempts=(timeout-1u)/ZF_POLL_MS+1u;
    for(uint32_t i=0;i<=attempts;++i) {
        const FxCardMountState state=io->mount_state(io->context);
        if(state==FX_CARD_MOUNT_READY)return FX_OK;
        if(state!=FX_CARD_MOUNT_PENDING)return FX_IO;
        const uint64_t spent=zf_elapsed(io,began);
        if(spent>=timeout || i==attempts)return FX_TIMEOUT;
        const uint32_t remaining=timeout-(uint32_t)spent;
        const FxResult result=io->wait_ms(io->context,remaining<ZF_POLL_MS?remaining:ZF_POLL_MS);
        if(result!=FX_OK)return result;
    }
    return FX_TIMEOUT;
}
static FxResult zf_read_body_small(const FxCardBootIO *io,uint32_t minimum,uint32_t maximum,int32_t fd,
                                   uint64_t began,uint32_t timeout,uint8_t **buffer_io,uint32_t *cap_io,uint32_t *size){
    uint32_t loaded=0u;
    uint64_t last_progress=began;
    const uint32_t hard_cap=timeout>ZF_HARD_CAP_MS?timeout:ZF_HARD_CAP_MS;
    FxResult result=FX_IO;
    uint8_t *buf=*buffer_io;
    uint32_t cap=*cap_io;
    for(uint32_t i=0;i<FX_READ_CALL_LIMIT;++i) {
        uint64_t now=io->clock_ms(io->context);
        if(zf_read_expired(now,began,last_progress,timeout,hard_cap)) { result=FX_TIMEOUT; break; }
        if((i&7u)==0u && io->mount_state(io->context)!=FX_CARD_MOUNT_READY) break;
        uint32_t limit=maximum+1u,requested=limit-loaded,actual=0u;
        if(requested>FX_BOOT_READ_CHUNK)requested=FX_BOOT_READ_CHUNK;
        uint32_t room=cap-loaded;
        if(!room) {
            uint32_t next_cap=(cap>limit/2u)?limit:cap*2u;
            uint8_t *grown=io->allocate(io->context,next_cap);
            if(!grown) { result=FX_BUDGET; break; }
            if(loaded)memcpy(grown,buf,loaded);
            io->release(io->context,buf);
            buf=grown; cap=next_cap; room=next_cap-loaded;
        }
        if(requested>room)requested=room;
        if(io->files.read(io->files.context,fd,buf+loaded,requested,&actual)) break;
        now=io->clock_ms(io->context);
        if(zf_read_expired(now,began,last_progress,timeout,hard_cap)) { result=FX_TIMEOUT; break; }
        if(actual>requested || actual>maximum-loaded) { result=FX_BOUNDS; break; }
        if(!actual) {
            *size=loaded;
            result=loaded>=minimum?FX_OK:FX_BOUNDS;
            break;
        }
        loaded+=actual;
        last_progress=now;
        if(io->progress)io->progress(io->context);
    }
    *buffer_io=buf;
    *cap_io=cap;
    return result;
}
static FxResult zf_port_body(const FxCardBootIO *io,uint32_t min,uint32_t max,int32_t fd,uint64_t began,uint32_t timeout,uint8_t **buf,uint32_t *cap,uint32_t *loaded){
    ZfPortRead v={io,fd,began};
    if(!zfport_active(&v) || *cap<=ZF_PORT_SIZE || min>ZF_PORT_SIZE || max<ZF_PORT_SIZE)return FX_INTERRUPTED;
    uint8_t *mem=((void *(*)(uint32_t))(uintptr_t)0x40ca0b24u)(65536u+128u);
    if(!mem){
        FxResult e=zf_read_body_small(io,min,max,fd,began,timeout,buf,cap,loaded);
        if(e!=FX_OK)return e;
        return zfport_digest(*buf,*loaded)?FX_OK:FX_INTEGRITY;
    }
    uintptr_t a=(uintptr_t)mem;
    if(a<UINT64_C(0xa14c00000) || a>UINT64_C(0xa15bff000)-65536u-128u || (a&63u))return FX_INTEGRITY;
    ZfInput in={&v,zfport_active,zfport_fetch,mem+64,65536u};
    unsigned status=zf_blocks(&in,*buf,*cap,ZF_PORT_SIZE);
    ((void (*)(void *))(uintptr_t)0x40ca0cd4u)(mem);
    if(status==ZF_STOP || !zfport_active(&v))return FX_INTERRUPTED;
    if(!status && !zfport_digest(*buf,ZF_PORT_SIZE))status=15u;
    if(status)return FX_INTEGRITY;
    *loaded=ZF_PORT_SIZE;return FX_OK;
}
static int zfport_candidate(const FxCardPayloadBoot *b,const char *path){
    const FxCardBootIO *io=b->io;const FxTextFiles *f=&io->files;
    if(b->loader_abi!=3u || b->boot_drive!='A' || memcmp(zfport_app,b->application,32) ||
       memcmp(path,ZF_PORT_PATH,sizeof(ZF_PORT_PATH)) || !io->mount_state || !io->clock_ms || !f->open || !f->read || !f->close ||
       io->missing_file_error!=0x80000010u || !fx_load_frq_hz() || !zfport_ready(io))return 0;
    return 1;
}
FxResult fxi_zf_boot_read(const FxCardPayloadBoot *b,const char *path,uint32_t minimum,uint32_t maximum,
    uint32_t mount_timeout,uint32_t load_timeout,FxResult (*accept)(void *,const void *,uint32_t),void *context){
    const FxCardBootIO *io=b->io;const FxTextFiles *f=&io->files;
    int fast=0;
    if(zfport_candidate(b,path)){
        int32_t flag=f->open(f->context,"A:\\FENESTRA\\B_6891ED.FLG",FX_TEXT_READ);
        if(flag>=0)return f->close(f->context,flag)?FX_CLOSE:
            fx_card_boot_read(io,path,minimum,maximum,mount_timeout,load_timeout,accept,context);
        if((uint32_t)flag==io->missing_file_error && zfport_ready(io))fast=1;
    }
    if(!fast)return fx_card_boot_read(io,path,minimum,maximum,mount_timeout,load_timeout,accept,context);
    if(!minimum || minimum>maximum || maximum>FX_CARD_READ_MAX || !mount_timeout || !load_timeout ||
       !io->wait_ms || !io->allocate || !io->release || !accept)return FX_ARGUMENT;
    FxResult result=zf_wait_mount(io,mount_timeout);
    if(result!=FX_OK)return result;
    const uint64_t began=io->clock_ms(io->context);
    const uint32_t hard_cap=load_timeout>ZF_HARD_CAP_MS?load_timeout:ZF_HARD_CAP_MS;
    const int32_t fd=f->open(f->context,path,FX_TEXT_READ);
    if(fd<0)return (uint32_t)fd==io->missing_file_error?FX_EMPTY:FX_IO;
    uint8_t *buffer=0;
    uint32_t loaded=0u;
    uint32_t buf_cap=(maximum+1u<=ZF_BUF_CAP)?(maximum+1u):ZF_BUF_CAP;
    if(zf_elapsed(io,began)>=load_timeout)result=FX_TIMEOUT;
    else {
        buffer=io->allocate(io->context,buf_cap);
        result=buffer?zf_port_body(io,minimum,maximum,fd,began,load_timeout,&buffer,&buf_cap,&loaded):FX_BUDGET;
    }
    if(f->close(f->context,fd) && result==FX_OK)result=FX_CLOSE;
    if(result==FX_OK) {
        if(zf_elapsed(io,began)>=hard_cap)result=FX_TIMEOUT;
        else if(io->mount_state(io->context)!=FX_CARD_MOUNT_READY)result=FX_IO;
        else if(zf_elapsed(io,began)>=hard_cap)result=FX_TIMEOUT;
        else result=accept(context,buffer,loaded);
    }
    if(buffer)io->release(io->context,buffer);
    return result;
}
#endif
#endif
