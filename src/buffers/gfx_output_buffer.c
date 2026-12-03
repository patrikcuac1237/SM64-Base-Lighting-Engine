#include <ultra64.h>
#include "gfx_output_buffer.h"

#ifdef TARGET_PC
u64 gGfxSPTaskOutputBuffer[0x8000];
#else
u64 gGfxSPTaskOutputBuffer[0x2fc0];
#endif
