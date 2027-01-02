#include "fenestra_zf_stream.h"
#include "fxi_zf_bootpkg.h"
#include "port_bootpkg.h"
#include "fenestra_memory.h"

extern __attribute__((weak)) FxResult fxi_startup_disarm_settled(FxStartup *s, const FxStartupIO *io);
extern __attribute__((weak)) void fx_startup_files_clear_dir_hint(const FxStartupIO *io);

static void *bp_heap1_alloc(uint32_t n) {
    const FxPortBoardProfile *b = fx_port_board();
    return (b && b->heap_allocate) ? FX_PORT_FN(b->heap_allocate, void *(*)(uint32_t, uint32_t))(n, 1u) : 0;
}

static void bp_heap1_free(void *m) {
    const FxPortBoardProfile *b = fx_port_board();
    if (b && b->heap_release && m) FX_PORT_FN(b->heap_release, void (*)(void *))(m);
}

typedef struct {
    const FxModuleDirectory *base;
    const uint8_t *pkg_data;
} FxiBootPkgDirCtx;

static FxResult bp_dir_open(void *c) { const FxiBootPkgDirCtx *b = c; return b->base->open(b->base->context); }
static FxResult bp_dir_next(void *c, FxModuleDirectoryEntry *out) { const FxiBootPkgDirCtx *b = c; return b->base->next(b->base->context, out); }
static FxResult bp_dir_close(void *c) { const FxiBootPkgDirCtx *b = c; return b->base->close(b->base->context); }
static FxResult bp_dir_read(void *c, const char *f, uint8_t *out, uint32_t cap, uint32_t *got) {
    const FxiBootPkgDirCtx *b = c;
    if (b->pkg_data && f && fxi_zf_bp_ieq(f, "loadord.txt")) {
        const FxiZfBootPkgEntry *e = fxi_zf_bootpkg_find(b->pkg_data, "loadord.txt", FXI_ZF_BOOTPKG_KIND_LOADORD);
        if (e && e->bytes <= cap) {
            memcpy(out, b->pkg_data + e->offset, e->bytes);
            if (got) *got = e->bytes;
            return FX_OK;
        }
    }
    return b->base->read(b->base->context, f, out, cap, got);
}

int fxi_bootpkg_bind_dir(const FxModuleDirectory *base, const uint8_t *pkg_data,
                         void *storage, uint32_t storage_bytes, FxModuleDirectory *out_io) {
    if (!base || !pkg_data || !storage || storage_bytes < (uint32_t)sizeof(FxiBootPkgDirCtx) || !out_io)
        return 0;
    FxiBootPkgDirCtx *ctx = (FxiBootPkgDirCtx *)storage;
    *ctx = (FxiBootPkgDirCtx){ base, pkg_data };
    *out_io = (FxModuleDirectory){ ctx, bp_dir_open, bp_dir_next, bp_dir_close, bp_dir_read };
    return 1;
}

int fxi_bootpkg_load(uint32_t known_bytes, const uint8_t target_sha[32],
                     uint8_t **alloc_out, const uint8_t **data_out, uint32_t *bytes_out) {
    *alloc_out = 0; *data_out = 0; *bytes_out = 0u;
    if (known_bytes < 512u || (known_bytes & 511u) != 0u || known_bytes > FXI_ZF_BOOTPKG_MAX_BYTES)
        return 0;
    const FxPortBoardProfile *b = fx_port_board();
    if (!b || !b->card_read || !b->card_close) return 0;
    uint8_t *raw = bp_heap1_alloc(known_bytes + 64u);
    if (!raw) return 0;
    uint8_t *aligned = (uint8_t *)(((uintptr_t)raw + 63u) & ~(uintptr_t)63u);
    char path[32] = "A:\\FENESTRA\\BOOTPKG.BIN";
    path[0] = fx_port_active_drive();
    int32_t fd = fx_port_card_open(path, 0u, 0u);
    if (fd < 0) { bp_heap1_free(raw); return 0; }
    FxZfIo io;
    fxi_zf_io_begin(&io, (FxZfRead)b->card_read, (FxZfWrite)b->card_write, b->card_read_max);
    uint32_t pos = 0u, err = 0u;
    while (pos < known_bytes) {
        uint32_t chunk = 0u;
        err = fxi_zf_io_read(&io, fd, pos, aligned + pos, known_bytes - pos, &chunk);
        if (err || !chunk || chunk > known_bytes - pos) { err = 1u; break; }
        pos += chunk;
    }
    if (!err) {
        uint8_t eof_b = 0u;
        uint32_t eof_got = 0u;
        uint32_t er = fxi_zf_io_read(&io, fd, pos, &eof_b, 1u, &eof_got);
        if (er || eof_got) err = 1u;
    }
    uint32_t closed = FX_PORT_FN(b->card_close, uint32_t (*)(int32_t))(fd);
    if (err || closed || pos != known_bytes ||
        !fxi_zf_bootpkg_validate(aligned, known_bytes, target_sha, 0, 0)) {
        bp_heap1_free(raw);
        return 0;
    }
    *alloc_out = raw;
    *data_out = aligned;
    *bytes_out = known_bytes;
    return 1;
}

