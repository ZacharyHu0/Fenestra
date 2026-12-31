/* Full file, stable identity, initial offset zero. Caller owns a private unpublished output.
 * The transport must return CPU ownership on all exits, including failed reads.
 * Check device visibility and completion in the backend, never infer them from alignment. */
#ifndef ZF_BLOCKS_H
#define ZF_BLOCKS_H
#include <stdint.h>
#include <stddef.h>
enum ZfStatus { ZF_OK, ZF_REFUSE, ZF_STOP, ZF_IO, ZF_SHORT, ZF_OVERRUN, ZF_GUARD, ZF_EXTRA };
typedef struct {
    void *ctx;
    int (*active)(void *ctx);
    /* large=1 means an exact multiple of 512 into an exclusive aligned staging area.
       large=0 uses only the existing sub-sector path. Must be synchronous. */
    uint32_t (*read)(void *ctx, uint8_t *dst, uint32_t bytes, uint32_t *got, int large);
    uint8_t *area; /* dedicated slot, 64 bytes on each side belong to it too */
    uint32_t block;
} ZfInput;
static inline int zf_guards(const uint8_t *p, uint32_t n) {
    const volatile uint8_t *lo=p-64, *hi=p+n;
    for (unsigned i=0;i<64u;i++) if (lo[i]!=0x35u || hi[i]!=0xcau) return 0;
    return 1;
}
static inline enum ZfStatus zf_blocks(const ZfInput *in, uint8_t *out, uint32_t cap, uint32_t size) {
    if (!in || !out || size>cap || !in->active || !in->read || !in->area ||
        (in->block!=4096u && in->block!=65536u) || ((uintptr_t)in->area & 63u)) return ZF_REFUSE;
    uint8_t *p=in->area;
    uint32_t blk=in->block;
    uintptr_t a=(uintptr_t)p, d=(uintptr_t)out;
    if(a<64u || a>UINTPTR_MAX-blk-64u || d>UINTPTR_MAX-cap ||
       !(d+cap<=a-64u || a+blk+64u<=d)) return ZF_REFUSE;
    uint32_t pos=0;
    while (size-pos>=512u) {
        if (!in->active(in->ctx)) return ZF_STOP;
        uint32_t n=(size-pos)&~511u, got=0;
        if (n>blk) n=blk;
        for (unsigned i=0;i<64u;i++) { (p-64)[i]=0x35u; p[n+i]=0xcau; }
        uint32_t err=in->read(in->ctx,p,n,&got,1);
        if (!zf_guards(p,n)) return ZF_GUARD;
        if (got>n) return ZF_OVERRUN;
        if (err) return ZF_IO;
        if (got!=n) return ZF_SHORT;
        if (!in->active(in->ctx)) return ZF_STOP;
        for(uint32_t j=0;j<n;j++) out[pos+j]=p[j];
        pos+=n;
    }
    /* Partial sector and EOF never share a bulk request. */
    while (pos<size) {
        if (!in->active(in->ctx)) return ZF_STOP;
        uint32_t n=size-pos, got=0;
        uint32_t err=in->read(in->ctx,out+pos,n,&got,0);
        if(got>n) return ZF_OVERRUN;
        if(err) return ZF_IO;
        if(!got) return ZF_SHORT;
        pos+=got;
    }
    if (!in->active(in->ctx)) return ZF_STOP;
    uint8_t end=0;uint32_t got=0;
    if(in->read(in->ctx,&end,1u,&got,0)) return ZF_IO;
    if(got) return ZF_EXTRA;
    return in->active(in->ctx)?ZF_OK:ZF_STOP;
}
#endif
