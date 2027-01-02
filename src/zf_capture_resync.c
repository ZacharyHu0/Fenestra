#include "fenestra_core_runtime.h"
#include "fenestra_port_services.h"
#include "native_translation_impl.h"
#include <stdint.h>

/* Nikon Zf C 3.01 post-Virtual-NVM-replay CaptureStateControlService resync.
 * Virtual NVM replays B_0010 via raw memcpy after InitializeFastBoot has
 * already snapshotted internal SPI Flash NVM into CaptureStateControlService's
 * cache (0x0a03cd0770..0x0a03cd07a3). Once (get_boot_flags() & 7) == 7 and
 * init_flag == 1, reconcile those 13 cached words on the single Loader thread
 * so stale Inhibit 0x40 is cleared and mechanical/electronic shutter release. */
static const uint8_t k_zf_c301_sha256[32] = {
    0x68, 0x91, 0xed, 0xd2, 0x2d, 0x9a, 0x40, 0x04,
    0x2e, 0x47, 0x18, 0x48, 0x0d, 0x29, 0x08, 0x26,
    0x82, 0xbb, 0xd1, 0x2a, 0xea, 0x17, 0x2c, 0x51,
    0xf4, 0xf1, 0x64, 0xb9, 0x7f, 0x74, 0xfe, 0x08,
};

enum {
    ZF_CS_WATCH_VA      = 0x0a02ae4718ULL,
    ZF_CS_WATCH_COUNT   = 14u,
    ZF_CS_WATCH_STRIDE  = 0x18u,
    ZF_CS_CACHE_PIDS_VA = 0x0a02ae4940ULL,
    ZF_CS_CACHE_VALS_VA = 0x0a03cd0770ULL,
    ZF_CS_CACHE_COUNT   = 13u,
    ZF_CS_INIT_FLAG_VA  = 0x0a03cd09c9ULL,
    ZF_CS_INHIBIT_VA    = 0x0a03cd8ec4ULL,
    ZF_XIP_LO           = 0x40160000ULL,
    ZF_XIP_HI           = 0x44ce0000ULL,
};

#if defined(__aarch64__)
static const FxPortNvmSpec *zf_nvm_spec(void) {
    const FxPortServicesV4 *svc = fx_core_services();
    return svc ? svc->nvm : 0;
}

static uint64_t zf_now_ms(void) {
    uint64_t ticks = 0u, freq = 0u;
    __asm__ volatile("isb; mrs %0, cntpct_el0; mrs %1, cntfrq_el0" : "=&r"(ticks), "=r"(freq));
    if (!freq || freq > UINT64_MAX / 1000u) return 0u;
    return (ticks / freq) * 1000u + ((ticks % freq) * 1000u) / freq;
}

static int zf_c301_target_match(const FxPortNvmSpec *sp) {
    if (!sp) return 0;
    for (uint32_t i = 0u; i < 32u; ++i)
        if (sp->target_sha256[i] != k_zf_c301_sha256[i]) return 0;
    return 1;
}

static int zf_ram_readable(const FxPortNvmSpec *sp, uint64_t addr, uint32_t bytes) {
    if (!sp || !addr || !bytes || addr > UINT64_MAX - bytes) return 0;
    for (uint64_t at = addr; at < addr + bytes; ) {
        uint64_t par = fx_translation_probe((uintptr_t)at, FX_TRANSLATE_EL1_READ);
        uint64_t pa = par & UINT64_C(0x0000fffffffff000);
        if ((par & 1u) || pa < sp->ram_lo || pa >= sp->ram_hi) return 0;
        uint64_t step = 4096u - (at & 4095u);
        if (step > (addr + bytes) - at) step = (addr + bytes) - at;
        at += step;
    }
    return 1;
}

static void zf_enqueue_watch_posts(uint32_t pid, uint64_t enqueued[ZF_CS_WATCH_COUNT],
                                   uint32_t *enq_cnt,
                                   void (*enqueue_post)(uint64_t, uint64_t, uint32_t)) {
    for (uint32_t j = 0u; j < ZF_CS_WATCH_COUNT; ++j) {
        uint64_t row = ZF_CS_WATCH_VA + (uint64_t)j * ZF_CS_WATCH_STRIDE;
        if (*(const volatile uint32_t *)(uintptr_t)row != pid) continue;
        uint64_t post_fn = *(const volatile uint64_t *)(uintptr_t)(row + 8u);
        if (post_fn < ZF_XIP_LO || post_fn >= ZF_XIP_HI || (post_fn & 3u) != 0u) continue;
        int dup = 0;
        for (uint32_t k = 0u; k < *enq_cnt; ++k)
            if (enqueued[k] == post_fn) { dup = 1; break; }
        if (!dup && *enq_cnt < ZF_CS_WATCH_COUNT) {
            enqueued[(*enq_cnt)++] = post_fn;
            enqueue_post(post_fn, 0u, 0u);
        }
    }
}

