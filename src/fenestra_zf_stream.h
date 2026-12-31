#ifndef FENESTRA_ZF_STREAM_H
#define FENESTRA_ZF_STREAM_H
#include "fenestra.h"
/* A single forward-only file. The caller owns open, close and validation. */
typedef uint32_t (*FxZfRead)(int32_t, void *, uint32_t, uint32_t *);
typedef struct {
    FxZfRead read;
    uint8_t *window;
    uint32_t limit, extent, consumed, offset, ready, enabled, failed;
} FxZfStream;
typedef uint32_t (*FxZfWrite)(int32_t, const void *, uint32_t, uint32_t *, void *);
/* Position-aware sequential card I/O. pos tracks the file cursor; the caller owns open/close. */
typedef struct {
    FxZfRead read;
    FxZfWrite write;
    uint32_t limit, enabled, write_ok;
} FxZfIo;
#if (defined(FX_UNIVERSAL_CORE) && defined(__aarch64__)) || defined(FX_ZF_STREAM_TEST)
#define FX_ZF_STREAM_ENABLED 1
void fxi_zf_begin(FxZfStream *, FxZfRead, uint32_t limit, uint32_t extent);
uint32_t fxi_zf_read(FxZfStream *, int32_t, void *, uint32_t, uint32_t *);
uint32_t fxi_zf_read_all(FxZfRead, uint32_t limit, uint32_t extent, int32_t fd, uint8_t *out,
                          uint32_t target, uint32_t *bytes, uint32_t max_calls);
void fxi_zf_end(FxZfStream *);
void fxi_zf_io_begin(FxZfIo *, FxZfRead, FxZfWrite, uint32_t limit);
uint32_t fxi_zf_io_read(FxZfIo *, int32_t fd, uint32_t pos, void *dst, uint32_t n, uint32_t *got);
uint32_t fxi_zf_io_write(FxZfIo *, int32_t fd, uint32_t pos, const void *src, uint32_t n, uint32_t *done);
#else
static inline void fxi_zf_begin(FxZfStream *s, FxZfRead read, uint32_t limit, uint32_t extent) {
    *s = (FxZfStream){.read=read, .limit=limit, .extent=extent};
}
static inline uint32_t fxi_zf_read(FxZfStream *s,int32_t fd,void *dst,uint32_t n,uint32_t *got) {
    if(!got)return 1u;
    *got=0u;
    if(!s || !s->read || !dst || !n || fd<0)return 1u;
    if(s->limit && n>s->limit)n=s->limit;
    uint32_t err=s->read(fd,dst,n,got);
    if(*got>n){*got=0u;return err?err:1u;}
    return err;
}
static inline void fxi_zf_end(FxZfStream *s) { (void)s; }
static inline uint32_t fxi_zf_read_all(FxZfRead read, uint32_t limit, uint32_t extent, int32_t fd,
                                       uint8_t *out, uint32_t target, uint32_t *bytes, uint32_t max_calls) {
    FxZfStream stream;
    fxi_zf_begin(&stream, read, limit, extent);
    uint32_t err = 0u;
    for (uint32_t calls = 0u; *bytes < target;) {
        if (++calls > max_calls) { err = 1u; break; }
        uint32_t done = 0u, room = target - *bytes;
        err = fxi_zf_read(&stream, fd, out + *bytes, room, &done);
        if (err || done > room) { err = 1u; break; }
        *bytes += done; if (!done) break;
    }
    fxi_zf_end(&stream);
    return err;
}
static inline void fxi_zf_io_begin(FxZfIo *io, FxZfRead read, FxZfWrite write, uint32_t limit) {
    *io = (FxZfIo){.read=read, .write=write, .limit=limit};
}
static inline uint32_t fxi_zf_io_read(FxZfIo *io, int32_t fd, uint32_t pos, void *dst, uint32_t n, uint32_t *got) {
    (void)pos;
    if (!got) return 1u;
    *got = 0u;
    if (!io || !io->read || !dst || !n || fd < 0) return 1u;
    if (io->limit && n > io->limit) n = io->limit;
    uint32_t err = io->read(fd, dst, n, got);
    if (*got > n) { *got = 0u; return err ? err : 1u; }
    return err;
}
static inline uint32_t fxi_zf_io_write(FxZfIo *io, int32_t fd, uint32_t pos, const void *src, uint32_t n, uint32_t *done) {
    (void)pos;
    if (!done) return 1u;
    *done = 0u;
    if (!io || !io->write || !src || !n || fd < 0) return 1u;
    if (io->limit && n > io->limit) n = io->limit;
    uint32_t err = io->write(fd, src, n, done, 0);
    if (*done > n) { *done = 0u; return err ? err : 1u; }
    return err;
}
#endif
#endif
