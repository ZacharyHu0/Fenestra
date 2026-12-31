#include "fenestra_core_port.h"
#include "fenestra_core_runtime.h"
#include "fenestra_port_services.h"
#include "fenestra_nvm_guard.h"
#include "fenestra_nvm_virtual.h"
#include "fenestra_port_card_shim.h"
#include "fenestra_memory.h"
#include "native_translation_impl.h"
#include "port_hal.h"
#include "fenestra_zf_stream.h"

static const FxPortNvmSpec *port_nvm_spec(void) {
    const FxPortServicesV4 *svc = fx_core_services();
    return svc ? svc->nvm : 0;
}

static FxNvmVirtualStore *port_nvm_store(void) { return fx_core_nvm_store(); }

static uint64_t fx_port_nvm_now_ms(void) {
#if defined(__aarch64__)
    uint64_t ticks = 0u, freq = 0u;
    __asm__ volatile("isb; mrs %0, cntpct_el0; mrs %1, cntfrq_el0" : "=&r"(ticks), "=r"(freq));
    if (!freq || freq > UINT64_MAX / 1000u) return 0u;
    return (ticks / freq) * 1000u + ((ticks % freq) * 1000u) / freq;
#else
    return 0u;
#endif
}

__attribute__((weak)) int fx_port_nvm_allow_ram_replay(void);
__attribute__((weak)) int fx_port_nvm_shutting_down(void);

static int fx_port_nvm_ram_writable(uintptr_t addr, uint32_t bytes) {
    if (fx_port_nvm_allow_ram_replay && !fx_port_nvm_allow_ram_replay()) return 0;
    const FxPortNvmSpec *sp = port_nvm_spec();
    if (!sp || !addr || !bytes || addr > UINTPTR_MAX - bytes) return 0;
    for (uint64_t at = (uint64_t)addr; at < (uint64_t)addr + bytes; ) {
        uint64_t par = fx_translation_probe((uintptr_t)at, FX_TRANSLATE_EL1_WRITE);
        uint64_t pa = par & UINT64_C(0x0000fffffffff000);
        if ((par & 1u) || pa < sp->ram_lo || pa >= sp->ram_hi) return 0;
        uint64_t step = 4096u - (at & 4095u);
        if (step > ((uint64_t)addr + bytes) - at) step = ((uint64_t)addr + bytes) - at;
        at += step;
    }
    return 1;
}

static int nvm_make_guard(FxNvmGuard *out) {
    const FxPortNvmSpec *sp = port_nvm_spec();
    if (!sp || !sp->masks || !sp->mask_words) return 0;
    *out = (FxNvmGuard){
        .active = fx_port_nvm_guard_active,
        .masks = sp->masks,
        .mask_words = sp->mask_words,
        .fail_closed_above = 0u,
    };
    return 1;
}

static uint32_t fx_port_nvm_dir_open(const char *path, int32_t *fd) {
    const FxPortServicesV4 *svc = fx_core_services();
    const FxPortBoardProfile *b = svc ? svc->board : 0;
    if (!b || !b->card_dir_open || !path || !fd) return UINT32_C(0x80000001);
    *fd = -1;
    return ((uint32_t (*)(const char *, int32_t *))(uintptr_t)b->card_dir_open)(path, fd);
}

static uint32_t fx_port_nvm_dir_next(int32_t fd, char name_out[64]) {
    const FxPortServicesV4 *svc = fx_core_services();
    const FxPortBoardProfile *b = svc ? svc->board : 0;
    if (!b || !b->card_dir_next || !name_out) return 2u;
    uint8_t data[0x220] __attribute__((aligned(8))) = {0};
    uint32_t r = ((uint32_t (*)(int32_t, void *))(uintptr_t)b->card_dir_next)(fd, data);
    if (r == UINT32_C(0x80000030)) return 1u;
    if (r != 0u) return 2u;
    fx_port_decode_module_dirent_name(data, name_out, 64u);
    return 0u;
}

static uint32_t fx_port_nvm_dir_close(int32_t fd) {
    const FxPortServicesV4 *svc = fx_core_services();
    const FxPortBoardProfile *b = svc ? svc->board : 0;
    if (!b || !b->card_dir_close) return 1u;
    return ((uint32_t (*)(int32_t))(uintptr_t)b->card_dir_close)(fd);
}

