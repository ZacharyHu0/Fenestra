#ifndef FENESTRA_PORT_UI_LANG_H
#define FENESTRA_PORT_UI_LANG_H

#include "port_state.h"
#include "fenestra_startup_ui.h"
#include "internal/ui_lang_internal.h"

typedef struct { const uint16_t *p; uint32_t n; } FxiStrSpan;

static inline uint32_t fxi_port_lang_index(const FxPortBoardProfile *b, int32_t language) {
    if (!b || (uint32_t)language >= b->stock_language_count) return FXI_LANG_EN;
    if (language == 8) return FXI_LANG_ZH_CN;
    if (language == 9) return FXI_LANG_ZH_TW;
    return FXI_LANG_EN;
}

static inline void fxi_core_enable_label(FxPortState *s, uint32_t li,
                                         const uint16_t **text, uint32_t *bytes) {
    FxStartupService *startup = fx_port_core_startup(s);
    uint32_t cmd = atomic_load(&startup->command);
    uint32_t act = atomic_load(&s->activation), mphase = atomic_load(&s->phase);
    FxEnableState st = fx_startup_enable_state(
        fx_startup_service_shutting_down(startup), atomic_load(&startup->phase),
        atomic_load(&startup->desired), atomic_load(&startup->abnormal_flag),
        cmd == FX_START_AUTO_ON || cmd == FX_START_AUTO_OFF || cmd == FX_START_RESET,
        atomic_load(&startup->config_error), act && mphase < 2u, act && mphase == 2u, act && mphase >= 3u);
    static const uint16_t s_off_en[] = u"Off", s_non_en[] = u"Next On", s_on_en[] = u"On";
    static const uint16_t s_noff_en[] = u"Next Off", s_load_en[] = u"Loading", s_stop_en[] = u"Stopping";
    static const uint16_t s_chk_en[] = u"Checking card", s_sav_en[] = u"Saving", s_safe_en[] = u"Safe mode";
    static const uint16_t s_cerr_en[] = u"Card error", s_serr_en[] = u"Save error", s_err_en[] = u"Error";
    static const uint16_t s_off_cn[] = u"已关闭", s_non_cn[] = u"下次开启", s_on_cn[] = u"运行中";
    static const uint16_t s_noff_cn[] = u"下次关闭", s_load_cn[] = u"加载中", s_stop_cn[] = u"正在停止";
    static const uint16_t s_chk_cn[] = u"准备中", s_sav_cn[] = u"保存中", s_safe_cn[] = u"安全模式";
    static const uint16_t s_cerr_cn[] = u"卡错误", s_serr_cn[] = u"保存错误", s_err_cn[] = u"错误";
    static const uint16_t s_off_tw[] = u"已關閉", s_non_tw[] = u"下次開啟", s_on_tw[] = u"執行中";
    static const uint16_t s_noff_tw[] = u"下次關閉", s_load_tw[] = u"載入中", s_stop_tw[] = u"正在停止";
    static const uint16_t s_chk_tw[] = u"準備中", s_sav_tw[] = u"儲存中", s_safe_tw[] = u"安全模式";
    static const uint16_t s_cerr_tw[] = u"卡錯誤", s_serr_tw[] = u"儲存錯誤", s_err_tw[] = u"錯誤";
    static const FxiStrSpan tab_cn[12] = {
        [FX_ENABLE_OFF] = {s_off_cn, sizeof(s_off_cn) - 2u}, [FX_ENABLE_NEXT_ON] = {s_non_cn, sizeof(s_non_cn) - 2u},
        [FX_ENABLE_ON] = {s_on_cn, sizeof(s_on_cn) - 2u}, [FX_ENABLE_NEXT_OFF] = {s_noff_cn, sizeof(s_noff_cn) - 2u},
        [FX_ENABLE_LOADING] = {s_load_cn, sizeof(s_load_cn) - 2u}, [FX_ENABLE_STOPPING] = {s_stop_cn, sizeof(s_stop_cn) - 2u},
        [FX_ENABLE_CHECKING_CARD] = {s_chk_cn, sizeof(s_chk_cn) - 2u}, [FX_ENABLE_SAVING] = {s_sav_cn, sizeof(s_sav_cn) - 2u},
        [FX_ENABLE_SAFE_MODE] = {s_safe_cn, sizeof(s_safe_cn) - 2u}, [FX_ENABLE_CARD_ERROR] = {s_cerr_cn, sizeof(s_cerr_cn) - 2u},
        [FX_ENABLE_SAVE_ERROR] = {s_serr_cn, sizeof(s_serr_cn) - 2u}, [FX_ENABLE_ERROR] = {s_err_cn, sizeof(s_err_cn) - 2u},
    };
    static const FxiStrSpan tab_tw[12] = {
        [FX_ENABLE_OFF] = {s_off_tw, sizeof(s_off_tw) - 2u}, [FX_ENABLE_NEXT_ON] = {s_non_tw, sizeof(s_non_tw) - 2u},
        [FX_ENABLE_ON] = {s_on_tw, sizeof(s_on_tw) - 2u}, [FX_ENABLE_NEXT_OFF] = {s_noff_tw, sizeof(s_noff_tw) - 2u},
        [FX_ENABLE_LOADING] = {s_load_tw, sizeof(s_load_tw) - 2u}, [FX_ENABLE_STOPPING] = {s_stop_tw, sizeof(s_stop_tw) - 2u},
        [FX_ENABLE_CHECKING_CARD] = {s_chk_tw, sizeof(s_chk_tw) - 2u}, [FX_ENABLE_SAVING] = {s_sav_tw, sizeof(s_sav_tw) - 2u},
        [FX_ENABLE_SAFE_MODE] = {s_safe_tw, sizeof(s_safe_tw) - 2u}, [FX_ENABLE_CARD_ERROR] = {s_cerr_tw, sizeof(s_cerr_tw) - 2u},
        [FX_ENABLE_SAVE_ERROR] = {s_serr_tw, sizeof(s_serr_tw) - 2u}, [FX_ENABLE_ERROR] = {s_err_tw, sizeof(s_err_tw) - 2u},
    };
    static const FxiStrSpan tab_en[12] = {
        [FX_ENABLE_OFF] = {s_off_en, sizeof(s_off_en) - 2u}, [FX_ENABLE_NEXT_ON] = {s_non_en, sizeof(s_non_en) - 2u},
        [FX_ENABLE_ON] = {s_on_en, sizeof(s_on_en) - 2u}, [FX_ENABLE_NEXT_OFF] = {s_noff_en, sizeof(s_noff_en) - 2u},
        [FX_ENABLE_LOADING] = {s_load_en, sizeof(s_load_en) - 2u}, [FX_ENABLE_STOPPING] = {s_stop_en, sizeof(s_stop_en) - 2u},
        [FX_ENABLE_CHECKING_CARD] = {s_chk_en, sizeof(s_chk_en) - 2u}, [FX_ENABLE_SAVING] = {s_sav_en, sizeof(s_sav_en) - 2u},
        [FX_ENABLE_SAFE_MODE] = {s_safe_en, sizeof(s_safe_en) - 2u}, [FX_ENABLE_CARD_ERROR] = {s_cerr_en, sizeof(s_cerr_en) - 2u},
        [FX_ENABLE_SAVE_ERROR] = {s_serr_en, sizeof(s_serr_en) - 2u}, [FX_ENABLE_ERROR] = {s_err_en, sizeof(s_err_en) - 2u},
    };
    const FxiStrSpan *tab = (li == FXI_LANG_ZH_CN) ? tab_cn : ((li == FXI_LANG_ZH_TW) ? tab_tw : tab_en);
    uint32_t idx = ((uint32_t)st < 12u && tab[st].p) ? (uint32_t)st : (uint32_t)FX_ENABLE_OFF;
    *text = tab[idx].p;
    *bytes = tab[idx].n;
}

