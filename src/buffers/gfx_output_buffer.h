#ifndef GFX_OUTPUT_BUFFER_H
#define GFX_OUTPUT_BUFFER_H

#include <PR/ultratypes.h>

extern #ifdef TARGET_PC
u64 gGfxSPTaskOutputBuffer[0x8000];
#else
u64 gGfxSPTaskOutputBuffer[0x2fc0];
#endif

#endif // GFX_OUTPUT_BUFFER_H
