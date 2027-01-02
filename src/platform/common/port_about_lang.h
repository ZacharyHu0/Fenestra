#ifndef FENESTRA_PORT_ABOUT_LANG_H
#define FENESTRA_PORT_ABOUT_LANG_H

#include "fenestra_about.h"
#include "internal/ui_lang_internal.h"

static inline void fxi_about_select_doc_v4_lang(FxAboutState *ab, uint32_t kind, const char *model,
                                                const char *version, uint32_t record_identity,
                                                const FxPortAboutInfo *port_about, uint32_t li) {
    if (!ab) return;
    if (li == FXI_LANG_EN) {
        fx_about_select_doc_v4(ab, kind, model, version, record_identity, port_about);
        return;
    }
    if (kind >= FX_ABOUT_DOC_EASTER_EGG) kind = FX_ABOUT_DOC_FENESTRA;
    ab->doc_kind = kind; ab->active_egg = 0; ab->offset = 0u; ab->next = 0u;
    ab->history_len = 0u; ab->pending = 1u; ab->ready = 0u; ab->retry = 0u;
    uint32_t pos = 0u, cap = (uint32_t)sizeof(ab->doc_buf);
    char *out = ab->doc_buf;
    out[0] = 0;
    int tw = (li == FXI_LANG_ZH_TW);
    if (kind == FX_ABOUT_DOC_FENESTRA) {
        fx_about_append(out, cap, &pos, tw
            ? "Fenestra v" FX_ABOUT_VERSION_STRING "\nABI: FxCorePort v4\n開發者: " FX_ABOUT_FENESTRA_AUTHOR_FULL "\n" FX_ABOUT_FENESTRA_COPYRIGHT "\n授權: PolyForm NC 1.0.0\n\n相機擴展平台，運行機型: "
            : "Fenestra v" FX_ABOUT_VERSION_STRING "\nABI: FxCorePort v4\n开发者: " FX_ABOUT_FENESTRA_AUTHOR_FULL "\n" FX_ABOUT_FENESTRA_COPYRIGHT "\n许可: PolyForm NC 1.0.0\n\n相机扩展平台，运行机型: ");
        fx_about_append(out, cap, &pos, model ? model : "Nikon");
        fx_about_append(out, cap, &pos, " ");
        fx_about_append(out, cap, &pos, version ? version : "");
    } else if (kind == FX_ABOUT_DOC_PORT) {
        fx_about_append(out, cap, &pos, tw ? "相機適配資訊\n機型: " : "相机适配信息\n机型: ");
        fx_about_append(out, cap, &pos, model ? model : "Nikon");
        fx_about_append(out, cap, &pos, tw ? "\n韌體: " : "\n固件: ");
        fx_about_append(out, cap, &pos, version ? version : "");
        fx_about_append(out, cap, &pos, tw ? "\n適配版本: " : "\n适配版本: ");
        fx_about_append(out, cap, &pos, (port_about && port_about->port_version && port_about->port_version[0]) ? port_about->port_version : FX_ABOUT_VERSION_STRING);
        fx_about_append(out, cap, &pos, tw ? "\n目標識別: 0x" : "\n目标标识: 0x");
        fx_about_append_hex32(out, cap, &pos, record_identity);
        fx_about_append(out, cap, &pos, tw ? "\n開發者: " : "\n开发者: ");
        fx_about_append(out, cap, &pos, (port_about && port_about->port_author && port_about->port_author[0]) ? port_about->port_author : FX_ABOUT_FENESTRA_AUTHOR);
    } else if (kind == FX_ABOUT_DOC_LICENSE) {
        fx_about_append(out, cap, &pos, tw
            ? "PolyForm Noncommercial 1.0.0\n允許日常及拍攝使用。\n非營利使用，禁止有償安裝服務。\n相片與影片所有權不變。\n詳細內容請見 LICENSE / EXCEPTIONS.md。"
            : "PolyForm Noncommercial 1.0.0\n允许日常及拍摄使用。\n禁止出售或有偿安装服务。\n照片与视频归拍摄者所有。\n详细内容见 LICENSE / EXCEPTIONS.md。");
    } else if (kind == FX_ABOUT_DOC_CREDITS) {
        fx_about_append(out, cap, &pos, tw
            ? "聲明: Fenestra (" FX_ABOUT_FENESTRA_COPYRIGHT ")。\n與 Nikon、RED 無關，未獲其認可。\n開發者: " FX_ABOUT_FENESTRA_AUTHOR_FULL
            : "声明: Fenestra (" FX_ABOUT_FENESTRA_COPYRIGHT ")。\n与 Nikon、RED 无关，未获其认可。\n开发者: " FX_ABOUT_FENESTRA_AUTHOR_FULL);
    } else if (kind == FX_ABOUT_DOC_FENESTRA_CONTRIBUTORS) {
        fx_about_format_contributors_doc(tw ? "平台開發者" : "平台开发者", "Fenestra v" FX_ABOUT_VERSION_STRING, FX_ABOUT_FENESTRA_CONTRIBUTORS, FX_ABOUT_FENESTRA_COPYRIGHT, out, cap, &pos);
    } else if (kind == FX_ABOUT_DOC_PORT_CONTRIBUTORS) {
        fx_about_format_contributors_doc(tw ? "適配開發者" : "适配开发者", model ? model : "Nikon", (port_about && port_about->port_author) ? port_about->port_author : FX_ABOUT_FENESTRA_AUTHOR, (port_about && port_about->port_copyright && port_about->port_copyright[0]) ? port_about->port_copyright : FX_ABOUT_PORT_DEFAULT_COPYRIGHT, out, cap, &pos);
    }
    ab->doc_bytes = pos;
    fx_about_sync_display_preview(ab);
}

