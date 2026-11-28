/* The OS calls melee-ps3's GX code makes. OSReport is Aurora's; the address translations are
 * DuskOnPS3's region map (gx_rsx/melee_os_shim.c), named through -D in CMake. DuskOnPS3. */
#ifndef TP3_MELEE_DOLPHIN_OS_H
#define TP3_MELEE_DOLPHIN_OS_H
#include <dolphin/types.h>
#ifdef __cplusplus
extern "C" {
#endif
/* melee-ps3's backend reports through OSReport; Aurora's is quiet outside developer mode, so the
 * GX code's reports go to DuskOnPS3's run log instead. */
void tp3_gx_report(const char* fmt, ...);
#define OSReport tp3_gx_report
void* OSPhysicalToCached(u32 paddr);
u32 OSCachedToPhysical(void* caddr);
#ifdef __cplusplus
}
#endif
#endif
