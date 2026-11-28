/* The OS calls melee-ps3's GX code makes. OSReport is Aurora's; the address translations are
 * DuskOnPS3's region map (gx_rsx/melee_os_shim.c), named through -D in CMake. DuskOnPS3. */
#ifndef TP3_MELEE_DOLPHIN_OS_H
#define TP3_MELEE_DOLPHIN_OS_H
#include <dolphin/types.h>
#ifdef __cplusplus
extern "C" {
#endif
void OSReport(const char* fmt, ...);
void* OSPhysicalToCached(u32 paddr);
u32 OSCachedToPhysical(void* caddr);
#ifdef __cplusplus
}
#endif
#endif
