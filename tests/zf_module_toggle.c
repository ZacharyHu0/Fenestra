/* Exercise the real Modules menu and validator against the released demo.
 * Only the card transport and camera UI are simulated. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FX_UNIVERSAL_CORE 1
#include "fenestra_core_runtime.h"
#include "../src/native_modules.c"

static FxPortBoardProfile board;
static const FxPortServicesV4 svc = {.board = &board};
const FxPortServicesV4 *fx_core_services(void) { return &svc; }
char fx_core_boot_drive(void) { return 'A'; }
uint32_t fx_native_module_loaded(const char *id) { (void)id; return 0; }
void fx_native_ui_refresh_owner(FxPlatformOwner *o) { (void)o; }
const uintptr_t fx_native_ui_actions[FX_UI_CONTROLS] = {0}, fx_native_ui_options[FX_UI_MAX_OPTIONS] = {0};
FxResult fx_native_ui_init(FxNativeUi *u, FxPlatformOwner *o, const FxNativeMenuProfile *p, void *(*a)(uint32_t),
    uint32_t pb, uint32_t tb, uint32_t rb, const uintptr_t act[FX_UI_CONTROLS], const uintptr_t opt[FX_UI_OPTIONS], const uintptr_t cb[5]) {
    (void)u;(void)o;(void)p;(void)a;(void)pb;(void)tb;(void)rb;(void)act;(void)opt;(void)cb;return FX_OK;
}
FxResult fx_native_call_frame_check(const FxNativeCallFrame *a) { (void)a; return FX_OK; }
void fx_extensions_stop(FxPlatformOwner *o) { (void)o; }
static void *alloc_index(uint32_t n) { return malloc(n); }
static uint8_t pkg[65536];
static uint32_t size, pos, peak, calls, reject_large, short_name, corrupt;
static char filename_on_card[96] = "A:\\FENESTRA\\zf-demo.wlm";
static int32_t card_open(const char *p, uint32_t mode, uint32_t attr) {
    assert(!mode && !attr);
    if (short_name && strstr(p,".disabled")) return (int32_t)0x80001001u;
    pos = 0; return strcmp(p,filename_on_card) ? (int32_t)0x80000010u : 7;
}
static uint32_t card_read(int32_t fd, void *dst, uint32_t request, uint32_t *done) {
    assert(fd == 7); ++calls; if (request > peak) peak = request;
    if (reject_large && request >= 512u) return 1;
    *done = request < size-pos ? request : size-pos;
    if (short_name && *done > 197u) *done = 197u;
    memcpy(dst, pkg + pos, *done); pos += *done;
    if (corrupt && *done && pos == size) ((uint8_t *)dst)[*done-1u] ^= 1u;
    return 0;
}
static uint32_t card_close(int32_t fd) { assert(fd == 7); return 0; }
static uint32_t card_rename(const char *a, const char *b) {
    if (short_name && (strstr(a,".disabled") || strstr(b,".disabled"))) return 0x80001001u;
    assert(!strcmp(a,filename_on_card) && strlen(b) < sizeof(filename_on_card));
    strcpy(filename_on_card,b); return 0;
}
static uint32_t dir_open(const char *p, int32_t *fd) { (void)p; *fd=8; pos=0; return 0; }
static uint32_t dir_next(int32_t fd, void *raw) {
    assert(fd==8); if (pos++) return 0x80000030u;
    const char *n=filename_on_card+12; uint8_t *d=raw;
    for (size_t i=0;n[i];i++) d[14+2*i]=(uint8_t)n[i];
    memcpy(d+0x218,&size,4); return 0;
}
static uint32_t dir_close(int32_t fd) { assert(fd==8);return 0; }
#define BIND(s,f) {.name=s,.kind=FX_BIND_FUNCTION,.abi=FX_CALL_U64_8,.version=1,.address=(uintptr_t)f}
int main(int argc, char **argv) {
    assert(argc==7); FILE *f=fopen(argv[1],"rb"); assert(f);
    size=(uint32_t)fread(pkg,1,sizeof(pkg),f); assert(feof(f) && size>512); fclose(f);
    board.card_read_max=(uint32_t)atoi(argv[3]);reject_large=(uint32_t)atoi(argv[4]);
    short_name=(uint32_t)atoi(argv[5]);corrupt=(uint32_t)atoi(argv[6]);
    FxNamedBinding binds[]={BIND("rtos.memory.release",free), BIND("camera.card.open",card_open),
        BIND("camera.card.read",card_read), BIND("camera.card.close",card_close), BIND("camera.card.rename",card_rename),
        BIND("camera.card.directory.open",dir_open), BIND("camera.card.directory.next",dir_next), BIND("camera.card.directory.close",dir_close)};
    FxPlatform plat={.abi=FX_PLATFORM_ABI,.count=8u,.model="Zf",.firmware="C 3.01",.bindings=binds};
    assert(strlen(argv[2])==64);
    for (unsigned i=0;i<32;i++) { unsigned v; assert(sscanf(argv[2]+2*i,"%2x",&v)==1); plat.module_identity[i]=(uint8_t)v; }
    memcpy(plat.identity,plat.module_identity,32);
    static FxNativeModules m; FxModuleManager *mgr=&m.manager;
    assert(fx_native_modules_init(&m,&plat,NULL,alloc_index,0,0,NULL,0)==FX_OK);
    assert(fx_native_modules_open(&m)==FX_OK && mgr->count==1 && mgr->entries[0].valid);
    for (unsigned pass=0;pass<2;pass++) {
        assert(fx_module_manager_enable(mgr,0,0)==FX_OK && !mgr->entries[0].enabled);
        const char *suffix=short_name?"zf-demo.off":"zf-demo.wlm.disabled";
        assert(!strcmp(filename_on_card+12,suffix));
        if (pass) assert(fx_native_modules_open(&m)==FX_OK && mgr->count==1 && !mgr->entries[0].enabled);
        peak=calls=0; FxResult r=fx_module_manager_enable(mgr,0,1);
        printf("pass=%u peak=%u calls=%u result=%u error=%u file=%s\n",pass,peak,calls,r,mgr->entries[0].error,filename_on_card+12);
        if (corrupt || (reject_large && !board.card_read_max)) {
            assert(r==(corrupt ? FX_INTEGRITY : FX_IO) && mgr->entries[0].error==(uint32_t)r);
            assert(!mgr->entries[0].enabled && !strcmp(filename_on_card+12,suffix)); break;
        }
        if (r!=FX_OK) return 2;
        assert(mgr->entries[0].enabled && mgr->entries[0].valid && !strcmp(filename_on_card+12,"zf-demo.wlm"));
        if (board.card_read_max) assert(peak<=board.card_read_max); else assert(peak==size+1u);
    }
    fx_module_manager_destroy(mgr);return 0;
}