static void zf_c301_reconcile_capture_state(const FxPortNvmSpec *sp) {
    if (!zf_ram_readable(sp, ZF_CS_WATCH_VA, ZF_CS_WATCH_COUNT * ZF_CS_WATCH_STRIDE)) return;
    uint32_t (*ds_get_raw)(uint32_t, uint32_t *) =
        (uint32_t (*)(uint32_t, uint32_t *))(uintptr_t)UINT64_C(0x40fdbc88);
    void (*enqueue_post)(uint64_t, uint64_t, uint32_t) =
        (void (*)(uint64_t, uint64_t, uint32_t))(uintptr_t)UINT64_C(0x40f9a10c);
    void (*enqueue_eval)(uint64_t, uint64_t, uint32_t) =
        (void (*)(uint64_t, uint64_t, uint32_t))(uintptr_t)UINT64_C(0x40f9a240);
    uint64_t enqueued[ZF_CS_WATCH_COUNT];
    uint32_t enq_cnt = 0u, mismatch = 0u;
    for (uint32_t i = 0u; i < ZF_CS_CACHE_COUNT; ++i) {
        uint32_t pid = *(const volatile uint32_t *)(uintptr_t)(ZF_CS_CACHE_PIDS_VA + (uint64_t)i * 4u);
        uint32_t cached = *(const volatile uint32_t *)(uintptr_t)(ZF_CS_CACHE_VALS_VA + (uint64_t)i * 4u);
        uint32_t cur = 0u;
        if (!(ds_get_raw(pid, &cur) & 1u) || cur == cached) continue;
        mismatch = 1u;
        zf_enqueue_watch_posts(pid, enqueued, &enq_cnt, enqueue_post);
    }
    uint32_t inh0 = *(const volatile uint32_t *)(uintptr_t)ZF_CS_INHIBIT_VA;
    if (mismatch || (inh0 & 1u) != 0u)
        enqueue_eval(UINT64_C(0x40f7333c), 0u, 0u);
}

static int zf_c301_cache_mismatch(void) {
    uint32_t (*ds_get_raw)(uint32_t, uint32_t *) =
        (uint32_t (*)(uint32_t, uint32_t *))(uintptr_t)UINT64_C(0x40fdbc88);
    for (uint32_t i = 0u; i < ZF_CS_CACHE_COUNT; ++i) {
        uint32_t pid = *(const volatile uint32_t *)(uintptr_t)(ZF_CS_CACHE_PIDS_VA + (uint64_t)i * 4u);
        uint32_t cached = *(const volatile uint32_t *)(uintptr_t)(ZF_CS_CACHE_VALS_VA + (uint64_t)i * 4u);
        uint32_t cur = 0u;
        if ((ds_get_raw(pid, &cur) & 1u) && cur != cached) return 1;
    }
    return 0;
}
#endif

void fxi_zf_c301_poll_capture_state_settle(void) {
#if defined(__aarch64__)
    static uint32_t s_post_ready_checks = 0u;
    static uint32_t s_pre_ready_waits = 0u;
    static uint64_t s_last_check_ms = 0u;
    if (s_post_ready_checks >= 5u || s_pre_ready_waits >= 100u) return;
    const FxPortNvmSpec *sp = zf_nvm_spec();
    if (!zf_c301_target_match(sp)) { s_post_ready_checks = 5u; return; }
    uint64_t now = zf_now_ms();
    if (s_last_check_ms && now >= s_last_check_ms && (now - s_last_check_ms) < 100u) return;
    s_last_check_ms = now;
    uint32_t (*get_boot_flags)(void) =
        (uint32_t (*)(void))(uintptr_t)UINT64_C(0x40e8a180);
    if ((get_boot_flags() & 7u) != 7u ||
        !zf_ram_readable(sp, ZF_CS_INIT_FLAG_VA, 1u) ||
        !zf_ram_readable(sp, ZF_CS_CACHE_PIDS_VA, ZF_CS_CACHE_COUNT * 4u) ||
        !zf_ram_readable(sp, ZF_CS_CACHE_VALS_VA, ZF_CS_CACHE_COUNT * 4u) ||
        !zf_ram_readable(sp, ZF_CS_INHIBIT_VA, 4u) ||
        *(const volatile uint8_t *)(uintptr_t)ZF_CS_INIT_FLAG_VA != 1u) {
        ++s_pre_ready_waits;
        return;
    }
    uint32_t inh0 = *(const volatile uint32_t *)(uintptr_t)ZF_CS_INHIBIT_VA;
    if (!zf_c301_cache_mismatch() && (inh0 & 1u) == 0u) {
        s_post_ready_checks = 5u;
        return;
    }
    zf_c301_reconcile_capture_state(sp);
    ++s_post_ready_checks;
#endif
}
