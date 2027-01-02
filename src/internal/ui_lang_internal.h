#ifndef FENESTRA_UI_LANG_INTERNAL_H
#define FENESTRA_UI_LANG_INTERNAL_H

#include <stdint.h>

enum {
    FXI_LANG_ZH_CN = 0u,
    FXI_LANG_ZH_TW = 1u,
    FXI_LANG_EN    = 2u
};

#if defined(__GNUC__) || defined(__clang__)
extern __attribute__((weak)) void fxi_ui_set_lang_mode(uint32_t mode);
extern __attribute__((weak)) uint32_t fxi_ui_get_lang_mode(void);
static inline uint32_t fxi_ui_lang_or_en(void) {
    if (!fxi_ui_get_lang_mode) return FXI_LANG_EN;
    uint32_t v = fxi_ui_get_lang_mode();
    return (v <= FXI_LANG_EN) ? v : FXI_LANG_EN;
}
#else
static inline uint32_t fxi_ui_lang_or_en(void) { return FXI_LANG_EN; }
#endif

#endif /* FENESTRA_UI_LANG_INTERNAL_H */
