#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ultra64.h>


void *fs_packtype_zip = NULL;

void osSyncPrintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}

void guMtxIdentF(float mf[4][4]) {
    int i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            mf[i][j] = (i == j) ? 1.0f : 0.0f;
        }
    }
}

void guMtxF2L(float mf[4][4], Mtx *m) {
    int i, j;
    s32 e1, e2;
    s32 ai, af;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 2; j++) {
            e1 = (s32)(mf[i][j * 2] * 65536.0f);
            e2 = (s32)(mf[i][j * 2 + 1] * 65536.0f);
            ai = (e1 & 0xFFFF0000) | ((e2 >> 16) & 0xFFFF);
            af = ((e1 << 16) & 0xFFFF0000) | (e2 & 0xFFFF);
            m->m[0][i * 2 + j] = ai;
            m->m[2][i * 2 + j] = af;
        }
    }
}

void guMtxL2F(float mf[4][4], Mtx *m) {
    int i, j;
    u32 ai, af;
    s32 q1, q2;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 2; j++) {
            ai = m->m[0][i * 2 + j];
            af = m->m[2][i * 2 + j];
            q1 = (s32)((ai & 0xFFFF0000) | ((af >> 16) & 0xFFFF));
            q2 = (s32)(((ai << 16) & 0xFFFF0000) | (af & 0xFFFF));
            mf[i][j * 2] = (float)q1 / 65536.0f;
            mf[i][j * 2 + 1] = (float)q2 / 65536.0f;
        }
    }
}

void guMtxIdent(Mtx *m) {
    float mf[4][4];
    guMtxIdentF(mf);
    guMtxF2L(mf, m);
}

void guTranslateF(float mf[4][4], float x, float y, float z) {
    guMtxIdentF(mf);
    mf[3][0] = x;
    mf[3][1] = y;
    mf[3][2] = z;
}

void guTranslate(Mtx *m, float x, float y, float z) {
    float mf[4][4];
    guTranslateF(mf, x, y, z);
    guMtxF2L(mf, m);
}

void guScaleF(float mf[4][4], float x, float y, float z) {
    guMtxIdentF(mf);
    mf[0][0] = x;
    mf[1][1] = y;
    mf[2][2] = z;
    mf[3][3] = 1.0f;
}

void guScale(Mtx *m, float x, float y, float z) {
    float mf[4][4];
    guScaleF(mf, x, y, z);
    guMtxF2L(mf, m);
}

void guRotateF(float mf[4][4], float a, float x, float y, float z) {
    static float dtor = 3.14159265358979323846f / 180.0f;
    float sine, cosine, ab, bc, ca, t;
    float mag = sqrtf(x * x + y * y + z * z);

    if (mag != 0.0f) {
        x /= mag;
        y /= mag;
        z /= mag;
    }

    a *= dtor;
    sine = sinf(a);
    cosine = cosf(a);
    t = 1.0f - cosine;
    ab = x * y * t;
    bc = y * z * t;
    ca = z * x * t;

    guMtxIdentF(mf);
    mf[0][0] = x * x * t + cosine;
    mf[0][1] = ab + z * sine;
    mf[0][2] = ca - y * sine;

    mf[1][0] = ab - z * sine;
    mf[1][1] = y * y * t + cosine;
    mf[1][2] = bc + x * sine;

    mf[2][0] = ca + y * sine;
    mf[2][1] = bc - x * sine;
    mf[2][2] = z * z * t + cosine;
}

void guRotate(Mtx *m, float a, float x, float y, float z) {
    float mf[4][4];
    guRotateF(mf, a, x, y, z);
    guMtxF2L(mf, m);
}

void guOrthoF(float mf[4][4], float l, float r, float b, float t, float n, float f, float scale) {
    int i, j;
    if (l == r || b == t || n == f) return;
    guMtxIdentF(mf);
    mf[0][0] = 2.0f / (r - l);
    mf[1][1] = 2.0f / (t - b);
    mf[2][2] = -2.0f / (f - n);
    mf[3][0] = -(r + l) / (r - l);
    mf[3][1] = -(t + b) / (t - b);
    mf[3][2] = -(f + n) / (f - n);
    mf[3][3] = 1.0f;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            mf[i][j] *= scale;
}

void guOrtho(Mtx *m, float l, float r, float b, float t, float n, float f, float scale) {
    float mf[4][4];
    guOrthoF(mf, l, r, b, t, n, f, scale);
    guMtxF2L(mf, m);
}

void guPerspectiveF(float mf[4][4], u16 *perspNorm, float fovy, float aspect, float near, float far, float scale) {
    float cot;
    int i, j;

    fovy *= 3.14159265358979323846f / 180.0f;
    cot = cosf(fovy / 2.0f) / sinf(fovy / 2.0f);

    guMtxIdentF(mf);
    mf[0][0] = cot / aspect;
    mf[1][1] = cot;
    mf[2][2] = (near + far) / (near - far);
    mf[2][3] = -1.0f;
    mf[3][2] = (2.0f * near * far) / (near - far);
    mf[3][3] = 0.0f;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            mf[i][j] *= scale;

    if (perspNorm != NULL) {
        if (near + far <= 2.0f) {
            *perspNorm = 0xFFFF;
        } else {
            *perspNorm = (u16)((2.0f * 65536.0f) / (near + far));
            if (*perspNorm <= 0) *perspNorm = 1;
        }
    }
}

void guPerspective(Mtx *m, u16 *perspNorm, float fovy, float aspect, float near, float far, float scale) {
    float mf[4][4];
    guPerspectiveF(mf, perspNorm, fovy, aspect, near, far, scale);
    guMtxF2L(mf, m);
}

