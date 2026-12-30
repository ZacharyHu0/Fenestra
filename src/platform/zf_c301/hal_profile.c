/* Pure-data Nikon Zf C3.01 HAL & FxPortServicesV4 descriptor.
 * All shared runtime logic (menu, lifecycle, PTP, observation, installer,
 * safe-format, NVM guard) lives once in Core (BOOT.BIN). */
#include "platform_port_profile.h"
#include "port_state.h"
#include "zf_debug_identity.h"
#ifdef FX_CARD_PORT_INPUTS
#include "platform_bindings.h"
#endif

FX_PORT_DECLARE_TRAMPOLINES(zf);

FX_PORT_DEFINE_UI_LAYOUT(zf_ui_layout, FX_PORT_GUI_CURRENT_PAGE,
                         0x403b894c, 0x403b8a60, 0x403b8ba0, 0x403b89c8,
                         0x403b735c, 0x403b7620, 0x403b8e44, 0x403b7874);

static const FxNativeVisibilityProfile zf_ui_visibility = {
    FX_PORT_GUI_CURRENT_PAGE, FX_PORT_GUI_FIND_ROW, 0x403fb694u, UINT64_C(0x40329e1c),
    FX_PORT_GUI_ROW_CHILD, FX_PORT_GUI_ROW_STRIDE, FX_PORT_GUI_ARROW_CHILD_ID, FX_PORT_GUI_VALUE_CHILD_ID
};

static const FxNativeTextProfile zf_ui_text = {
    FX_PORT_GUI_CURRENT_PAGE, FX_PORT_GUI_FIND_ROW, FX_PORT_GUI_ROW_CHILD,
    0x403fb674u, 0x403fb6b4u, 0x403367a4u, 0x40329e1cu,
    FX_PORT_GUI_VALUE_CHILD_ID, FX_PORT_GUI_ROW_STRIDE, FX_PORT_GUI_VALUE_STRIDE,
    0x403fb888u, 0x403291ecu, 0x403290c8u
};

static const FxNativeEvent zf_editor_events[] = {
    {0x2acu, 0x40517404u, 0x0u, 0u}, {0x2adu, 0x40517408u, 0x0u, 0u},
    {0x2aeu, 0x4051740cu, 0x0u, 0u}, {0x2afu, 0x40517410u, 0x0u, 0u},
    {0x2c6u, 0x4051741cu, 0x0u, 0u}, {0x2c7u, 0x40517420u, 0x0u, 0u},
    {0x2c8u, 0x40517420u, 0x403bab94u, 0u}, {0x2c9u, 0x4051741cu, 0x403bab94u, 0u},
    {0x2d7u, 0x40517458u, 0x0u, 0u}, {0x2dau, 0x4051745cu, 0x0u, 0u},
    {0x32bu, 0x40517464u, 0x0u, 0u}, {0x32du, 0x40517468u, 0x0u, 0u},
};

static const FxNativeUiEditorProfile zf_ui_editor = {
    (const FxNativePage *)(uintptr_t)UINT64_C(0xa02909fb8), zf_editor_events,
    12u, 0x2d8u, 0x2a7u, 0x32fu,
    0x4061c588u, 0x4061e684u, 0x4051cea0u, 0x403bb240u, FX_PORT_GUI_CURRENT_PAGE
};

static const FxNativeUiReaderProfile zf_ui_reader = {
    {FX_PORT_GUI_CURRENT_PAGE, FX_PORT_GUI_FIND_ROW, 0x403367a4u, FX_PORT_GUI_MARK_DIRTY,
     0x40331924u, 0x4032f560u, FX_PORT_GUI_TITLE_CHILD_ID},
    0x403291ecu, 0x403290c8u, 720u, 480u
};

static const FxNativeTitleProfile zf_ui_title = {
    FX_PORT_GUI_CURRENT_PAGE, FX_PORT_GUI_FIND_ROW, 0x403367a4u, FX_PORT_GUI_MARK_DIRTY,
    0x40331924u, 0x4032f560u, FX_PORT_GUI_TITLE_CHILD_ID
};