/* Zf: track per-fd sequential offsets so aligned bulk reads/writes use the
 * dedicated pool while unaligned/tail I/O stays on the 511-byte small path. */
enum { NVM_ZF_IO_SLOTS = 8u };
typedef struct { int32_t fd; uint32_t pos; } NvmZfFd;
static int32_t (*nvm_zf_open)(const char *, uint32_t, uint32_t);
static uint32_t (*nvm_zf_close)(int32_t);
static FxZfIo nvm_zf_io;
static NvmZfFd nvm_zf_fds[NVM_ZF_IO_SLOTS];

static int nvm_zf_slot(int32_t fd) {
    for (uint32_t i = 0u; i < NVM_ZF_IO_SLOTS; ++i)
        if (nvm_zf_fds[i].fd == fd) return (int)i;
    return -1;
}
static void nvm_zf_forget(int32_t fd) {
    for (uint32_t i = 0u; i < NVM_ZF_IO_SLOTS; ++i)
        if (nvm_zf_fds[i].fd == fd) nvm_zf_fds[i].fd = -1;
}
static int32_t fx_port_nvm_open(const char *path, uint32_t flags, uint32_t attr) {
    if (!nvm_zf_open) return -1;
    int32_t fd = nvm_zf_open(path, flags, attr);
    if (fd >= 0) {
        int slot = nvm_zf_slot(fd);
        if (slot < 0) for (uint32_t i = 0u; i < NVM_ZF_IO_SLOTS; ++i)
            if (nvm_zf_fds[i].fd < 0) { slot = (int)i; break; }
        if (slot >= 0) { nvm_zf_fds[slot].fd = fd; nvm_zf_fds[slot].pos = 0u; }
    }
    return fd;
}
static uint32_t fx_port_nvm_close(int32_t fd) {
    nvm_zf_forget(fd);
    return nvm_zf_close ? nvm_zf_close(fd) : 1u;
}
static uint32_t fx_port_nvm_read(int32_t fd, void *dst, uint32_t bytes, uint32_t *got) {
    if (!got) return 1u;
    *got = 0u;
    if (!nvm_zf_io.read || !dst || !bytes || fd < 0) return 1u;
    int slot = nvm_zf_slot(fd);
    if (slot < 0) {
        uint32_t n = nvm_zf_io.limit && bytes > nvm_zf_io.limit ? nvm_zf_io.limit : bytes;
        uint32_t err = nvm_zf_io.read(fd, dst, n, got);
        if (*got > n) { *got = 0u; return err ? err : 1u; }
        return err;
    }
    uint32_t pos = nvm_zf_fds[slot].pos;
    uint32_t err = fxi_zf_io_read(&nvm_zf_io, fd, pos, dst, bytes, got);
    if (!err && *got <= bytes) nvm_zf_fds[slot].pos = pos + *got;
    else if (err) nvm_zf_fds[slot].fd = -1;
    return err;
}
static uint32_t fx_port_nvm_write(int32_t fd, const void *src, uint32_t bytes, uint32_t *done, void *arg) {
    (void)arg;
    if (!done) return 1u;
    *done = 0u;
    if (!nvm_zf_io.write || !src || !bytes || fd < 0) return 1u;
    int slot = nvm_zf_slot(fd);
    if (slot < 0) {
        uint32_t n = nvm_zf_io.limit && bytes > nvm_zf_io.limit ? nvm_zf_io.limit : bytes;
        uint32_t err = nvm_zf_io.write(fd, src, n, done, 0);
        if (*done > n) { *done = 0u; return err ? err : 1u; }
        return err;
    }
    uint32_t pos = nvm_zf_fds[slot].pos;
    uint32_t err = fxi_zf_io_write(&nvm_zf_io, fd, pos, src, bytes, done);
    if (!err && *done <= bytes) nvm_zf_fds[slot].pos = pos + *done;
    else if (err) nvm_zf_fds[slot].fd = -1;
    return err;
}
static int nvm_make_io(FxNvmVirtualIO *out) {
    const FxPortNvmSpec *sp = port_nvm_spec();
    if (!sp || !sp->allocate || !sp->release || !sp->open || !sp->read ||
        !sp->write || !sp->close || !sp->unlink || !sp->mkdir)
        return 0;
    memset(out, 0, sizeof(*out));
    out->allocate = (void *(*)(uint32_t, uint32_t))sp->allocate;
    out->release = (void (*)(void *))sp->release;
    out->open = (int32_t (*)(const char *, uint32_t, uint32_t))sp->open;
    out->read = (uint32_t (*)(int32_t, void *, uint32_t, uint32_t *))sp->read;
    out->write = (uint32_t (*)(int32_t, const void *, uint32_t, uint32_t *, void *))sp->write;
    const FxPortBoardProfile *b = fx_port_board();
    int wrap = b && b->card_read_max;
    if (wrap) {
        if (b->card_read != sp->read || b->card_write != sp->write) return 0;
        nvm_zf_open = (int32_t (*)(const char *, uint32_t, uint32_t))sp->open;
        nvm_zf_close = (uint32_t (*)(int32_t))sp->close;
        for (uint32_t i = 0u; i < NVM_ZF_IO_SLOTS; ++i) { nvm_zf_fds[i].fd = -1; nvm_zf_fds[i].pos = 0u; }
        fxi_zf_io_begin(&nvm_zf_io, (FxZfRead)b->card_read, (FxZfWrite)b->card_write, b->card_read_max);
        out->open = fx_port_nvm_open;
        out->read = fx_port_nvm_read;
        out->write = fx_port_nvm_write;
        out->close = fx_port_nvm_close;
    } else {
        out->close = (uint32_t (*)(int32_t))sp->close;
    }
    out->unlink = (uint32_t (*)(const char *))sp->unlink;
    out->mkdir = (uint32_t (*)(const char *))sp->mkdir;
    out->now_ms = fx_port_nvm_now_ms;
    out->ram_writable = fx_port_nvm_ram_writable;
    out->drive = sp->boot_drive ? (char)sp->boot_drive : 'A';
    memcpy(out->tag6, sp->tag6, sizeof(out->tag6));
    memcpy(out->target_sha256, sp->target_sha256, sizeof(out->target_sha256));
    return 1;
}

