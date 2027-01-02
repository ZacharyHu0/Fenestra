#ifndef FENESTRA_PORT_DEV_INTERNAL_H
#define FENESTRA_PORT_DEV_INTERNAL_H

#include "port_state.h"
#include "fenestra_accounting.h"
#include "fenestra_memory.h"
#include "fenestra_native_namespace.h"
#include "internal/ui_lang_internal.h"

#define FX_NATIVE_DEV_PAGE UINT32_C(0x7004)
#define FXI_DEV_CFG_MAGIC  UINT32_C(0x31564446)
#define FXI_DEV_CFG_VER    UINT32_C(1)
#define FXI_DEV_RING_CAP   128u
#define FXI_DEV_DYN_SLOTS  5u
#define FXI_DEV_DYN_CAP    44u

#define FXI_ROW_DEV_ENTRY  UINT32_C(0x7ffd)
#define FXI_ROW_DEV_MODE   UINT32_C(0x7f80)
#define FXI_ROW_AUTO_USB   UINT32_C(0x7f81)
#define FXI_ROW_DEV_POWER  UINT32_C(0x7f82)
#define FXI_ROW_DEV_SHOTS  UINT32_C(0x7f83)
#define FXI_ROW_DEV_EXPORT UINT32_C(0x7f84)
#define FXI_ROW_DEV_MODS   UINT32_C(0x7f85)
#define FXI_ROW_DEV_MEM    UINT32_C(0x7f86)

enum { FXI_DEV_CSV_IDLE = 0u, FXI_DEV_CSV_SAVING = 1u, FXI_DEV_CSV_OK = 2u, FXI_DEV_CSV_ERR = 3u };
enum { FXI_PWR_NONE = 0u, FXI_PWR_BATTERY = 1u, FXI_PWR_EXTERNAL = 2u };

typedef struct {
    uint32_t magic, version, record_id;
    uint8_t dev_mode, auto_usb;
    uint16_t reserved0;
    uint32_t reserved1, crc32;
} FxiDevCfg;
_Static_assert(sizeof(FxiDevCfg) == 24u, "FxiDevCfg must be 24 bytes");

typedef struct {
    uint32_t uptime_s;
    uint16_t mean_mv, min_mv, shots_delta, total_shots;
    uint32_t lut_delta;
    uint8_t source, pct;
    uint16_t pad;
} FxiDevMinute;

typedef struct {
    FxNativeMenu menu;
    _Atomic uint32_t menu_built, dev_mode, auto_usb, cfg_loaded, cfg_save_pending, csv_req, csv_state, force_sample;
    uint32_t cfg_open_retries, csv_num;
    uint64_t last_sample_s, bucket_start_s;
    uint32_t valid, source, pct, mv, start_pct, start_pct_set, session_min_mv;
    uint32_t total_shots, prev_shots, lut_active, total_lut, prev_lut;
    uint32_t mods_online, mods_fault, fault_err;
    char fault_id[16];
    uint32_t mem_used_k, mem_peak_k, bucket_started, open_mv_sum, open_mv_cnt, open_min_mv, open_shots, open_lut;
    uint32_t minutes_total, ring_head, ring_count;
    FxiDevMinute ring[FXI_DEV_RING_CAP];
    _Atomic uint32_t dyn_bank[FXI_DEV_DYN_SLOTS];
    uint16_t dyn_buf[3][FXI_DEV_DYN_SLOTS][2][FXI_DEV_DYN_CAP];
    uint32_t dyn_len[3][FXI_DEV_DYN_SLOTS][2];
    uint32_t dyn_ready;
    _Alignas(64) uint8_t io_dma[192];
} FxiDevState;

extern FxiDevState g_fxi_dev;
uint32_t fxi_dev_crc32(const uint8_t *data, uint32_t len);
uint64_t fxi_dev_uptime_s(void);
void fxi_dev_cfg_path(char *out, const char *name);
int fxi_dev_publish_all_dyn(void);
void fxi_dev_load_cfg(FxPortState *s);
void fxi_dev_save_cfg(void);
void fxi_dev_export_csv(FxPortState *s);
int fxi_dev_mode_enabled(void);
int fxi_dev_auto_usb_enabled(void);
int fxi_dev_resolve_row_value(FxPortState *s, uint32_t row, int *enabled, uint32_t *val_out);
FxNativePage *fxi_dev_page(FxPortState *s);
void fxi_dev_reset_menu(void);
void fxi_dev_dyn_text(uint32_t slot, uint32_t li, const uint16_t **text, uint32_t *bytes);
void fxi_dev_on_loader_tick(FxPortState *s, int card_mounted, int shutting_down);
void fxi_dev_on_shutdown_cancel(FxPortState *s);
uint32_t fxi_dev_open_action(void *p);
uint32_t fxi_dev_mode_toggle(void *p);
uint32_t fxi_dev_auto_usb_toggle(void *p);
uint32_t fxi_dev_power_refresh_action(void *p);
uint32_t fxi_dev_csv_export_action(void *p);

#endif /* FENESTRA_PORT_DEV_INTERNAL_H */