static inline int fxi_about_menu_text_lang(const FxAboutState *ab, uint32_t offset, uint32_t li,
                                           const uint16_t **text, uint32_t *bytes) {
    if (li == FXI_LANG_EN) return fx_about_menu_text(ab, offset, text, bytes);
    static const uint16_t cn0[] = u"关于 Fenestra", tw0[] = u"關於 Fenestra", p1[] = u"Fenestra 平台";
    static const uint16_t cn2[] = u"平台开发者", tw2[] = u"平台開發者", cn3[] = u"相机适配", tw3[] = u"相機適配";
    static const uint16_t cn4[] = u"适配开发者", tw4[] = u"適配開發者", cn5[] = u"许可说明", tw5[] = u"許可說明";
    static const uint16_t cn6[] = u"版权与声明", tw6[] = u"版權與聲明";
    const int tw = (li == FXI_LANG_ZH_TW);
    const uint16_t *v = 0; uint32_t n = 0u;
    switch (offset) {
    case 0u: v = tw ? tw0 : cn0; n = (tw ? sizeof(tw0) : sizeof(cn0)) - 2u; break;
    case 1u: v = p1; n = sizeof(p1) - 2u; break;
    case 2u: v = tw ? tw2 : cn2; n = (tw ? sizeof(tw2) : sizeof(cn2)) - 2u; break;
    case 3u: v = tw ? tw3 : cn3; n = (tw ? sizeof(tw3) : sizeof(cn3)) - 2u; break;
    case 4u: v = tw ? tw4 : cn4; n = (tw ? sizeof(tw4) : sizeof(cn4)) - 2u; break;
    case 5u: v = tw ? tw5 : cn5; n = (tw ? sizeof(tw5) : sizeof(cn5)) - 2u; break;
    case 6u: v = tw ? tw6 : cn6; n = (tw ? sizeof(tw6) : sizeof(cn6)) - 2u; break;
    default: return fx_about_menu_text(ab, offset, text, bytes);
    }
    *text = v; *bytes = n; return 1;
}

#endif /* FENESTRA_PORT_ABOUT_LANG_H */
