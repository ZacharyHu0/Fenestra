#include "port_dev_internal.h"
#include "fenestra_zf_stream.h"
#include "fxi_zf_dma_clean.h"

uint32_t fxi_dev_crc32(const uint8_t *data, uint32_t len) {
    uint32_t crc = UINT32_C(0xffffffff);
    for (uint32_t i = 0u; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        for (uint32_t b = 0u; b < 8u; ++b)
            crc = (crc >> 1u) ^ (UINT32_C(0xedb88320) & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

uint64_t fxi_dev_uptime_s(void) {
#if defined(__aarch64__)
    uint64_t cnt = 0u, hz = 0u;
    __asm__ volatile("mrs %0,cntpct_el0; mrs %1,cntfrq_el0" : "=r"(cnt), "=r"(hz));
    return hz ? (cnt / hz) : 0u;
#else
    return 0u;
#endif
}

void fxi_dev_cfg_path(char *out, const char *name) {
    out[0] = fx_port_active_drive();
    out[1] = ':';
    out[2] = '\\';
    memcpy(out + 3u, "FENESTRA\\", 9u);
    uint32_t i = 0u;
    while (name[i] && i < 20u) { out[12u + i] = name[i]; ++i; }
    out[12u + i] = '\0';
}

static void dev_cinv64(void *p) {
#if defined(__aarch64__)
    uintptr_t a = (uintptr_t)p & ~(uintptr_t)63u;
    __asm__ volatile("dsb sy; dc civac, %0; dsb sy" :: "r"(a) : "memory");
#else
    (void)p;
#endif
}

void fxi_dev_load_cfg(FxPortState *s) {
    const FxPortBoardProfile *b = fx_port_board();
    if (!b || !b->card_read || !b->card_close) return;
    char path[40];
    fxi_dev_cfg_path(path, "DEV.CFG");
    int32_t fd = fx_port_raw_card_open(path, 0u, 0u);
    if (fd < 0) {
        uint32_t err = (uint32_t)fd;
        if (err == UINT32_C(0x80000010) || err == UINT32_C(0x80001001)) {
            atomic_store_explicit(&g_fxi_dev.dev_mode, 0u, memory_order_release);
            atomic_store_explicit(&g_fxi_dev.auto_usb, 0u, memory_order_release);
            atomic_store_explicit(&g_fxi_dev.cfg_loaded, 1u, memory_order_release);
        } else if (++g_fxi_dev.cfg_open_retries >= 10u) {
            atomic_store_explicit(&g_fxi_dev.cfg_loaded, 1u, memory_order_release);
        }
        return;
    }
    uint8_t *io_buf = g_fxi_dev.io_dma + 64u;
    memset(io_buf, 0, 64u); dev_cinv64(io_buf);
    FxZfIo io; fxi_zf_io_begin(&io, (FxZfRead)b->card_read, (FxZfWrite)b->card_write, b->card_read_max);
    uint32_t got = 0u, rrc = fxi_zf_io_read(&io, fd, 0u, io_buf, (uint32_t)sizeof(FxiDevCfg), &got);
    dev_cinv64(io_buf);
    (void)FX_PORT_FN(b->card_close, uint32_t (*)(int32_t))(fd);
    if (rrc != 0u) { if (++g_fxi_dev.cfg_open_retries >= 10u) atomic_store_explicit(&g_fxi_dev.cfg_loaded, 1u, memory_order_release); return; }
    atomic_store_explicit(&g_fxi_dev.cfg_loaded, 1u, memory_order_release);
    FxiDevCfg cfg; memcpy(&cfg, io_buf, sizeof(cfg));
    int ok = (got == (uint32_t)sizeof(FxiDevCfg) && cfg.magic == FXI_DEV_CFG_MAGIC && cfg.version == FXI_DEV_CFG_VER &&
              cfg.record_id == b->record_identity && cfg.crc32 == fxi_dev_crc32(io_buf, 20u) &&
              cfg.dev_mode <= 1u && cfg.auto_usb <= 1u);
    atomic_store_explicit(&g_fxi_dev.dev_mode, (ok && cfg.dev_mode) ? 1u : 0u, memory_order_release);
    atomic_store_explicit(&g_fxi_dev.auto_usb, (ok && cfg.auto_usb) ? 1u : 0u, memory_order_release);
    if (ok && cfg.dev_mode && cfg.auto_usb && fx_port_menu_ptp_active()) fx_port_ptp_set_enabled(s, 1);
    fx_port_refresh_core(s);
}

void fxi_dev_save_cfg(void) {
    const FxPortBoardProfile *b = fx_port_board();
    if (!b || !b->card_read || !b->card_write || !b->card_close) return;
    FxiDevCfg cfg; memset(&cfg, 0, sizeof(cfg));
    cfg.magic = FXI_DEV_CFG_MAGIC; cfg.version = FXI_DEV_CFG_VER; cfg.record_id = b->record_identity;
    cfg.dev_mode = fxi_dev_mode_enabled() ? 1u : 0u; cfg.auto_usb = fxi_dev_auto_usb_enabled() ? 1u : 0u;
    cfg.crc32 = fxi_dev_crc32((const uint8_t *)&cfg, 20u);
    char tmp[40], dst[40]; fxi_dev_cfg_path(tmp, "_DEVCFG.TMP"); fxi_dev_cfg_path(dst, "DEV.CFG");
    (void)fx_port_raw_card_unlink(tmp);
    int32_t fd = fx_port_raw_card_open(tmp, UINT32_C(0x101), 0u);
    if (fd < 0) return;
    uint8_t *io_buf = g_fxi_dev.io_dma + 64u;
    memset(io_buf, 0, 64u); memcpy(io_buf, &cfg, sizeof(cfg)); fxi_zf_dma_clean_buf(io_buf, 64u);
    FxZfIo io; fxi_zf_io_begin(&io, (FxZfRead)b->card_read, (FxZfWrite)b->card_write, b->card_read_max);
    uint32_t wrote = 0u, wrc = fxi_zf_io_write(&io, fd, 0u, io_buf, (uint32_t)sizeof(cfg), &wrote);
    uint32_t crc = FX_PORT_FN(b->card_close, uint32_t (*)(int32_t))(fd);
    if (wrc || crc || wrote != (uint32_t)sizeof(cfg)) { (void)fx_port_raw_card_unlink(tmp); return; }
    (void)fx_port_raw_card_unlink(dst); (void)fx_port_raw_card_rename(tmp, dst);
}

static uint32_t csv_str(char *dst, uint32_t pos, uint32_t cap, const char *s) {
    while (*s && pos + 1u < cap) dst[pos++] = *s++;
    dst[pos] = '\0';
    return pos;
}

static uint32_t csv_u32(char *dst, uint32_t pos, uint32_t cap, uint32_t v) {
    char tmp[12]; uint32_t n = 0u;
    if (!v) { if (pos + 1u < cap) dst[pos++] = '0'; dst[pos] = '\0'; return pos; }
    while (v && n < 12u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    while (n && pos + 1u < cap) dst[pos++] = tmp[--n];
    dst[pos] = '\0';
    return pos;
}

static uint32_t csv_row(char *buf, uint32_t pos, uint32_t cap, const FxiDevMinute *m) {
    pos = csv_u32(buf, pos, cap, m->uptime_s); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->source); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->pct); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->mean_mv); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->min_mv); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->shots_delta); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->total_shots); pos = csv_str(buf, pos, cap, ",");
    pos = csv_u32(buf, pos, cap, m->lut_delta);
    return csv_str(buf, pos, cap, "\n");
}

