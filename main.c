#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <stdlib.h>

PSP_MODULE_INFO("BajaArena", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static unsigned int __attribute__((aligned(16))) list[262144];
typedef struct { unsigned int c; float x, y, z; } V;
typedef struct { float x, y, z, yaw, hp, en; int punch, cool, dash, block, flash, charging; float ox, oz, walk; } Bot;
typedef struct { float x, y, z, vx, vy, vz, r, dmg; int owner, life; } Shot;
static Bot b[2];
static Shot s[16];

static int exitCb(int a, int c, void *d) { sceKernelExitGame(); return 0; }
static int cbThread(SceSize n, void *p) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", exitCb, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

static void rect(float x, float y, float w, float h, unsigned int c);

static void box(float x, float y, float z, float w, float h, float d, unsigned int col) {
    static const char idx[36] = {0,1,2,2,1,3, 4,6,5,5,6,7, 0,4,1,1,4,5,
                                 2,3,6,6,3,7, 0,2,4,4,2,6, 1,5,3,3,5,7};
    V *v = sceGuGetMemory(36 * sizeof(V));
    int i;
    for (i = 0; i < 36; i++) {
        int k = idx[i], face = i / 6;
        unsigned int shade = face == 3 ? 255 : face == 2 ? 110 : 160 + face * 15;
        unsigned int r = (col & 255) * shade / 255;
        unsigned int g = ((col >> 8) & 255) * shade / 255;
        unsigned int bl = ((col >> 16) & 255) * shade / 255;
        v[i].c = 0xff000000 | (bl << 16) | (g << 8) | r;
        v[i].x = x + ((k & 1) ? w : -w) / 2;
        v[i].y = y + ((k & 2) ? h : -h) / 2;
        v[i].z = z + ((k & 4) ? d : -d) / 2;
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 36, 0, v);
}

static void place(float x, float y, float z, float yaw) {
    ScePspFVector3 p = {x, y, z};
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumTranslate(&p);
    sceGumRotateY(yaw);
}

static int frame;

static void glow(int on) {
    if (on) {
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0x00999999, 0x00ffffff);
        sceGuDepthMask(GU_TRUE);
    } else {
        sceGuDisable(GU_BLEND);
        sceGuDepthMask(GU_FALSE);
    }
}

