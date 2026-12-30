#include "../../native_rtos_printf.inc"
#include "port_trampolines.inc"
.text
FX_RTOS_PRINTF fx_zf_rtos_printf,fx_rtos_vprintf,fx_zf_rtos_original_printf
FX_PORT_DISPLACED_TRAMP fx_zf_rtos_original_printf,fx_zf_rtos_original_printf.inc,0x40c05738