static uint32_t csv_find_next_num(const FxPortBoardProfile *b, char dst[40]) {
    char fname[16];
    for (uint32_t n = 1u; n <= 999u; ++n) {
        fname[0]='P'; fname[1]='O'; fname[2]='W'; fname[3]='R'; fname[4]='_';
        fname[5]=(char)('0'+(n/100u)%10u); fname[6]=(char)('0'+(n/10u)%10u); fname[7]=(char)('0'+n%10u);
        fname[8]='.'; fname[9]='C'; fname[10]='S'; fname[11]='V'; fname[12]='\0';
        fxi_dev_cfg_path(dst, fname);
        int32_t probe = fx_port_raw_card_open(dst, 0u, 0u);
        if (probe >= 0) { (void)FX_PORT_FN(b->card_close, uint32_t (*)(int32_t))(probe); continue; }
        return n;
    }
    return 0u;
}

static uint32_t csv_format_report(char *buf, uint32_t cap) {
    uint32_t pos = csv_str(buf, 0u, cap, "# Fenestra Power Log\n# start_pct=");
    pos = csv_u32(buf, pos, cap, g_fxi_dev.start_pct_set ? g_fxi_dev.start_pct : 0u);
    pos = csv_str(buf, pos, cap, ",cur_pct="); pos = csv_u32(buf, pos, cap, g_fxi_dev.pct);
    pos = csv_str(buf, pos, cap, ",session_min_mv="); pos = csv_u32(buf, pos, cap, g_fxi_dev.session_min_mv);
    pos = csv_str(buf, pos, cap, ",mods_on="); pos = csv_u32(buf, pos, cap, g_fxi_dev.mods_online);
    pos = csv_str(buf, pos, cap, ",mods_err="); pos = csv_u32(buf, pos, cap, g_fxi_dev.mods_fault);
    pos = csv_str(buf, pos, cap, ",mem_used_k="); pos = csv_u32(buf, pos, cap, g_fxi_dev.mem_used_k);
    pos = csv_str(buf, pos, cap, ",mem_peak_k="); pos = csv_u32(buf, pos, cap, g_fxi_dev.mem_peak_k);
    pos = csv_str(buf, pos, cap, "\nuptime_s,source,pct,mean_mv,min_mv,shots_delta,total_shots,lut_delta\n");
    uint32_t start = (g_fxi_dev.ring_count == FXI_DEV_RING_CAP) ? g_fxi_dev.ring_head : 0u;
    for (uint32_t i = 0u; i < g_fxi_dev.ring_count && pos + 96u < cap; ++i)
        pos = csv_row(buf, pos, cap, &g_fxi_dev.ring[(start + i) % FXI_DEV_RING_CAP]);
    if (pos + 96u < cap) {
        FxiDevMinute cur; memset(&cur, 0, sizeof(cur));
        cur.uptime_s = (uint32_t)fxi_dev_uptime_s(); cur.source = (uint8_t)g_fxi_dev.source;
        cur.pct = (uint8_t)g_fxi_dev.pct;
        cur.mean_mv = g_fxi_dev.open_mv_cnt ? (uint16_t)(g_fxi_dev.open_mv_sum / g_fxi_dev.open_mv_cnt) : (uint16_t)g_fxi_dev.mv;
        cur.min_mv = (uint16_t)(g_fxi_dev.open_min_mv ? g_fxi_dev.open_min_mv : g_fxi_dev.mv);
        cur.shots_delta = (uint16_t)(g_fxi_dev.open_shots > 65535u ? 65535u : g_fxi_dev.open_shots);
        cur.total_shots = (uint16_t)(g_fxi_dev.total_shots > 65535u ? 65535u : g_fxi_dev.total_shots);
        cur.lut_delta = g_fxi_dev.open_lut;
        pos = csv_row(buf, pos, cap, &cur);
    }
    return pos;
}

