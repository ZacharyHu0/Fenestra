/* Used by the card Core only. Original mount/close/accept and Port validators stay in control. */
#include "fenestra_load_sequence.h"
#include "zf_blocks.h"
#define ZF_PORT_PATH "A:\\FENESTRA\\PORTS\\P_6891ED.BIN"
#define ZF_PORT_SIZE 21284u
static const uint8_t zfport_sha[32]={109,15,145,33,101,220,163,217,138,211,51,165,63,202,27,149,37,111,34,194,224,58,200,224,93,196,195,35,170,234,35,119};
static const uint8_t zfport_app[32]={0x68,0x91,0xed,0xd2,0x2d,0x9a,0x40,0x04,0x2e,0x47,0x18,0x48,0x0d,0x29,0x08,0x26,0x82,0xbb,0xd1,0x2a,0xea,0x17,0x2c,0x51,0xf4,0xf1,0x64,0xb9,0x7f,0x74,0xfe,0x08};
static const FxCardBootIO *zf_port_io;
static int zfport_ready(const FxCardBootIO *io){return io->mount_state(io->context)==FX_CARD_MOUNT_READY;}
FxResult fxi_zf_select_port(const FxCardPayloadBoot *b,const char *path){
    const FxCardBootIO *io=b->io;const FxTextFiles *f=&io->files;
    zf_port_io=0;
    if(b->loader_abi!=3u || b->boot_drive!='A' || memcmp(zfport_app,b->application,32) ||
       memcmp(path,ZF_PORT_PATH,sizeof(ZF_PORT_PATH)) || !io->mount_state || !io->clock_ms || !f->open || !f->read || !f->close ||
       io->missing_file_error!=0x80000010u || !fx_load_frq_hz() || !zfport_ready(io))return FX_OK;
    /* If a boot was left unfinished, use the original small reads for recovery. */
    int32_t fd=f->open(f->context,"A:\\FENESTRA\\B_6891ED.FLG",FX_TEXT_READ);
    if(fd>=0){return f->close(f->context,fd)?FX_CLOSE:FX_OK;}
    if((uint32_t)fd!=io->missing_file_error || !zfport_ready(io))return FX_OK;
    zf_port_io=io;
    return FX_OK;
}
typedef struct {const FxCardBootIO *io;int32_t fd;uint64_t began;} ZfPortRead;
static int zfport_active(void *arg){ZfPortRead *v=arg;return zfport_ready(v->io) && elapsed(v->io,v->began)<3000u;}
typedef void (*ZfPortCache)(void *,uint32_t);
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
static FxResult zf_port_body(const FxCardBootIO *io,uint32_t min,uint32_t max,int32_t fd,uint64_t began,uint32_t timeout,uint8_t **buf,uint32_t *cap,uint32_t *loaded){
    ZfPortRead v={io,fd,began};
    if(!zfport_active(&v) || *cap<=ZF_PORT_SIZE || min>ZF_PORT_SIZE || max<ZF_PORT_SIZE)return FX_INTERRUPTED;
    uint8_t *mem=((void *(*)(uint32_t))(uintptr_t)0x40ca0b24u)(65536u+128u);
    if(!mem){
        FxResult e=read_body(io,min,max,fd,began,timeout,buf,cap,loaded);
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