static const FxNvmVirtualDirScan *nvm_make_dir_scan(FxNvmVirtualDirScan *out) {
    const FxPortServicesV4 *svc = fx_core_services();
    const FxPortBoardProfile *b = svc ? svc->board : 0;
    if (!b || !b->card_dir_open || !b->card_dir_next || !b->card_dir_close) return 0;
    *out = (FxNvmVirtualDirScan){ fx_port_nvm_dir_open, fx_port_nvm_dir_next, fx_port_nvm_dir_close };
    return out;
}

int fx_card_port_nvm_on_latch(void) {
    FxNvmVirtualStore *store = port_nvm_store();
    const FxPortNvmSpec *sp = port_nvm_spec();
    FxNvmVirtualIO io;
    FxNvmVirtualDirScan dir_buf;
    if (!store || !sp || !nvm_make_io(&io)) return (int)FX_STATE;
    const FxNvmVirtualDirScan *dir = nvm_make_dir_scan(&dir_buf);
    FxResult r = dir
        ? fx_nvm_virtual_activate_scanned(store, &io, dir, sp->replay_specs, sp->replay_count)
        : fx_nvm_virtual_activate(store, &io, sp->replay_specs, sp->replay_count);
    int32_t (*delay_fn)(uint32_t) = (int32_t (*)(uint32_t))sp->task_delay;
    for (uint32_t wait = 0u; r == FX_BUSY && wait < 5000u && delay_fn; ++wait) {
        if (fx_port_nvm_shutting_down && fx_port_nvm_shutting_down()) return (int)FX_STATE;
        (void)delay_fn(1u);
        r = dir
            ? fx_nvm_virtual_activate_scanned(store, &io, dir, sp->replay_specs, sp->replay_count)
            : fx_nvm_virtual_activate(store, &io, sp->replay_specs, sp->replay_count);
    }
    return (int)r;
}

int fx_card_port_nvm_poll(uint64_t now_ms, int force_all) {
    FxNvmVirtualStore *store = port_nvm_store();
    if (!store) return (int)FX_STATE;
    if (!now_ms && !force_all) now_ms = fx_port_nvm_now_ms();
    return (int)fx_nvm_virtual_poll_flush(store, now_ms, force_all);
}

int fx_card_port_nvm_clear(void) {
    FxNvmVirtualStore *store = port_nvm_store();
    const FxPortNvmSpec *sp = port_nvm_spec();
    if (!store || !sp) return (int)FX_STATE;
    return (int)fx_nvm_virtual_clear(store, sp->replay_specs, sp->replay_count);
}