static uint32_t csv_write_all(const FxPortBoardProfile *b, int32_t fd, const char *buf, uint32_t pos) {
    FxZfIo io; fxi_zf_io_begin(&io, (FxZfRead)b->card_read, (FxZfWrite)b->card_write, b->card_read_max);
    uint8_t *io_buf = g_fxi_dev.io_dma + 64u;
    uint32_t off = 0u;
    while (off < pos) {
        uint32_t rem = pos - off, wrote = 0u, werr = 0u;
        if ((off & 511u) == 0u && rem >= 512u) {
            uint32_t take = rem & ~511u;
            fxi_zf_dma_clean_buf(buf + off, take);
            werr = fxi_zf_io_write(&io, fd, off, buf + off, take, &wrote);
            if (werr || !wrote || wrote > take) return 0u;
        } else {
            uint32_t step = rem > 64u ? 64u : rem;
            memset(io_buf, 0, 64u); memcpy(io_buf, buf + off, step); fxi_zf_dma_clean_buf(io_buf, 64u);
            werr = fxi_zf_io_write(&io, fd, off, io_buf, step, &wrote);
            if (werr || wrote != step) return 0u;
        }
        off += wrote;
    }
    return off;
}

void fxi_dev_export_csv(FxPortState *s) {
    const FxPortBoardProfile *b = fx_port_board();
    char dst[40], tmp[40];
    uint32_t chosen = (b && b->card_read && b->card_write && b->card_close) ? csv_find_next_num(b, dst) : 0u;
    if (!chosen) { atomic_store_explicit(&g_fxi_dev.csv_state, FXI_DEV_CSV_ERR, memory_order_release); return; }
    const uint32_t cap = 12288u;
    int from_pool1 = 0;
    uint8_t *raw = (b->heap_allocate && b->heap_release) ? FX_PORT_FN(b->heap_allocate, void *(*)(uint32_t, uint32_t))(cap + 64u, 1u) : 0;
    if (raw) from_pool1 = 1;
    else raw = fx_port_allocate(cap + 64u);
    if (!raw) { atomic_store_explicit(&g_fxi_dev.csv_state, FXI_DEV_CSV_ERR, memory_order_release); return; }
    char *buf = (char *)(((uintptr_t)raw + 63u) & ~(uintptr_t)63u);
    uint32_t pos = csv_format_report(buf, cap);
    fxi_dev_cfg_path(tmp, "_POWRTMP.CSV");
    (void)fx_port_raw_card_unlink(tmp);
    int32_t fd = fx_port_raw_card_open(tmp, UINT32_C(0x101), 0u);
    uint32_t wrote = (fd >= 0) ? csv_write_all(b, fd, buf, pos) : 0u;
    uint32_t crc = (fd >= 0) ? FX_PORT_FN(b->card_close, uint32_t (*)(int32_t))(fd) : 1u;
    if (from_pool1) FX_PORT_FN(b->heap_release, void (*)(void *))(raw);
    else fx_port_release(raw);
    if (fd < 0 || crc || wrote != pos || fx_port_raw_card_rename(tmp, dst) != 0u) {
        (void)fx_port_raw_card_unlink(tmp);
        atomic_store_explicit(&g_fxi_dev.csv_state, FXI_DEV_CSV_ERR, memory_order_release);
        return;
    }
    g_fxi_dev.csv_num = chosen;
    atomic_store_explicit(&g_fxi_dev.csv_state, FXI_DEV_CSV_OK, memory_order_release);
    (void)fxi_dev_publish_all_dyn();
    fx_port_refresh_core(s);
}