void fxi_bootpkg_free(uint8_t *alloc) {
    bp_heap1_free(alloc);
}

const FxModuleDirectory *fxi_bootpkg_try_attach(
    const FxPortState *s, const uint8_t target_sha[32], const FxModuleDirectory *use_io,
    void *ctx_storage, uint32_t ctx_bytes, FxModuleDirectory *out_io,
    uint8_t **alloc_out, const uint8_t **data_out) {
    *alloc_out = 0; *data_out = 0;
    uint32_t pkg_hint = 0u, pkg_bytes = 0u;
    if (fxi_port_dir_snapshot_bootpkg && fxi_port_dir_snapshot_bootpkg(s, &pkg_hint, 0) == 1)
        (void)fxi_bootpkg_load(pkg_hint, target_sha, alloc_out, data_out, &pkg_bytes);
    if (*data_out && fxi_bootpkg_bind_dir(use_io, *data_out, ctx_storage, ctx_bytes, out_io))
        return out_io;
    return use_io;
}

void fxi_bootpkg_cleanup_abort(FxPortState *s, FxModuleInventory *inv, uint8_t *pkg_alloc) {
    if (pkg_alloc) bp_heap1_free(pkg_alloc);
    if (inv) fx_modules_destroy(inv);
    (void)s;
}

void fxi_bootpkg_init_cache(FxPortState *s, FxLoadTiming *lt, const FxModuleInventory *inv,
    const uint8_t *pkg_data, const uint8_t target_sha[32], uint8_t *all_bp_out, uint8_t *plan_cache_out,
    FxIndexCacheEntry **cached_out, uint32_t *cached_cnt_out) {
    uint8_t all_bp = (uint8_t)(pkg_data && fxi_bootpkg_all_present(pkg_data, inv->entries, inv->count));
    *all_bp_out = all_bp; *cached_out = 0; *cached_cnt_out = 0u;
    if (all_bp) { lt->cache_hit = 1u; *plan_cache_out = 0u; ++lt->blind_opens_skipped; return; }
    if (inv->count > 0u && fx_port_dir_snapshot_index_present(s) == 0)
        ++lt->blind_opens_skipped;
    uint64_t t_cl = fx_load_ticks_now();
    int hit = (inv->count > 0u && fx_port_lifecycle_cache_load(s, inv->entries, inv->count, target_sha, cached_out, cached_cnt_out) == FX_OK);
    lt->cache_load_ticks += fx_load_ticks_now() - t_cl;
    lt->cache_hit = hit ? 1u : 0u; *plan_cache_out = (uint8_t)lt->cache_hit;
}

int fxi_mem_same_name(const char *a, const char *b) {
    if (!a || !b) return 0;
    for (uint32_t i = 0u; i < FX_MODULE_FILE_BYTES; ++i) { if (a[i] != b[i]) return 0; if (!a[i]) return 1; }
    return 1;
}

