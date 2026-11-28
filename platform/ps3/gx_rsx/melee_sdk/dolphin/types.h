/* The GameCube SDK base types melee-ps3's GX code uses, for building it as C next to Aurora (whose
 * dolphin headers assume C++). DuskOnPS3. */
#ifndef TP3_MELEE_DOLPHIN_TYPES_H
#define TP3_MELEE_DOLPHIN_TYPES_H
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef float f32;
typedef double f64;
typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile s32 vs32;
typedef int BOOL;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#endif