static const FxNativeDialogStyle zf_ui_dialog = {
    (const FxNativeDescriptor *)(uintptr_t)UINT64_C(0xa028b9e50),
    (const FxNativeRow *)(uintptr_t)UINT64_C(0x4386689c), 340u, 2u
};

FX_PORT_DEFINE_PTP_IDENTITY(zf_ptp_identity, FX_PTP_CAPABILITIES,
                            fx_zf_debug_application, fx_zf_debug_module, fx_zf_debug_build);

FX_PORT_DEFINE_PTP_PROFILE(zf, UINT64_C(0x407f55dc), UINT64_C(0x407f5618), UINT64_C(0x407f56c0),
                           UINT64_C(0x407f56cc), UINT64_C(0x407f59bc),
                           UINT64_C(0xa0498bf1c), UINT64_C(0xa0498c7c8), 0x200u);

FX_PORT_DEFINE_LINUX_PROFILE(UINT64_C(0xa02fb60c4), UINT64_C(0xa02fb7b98), UINT64_C(0xa02fb7ba0),
                             UINT64_C(0xa02fb7530), UINT64_C(0xa02fb5230),
                             UINT64_C(0xa14c00000), UINT64_C(0xa15bff000), 0xfff000u, "FXL3",
                             UINT64_C(0x40ca00cc), UINT64_C(0x40ca0b24), UINT64_C(0x40ca0cd4),
                             UINT64_C(0x40ca0e50),
                             UINT64_C(0x4123b3e0), UINT64_C(0x4123b4a0),
                             UINT64_C(0x4123ae78), UINT64_C(0x4123a470), 4u, 0u);

static const FxPortHal zf_hal = {
    .menu = {
        .state_magic = UINT32_C(0x465a464d), .startup_meta_magic = UINT32_C(0x46585346),
        .ptp_meta_magic = UINT32_C(0x46585046), .nav_terminal = 0x3dcu, .nav_back_event = 0x2aeu,
        .nav_select_events = {0x2afu, 0x2b4u, 0x2c8u, 0x2d7u},
        .nav_compact_prefix = 14u, .nav_compact_terminal_index = 14u,
        .page_close_cb = UINT64_C(0x403bb174), .entry_link_action = 0u,
        .setup_row_id_fenestra = 0x7ff0u, .setup_row_id_wonder = 0x7ff1u, .reserved0 = 0u,
    },
    .ui = {
        .current_page = FX_PORT_FN(FX_PORT_GUI_CURRENT_PAGE, void *(*)(void)),
        .layout = &zf_ui_layout, .visibility = &zf_ui_visibility,
        .text = &zf_ui_text, .editor = &zf_ui_editor, .reader = &zf_ui_reader,
        .title = &zf_ui_title, .dialog = &zf_ui_dialog,
        .menu_draw = {0x40400768u, 0x4033105cu, 0x403fac7cu, 0x403fea74u, 0x40c7cc80u,
                      FX_PORT_GUI_FIND_ROW, FX_PORT_GUI_TITLE_CHILD_ID, 0u},
    },
    .comm = FX_PORT_COMM_BUNDLE(zf, FX_PTP_CAPABILITIES, &zf_ptp_identity),
};

FX_PORT_DEFINE_BOARD_PROFILE(zf_board, FX_TARGET_PORT_AUTHOR, FX_TARGET_PORT_COPYRIGHT, 0);
FX_PORT_DEFINE_FONT_PROFILE(zf_font);
FX_PORT_DEFINE_SERVICES_V4(zf_hal, zf_board, zf_font, 0);

FX_PORT_DEFINE_TARGET_EXPORTS(zf)

FX_PORT_DEFINE_METADATA(zf, UINT32_C(0x465a464d), UINT32_C(0x46585346), UINT32_C(0x46585046));