static inline void fxi_core_menu_label(FxPortState *s, uint32_t offset, uint32_t li,
                                       const uint16_t **text, uint32_t *bytes) {
    if (offset == 10u) { fxi_core_enable_label(s, li, text, bytes); return; }
    static const uint16_t en0[] = u"Fenestra", en1[] = u"WonderLantern", en2[] = u"Settings",
        en3[] = u"Volatile", en4[] = u"Back", en5[] = u"No loaded modules", en6[] = u"Virtual",
        en7[] = u"Clear virtual NVM", en8[] = u"Clearing", en9[] = u"Cleared", en11[] = u"Modules",
        en12[] = u"Enable", en13[] = u"Normal", en14[] = u"On", en15[] = u"Off",
        en16[] = u"Reset settings", en20[] = u"USB Debug", en21[] = u"Previous", en22[] = u"Next",
        en23[] = u"Safe format", en24[] = u"UI resources unavailable", en25[] = u"Retry",
        en26[] = u"Developer Options", en27[] = u"Developer Mode", en28[] = u"Auto USB Debug",
        en29[] = u"Battery Power", en30[] = u"Shots & Min V", en31[] = u"Export Power CSV",
        en32[] = u"Plugin Status", en33[] = u"Memory Pool", endef[] = u"Module";
    static const uint16_t cn0[] = u"扩展功能", cn1[] = u"扩展应用", cn2[] = u"虚拟设置",
        cn3[] = u"易失模式", cn4[] = u"返回", cn5[] = u"无已加载的插件", cn6[] = u"虚拟模式",
        cn7[] = u"清除虚拟设置", cn8[] = u"正在清除", cn9[] = u"已清除", cn11[] = u"插件管理",
        cn12[] = u"启动自动加载", cn13[] = u"正常模式", cn14[] = u"开启", cn15[] = u"关闭",
        cn16[] = u"重置启动配置", cn20[] = u"USB 调试", cn21[] = u"上一页", cn22[] = u"下一页",
        cn23[] = u"安全格式化", cn24[] = u"UI 菜单不可用", cn25[] = u"重试",
        cn26[] = u"开发者选项", cn27[] = u"开发者模式", cn28[] = u"开机自启 USB 调试",
        cn29[] = u"电池功耗", cn30[] = u"拍摄与压降", cn31[] = u"导出功耗表",
        cn32[] = u"插件状态", cn33[] = u"内存池用量", cndef[] = u"插件";
    static const uint16_t tw0[] = u"擴展功能", tw1[] = u"擴展應用", tw2[] = u"虛擬設定",
        tw3[] = u"易失模式", tw4[] = u"返回", tw5[] = u"無已載入的插件", tw6[] = u"虛擬模式",
        tw7[] = u"清除虛擬設定", tw8[] = u"正在清除", tw9[] = u"已清除", tw11[] = u"插件管理",
        tw12[] = u"啟動自動載入", tw13[] = u"正常模式", tw14[] = u"開啟", tw15[] = u"關閉",
        tw16[] = u"重設啟動設定", tw20[] = u"USB 偵錯", tw21[] = u"上一頁", tw22[] = u"下一頁",
        tw23[] = u"安全格式化", tw24[] = u"UI 資源不可用", tw25[] = u"重試",
        tw26[] = u"開發者選項", tw27[] = u"開發者模式", tw28[] = u"開機自啟 USB 偵錯",
        tw29[] = u"電池功耗", tw30[] = u"拍攝與壓降", tw31[] = u"匯出功耗表",
        tw32[] = u"插件狀態", tw33[] = u"記憶體用量", twdef[] = u"插件";
    static const FxiStrSpan tab_cn[34] = {
        [0]={cn0,sizeof(cn0)-2u},[1]={cn1,sizeof(cn1)-2u},[2]={cn2,sizeof(cn2)-2u},[3]={cn3,sizeof(cn3)-2u},
        [4]={cn4,sizeof(cn4)-2u},[5]={cn5,sizeof(cn5)-2u},[6]={cn6,sizeof(cn6)-2u},[7]={cn7,sizeof(cn7)-2u},
        [8]={cn8,sizeof(cn8)-2u},[9]={cn9,sizeof(cn9)-2u},[11]={cn11,sizeof(cn11)-2u},[12]={cn12,sizeof(cn12)-2u},
        [13]={cn13,sizeof(cn13)-2u},[14]={cn14,sizeof(cn14)-2u},[15]={cn15,sizeof(cn15)-2u},[16]={cn16,sizeof(cn16)-2u},
        [20]={cn20,sizeof(cn20)-2u},[21]={cn21,sizeof(cn21)-2u},[22]={cn22,sizeof(cn22)-2u},[23]={cn23,sizeof(cn23)-2u},
        [24]={cn24,sizeof(cn24)-2u},[25]={cn25,sizeof(cn25)-2u},[26]={cn26,sizeof(cn26)-2u},[27]={cn27,sizeof(cn27)-2u},
        [28]={cn28,sizeof(cn28)-2u},[29]={cn29,sizeof(cn29)-2u},[30]={cn30,sizeof(cn30)-2u},[31]={cn31,sizeof(cn31)-2u},
        [32]={cn32,sizeof(cn32)-2u},[33]={cn33,sizeof(cn33)-2u},
    };
    static const FxiStrSpan tab_tw[34] = {
        [0]={tw0,sizeof(tw0)-2u},[1]={tw1,sizeof(tw1)-2u},[2]={tw2,sizeof(tw2)-2u},[3]={tw3,sizeof(tw3)-2u},
        [4]={tw4,sizeof(tw4)-2u},[5]={tw5,sizeof(tw5)-2u},[6]={tw6,sizeof(tw6)-2u},[7]={tw7,sizeof(tw7)-2u},
        [8]={tw8,sizeof(tw8)-2u},[9]={tw9,sizeof(tw9)-2u},[11]={tw11,sizeof(tw11)-2u},[12]={tw12,sizeof(tw12)-2u},
        [13]={tw13,sizeof(tw13)-2u},[14]={tw14,sizeof(tw14)-2u},[15]={tw15,sizeof(tw15)-2u},[16]={tw16,sizeof(tw16)-2u},
        [20]={tw20,sizeof(tw20)-2u},[21]={tw21,sizeof(tw21)-2u},[22]={tw22,sizeof(tw22)-2u},[23]={tw23,sizeof(tw23)-2u},
        [24]={tw24,sizeof(tw24)-2u},[25]={tw25,sizeof(tw25)-2u},[26]={tw26,sizeof(tw26)-2u},[27]={tw27,sizeof(tw27)-2u},
        [28]={tw28,sizeof(tw28)-2u},[29]={tw29,sizeof(tw29)-2u},[30]={tw30,sizeof(tw30)-2u},[31]={tw31,sizeof(tw31)-2u},
        [32]={tw32,sizeof(tw32)-2u},[33]={tw33,sizeof(tw33)-2u},
    };
    static const FxiStrSpan tab_en[34] = {
        [0]={en0,sizeof(en0)-2u},[1]={en1,sizeof(en1)-2u},[2]={en2,sizeof(en2)-2u},[3]={en3,sizeof(en3)-2u},
        [4]={en4,sizeof(en4)-2u},[5]={en5,sizeof(en5)-2u},[6]={en6,sizeof(en6)-2u},[7]={en7,sizeof(en7)-2u},
        [8]={en8,sizeof(en8)-2u},[9]={en9,sizeof(en9)-2u},[11]={en11,sizeof(en11)-2u},[12]={en12,sizeof(en12)-2u},
        [13]={en13,sizeof(en13)-2u},[14]={en14,sizeof(en14)-2u},[15]={en15,sizeof(en15)-2u},[16]={en16,sizeof(en16)-2u},
        [20]={en20,sizeof(en20)-2u},[21]={en21,sizeof(en21)-2u},[22]={en22,sizeof(en22)-2u},[23]={en23,sizeof(en23)-2u},
        [24]={en24,sizeof(en24)-2u},[25]={en25,sizeof(en25)-2u},[26]={en26,sizeof(en26)-2u},[27]={en27,sizeof(en27)-2u},
        [28]={en28,sizeof(en28)-2u},[29]={en29,sizeof(en29)-2u},[30]={en30,sizeof(en30)-2u},[31]={en31,sizeof(en31)-2u},
        [32]={en32,sizeof(en32)-2u},[33]={en33,sizeof(en33)-2u},
    };
    const FxiStrSpan *tab = (li == FXI_LANG_ZH_CN) ? tab_cn : ((li == FXI_LANG_ZH_TW) ? tab_tw : tab_en);
    if (offset < 34u && tab[offset].p) { *text = tab[offset].p; *bytes = tab[offset].n; return; }
    if (li == FXI_LANG_ZH_CN) { *text = cndef; *bytes = sizeof(cndef) - 2u; }
    else if (li == FXI_LANG_ZH_TW) { *text = twdef; *bytes = sizeof(twdef) - 2u; }
    else { *text = endef; *bytes = sizeof(endef) - 2u; }
}

#endif /* FENESTRA_PORT_UI_LANG_H */
