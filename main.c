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
typedef struct { float x, y, z, yaw, hp, en; int punch, cool, dash, block, flash; } Bot;
typedef struct { float x, y, z, vx, vy, vz, r, dmg; int owner, life; } Shot;
static Bot b[2];
static Shot s[16];

static int exitCb(int a, int c, void *d) { sceKernelExitGame(); return 0; }
static int cbThread(SceSize n, void *p) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", exitCb, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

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

static void robot(Bot *r, unsigned int col) {
    unsigned int dark = 0xff444444;
    float reach = r->punch > 8 ? 0.9f : 0.0f;
    if (r->flash) col = 0xffffffff;
    place(r->x, r->y, r->z, r->yaw);
    box(-0.3f, 0.45f, 0, 0.35f, 0.9f, 0.4f, dark);
    box(0.3f, 0.45f, 0, 0.35f, 0.9f, 0.4f, dark);
    box(0, 1.4f, 0, 1.1f, 1.0f, 0.7f, col);
    box(0, 2.2f, 0, 0.5f, 0.5f, 0.5f, col);
    box(0, 2.25f, 0.27f, 0.35f, 0.12f, 0.05f, 0xff00ffff);
    box(-0.75f, 1.4f, 0, 0.3f, 0.9f, 0.35f, dark);
    box(0.75f, 1.4f, reach, 0.3f, 0.9f - reach * 0.6f, 0.35f + reach, dark);
    if (r->block) box(0, 1.4f, 0.8f, 1.6f, 1.6f, 0.08f, 0xffffcc66);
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
    if (charge) me->en += 0.6f;
    if (hit & PSP_CTRL_TRIANGLE) fire(0, charge && me->en >= 100);
    if ((hit & PSP_CTRL_SQUARE) && !me->block) punch(0);
    if (hit & PSP_CTRL_CIRCLE) me->dash = 10;
    move(me, charge ? 0 : fx*ay - fz*ax, charge ? 0 : fz*ay + fx*ax,
         p->Buttons & PSP_CTRL_CROSS);

    ai->block = dist < 3 && rand() % 100 < 15;
    charge = ai->en < 30 && dist > 5;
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
    sceGuEnable(GU_DEPTH_TEST);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(60.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &at, &up);

    place(0, 0, 0, 0);
    for (i = 0; i < 8; i++)
        for (j = 0; j < 8; j++)
            box(i*3.2f - 11.2f, -0.25f, j*3.2f - 11.2f, 3.2f, 0.5f, 3.2f,
                (i + j) & 1 ? 0xff707070 : 0xff505050);
    robot(&b[0], 0xffff8020);
    robot(&b[1], 0xff2030e0);
    for (i = 0; i < 16; i++) if (s[i].life) {
        place(s[i].x, s[i].y, s[i].z, s[i].life * 0.3f);
        box(0, 0, 0, s[i].r, s[i].r, s[i].r, s[i].owner ? 0xff4060ff : 0xffffee40);
    }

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