uint32_t fx_card_port_nvm_status(int clearing) {
    FxNvmVirtualStore *store = port_nvm_store();
    if (!store) return FX_NVM_STATUS_NORMAL;
    return fx_nvm_virtual_status(store, fx_port_nvm_guard_active(), clearing);
}

int fx_card_port_nvm_should_block(uint32_t block_id) {
    FxNvmGuard guard;
    return nvm_make_guard(&guard) ? fx_nvm_guard_should_block(&guard, block_id) : 0;
}

int fx_card_port_nvm_write_schema(uint32_t block_id, const void *desc) {
    FxNvmGuard guard;
    if (!nvm_make_guard(&guard) || !fx_nvm_guard_should_block(&guard, block_id)) return 0;
    FxNvmVirtualStore *store = port_nvm_store();
    if (store && desc) {
        const void *buf = *(const void *const *)desc;
        uint32_t bytes = *(const uint32_t *)((const uint8_t *)desc + 8u);
        (void)fx_nvm_virtual_write(store, block_id, buf, bytes);
    }
    return 1;
}

int fx_card_port_nvm_write_block(uint32_t block_id, const void *buf, uint32_t bytes) {
    FxNvmGuard guard;
    if (!nvm_make_guard(&guard) || !fx_nvm_guard_should_block(&guard, block_id)) return 0;
    FxNvmVirtualStore *store = port_nvm_store();
    if (store) (void)fx_nvm_virtual_write(store, block_id, buf, bytes);
    return 1;
}

int fx_card_port_nvm_erase_block(uint32_t block_id) {
    FxNvmGuard guard;
    if (!nvm_make_guard(&guard) || !fx_nvm_guard_should_block(&guard, block_id)) return 0;
    FxNvmVirtualStore *store = port_nvm_store();
    if (store) (void)fx_nvm_virtual_erase(store, block_id);
    return 1;
}

int fx_card_port_nvm_read_pre(uint32_t block_id) {
    FxNvmGuard guard;
    if (!nvm_make_guard(&guard) || !fx_nvm_guard_should_block(&guard, block_id)) return 0;
    FxNvmVirtualStore *store = port_nvm_store();
    return store ? fx_nvm_virtual_is_erased(store, block_id) : 0;
}

uint32_t fx_card_port_nvm_read_schema_post(uint32_t block_id, void *desc, uint32_t orig_res) {
    FxNvmGuard guard;
    if (!nvm_make_guard(&guard) || !fx_nvm_guard_should_block(&guard, block_id) || !desc) return orig_res;
    FxNvmVirtualStore *store = port_nvm_store();
    if (!store) return orig_res;
    void *buf = *(void *const *)desc;
    uint32_t bytes = *(const uint32_t *)((const uint8_t *)desc + 8u);
    return fx_nvm_virtual_read(store, block_id, buf, bytes) ? 1u : orig_res;
}

uint32_t fx_card_port_nvm_read_block_post(uint32_t block_id, void *buf, uint32_t bytes, uint32_t orig_res) {
    FxNvmGuard guard;
    if (!nvm_make_guard(&guard) || !fx_nvm_guard_should_block(&guard, block_id) || !buf) return orig_res;
    FxNvmVirtualStore *store = port_nvm_store();
    if (!store) return orig_res;
    return fx_nvm_virtual_read(store, block_id, buf, bytes) ? 1u : orig_res;
}

/* Single unified Core IAT dispatcher for all 6 NVM assembly gate operations (v4). */
uint32_t fx_card_port_nvm_gate(uint32_t op, uint32_t block_id, uintptr_t a1, uint32_t a2, uint32_t a3) {
    switch (op) {
    case 0u: return (uint32_t)fx_card_port_nvm_write_schema(block_id, (const void *)a1);
    case 1u: return (uint32_t)fx_card_port_nvm_write_block(block_id, (const void *)a1, a2);
    case 2u: return (uint32_t)fx_card_port_nvm_erase_block(block_id);
    case 3u: return (uint32_t)fx_card_port_nvm_read_pre(block_id);
    case 4u: return fx_card_port_nvm_read_schema_post(block_id, (void *)a1, a2);
    case 5u: return fx_card_port_nvm_read_block_post(block_id, (void *)a1, a2, a3);
    default: return 0u;
    }
}