void guLookAtF(float mf[4][4], float xEye, float yEye, float zEye,
               float xAt, float yAt, float zAt,
               float xUp, float yUp, float zUp) {
    float len, xLook, yLook, zLook, xRight, yRight, zRight;

    guMtxIdentF(mf);

    xLook = xAt - xEye;
    yLook = yAt - yEye;
    zLook = zAt - zEye;
    len = -1.0f / sqrtf(xLook * xLook + yLook * yLook + zLook * zLook);
    xLook *= len;
    yLook *= len;
    zLook *= len;

    xRight = yUp * zLook - zUp * yLook;
    yRight = zUp * xLook - xUp * zLook;
    zRight = xUp * yLook - yUp * xLook;
    len = 1.0f / sqrtf(xRight * xRight + yRight * yRight + zRight * zRight);
    xRight *= len;
    yRight *= len;
    zRight *= len;

    xUp = yLook * zRight - zLook * yRight;
    yUp = zLook * xRight - xLook * zRight;
    zUp = xLook * yRight - yLook * xRight;
    len = 1.0f / sqrtf(xUp * xUp + yUp * yUp + zUp * zUp);
    xUp *= len;
    yUp *= len;
    zUp *= len;

    mf[0][0] = xRight;
    mf[1][0] = yRight;
    mf[2][0] = zRight;
    mf[3][0] = -(xEye * xRight + yEye * yRight + zEye * zRight);

    mf[0][1] = xUp;
    mf[1][1] = yUp;
    mf[2][1] = zUp;
    mf[3][1] = -(xEye * xUp + yEye * yUp + zEye * zUp);

    mf[0][2] = xLook;
    mf[1][2] = yLook;
    mf[2][2] = zLook;
    mf[3][2] = -(xEye * xLook + yEye * yLook + zEye * zLook);

    mf[0][3] = 0.0f;
    mf[1][3] = 0.0f;
    mf[2][3] = 0.0f;
    mf[3][3] = 1.0f;
}

void guLookAt(Mtx *m, float xEye, float yEye, float zEye,
              float xAt, float yAt, float zAt,
              float xUp, float yUp, float zUp) {
    float mf[4][4];
    guLookAtF(mf, xEye, yEye, zEye, xAt, yAt, zAt, xUp, yUp, zUp);
    guMtxF2L(mf, m);
}

void guNormalize(float *x, float *y, float *z) {
    float m = 1.0f / sqrtf((*x) * (*x) + (*y) * (*y) + (*z) * (*z));
    *x *= m;
    *y *= m;
    *z *= m;
}

#include "game/main.h"
#include "game/game_init.h"
#include "audio/external.h"
#include "audio/synthesis.h"
#include "audio/seqplayer.h"
#include "audio/load.h"
#include "gfx/gfx_pc.h"

struct Config gConfig = { 0 };
s8 gAudioEnabled = TRUE;
OSIoMesg gDmaIoMesg;
OSMesgQueue gDmaMesgQueue;
OSMesg gMainReceivedMesg;
s8 gNmiResetBarsTimer = 0;

Lights1 marioLights[8] = { 0 };
u8 curMarioLightCount = 0;

u64 rspbootTextStart[1], rspbootTextEnd[1];
u64 aspMainTextStart[1], aspMainDataStart[1], aspMainDataEnd[1];
u64 gspF3DEX3_BrZTextStart[1], gspF3DEX3_BrZTextEnd[1];
u64 gspF3DEX3_BrZDataStart[1], gspF3DEX3_BrZDataEnd[1];

const Gfx ssl_dl_quicksand_pit_begin[] = { gsSPEndDisplayList() };
const Gfx ssl_dl_quicksand_pit_end[]   = { gsSPEndDisplayList() };
const Gfx ssl_dl_quicksand_pit[]       = { gsSPEndDisplayList() };
u8 ssl_movtex_tris_quicksand_pit[64]   = { 0 };

void exec_display_list(struct SPTask *spTask) {
    if (spTask != NULL && spTask->task.t.data_ptr != NULL) {
        gfx_run((Gfx *)spTask->task.t.data_ptr);
    }
}

void alSeqFileNew(ALSeqFile *f, u8 *base) {
    int i;
    if (f == NULL || base == NULL) return;
    for (i = 0; i < f->seqCount; i++) {
        if (f->seqArray[i].offset != NULL) {
            f->seqArray[i].offset = (u8 *)((uintptr_t)base + (uintptr_t)f->seqArray[i].offset);
        }
    }
}

void set_sequence_player_volume(s32 player, f32 volume) {
    if (player >= 0 && player < SEQUENCE_PLAYERS) {
        gSequencePlayers[player].fadeVolume = volume;
    }
}

void create_next_audio_buffer(s16 *samples, u32 num_samples) {
    static u64 audioCmdBuf[0x1000];
    s32 writtenCmds = 0;
    synthesis_execute(audioCmdBuf, &writtenCmds, samples, (s32)num_samples);
}

void thread6_rumble_loop(UNUSED void *arg) {
}

u32 osAiGetLength(void) {
    return 0;
}

s32 osAiSetNextBuffer(UNUSED void *addr, UNUSED u32 size) {
    return 0;
}

u32 osGetMemSize(void) {
    return 0x800000;
}

void osMapTLB(UNUSED s32 index, UNUSED OSPageMask pm, UNUSED void *vaddr, UNUSED u32 evenpaddr, UNUSED u32 oddpaddr, UNUSED s32 asid) {
}

void osUnmapTLB(UNUSED s32 index) {
}

s32 _Printf(UNUSED char *(*prout)(char *, const char *, size_t), char *dst, const char *fmt, va_list args) {
    if (dst != NULL) {
        return vsprintf(dst, fmt, args);
    }
    return 0;
}