int fxi_bootpkg_all_present(const uint8_t *pkg_data, const FxDiscoveredModule *entries, uint32_t count) {
    if (!pkg_data || !count || !entries) return 0;
    for (uint32_t i = 0u; i < count; ++i) {
        if (!entries[i].enabled) continue;
        const FxiZfBootPkgEntry *bp = fxi_zf_bootpkg_find(pkg_data, entries[i].file, FXI_ZF_BOOTPKG_KIND_WLM);
        if (!bp || bp->bytes != entries[i].bytes) return 0;
    }
    return 1;
}

const uint8_t *fxi_bootpkg_slice(const uint8_t *pkg_data, const char *file, uint32_t expected_bytes) {
    if (!pkg_data || !file) return 0;
    const FxiZfBootPkgEntry *bp = fxi_zf_bootpkg_find(pkg_data, file, FXI_ZF_BOOTPKG_KIND_WLM);
    if (!bp || bp->bytes != expected_bytes) return 0;
    return pkg_data + bp->offset;
}

uint8_t *fxi_bootpkg_clone_worker_buf(const uint8_t *pkg_ptr, uint32_t pkg_len, uint32_t *cap_out) {
    if (cap_out) *cap_out = 0u;
    if (!pkg_ptr || !pkg_len) return 0;
    uint32_t cap = pkg_len + 1u;
    uint8_t *copy = bp_heap1_alloc(cap);
    if (!copy) return 0;
    memcpy(copy, pkg_ptr, pkg_len);
    copy[pkg_len] = 0u;
    if (cap_out) *cap_out = cap;
    return copy;
}

static uint64_t bp_now_ms(void) {
#if defined(__aarch64__)
    uint64_t ticks = 0u, freq = 0u;
    __asm__ volatile("isb; mrs %0, cntpct_el0; mrs %1, cntfrq_el0" : "=&r"(ticks), "=r"(freq));
    if (!freq || freq > UINT64_MAX / 1000u) return 0u;
    return (ticks / freq) * 1000u + ((ticks % freq) * 1000u) / freq;
#else
    return 0u;
#endif
}

/* Disarm our own B_<TAG6>.FLG once boot is healthy & settled for 3 s so a
 * later battery pull or hot card eject never traps the next cold boot in
 * Safe mode, while keeping full Safe-mode protection during boot/load. */
void fxi_loader_step_disarm_settled(FxPortState *s, FxStartupService *startup, int card_mounted) {
#if defined(FX_UNIVERSAL_CORE) || defined(FX_CARD_PORT_INPUTS)
    static uint64_t s_settled_since_ms = 0u;
    static uint64_t s_last_try_ms = 0u;
    static uint32_t s_tries = 0u;
    static uint32_t s_done = 0u;
    if (s_done || !s || !startup || !fxi_startup_disarm_settled ||
        fx_startup_service_shutting_down(startup))
        return;
    if (!startup->journal.owned && startup->journal.phase == FX_STARTUP_RUNNING) {
        s_done = 1u;
        return;
    }
    if (!card_mounted ||
        !atomic_load_explicit(&s->boot_settled, memory_order_acquire) ||
        atomic_load_explicit(&s->phase, memory_order_acquire) != 2u ||
        startup->journal.phase != FX_STARTUP_RUNNING ||
        startup->journal.error != FX_OK ||
        !startup->journal.owned ||
        atomic_load_explicit(&startup->command, memory_order_acquire) != 0u) {
        return;
    }
    uint64_t now_ms = bp_now_ms();
    if (!now_ms) return;
    if (!s_settled_since_ms) { s_settled_since_ms = now_ms; return; }
    if (now_ms < s_settled_since_ms || (now_ms - s_settled_since_ms) < 3000u) return;
    if (s_tries >= 5u) { s_done = 1u; return; }
    if (s_last_try_ms && now_ms >= s_last_try_ms && (now_ms - s_last_try_ms) < 500u) return;
    if (fx_startup_files_clear_dir_hint) fx_startup_files_clear_dir_hint(&startup->io);
    FxResult dr = fxi_startup_disarm_settled(&startup->journal, &startup->io);
    ++s_tries;
    s_last_try_ms = now_ms;
    if (dr == FX_OK || !startup->journal.owned || dr == FX_INTEGRITY) s_done = 1u;
#else
    (void)s; (void)startup; (void)card_mounted;
#endif
}
