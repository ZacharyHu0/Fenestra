#include "port_dev_internal.h"
#include "fenestra_resources.h"

extern __attribute__((weak)) int fxi_zf_probe_power(uint32_t *valid_out, uint32_t *src_out, uint32_t *pct_out, uint32_t *mv_out);
extern __attribute__((weak)) int fxi_zf_probe_lut_shots(int lut_module_loaded, uint32_t *shots_out, uint32_t *lut_out);

FxiDevState g_fxi_dev;

int fxi_dev_mode_enabled(void) { return atomic_load_explicit(&g_fxi_dev.dev_mode, memory_order_acquire) != 0u; }
int fxi_dev_auto_usb_enabled(void) { return atomic_load_explicit(&g_fxi_dev.auto_usb, memory_order_acquire) != 0u; }
int fxi_dev_resolve_row_value(FxPortState *s, uint32_t row, int *enabled, uint32_t *val_out) {
    int sd = fx_startup_service_shutting_down(fx_port_core_startup(s));
    if (row == FXI_ROW_DEV_MODE) { *enabled = !sd; *val_out = FX_PORT_TEXT_BASE + (fxi_dev_mode_enabled() ? 14u : 15u); return 1; }
    if (row == FXI_ROW_AUTO_USB) { *enabled = fxi_dev_mode_enabled() && !sd; *val_out = FX_PORT_TEXT_BASE + (fxi_dev_auto_usb_enabled() ? 14u : 15u); return 1; }
    if (row == FXI_ROW_DEV_POWER) { *enabled = 1; *val_out = FX_PORT_TEXT_BASE + 35u; return 1; }
    if (row == FXI_ROW_DEV_SHOTS) { *enabled = 1; *val_out = FX_PORT_TEXT_BASE + 36u; return 1; }
    if (row == FXI_ROW_DEV_EXPORT) { *enabled = fxi_dev_mode_enabled() && !sd; *val_out = FX_PORT_TEXT_BASE + 37u; return 1; }
    if (row == FXI_ROW_DEV_MODS) { *enabled = 0; *val_out = FX_PORT_TEXT_BASE + 38u; return 1; }
    if (row == FXI_ROW_DEV_MEM) { *enabled = 0; *val_out = FX_PORT_TEXT_BASE + 39u; return 1; }
    return 0;
}
FxNativePage *fxi_dev_page(FxPortState *s) { (void)s; return atomic_load_explicit(&g_fxi_dev.menu_built, memory_order_acquire) ? &g_fxi_dev.menu.page : 0; }
void fxi_dev_reset_menu(void) { atomic_store_explicit(&g_fxi_dev.menu_built, 0u, memory_order_release); memset(&g_fxi_dev.menu, 0, sizeof(g_fxi_dev.menu)); }

void fxi_dev_dyn_text(uint32_t slot, uint32_t li, const uint16_t **text, uint32_t *bytes) {
    static const uint16_t dash[] = u"--";
    if (slot >= FXI_DEV_DYN_SLOTS || li > FXI_LANG_EN || !g_fxi_dev.dyn_ready) { *text = dash; *bytes = sizeof(dash) - 2u; return; }
    uint32_t bank = atomic_load_explicit(&g_fxi_dev.dyn_bank[slot], memory_order_acquire) & 1u;
    uint32_t len = g_fxi_dev.dyn_len[li][slot][bank];
    if (!len || len >= FXI_DEV_DYN_CAP) { *text = dash; *bytes = sizeof(dash) - 2u; return; }
    *text = g_fxi_dev.dyn_buf[li][slot][bank]; *bytes = len * 2u;
}

