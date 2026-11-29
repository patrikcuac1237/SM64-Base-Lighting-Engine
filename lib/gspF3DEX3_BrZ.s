#include "macros.inc"
.set UCODE_SIZE, 0x800

.section .text

.balign 16
glabel gspF3DEX3_BrZTextStart
    .incbin "lib/PR/f3dex3/F3DEX3_BrZ.code"
glabel gspF3DEX3_BrZTextEnd

/* DATA SECTION START */

.section .data

.balign 16
glabel gspF3DEX3_BrZDataStart
    .incbin "lib/PR/f3dex3/F3DEX3_BrZ.data"
glabel gspF3DEX3_BrZDataEnd
