#include "fenestra_core_runtime.h"
#include "fenestra_port_services.h"
#include "native_translation_impl.h"
#include "fenestra_memory.h"
#include <stdint.h>

enum {
    FXI_PWR_NONE     = 0u,
    FXI_PWR_BATTERY  = 1u,
    FXI_PWR_EXTERNAL = 2u,
};

#if defined(__aarch64__)
#define FXI_ZF_BAT_GET_VA   UINT64_C(0x40e7ed74)
#define FXI_ZF_BAT_PROLOG   UINT32_C(0xf81e0ff4)
#define FXI_ZF_BAT_LEN_INS  UINT32_C(0x52801182)
#define FXI_ZF_LUT_STUB_VA  UINT64_C(0x48100a00)
#define FXI_ZF_LUT_MAGIC    UINT32_C(0x5a465354)

static const uint8_t k_zf_c301_sha[32] = {
    0x68, 0x91, 0xed, 0xd2, 0x2d, 0x9a, 0x40, 0x04,
    0x2e, 0x47, 0x18, 0x48, 0x0d, 0x29, 0x08, 0x26,
    0x82, 0xbb, 0xd1, 0x2a, 0xea, 0x17, 0x2c, 0x51,
    0xf4, 0xf1, 0x64, 0xb9, 0x7f, 0x74, 0xfe, 0x08,
};

static int zf_power_target_ok(void) {
    static uint32_t s_state = 0u;
    if (s_state) return s_state == 1u;
    const FxPortServicesV4 *svc = fx_core_services();
    const FxPortBoardProfile *b = svc ? svc->board : 0;
    if (!b) return 0;
    int match = (b->record_identity == 60301u);
    if (match && svc->nvm) {
        for (uint32_t i = 0u; i < 32u; ++i)
            if (svc->nvm->target_sha256[i] != k_zf_c301_sha[i]) { match = 0; break; }
    }
    if (match &&
        *(const volatile uint32_t *)(uintptr_t)FXI_ZF_BAT_GET_VA == FXI_ZF_BAT_PROLOG &&
        *(const volatile uint32_t *)(uintptr_t)(FXI_ZF_BAT_GET_VA + 0x34u) == FXI_ZF_BAT_LEN_INS) {
        s_state = 1u;
        return 1;
    }
    s_state = 2u;
    return 0;
}

static void decode_bat_words(const uint32_t w[35], uint32_t *valid_out,
                             uint32_t *src_out, uint32_t *pct_out, uint32_t *mv_out) {
    *valid_out = 0u; *src_out = FXI_PWR_NONE; *pct_out = 0u; *mv_out = 0u;
    if ((w[0] & 0xffu) == 0u) return;
    uint32_t mode = w[1];
    if (mode == 3u || mode == 4u) {
        *valid_out = 1u; *src_out = FXI_PWR_EXTERNAL;
        return;
    }
    if (mode == 1u) {
        uint32_t p = w[0x34u / 4u], raw_mv = w[0x38u / 4u];
        if (p <= 100u) {
            *valid_out = 1u; *src_out = FXI_PWR_BATTERY; *pct_out = p;
            *mv_out = (raw_mv >= 4500u && raw_mv <= 9500u) ? raw_mv : 0u;
        }
        return;
    }
    if (mode == 2u || mode == 6u || mode == 7u) {
        uint32_t p1 = w[0x5cu / 4u], p2 = w[0x84u / 4u];
        uint32_t p = (mode == 7u && p2 <= 100u) ? p2 : p1;
        if (mode == 2u && p2 <= 100u && p2 > p) p = p2;
        if (p <= 100u) { *valid_out = 1u; *src_out = FXI_PWR_BATTERY; *pct_out = p; }
    }
}
#endif

int fxi_zf_probe_power(uint32_t *valid_out, uint32_t *src_out,
                       uint32_t *pct_out, uint32_t *mv_out) {
#if defined(__aarch64__)
    if (!zf_power_target_ok()) return 0;
    uint32_t w[35];
    memset(w, 0, sizeof(w));
    ((void (*)(uint32_t *))(uintptr_t)FXI_ZF_BAT_GET_VA)(w);
    decode_bat_words(w, valid_out, src_out, pct_out, mv_out);
    return 1;
#else
    *valid_out = 0u; *src_out = FXI_PWR_NONE; *pct_out = 0u; *mv_out = 0u;
    return 0;
#endif
}

int fxi_zf_probe_lut_shots(int lut_module_loaded, uint32_t *shots_out, uint32_t *lut_out) {
#if defined(__aarch64__)
    if (!lut_module_loaded || !zf_power_target_ok()) return 0;
    if ((fx_translation_probe(FXI_ZF_LUT_STUB_VA, FX_TRANSLATE_EL1_READ) & 1ull) != 0ull)
        return 0;
    const volatile uint32_t *st = (const volatile uint32_t *)(uintptr_t)FXI_ZF_LUT_STUB_VA;
    if (st[0] != FXI_ZF_LUT_MAGIC || st[3] != 1u) return 0;
    if (shots_out) *shots_out = st[0x80u / 4u];
    if (lut_out) *lut_out = st[0x84u / 4u];
    return 1;
#else
    (void)lut_module_loaded; (void)shots_out; (void)lut_out;
    return 0;
#endif
}