static uint32_t u16_str(uint16_t *dst, uint32_t pos, const uint16_t *s) {
    while (*s && pos + 1u < FXI_DEV_DYN_CAP) dst[pos++] = *s++;
    dst[pos] = 0u; return pos;
}
static uint32_t u16_asc(uint16_t *dst, uint32_t pos, const char *s) {
    while (*s && pos + 1u < FXI_DEV_DYN_CAP) { uint8_t ch = (uint8_t)*s++; dst[pos++] = (ch == 0x6au) ? 0x4au : ch; }
    dst[pos] = 0u; return pos;
}
static uint32_t u16_u32(uint16_t *dst, uint32_t pos, uint32_t v) {
    char tmp[12]; uint32_t n = 0u;
    if (!v) { if (pos + 1u < FXI_DEV_DYN_CAP) dst[pos++] = '0'; dst[pos] = 0u; return pos; }
    while (v && n < 12u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (n && pos + 1u < FXI_DEV_DYN_CAP) dst[pos++] = (uint8_t)tmp[--n];
    dst[pos] = 0u; return pos;
}
static uint32_t u16_mv(uint16_t *dst, uint32_t pos, uint32_t mv) {
    pos = u16_u32(dst, pos, mv / 1000u); pos = u16_asc(dst, pos, ".");
    uint32_t c = (mv % 1000u) / 10u;
    if (c < 10u) pos = u16_asc(dst, pos, "0");
    return u16_asc(dst, u16_u32(dst, pos, c), "V");
}
static void copy_short_id(char *dst, const char *src) {
    uint32_t i = 0u;
    if (src) while (src[i] && i < 15u) { dst[i] = src[i]; ++i; }
    dst[i] = '\0';
}

static uint32_t fmt_power(uint32_t li, uint16_t *out) {
    if (!g_fxi_dev.valid || g_fxi_dev.source == FXI_PWR_NONE) return u16_asc(out, 0u, "--");
    if (g_fxi_dev.source == FXI_PWR_EXTERNAL) {
        if (li == FXI_LANG_ZH_CN) return u16_str(out, 0u, u"外接供电");
        if (li == FXI_LANG_ZH_TW) return u16_str(out, 0u, u"外接供電");
        return u16_asc(out, 0u, "Ext Power");
    }
    uint32_t p = g_fxi_dev.mv ? u16_asc(out, u16_mv(out, 0u, g_fxi_dev.mv), " ") : 0u;
    p = u16_asc(out, u16_u32(out, p, g_fxi_dev.pct), "%");
    if (g_fxi_dev.minutes_total >= 1u && g_fxi_dev.start_pct_set) {
        uint32_t up = g_fxi_dev.pct >= g_fxi_dev.start_pct;
        p = u16_asc(out, p, up ? " +" : " -");
        p = u16_u32(out, p, up ? (g_fxi_dev.pct - g_fxi_dev.start_pct) : (g_fxi_dev.start_pct - g_fxi_dev.pct));
        p = u16_asc(out, u16_u32(out, u16_asc(out, p, "%/"), g_fxi_dev.minutes_total), "m");
    }
    return p;
}

static uint32_t fmt_shots(uint32_t li, uint16_t *out) {
    uint32_t p = 0u;
    if (g_fxi_dev.lut_active) {
        p = u16_u32(out, p, g_fxi_dev.total_shots);
        p = (li == FXI_LANG_ZH_CN) ? u16_str(out, p, u"张") : (li == FXI_LANG_ZH_TW) ? u16_str(out, p, u"張") : u16_asc(out, p, "sh");
    } else {
        p = (li == FXI_LANG_ZH_CN) ? u16_str(out, p, u"LUT未启用") : (li == FXI_LANG_ZH_TW) ? u16_str(out, p, u"LUT未啟用") : u16_asc(out, p, "LUT Off");
    }
    if (g_fxi_dev.session_min_mv) {
        p = (li == FXI_LANG_EN) ? u16_asc(out, p, " Min ") : u16_str(out, p, u" 最低");
        p = u16_mv(out, p, g_fxi_dev.session_min_mv);
    }
    return p;
}

static uint32_t fmt_csv(uint32_t li, uint16_t *out) {
    uint32_t cst = atomic_load_explicit(&g_fxi_dev.csv_state, memory_order_acquire);
    if (cst == FXI_DEV_CSV_SAVING) return (li == FXI_LANG_ZH_CN) ? u16_str(out, 0u, u"保存中") : (li == FXI_LANG_ZH_TW) ? u16_str(out, 0u, u"儲存中") : u16_asc(out, 0u, "Saving");
    if (cst == FXI_DEV_CSV_OK && g_fxi_dev.csv_num) {
        uint32_t n = g_fxi_dev.csv_num, p = u16_asc(out, 0u, "POWR_");
        if (n < 100u) p = u16_asc(out, p, "0");
        if (n < 10u) p = u16_asc(out, p, "0");
        return u16_asc(out, u16_u32(out, p, n), ".CSV");
    }
    if (cst == FXI_DEV_CSV_ERR) return (li == FXI_LANG_ZH_CN) ? u16_str(out, 0u, u"保存错误") : (li == FXI_LANG_ZH_TW) ? u16_str(out, 0u, u"儲存錯誤") : u16_asc(out, 0u, "Error");
    return (li == FXI_LANG_ZH_CN) ? u16_str(out, 0u, u"按OK保存") : (li == FXI_LANG_ZH_TW) ? u16_str(out, 0u, u"按OK儲存") : u16_asc(out, 0u, "Press OK");
}

static uint32_t fmt_slot(uint32_t slot, uint32_t li, uint16_t *out) {
    out[0] = 0u;
    if (slot == 0u) return fmt_power(li, out);
    if (slot == 1u) return fmt_shots(li, out);
    if (slot == 2u) return fmt_csv(li, out);
    if (slot == 3u) {
        if (g_fxi_dev.mods_fault && g_fxi_dev.fault_id[0]) {
            uint32_t p = u16_asc(out, u16_u32(out, 0u, g_fxi_dev.mods_online), "/");
            p = u16_asc(out, u16_u32(out, p, g_fxi_dev.mods_fault), " ");
            return u16_u32(out, u16_asc(out, u16_asc(out, p, g_fxi_dev.fault_id), ":"), g_fxi_dev.fault_err);
        }
        uint32_t p = u16_u32(out, 0u, g_fxi_dev.mods_online);
        p = (li == FXI_LANG_ZH_CN) ? u16_str(out, p, u" 在线 / ") : (li == FXI_LANG_ZH_TW) ? u16_str(out, p, u" 在線 / ") : u16_asc(out, p, " On / ");
        p = u16_u32(out, p, g_fxi_dev.mods_fault);
        return (li == FXI_LANG_ZH_CN) ? u16_str(out, p, u" 错误") : (li == FXI_LANG_ZH_TW) ? u16_str(out, p, u" 錯誤") : u16_asc(out, p, " Err");
    }
    uint32_t p = (li == FXI_LANG_EN) ? 0u : u16_str(out, 0u, u"已用 ");
    p = u16_u32(out, p, g_fxi_dev.mem_used_k);
    p = (li == FXI_LANG_EN) ? u16_asc(out, p, "K / Pk ") : u16_str(out, p, u"K / 峰值 ");
    return u16_asc(out, u16_u32(out, p, g_fxi_dev.mem_peak_k), "K");
}

int fxi_dev_publish_all_dyn(void) {
    int changed = 0;
    for (uint32_t slot = 0u; slot < FXI_DEV_DYN_SLOTS; ++slot) {
        uint32_t cur = atomic_load_explicit(&g_fxi_dev.dyn_bank[slot], memory_order_relaxed) & 1u, next = cur ^ 1u;
        int sc = !g_fxi_dev.dyn_ready;
        for (uint32_t li = 0u; li < 3u; ++li) {
            uint32_t len = fmt_slot(slot, li, g_fxi_dev.dyn_buf[li][slot][next]);
            g_fxi_dev.dyn_len[li][slot][next] = len;
            if (!sc && (len != g_fxi_dev.dyn_len[li][slot][cur] ||
                memcmp(g_fxi_dev.dyn_buf[li][slot][next], g_fxi_dev.dyn_buf[li][slot][cur], (size_t)(len + 1u) * 2u) != 0))
                sc = 1;
        }
        if (sc) { atomic_store_explicit(&g_fxi_dev.dyn_bank[slot], next, memory_order_release); changed = 1; }
    }
    g_fxi_dev.dyn_ready = 1u;
    return changed;
}

static void sample_ring_bucket(uint64_t now_s, int new_sec, uint32_t d_shots, uint32_t d_lut) {
    if (!g_fxi_dev.bucket_started) { g_fxi_dev.bucket_started = 1u; g_fxi_dev.bucket_start_s = now_s; }
    if (g_fxi_dev.valid && g_fxi_dev.source == FXI_PWR_BATTERY && g_fxi_dev.mv) {
        if (new_sec) { g_fxi_dev.open_mv_sum += g_fxi_dev.mv; ++g_fxi_dev.open_mv_cnt; }
        if (!g_fxi_dev.open_min_mv || g_fxi_dev.mv < g_fxi_dev.open_min_mv) g_fxi_dev.open_min_mv = g_fxi_dev.mv;
    }
    g_fxi_dev.open_shots += d_shots; g_fxi_dev.open_lut += d_lut;
    if (now_s < g_fxi_dev.bucket_start_s || (now_s - g_fxi_dev.bucket_start_s) < UINT64_C(60)) return;
    uint64_t em = (now_s - g_fxi_dev.bucket_start_s) / UINT64_C(60);
    FxiDevMinute *sl = &g_fxi_dev.ring[g_fxi_dev.ring_head];
    sl->uptime_s = (uint32_t)now_s; sl->source = (uint8_t)g_fxi_dev.source; sl->pct = (uint8_t)g_fxi_dev.pct;
    sl->mean_mv = g_fxi_dev.open_mv_cnt ? (uint16_t)(g_fxi_dev.open_mv_sum / g_fxi_dev.open_mv_cnt) : 0u;
    sl->min_mv = (uint16_t)g_fxi_dev.open_min_mv;
    sl->shots_delta = (uint16_t)(g_fxi_dev.open_shots > 65535u ? 65535u : g_fxi_dev.open_shots);
    sl->total_shots = (uint16_t)(g_fxi_dev.total_shots > 65535u ? 65535u : g_fxi_dev.total_shots);
    sl->lut_delta = g_fxi_dev.open_lut;
    g_fxi_dev.ring_head = (g_fxi_dev.ring_head + 1u) % FXI_DEV_RING_CAP;
    if (g_fxi_dev.ring_count < FXI_DEV_RING_CAP) ++g_fxi_dev.ring_count;
    g_fxi_dev.minutes_total += (uint32_t)em; g_fxi_dev.bucket_start_s += em * UINT64_C(60);
    g_fxi_dev.open_mv_sum = g_fxi_dev.open_mv_cnt = g_fxi_dev.open_min_mv = g_fxi_dev.open_shots = g_fxi_dev.open_lut = 0u;
}

static void sample_module_counts(FxPortState *s) {
    uint32_t online = 0u, fault = 0u, ferr = 0u; char fid[16]; fid[0] = '\0';
    uint32_t mc = atomic_load_explicit(&s->modules, memory_order_acquire);
    fx_port_slot_read_enter(s);
    for (uint32_t i = 0u; i < mc; ++i) {
        FxResident *res = fx_port_slot_resident(s, i);
        if (res) {
            uint32_t ph = fx_resident_phase(res);
            if (ph == FX_RESIDENT_RUNNING) ++online;
            else if (ph == FX_RESIDENT_FAULT && (++fault, !fid[0])) { copy_short_id(fid, fx_resident_identity(res)); ferr = (uint32_t)fx_resident_error(res); }
            continue;
        }
        FxPortModuleWorker *w = fx_port_slot_worker(s, i);
        if (w) {
            uint32_t ph = fx_port_worker_phase(w);
            if (ph == FX_PORT_WORKER_ACTIVE || ph == FX_PORT_WORKER_FINISHED) ++online;
            else if (ph == FX_PORT_WORKER_FAULT && (++fault, !fid[0])) { copy_short_id(fid, fx_port_worker_identity(w)); ferr = fx_port_worker_error(w); }
            continue;
        }
        if (s->finished) {
            uint32_t rf = atomic_load_explicit(&s->finished[i].ready, memory_order_acquire);
            if (rf == 1u) ++online;
            else if (rf == 2u && (++fault, !fid[0])) { copy_short_id(fid, s->finished[i].id); ferr = s->finished[i].final_error; }
        }
    }
    fx_port_slot_read_leave(s);
    g_fxi_dev.mods_online = online; g_fxi_dev.mods_fault = fault; g_fxi_dev.fault_err = ferr; memcpy(g_fxi_dev.fault_id, fid, sizeof(fid));
}

static void dev_sample_telemetry(FxPortState *s, uint64_t now_s, int new_sec) {
    uint32_t valid = 0u, src = FXI_PWR_NONE, pct = 0u, mv = 0u;
    if (fxi_zf_probe_power) (void)fxi_zf_probe_power(&valid, &src, &pct, &mv);
    g_fxi_dev.valid = valid; g_fxi_dev.source = src;
    if (valid && src == FXI_PWR_BATTERY) {
        g_fxi_dev.pct = pct; g_fxi_dev.mv = mv;
        if (!g_fxi_dev.start_pct_set) { g_fxi_dev.start_pct = pct; g_fxi_dev.start_pct_set = 1u; }
        if (mv && (!g_fxi_dev.session_min_mv || mv < g_fxi_dev.session_min_mv)) g_fxi_dev.session_min_mv = mv;
    } else g_fxi_dev.mv = 0u;
    int lut_mod = fx_port_module_loaded("zflut") || fx_port_module_loaded("zf-photo-lut");
    uint32_t cs = g_fxi_dev.total_shots, cl = g_fxi_dev.total_lut;
    int lut_on = (fxi_zf_probe_lut_shots && fxi_zf_probe_lut_shots(lut_mod, &cs, &cl)) ? 1 : 0;
    g_fxi_dev.lut_active = (uint32_t)lut_on;
    uint32_t ds = (lut_on && cs >= g_fxi_dev.prev_shots) ? (cs - g_fxi_dev.prev_shots) : 0u;
    uint32_t dl = (lut_on && cl >= g_fxi_dev.prev_lut) ? (cl - g_fxi_dev.prev_lut) : 0u;
    if (lut_on) { g_fxi_dev.prev_shots = g_fxi_dev.total_shots = cs; g_fxi_dev.prev_lut = g_fxi_dev.total_lut = cl; }
    sample_ring_bucket(now_s, new_sec, ds, dl);
    sample_module_counts(s);
    FxSharedAccounts *acc = fx_port_core_accounts(s);
    if (acc && atomic_load_explicit(&acc->ready, memory_order_acquire)) {
        FxAccountInfo info; fx_account_info(&acc->state, &info);
        g_fxi_dev.mem_used_k = (uint32_t)(info.used / 1024u); g_fxi_dev.mem_peak_k = (uint32_t)(info.peak / 1024u);
    }
    const FxPortHal *hal = fx_port_hal();
    if (fxi_dev_publish_all_dyn() && hal && hal->ui.current_page &&
        atomic_load_explicit(&g_fxi_dev.menu_built, memory_order_acquire) &&
        hal->ui.current_page() == &g_fxi_dev.menu.page)
        fx_port_refresh_core(s);
}

void fxi_dev_on_loader_tick(FxPortState *s, int card_mounted, int shutting_down) {
    if (!s || shutting_down) return;
    if (card_mounted && atomic_load_explicit(&s->boot_settled, memory_order_acquire)) {
        if (!atomic_load_explicit(&g_fxi_dev.cfg_loaded, memory_order_acquire)) fxi_dev_load_cfg(s);
        if (atomic_exchange_explicit(&g_fxi_dev.cfg_save_pending, 0u, memory_order_acq_rel)) fxi_dev_save_cfg();
        if (atomic_exchange_explicit(&g_fxi_dev.csv_req, 0u, memory_order_acq_rel)) fxi_dev_export_csv(s);
    }
    uint64_t now_s = fxi_dev_uptime_s();
    uint32_t force = atomic_exchange_explicit(&g_fxi_dev.force_sample, 0u, memory_order_acq_rel);
    int new_sec = (!g_fxi_dev.dyn_ready || now_s != g_fxi_dev.last_sample_s);
    if (force || new_sec) { if (new_sec) g_fxi_dev.last_sample_s = now_s; dev_sample_telemetry(s, now_s, new_sec); }
}

void fxi_dev_on_shutdown_cancel(FxPortState *s) {
    if (s && fxi_dev_mode_enabled() && fxi_dev_auto_usb_enabled() && fx_port_menu_ptp_active())
        fx_port_ptp_set_enabled(s, 1);
}

static void dev_wake_loader(FxPortState *s) {
    FxWorkerWait *lw = s ? fx_port_core_loader_wait(s) : 0;
    if (lw && atomic_load_explicit(&lw->initialized, memory_order_acquire) == 1u) fx_worker_wait_signal(lw);
}

uint32_t fxi_dev_open_action(void *p) { (void)p; atomic_store_explicit(&g_fxi_dev.force_sample, 1u, memory_order_release); dev_wake_loader(fx_port_state()); return 1u; }
uint32_t fxi_dev_power_refresh_action(void *p) { return fxi_dev_open_action(p); }

uint32_t fxi_dev_mode_toggle(void *p) {
    (void)p; FxPortState *s = fx_port_state();
    if (!s || fx_startup_service_shutting_down(fx_port_core_startup(s))) return 1u;
    uint32_t next = fxi_dev_mode_enabled() ? 0u : 1u;
    atomic_store_explicit(&g_fxi_dev.dev_mode, next, memory_order_release);
    if (!next) fx_port_ptp_set_enabled(s, 0);
    else if (fxi_dev_auto_usb_enabled() && fx_port_menu_ptp_active()) fx_port_ptp_set_enabled(s, 1);
    atomic_store_explicit(&g_fxi_dev.cfg_save_pending, 1u, memory_order_release);
    dev_wake_loader(s); fx_port_refresh_core(s); return 1u;
}

uint32_t fxi_dev_auto_usb_toggle(void *p) {
    (void)p; FxPortState *s = fx_port_state();
    if (!s || !fxi_dev_mode_enabled() || fx_startup_service_shutting_down(fx_port_core_startup(s))) return 1u;
    uint32_t next = fxi_dev_auto_usb_enabled() ? 0u : 1u;
    atomic_store_explicit(&g_fxi_dev.auto_usb, next, memory_order_release);
    if (next && fx_port_menu_ptp_active()) fx_port_ptp_set_enabled(s, 1);
    atomic_store_explicit(&g_fxi_dev.cfg_save_pending, 1u, memory_order_release);
    dev_wake_loader(s); fx_port_refresh_core(s); return 1u;
}

uint32_t fxi_dev_csv_export_action(void *p) {
    (void)p; FxPortState *s = fx_port_state();
    if (!s || !fxi_dev_mode_enabled() || fx_startup_service_shutting_down(fx_port_core_startup(s))) return 1u;
    if (atomic_load_explicit(&g_fxi_dev.csv_state, memory_order_acquire) == FXI_DEV_CSV_SAVING) return 1u;
    atomic_store_explicit(&g_fxi_dev.csv_state, FXI_DEV_CSV_SAVING, memory_order_release);
    atomic_store_explicit(&g_fxi_dev.csv_req, 1u, memory_order_release);
    (void)fxi_dev_publish_all_dyn(); dev_wake_loader(s); fx_port_refresh_core(s); return 1u;
}