static void robot(Bot *r, unsigned int col, unsigned int trim) {
    unsigned int dark = 0xff3a3432, metal = 0xffb8aaa0;
    float moved = fabsf(r->x - r->ox) + fabsf(r->z - r->oz);
    float swing, bob, reach = r->punch > 8 ? 0.9f : 0.0f;
    int side;
    r->ox = r->x;
    r->oz = r->z;
    if (moved > 0.01f && r->y < 0.1f) r->walk += 0.3f;
    swing = moved > 0.01f && r->y < 0.1f ? sinf(r->walk) * 0.25f : 0;
    bob = sinf(frame * 0.08f) * 0.04f;
    if (r->flash) col = trim = 0xffffffff;

    place(r->x, 0.02f, r->z, r->yaw);
    box(0, 0, 0, 1.5f - r->y * 0.1f, 0.02f, 1.1f - r->y * 0.07f, 0xff181412);

    place(r->x, r->y, r->z, r->yaw);
    for (side = -1; side <= 1; side += 2) {
        float f = swing * side;
        box(side*0.33f, 0.12f, f + 0.1f, 0.45f, 0.24f, 0.65f, col);
        box(side*0.32f, 0.45f, f * 0.7f, 0.28f, 0.5f, 0.32f, metal);
        box(side*0.32f, 0.68f, f * 0.5f + 0.1f, 0.36f, 0.22f, 0.36f, trim);
        box(side*0.28f, 0.9f, f * 0.3f, 0.34f, 0.35f, 0.4f, dark);
    }
    box(0, 1.1f + bob, 0, 0.75f, 0.25f, 0.5f, metal);
    box(0, 1.35f + bob, 0, 0.6f, 0.3f, 0.45f, dark);
    box(0, 1.75f + bob, 0, 1.15f, 0.6f, 0.7f, col);
    box(0, 1.6f + bob, 0.36f, 0.6f, 0.2f, 0.08f, trim);
    box(0, 1.82f + bob, 0.38f, 0.24f, 0.24f, 0.06f, 0xff80ffff);
    box(0, 2.32f + bob, 0, 0.46f, 0.42f, 0.46f, metal);
    box(0, 2.56f + bob, 0, 0.52f, 0.14f, 0.52f, col);
    box(0, 2.34f + bob, 0.25f, 0.36f, 0.1f, 0.04f, 0xff30ffff);
    box(0, 2.72f + bob, 0.1f, 0.08f, 0.3f, 0.3f, trim);
    for (side = -1; side <= 1; side += 2) {
        float e = side > 0 ? reach : 0;
        box(side*0.82f, 1.95f + bob, 0, 0.55f, 0.42f, 0.65f, col);
        box(side*0.82f, 2.18f + bob, 0, 0.45f, 0.08f, 0.55f, trim);
        box(side*0.85f, 1.55f + bob, e * 0.4f, 0.24f, 0.45f, 0.28f + e * 0.6f, metal);
        box(side*0.87f, 1.15f + bob + e * 0.6f, e, 0.38f, 0.55f - e * 0.2f, 0.42f + e * 0.4f, col);
        box(side*0.87f, 0.82f + bob + e * 0.8f, e * 1.4f, 0.28f, 0.22f, 0.3f, dark);
        box(side*0.3f, 1.75f + bob, -0.5f, 0.32f, 0.75f, 0.3f, dark);
    }

    glow(1);
    if (r->y > 0.1f || r->dash) {
        float len = 0.5f + (frame % 3) * 0.15f;
        for (side = -1; side <= 1; side += 2) {
            box(side*0.3f, 1.3f - len / 2, -0.5f, 0.22f, len, 0.22f, 0xff1070ff);
            box(side*0.3f, 1.25f, -0.5f, 0.14f, 0.3f, 0.14f, 0xff80ffff);
        }
    }
    if (r->charging)
        for (side = 0; side < 8; side++) {
            float t = side * 0.785f + frame * 0.1f;
            float h = ((frame * 3 + side * 11) % 40) / 14.0f;
            box(cosf(t), h, sinf(t), 0.1f, 0.6f, 0.1f, 0xff30d0ff);
        }
    if (r->block) box(0, 1.4f, 0.85f, 1.8f, 2.0f, 0.06f, 0xff804020);
    glow(0);
}

static void scenery(void) {
    int i, j;
    place(0, 0, 0, 0);
    box(0, -1.2f, 0, 70, 0.2f, 70, 0xff241818);
    for (i = 0; i < 8; i++)
        for (j = 0; j < 8; j++)
            box(i*3.2f - 11.2f, -0.25f, j*3.2f - 11.2f, 3.05f, 0.5f, 3.05f,
                (i + j) & 1 ? 0xff605450 : 0xff4a403c);
    box(0, -0.4f, 0, 25.5f, 0.5f, 25.5f, 0xffc0a000);
    for (i = 0; i < 24; i++) {
        float t = i * 0.2618f, h = 4 + (i * 7) % 9;
        place(cosf(t) * 25, -1, sinf(t) * 25, 1.5708f - t);
        box(0, h / 2, 0, 3.5f, h, 3, i & 1 ? 0xff503028 : 0xff402430);
        box(0, h + 0.15f, 0, 3.6f, 0.2f, 3.1f, i % 3 ? 0xffff40c0 : 0xffffd020);
        for (j = 1; j < h - 1; j += 2)
            box((i + j) % 3 - 1.0f, j, -1.55f, 0.6f, 0.7f, 0.05f, 0xff60e0ff);
    }
}

static void sky(void) {
    int i;
    sceGuDisable(GU_DEPTH_TEST);
    for (i = 0; i < 17; i++)
        rect(0, i * 16, 480, 16, 0xff000000 | ((60 + i*5) << 16) | ((10 + i*4) << 8) | (20 + i*12));
    for (i = 0; i < 50; i++)
        rect((i * 97) % 480, (i * 53) % 100, 2, 2, 0xffffffff);
    sceGuEnable(GU_DEPTH_TEST);
}

static void rect(float x, float y, float w, float h, unsigned int c) {
    V *v = sceGuGetMemory(2 * sizeof(V));
    v[0].c = c; v[0].x = x;     v[0].y = y;     v[0].z = 0;
    v[1].c = c; v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}

static void reset(void) {
    int i;
    for (i = 0; i < 2; i++) {
        Bot n = {0, 0, i ? 6.0f : -6.0f, 0, 100, 30, 0, 0, 0, 0, 0};
        b[i] = n;
    }
    for (i = 0; i < 16; i++) s[i].life = 0;
}

static void hurt(Bot *t, float dmg) {
    t->hp -= t->block ? dmg * 0.2f : dmg;
    t->flash = 6;
    if (t->hp < 0) t->hp = 0;
}

static void fire(int who, int big) {
    Bot *a = &b[who], *t = &b[1 - who];
    float cost = big ? 100 : 15;
    float dx = t->x - a->x, dy = t->y - a->y, dz = t->z - a->z;
    float len = sqrtf(dx*dx + dy*dy + dz*dz) + 0.001f, spd = big ? 0.3f : 0.45f;
    int i;
    if (a->cool || a->en < cost) return;
    for (i = 0; i < 16; i++) if (!s[i].life) {
        Shot n = {a->x, a->y + 1.4f, a->z, dx/len*spd, dy/len*spd, dz/len*spd,
                  big ? 1.8f : 0.4f, big ? 40 : 6, who, 90};
        s[i] = n;
        a->en -= cost;
        a->cool = big ? 60 : 18;
        return;
    }
}

static void punch(int who) {
    Bot *a = &b[who], *t = &b[1 - who];
    float dx = t->x - a->x, dy = t->y - a->y, dz = t->z - a->z;
    if (a->cool) return;
    a->punch = 16;
    a->cool = 20;
    if (dx*dx + dy*dy + dz*dz < 5.0f) {
        hurt(t, 7);
        a->en += 5;
    }
}

static void move(Bot *a, float mx, float mz, int up) {
    float spd = a->dash ? 0.45f : a->block ? 0.05f : 0.14f;
    a->x += mx * spd;
    a->z += mz * spd;
    a->y += up ? 0.14f : -0.1f;
    if (a->y < 0) a->y = 0;
    if (a->y > 7) a->y = 7;
    if (a->x < -12) a->x = -12;
    if (a->x > 12) a->x = 12;
    if (a->z < -12) a->z = -12;
    if (a->z > 12) a->z = 12;
    if (a->en > 100) a->en = 100;
    if (a->punch) a->punch--;
    if (a->cool) a->cool--;
    if (a->dash) a->dash--;
    if (a->flash) a->flash--;
}

static void update(SceCtrlData *p, unsigned int hit) {
    Bot *me = &b[0], *ai = &b[1];
    float dx = ai->x - me->x, dz = ai->z - me->z;
    float dist = sqrtf(dx*dx + dz*dz) + 0.001f, fx = dx / dist, fz = dz / dist;
    float ax = (p->Lx - 128) / 128.0f, ay = (128 - p->Ly) / 128.0f;
    int i, charge;
    if (fabsf(ax) < 0.25f) ax = 0;
    if (fabsf(ay) < 0.25f) ay = 0;
    me->yaw = atan2f(dx, dz);
    ai->yaw = atan2f(-dx, -dz);

    me->block = (p->Buttons & PSP_CTRL_RTRIGGER) != 0;
    charge = (p->Buttons & PSP_CTRL_LTRIGGER) && !me->block;
    me->charging = charge;
    if (charge) me->en += 0.6f;
    if (hit & PSP_CTRL_TRIANGLE) fire(0, charge && me->en >= 100);
    if ((hit & PSP_CTRL_SQUARE) && !me->block) punch(0);
    if (hit & PSP_CTRL_CIRCLE) me->dash = 10;
    move(me, charge ? 0 : fx*ay - fz*ax, charge ? 0 : fz*ay + fx*ax,
         p->Buttons & PSP_CTRL_CROSS);

    ai->block = dist < 3 && rand() % 100 < 15;
    charge = ai->en < 30 && dist > 5;
    ai->charging = charge;
    if (charge) ai->en += 0.5f;
    if (!ai->block && dist < 2.2f && rand() % 100 < 4) punch(1);
    if (dist > 4 && rand() % 100 < 2) fire(1, ai->en >= 100);
    if (rand() % 200 == 0) ai->dash = 10;
    i = (!charge && dist > 2) ? 1 : 0;
    move(ai, -fx * i * 0.6f, -fz * i * 0.6f, me->y > ai->y + 0.3f);

    for (i = 0; i < 16; i++) if (s[i].life) {
        Bot *t = &b[1 - s[i].owner];
        float ex, ey, ez, rr = s[i].r + 0.8f;
        s[i].x += s[i].vx; s[i].y += s[i].vy; s[i].z += s[i].vz;
        s[i].life--;
        ex = t->x - s[i].x; ey = t->y + 1.4f - s[i].y; ez = t->z - s[i].z;
        if (ex*ex + ey*ey + ez*ez < rr*rr) {
            hurt(t, s[i].dmg);
            s[i].life = 0;
        }
    }
}

static void draw(void) {
    float dx = b[1].x - b[0].x, dz = b[1].z - b[0].z;
    float d = sqrtf(dx*dx + dz*dz) + 0.001f;
    ScePspFVector3 eye = {b[0].x - dx/d*7, b[0].y + 4.5f, b[0].z - dz/d*7};
    ScePspFVector3 at = {b[1].x, (b[0].y + b[1].y) / 2 + 1, b[1].z};
    ScePspFVector3 up = {0, 1, 0};
    int i, j;

    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(0xff402010);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    frame++;
    sky();
    sceGuEnable(GU_DEPTH_TEST);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(60.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &at, &up);

    scenery();
    robot(&b[0], 0xffe06818, 0xff20d8ff);
    robot(&b[1], 0xff2828d0, 0xffd0d0d0);
    glow(1);
    for (i = 0; i < 16; i++) if (s[i].life) {
        unsigned int col = s[i].owner ? 0xff2030ff : 0xffff9020;
        for (j = 0; j < 4; j++) {
            float r = s[i].r * (1 - j * 0.18f);
            place(s[i].x - s[i].vx*j, s[i].y - s[i].vy*j, s[i].z - s[i].vz*j, frame * 0.4f + j);
            box(0, 0, 0, r, r, r, col);
            if (!j) box(0, 0, 0, r * 1.7f, r * 0.5f, r * 1.7f, col);
        }
    }
    for (i = 0; i < 2; i++) if (b[i].flash) {
        place(b[i].x, b[i].y + 1.6f, b[i].z, 0);
        for (j = 0; j < 8; j++) {
            float t = j * 0.785f, r = (7 - b[i].flash) * 0.25f + 0.3f;
            box(cosf(t) * r, sinf(t) * r, 0, 0.2f, 0.2f, 0.2f, 0xff40e0ff);
        }
    }
    glow(0);

    sceGuDisable(GU_DEPTH_TEST);
    for (i = 0; i < 2; i++) {
        float x = i ? 270 : 10;
        rect(x, 10, 200, 10, 0xff202020);
        rect(x, 10, b[i].hp * 2, 10, 0xff30d030);
        rect(x, 23, 200, 5, 0xff202020);
        rect(x, 23, b[i].en * 2, 5, b[i].en >= 100 ? 0xff00ffff : 0xffe0a000);
    }
    if (b[0].hp <= 0 || b[1].hp <= 0)
        rect(140, 110, 200, 40, b[1].hp <= 0 ? 0xffff8020 : 0xff2030e0);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

int main(void) {
    SceCtrlData pad;
    unsigned int old = 0;
    int th = sceKernelCreateThread("cb", cbThread, 0x11, 0xFA0, 0, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);

    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void*)0, 512);
    sceGuDispBuffer(480, 272, (void*)0x88000, 512);
    sceGuDepthBuffer((void*)0x110000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    reset();
    for (;;) {
        unsigned int hit;
        sceCtrlReadBufferPositive(&pad, 1);
        hit = pad.Buttons & ~old;
        old = pad.Buttons;
        if (b[0].hp > 0 && b[1].hp > 0) update(&pad, hit);
        else if (hit & PSP_CTRL_START) reset();
        draw();
    }
    return 0;
}
