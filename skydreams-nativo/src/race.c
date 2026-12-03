// Logica della gara: stessa fisica, piloti del computer e oggetti del gioco web
#include "game.h"
#include "track.h"

Game G;

typedef struct { float skill, catchUp, leadCap; int shellCool; float boostP, bananaP; } Diff;
static const Diff DIFFS[3] = {
    { .91f, .08f, .35f, 0, .0004f, 0 },
    { .985f, .2f, .12f, 1100, .0008f, .0006f },
    { 1.02f, .32f, .04f, 600, .0015f, .0012f },
};
#define RACE_RUBBER .012f
#define RIVAL_FALL_FRAMES 50
#define BUMP_PUSH 1.4f
#define STAR_FRAMES 480
#define JUMP_FRAMES 600
#define WINGS_FRAMES 360
#define WING_Y .95f
#define G_NORMAL .006f
#define G_LONG .0036f

const VehDef VEH[V_COUNT] = {
    { "Fiat Panda", "Il mezzo originale", "Panda", "Panda", 1.95f, { 255, 59, 48, 255 } },
    { "Sebeto Fantasma", "In Vespa 50 Special bianca", "Sebeto Fantasma", "Sebeto", 1.95f, { 0x8f, 0xb4, 0xff, 255 } },
    { "Ape Car", "Piaggio a tre ruote", "Ape Car", "Ape", 2.0f, { 0x7f, 0xd0, 0x7f, 255 } },
    { "Daewoo Matiz", "La piccola coreana", "Matiz", "Matiz", 1.85f, { 0xff, 0x9a, 0xd0, 255 } },
    { "Tuk Tuk", "Risciò a motore da Chennai", "Tuk Tuk", "Tuk Tuk", 1.8f, { 0xff, 0xb3, 0x47, 255 } },
};
const Color PANDA_COLORS[4] = { { 0x94, 0x76, 0x3A, 255 }, { 0x3B, 0x4C, 0x43, 255 }, { 0xC4, 0x1E, 0x3A, 255 }, { 0xF4, 0xF5, 0xF0, 255 } };
const char *PANDA_COLOR_NAMES[4] = { "Panda Gialla", "Panda Verde", "Panda Rossa", "Panda Bianca" };
static const Color PANDA_DOTS[4] = { { 0xd9, 0xb0, 0x4a, 255 }, { 0x4f, 0xae, 0x7a, 255 }, { 0xff, 0x4d, 0x6d, 255 }, { 0xf2, 0xf2, 0xf2, 255 } };
static const Color PANDA_EXTRA[4] = { { 0x2F, 0x5D, 0xA8, 255 }, { 0xE8, 0x77, 0x22, 255 }, { 0x6B, 0x3F, 0xA0, 255 }, { 0x2a, 0x2a, 0x2a, 255 } };
static const char *PANDA_EXTRA_NAMES[4] = { "Panda Blu", "Panda Arancio", "Panda Viola", "Panda Nera" };
static const Color PANDA_EXTRA_DOTS[4] = { { 0x4d, 0x7f, 0xe0, 255 }, { 0xff, 0x9a, 0x3c, 255 }, { 0xa0, 0x70, 0xe0, 255 }, { 0x55, 0x55, 0x55, 255 } };
const Color HUMAN_COLORS[4] = { { 0xff, 0xd2, 0x4d, 255 }, { 0x4f, 0xd0, 0xff, 255 }, { 0xff, 0x6b, 0x9d, 255 }, { 0x8d, 0xff, 0x6b, 255 } };

static float rnd(void) { return (float)GetRandomValue(0, 1000000) / 1000001.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
float RaceBaseSpeed(float pz) { return fminf(.46f, .26f + pz / 9000.0f); }
const char *FmtTime(float t) { static char b[4][16]; static int k; k = (k + 1) & 3; int m = (int)(t / 60); float s = t - m * 60; snprintf(b[k], 16, "%d:%s%.1f", m, s < 10 ? "0" : "", s); return b[k]; }
int ItemIcon(int it) { static const int m[IT_COUNT] = { E_MUSHROOM, E_STAR, E_TURTLE, E_BANANA, E_BRIDGE, E_KANGAROO, E_WING }; return it >= 0 && it < IT_COUNT ? m[it] : E_NONE; }

void Toast(Racer *R, int icon, const char *txt) {
    if (!R->human) return;
    R->toastT = 100; R->toastIcon = icon; snprintf(R->toast, sizeof R->toast, "%s", txt);
}
static void ToastAll(int icon, const char *txt, float pz, float range) {
    for (int i = 0; i < G.nRacers; i++) if (G.r[i].human && fabsf(G.r[i].pz - pz) < range) Toast(&G.r[i], icon, txt);
}

// ---- piste: punto solido su qualunque pista, preferendo "pref" ----
int TrackAtF(float pz, float wx, int pref) {
    int row = (int)floorf(pz);
    if (pref >= 0) { int l = (int)lroundf(wx - worldOff(pref, pz) + 3); if (l >= 0 && l < LANES && rowSolidT(pref, row, l)) return pref; }
    for (int k = 0; k < TS.n; k++) {
        if (k == pref) continue;
        int l = (int)lroundf(wx - worldOff(k, pz) + 3);
        if (l >= 0 && l < LANES && rowSolidT(k, row, l)) return k;
    }
    return -1;
}
int SolidAtF(float pz, float wx) { return TrackAtF(pz, wx, -1) >= 0; }
static int ownSolid(int k, float pz, float x) { int l = (int)lroundf(x + 3); return l >= 0 && l < LANES && rowSolidT(k, (int)floorf(pz), l); }

// ---- pacchi sorpresa ----
int BoxCount(int row, float *out) {
    int n = 0, nt = TS.nRace;
    for (int t = 0; t < nt; t++) {
        float base = worldOff(t, (float)row);
        for (int l = -2; l <= 2; l += 2) {
            float W = base + l; int dup = 0;
            for (int j = 0; j < n; j++) if (fabsf(out[j] - W) < .8f) dup = 1;
            if (!dup && n < 16) out[n++] = W;
        }
    }
    return n;
}
static int boxSlot(int row) { return (row - BOX_FIRST) / BOX_EVERY; }
int BoxTakenUntil(int row, int i) { int s = boxSlot(row); if (s < 0 || s >= (int)(sizeof G.boxTaken / sizeof G.boxTaken[0])) return 0; return G.boxTaken[s][i]; }
static int boxTake(int row, float wx) {
    if (!isBoxRow(row)) return 0;
    float bs[16]; int n = BoxCount(row, bs), s = boxSlot(row);
    for (int i = 0; i < n; i++) {
        if (G.boxTaken[s][i] > G.boxClock) continue;
        if (fabsf(wx - bs[i]) < .75f) { G.boxTaken[s][i] = G.boxClock + BOX_RESPAWN; return 1; }
    }
    return 0;
}

int RacePlace(const Racer *R) {
    int p = 1;
    for (int i = 0; i < G.nRacers; i++) {
        const Racer *o = &G.r[i]; if (o == R) continue;
        if (R->done) { if (o->done && o->time < R->time) p++; }
        else if (o->done || o->pz > R->pz) p++;
    }
    return p;
}
int RollItemFor(int place) {
    float back = (float)(place - 1) * 3.0f / (G.nRacers - 1);   // 0 = primo ... 3 = ultimo (come nel web con 4)
    float w[IT_COUNT] = { 1.2f + back * .8f, .1f + back * .7f, .8f + back * .5f, 1.6f - back * .35f, 1.3f, 1.0f, .45f + back * .3f };
    float tot = 0; for (int k = 0; k < IT_COUNT; k++) tot += fmaxf(.1f, w[k]);
    float r = rnd() * tot;
    for (int k = 0; k < IT_COUNT; k++) { r -= fmaxf(.1f, w[k]); if (r <= 0) return k; }
    return IT_TURBO;
}
static int aiRoll(Racer *R) {
    const Diff *D = &DIFFS[G.diff];
    int ahead = 0; for (int i = 0; i < G.nRacers; i++) if (&G.r[i] != R && G.r[i].pz > R->pz) ahead++;
    float b = ahead / (float)(G.nRacers - 1);
    float w[4] = { 1 + 2 * b, D->shellCool ? .8f + b : 0, D->bananaP > 0 ? 1.6f - 1.2f * b : 0, .05f + .8f * b };
    int ids[4] = { IT_TURBO, IT_SHELL, IT_BANANA, IT_STAR };
    float tot = 0; for (int k = 0; k < 4; k++) tot += w[k];
    float r = rnd() * tot; for (int k = 0; k < 4; k++) { r -= w[k]; if (r <= 0) return ids[k]; }
    return IT_TURBO;
}

// ---- particelle ----
void SpawnParticle(int kind, float pz, float wx, float h, float vz, float vx, float vh, int life, float size, float grow, Color col) {
    for (int i = 0; i < (int)(sizeof G.parts / sizeof G.parts[0]); i++) if (!G.parts[i].active) {
        Particle *p = &G.parts[i];
        *p = (Particle){ 1, kind, 0, life, pz, wx, h, vz, vx, vh, size, grow, rnd() * 6, col };
        return;
    }
}
static void explosion(float pz, float wx, float h) {
    for (int i = 0; i < 12; i++) {
        float a = rnd() * 6.283f, up = rnd() * 1.4f;
        Vector3 d = Vector3Normalize((Vector3){ cosf(a), up, sinf(a) });
        SpawnParticle(PK_TETRA, pz, wx, h + .25f, d.z * .03f, d.x * .045f, d.y * .045f, 30, .35f, .97f, (Color){ 255, 170, 51, 255 });
    }
}

// ---- banane e gusci ----
static void dropBanana(int row, float W) {
    int n = 0; for (int i = 0; i < 20; i++) n += G.bananas[i].active;
    if (n > 16) return;
    for (int i = 0; i < 20; i++) if (!G.bananas[i].active) { G.bananas[i] = (Banana){ 1, row, W }; return; }
}
static void fireShell(Racer *from, int target) {
    for (int i = 0; i < 24; i++) if (!G.shells[i].active) {
        Shell *s = &G.shells[i];
        *s = (Shell){ 1, target, (int)(from - G.r), 0, from->trk, from->pz + .5f, from->wx, .4f, from->x, target >= 0 && G.r[target].human ? (Color){ 255, 59, 48, 255 } : (Color){ 46, 204, 64, 255 } };
        Sfx(SFX_ITEM);
        return;
    }
}
static void hitBy(Racer *R, int kind) {   // kind 0 guscio, 1 banana
    if (R->star > 0) { Toast(R, E_STAR, kind ? "Banana schiacciata!" : "Guscio respinto!"); return; }
    if (kind == 0) { R->spin = R->human ? 70 : 110; Toast(R, E_TURTLE, "Sei stato colpito!"); }
    else { R->spin = R->human ? 60 : 90; Toast(R, E_BANANA, "Scivolato!"); }
    if (R->human) Sfx(SFX_HIT);
}

void RaceUseItem(int hi) {
    Racer *R = &G.r[G.humanIdx[hi]];
    if (G.state == RS_COUNTDOWN || R->item < 0 || R->roulette > 0) return;
    int it = R->item; if (it >= IT_COUNT) return;
    static const char *msg[IT_COUNT] = { "TURBO!", "STELLA! Invincibile e vola sui buchi", "Guscio!", "Banana lasciata!", "Ponte!", "SUPER SALTO", "ALI!" };
    if (it == IT_TURBO) { R->boost = 150; R->stun = 0; }
    else if (it == IT_SHELL) {
        int tgt = -1; float bd = 1e9f;
        for (int i = 0; i < G.nRacers; i++) { Racer *o = &G.r[i]; float d = o->pz - R->pz; if (o != R && !o->done && d > 1 && d < 38 && d < bd) { bd = d; tgt = i; } }
        fireShell(R, tgt);   // senza nessuno davanti va dritto
    }
    else if (it == IT_BRIDGE) { int f = (int)R->pz - 3; bridgeFill(R->trk, f, f + 24); }
    else if (it == IT_STAR) { R->star = STAR_FRAMES; R->spin = R->stun = 0; }
    else if (it == IT_BANANA) dropBanana((int)floorf(R->pz) - 1, worldOff(R->trk, R->pz) + roundf(R->x));
    else if (it == IT_JUMP) R->jumpT = JUMP_FRAMES;
    else if (it == IT_WINGS) { R->wingsT = WINGS_FRAMES; R->wingHold = 0; }
    Toast(R, ItemIcon(it), msg[it]);
    if (it != IT_SHELL) Sfx(SFX_ITEM);
    R->item = IT_NONE;
}

// ---- partenza ----
void RaceStart(void) {
    int nt = 4;
    TracksInit(nt, (unsigned)GetRandomValue(1, 0x7fffffff));
    memset(G.bananas, 0, sizeof G.bananas); memset(G.shells, 0, sizeof G.shells); memset(G.parts, 0, sizeof G.parts);
    memset(G.boxTaken, 0, sizeof G.boxTaken); G.boxClock = 0;
    G.tick = 0; G.state = RS_COUNTDOWN; G.cd = 3 * 60 + 40; G.resultsAt = -1; G.results = 0; G.paused = 0; G.inRace = 1;
    G.nRacers = MAX_RACERS;
    int H = G.nHumans < 1 ? 1 : G.nHumans > 4 ? 4 : G.nHumans;
    static const int humanTracks[4] = { 1, 2, 0, 3 };
    // mezzi degli umani: G1 sceglie, gli altri a turno
    int vord[V_COUNT], nv = 0; vord[nv++] = G.veh; for (int v = 0; v < V_COUNT; v++) if (v != G.veh) vord[nv++] = v;
    int usedPanda[4] = { 0 }, usedVeh[V_COUNT] = { 0 };
    int pc[4], npc = 0; pc[npc++] = G.pandaCol; for (int c = 0; c < 4; c++) if (c != G.pandaCol) pc[npc++] = c;
    int pcUse = 0;
    // posti: 2 per pista
    int slotsTaken[4] = { 0 };
    memset(G.r, 0, sizeof G.r);
    memset(G.in, 0, sizeof G.in);   // niente oggetti o salti "rimasti premuti" dalla gara prima
    int n = 0;
    for (int h = 0; h < H; h++) {
        Racer *R = &G.r[n]; int v = vord[h % nv];
        R->human = 1; R->pid = h; R->veh = v; usedVeh[v] = 1;
        if (v == V_PANDA) { int c = pc[pcUse++ % 4]; usedPanda[c] = 1; R->paint = PANDA_COLORS[c]; R->painted = 1; }
        R->dot = HUMAN_COLORS[h];
        snprintf(R->name, sizeof R->name, "G%d · %s", h + 1, VEH[v].shortName);
        R->trk = R->homeTrk = humanTracks[h]; R->x = R->tx = -1; slotsTaken[R->trk]++;
        G.humanIdx[h] = n; n++;
    }
    // piloti del computer: prima gli altri mezzi, poi le Panda dei colori rimasti
    typedef struct { int veh; Color c; int painted; const char *name; Color dot; } Pool;
    Pool pool[16]; int np = 0;
    for (int v = 1; v < V_COUNT; v++) if (!usedVeh[v]) pool[np++] = (Pool){ v, WHITE, 0, VEH[v].name, VEH[v].dot };
    for (int c = 0; c < 4; c++) if (!usedPanda[c]) pool[np++] = (Pool){ V_PANDA, PANDA_COLORS[c], 1, PANDA_COLOR_NAMES[c], PANDA_DOTS[c] };
    for (int c = 0; c < 4; c++) pool[np++] = (Pool){ V_PANDA, PANDA_EXTRA[c], 1, PANDA_EXTRA_NAMES[c], PANDA_EXTRA_DOTS[c] };
    int ai = 0;
    (void)npc;
    for (int w = 0; w < 4 && n < MAX_RACERS; w++) for (int k = slotsTaken[w]; k < 2 && n < MAX_RACERS; k++) {
        Racer *R = &G.r[n]; Pool *p = &pool[ai % np];
        R->veh = p->veh; R->paint = p->c; R->painted = p->painted; R->dot = p->dot; snprintf(R->name, sizeof R->name, "%s", p->name);
        R->trk = R->homeTrk = w; R->x = R->tx = k ? 1 : -1;   // 2 posti per pista: -1 e +1
        R->skill = DIFFS[G.diff].skill + (ai % 4) * .012f - (ai >= 4 ? .008f : 0);
        R->cool = 360 + ai * 140;
        ai++; n++;
    }
    for (int i = 0; i < G.nRacers; i++) {
        Racer *R = &G.r[i];
        R->pz = CAM_FRONT; R->item = IT_NONE; R->lastBox = -1; R->safeZ = R->pz; R->safeTrk = R->trk; R->lastFallZ = -99;
        R->wx = worldOff(R->trk, R->pz) + R->x; R->prevX = R->x; R->lastLX = R->x;
    }
    G.plays++;
}

// ---- umani ----
static void humanFall(Racer *R) {
    if (R->done) {   // già al traguardo: nessuna penalità
        R->y = R->vy = 0;
        for (int d = 0; d <= 6; d++) for (int s = -1; s <= 1; s += 2) { int l = (int)lroundf(R->x + 3) + d * s; if (l >= 0 && l < LANES && rowSolidT(R->trk, (int)R->pz, l)) { R->x = l - 3; return; } }
        return;
    }
    R->fallCount = fabsf(R->lastFallZ - R->safeZ) < 6 ? R->fallCount + 1 : 1;
    R->lastFallZ = R->safeZ;
    int rescue = R->fallCount >= 2;
    R->trk = R->safeTrk;
    R->pz = fmaxf(CAM_FRONT, R->safeZ - 5);
    int row = (int)R->pz, best = (int)lroundf(clampf(R->safeX, -3, 3));
    static const int ds[7] = { 0, 1, -1, 2, -2, 3, -3 };
    for (int k = 0; k < 7; k++) { int l = (int)clampf(best + 3 + ds[k], 0, 6); if (rowSolidT(R->trk, row, l)) { best = l - 3; break; } }
    R->x = (float)best; R->y = R->vy = 0; R->boost = 0;
    if (rescue) { bridgeFill(R->trk, row - 3, row + 19); R->fallCount = 0; }
    R->falls++;
    Toast(R, rescue ? E_BRIDGE : E_BOOM, rescue ? "Ponte di soccorso!" : "Sei caduto!");
    Sfx(SFX_FALL);
}

static float humanSpeed(Racer *R) {
    if (G.state == RS_COUNTDOWN) return 0;
    float v = RaceBaseSpeed(R->pz - CAM_FRONT);
    if (R->boost > 0) v *= 1.55f;
    if (R->star > 0) v *= 1.3f;
    if (R->stun > 0) v *= .35f;
    if (R->spin > 0) v *= .12f;
    if (R->done) v *= .6f;
    return v;
}

static void autoPilot(Racer *R, HumanInput *in) {   // per prove automatiche
    int lane = (int)clampf(lroundf(R->x + 3), 0, 6), row = (int)R->pz;
    int hole = 0; for (int k = 1; k <= 3; k++) if (!rowSolidT(R->trk, row + k, lane)) hole = 1;
    in->jump = hole || R->y > .05f;
    int bad = 0; for (int k = 0; k <= 9; k++) if (!rowSolidT(R->trk, row + k, lane)) { bad = 1; break; }
    if (bad) { static const int ds[8] = { 1, -1, 2, -2, 3, -3, 4, -4 }; for (int d = 0; d < 8; d++) { int l = lane + ds[d]; if (l < 0 || l > 6) continue; int ok = 1; for (int k = 0; k <= 10; k++) if (!rowSolidT(R->trk, row + k, l)) { ok = 0; break; } if (ok) { R->tx = l - 3; break; } } }
    else R->tx = lane - 3;
    in->steer = clampf((R->tx - R->x) * 1.2f, -1, 1);
    in->itemPress = R->item >= 0 && G.tick % 90 == 0;
}

static void stepHuman(Racer *R, int hi) {
    HumanInput *in = &G.in[hi];
    if (G.autoDrive) autoPilot(R, in);
    if (G.state == RS_COUNTDOWN) { in->itemPress = 0; R->y = R->vy = 0; R->wx = worldOff(R->trk, R->pz) + R->x; return; }
    if (R->boost > 0) R->boost--;
    if (R->stun > 0) R->stun--;
    if (R->star > 0) { R->star--; R->spin = 0; R->stun = 0; }
    if (R->jumpT > 0) { R->jumpT--; if (!R->jumpT) Toast(R, E_KANGAROO, "Super salto finito"); }
    if (R->wingsT > 0) {
        if (R->wingsT == 1 && !SolidAtF(R->pz, R->wx) && R->wingHold < 150) R->wingHold++;
        else R->wingsT--;
        if (!R->wingsT) Toast(R, E_WING, "Ali finite");
    }
    if (R->spin > 0) R->spin--;
    if (R->roulette > 0) { R->roulette--; if (!R->roulette) { R->item = RollItemFor(RacePlace(R)); Sfx(SFX_BONUS); } }
    if (in->itemPress) { in->itemPress = 0; RaceUseItem(hi); }

    float jh = in->jump ? .1f : 0;
    if (R->y > -4) {
        R->x += .1f * clampf(in->steer, -2.5f, 2.5f);   // il mouse arriva a 2,5 come nel web
        float g = R->jumpT > 0 ? G_LONG : G_NORMAL;
        if (R->wingsT > 0) { R->vy = 0; R->y += (WING_Y - R->y) * .07f; jh = 0; }
        else { R->vy -= g; R->y += R->vy; }
        if (R->star > 0 && R->y < 0) { R->y = 0; R->vy = fmaxf(R->vy, 0); }
        R->pz += humanSpeed(R);
        R->wx = worldOff(R->trk, R->pz) + R->x;
        if (R->y < 0 && R->y > -.3f) {
            int k = TrackAtF(R->pz, R->wx, R->trk);
            if (k >= 0) {
                if (k != R->trk) { R->x = R->wx - worldOff(k, R->pz); R->trk = k; }   // cambio pista a un incrocio
                if (jh > 0 && R->jumpT > 0) for (int i = 0; i < 8; i++) { float a = i / 8.0f * 6.283f; SpawnParticle(PK_OCTA, R->pz, R->wx, .05f, sinf(a) * .05f + .02f, cosf(a) * .05f, .04f, 30, .07f, 1, i & 1 ? (Color){ 255, 225, 77, 255 } : (Color){ 127, 243, 255, 255 }); }
                if (jh > 0 && R->jumpT > 0) SpawnParticle(PK_RING, R->pz, R->wx, .02f, 0, 0, 0, 26, .5f, 1.11f, (Color){ 159, 246, 255, 230 });
                R->y = R->vy = jh;
            }
        }
    } else humanFall(R);
    R->wx = worldOff(R->trk, R->pz) + R->x;
    // ultimo punto sicuro
    if (R->y >= -.05f && ownSolid(R->trk, R->pz, R->x)) { R->safeZ = R->pz; R->safeX = roundf(R->x); R->safeTrk = R->trk; }
    if (G.state == RS_RACING && R->y < 1.3f && boxTake((int)floorf(R->pz), R->wx)) {
        if (R->item < 0 && R->roulette <= 0) R->roulette = 78;
        Sfx(SFX_BOX);
    }
    if (G.state != RS_COUNTDOWN && !R->done && R->pz >= RACE_LENGTH) {
        R->done = 1; R->time = G.tick / 60.0f;
        Toast(R, E_FLAG, "Traguardo!"); Sfx(SFX_FINISH);
    }
    // effetti: piume e stelline
    if (R->wingsT > 0 && G.tick % 4 == 0 && R->y > .2f) SpawnParticle(PK_FEATHER, R->pz - .2f, R->wx + (rnd() - .5f) * .8f, R->y + .4f, -.02f, (rnd() - .5f) * .01f, -.012f, 40, .06f, 1, WHITE);
    if (R->jumpT > 0 && R->y > .1f && G.tick % 3 == 0) SpawnParticle(PK_OCTA, R->pz - .1f, R->wx + (rnd() - .5f) * .4f, R->y + .3f, -.02f, 0, -.004f, 28, .05f, 1, G.tick & 1 ? (Color){ 255, 225, 77, 255 } : (Color){ 127, 243, 255, 255 });
    if (R->toastT > 0) R->toastT--;
}

// ---- piloti del computer ----
static int bananaInLane(Racer *R, int lane, int row) {
    for (int i = 0; i < 20; i++) { Banana *b = &G.bananas[i]; if (!b->active) continue;
        if (b->row >= row && b->row <= row + 9 && fabsf(worldOff(R->trk, (float)b->row) + lane - 3 - b->W) < .7f) return 1; }
    return 0;
}
static int laneFree(Racer *R, int row, int l, int len) { for (int k = 0; k <= len; k++) if (!rowSolidT(R->trk, row + k, l)) return 0; return 1; }

static void aiItems(Racer *R) {
    if (R->done || R->fall > 0 || R->spin > 0 || R->item < 0) return;
    if (++R->hold < 45) return;
    int late = R->hold > 720, it = R->item;
    int ahead = -1, behind = -1; float ba = 1e9f;
    for (int h = 0; h < G.nHumans; h++) {
        Racer *T = &G.r[G.humanIdx[h]]; if (T->done) continue;
        float d = T->pz - R->pz;
        if (d > 3 && d < 24 && d < ba) { ba = d; ahead = G.humanIdx[h]; }
        if (-d > 2 && -d < 12) behind = G.humanIdx[h];
    }
    if (it == IT_SHELL) { if (ahead < 0 && !late) return; if (ahead >= 0) fireShell(R, ahead); }
    else if (it == IT_BANANA) { if (behind < 0 && !late) return; dropBanana((int)floorf(R->pz) - 1, roundf(R->wx)); }
    else if (it == IT_TURBO) R->boost = 110;
    else if (it == IT_STAR) { R->boost = 200; R->spin = 0; }
    R->item = IT_NONE;
}

static void stepAI(Racer *R, float leadPr, int single, float singlePz) {
    const Diff *D = &DIFFS[G.diff];
    if (G.state == RS_COUNTDOWN) { R->wx = worldOff(R->trk, R->pz) + R->x; return; }
    if (R->fall > 0) {
        R->fall--; R->y = -(RIVAL_FALL_FRAMES - R->fall) * .09f;
        if (!R->fall) {
            R->pz = fmaxf(CAM_FRONT, R->pz - 6); R->y = 0; R->air = 0; R->spin = 30;
            int placed = 0; static const int ls[7] = { 3, 2, 4, 1, 5, 0, 6 };
            for (int dr = 0; dr < 12 && !placed; dr++) for (int k = 0; k < 7; k++) {
                int rr = (int)floorf(R->pz) + dr, l = ls[k];
                if (rowSolidT(R->trk, rr, l) && rowSolidT(R->trk, rr + 1, l) && rowSolidT(R->trk, rr + 2, l)) { R->pz = rr + .5f; R->x = R->tx = l - 3; placed = 1; break; }
            }
            if (!placed) R->x = R->tx = 0;
        }
        R->wx = worldOff(R->trk, R->pz) + R->x;
        return;
    }
    int lane = (int)clampf(lroundf(R->x + 3), 0, 6), row = (int)floorf(R->pz);
    int bad = !laneFree(R, row, lane, 8) || bananaInLane(R, lane, row);
    if (bad || fabsf(R->tx - (lane - 3)) > 1.5f) {
        int found = 0; static const int ds[13] = { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6, -6 };
        for (int d = 0; d < 13; d++) { int l = lane + ds[d]; if (l < 0 || l > 6) continue; if (laneFree(R, row, l, 10) && !bananaInLane(R, l, row)) { R->tx = l - 3; found = 1; break; } }
        if (!found) R->tx = lane - 3;
    } else if (rnd() < .004f) {
        int l = (int)clampf(lane + (rnd() < .5f ? -1 : 1), 0, 6);
        if (laneFree(R, row, l, 10)) R->tx = l - 3;
    }
    if (R->bump < 28) R->x += (R->tx - R->x) * .16f;
    float rub = clampf((leadPr - R->pz - 12) * RACE_RUBBER, -D->leadCap, R->pz > RACE_LENGTH * .85f ? 0 : D->catchUp);
    float v = RaceBaseSpeed(R->pz) * R->skill * (1 + rub) * (1 + .06f * sinf(G.tick / 240.0f + R->skill * 40));
    if (R->boost > 0) { v *= 1.5f; R->boost--; }
    if (R->spin > 0) { v *= .12f; R->spin--; }
    if (R->air > 0) R->air--;
    else if (!rowSolidT(R->trk, (int)floorf(R->pz + 1), (int)clampf(lroundf(R->x + 3), 0, 6))) R->air = 36;
    else if (G.state == RS_RACING && rnd() < .007f) R->air = 36;
    R->y = R->air > 0 ? sinf((36 - R->air) / 36.0f * PI) * .9f : 0;
    R->pitch = R->air > 0 ? -cosf((36 - R->air) / 36.0f * PI) * .3f : 0;
    R->pz += v;
    R->wx = worldOff(R->trk, R->pz) + R->x;
    if (R->bump > 0 && R->air <= 0 && G.state == RS_RACING && !SolidAtF(R->pz, R->wx)) {
        R->fall = RIVAL_FALL_FRAMES; R->falls++;
        char b[64]; snprintf(b, sizeof b, R->veh == V_SEBETO ? "%s è caduto!" : "%s è caduta!", R->name);
        ToastAll(E_DASH, b, R->pz, 30);
    }
    if (single && R->pz > singlePz + 37) R->pz = singlePz + 37;
    if (!R->done && R->pz >= RACE_LENGTH) { R->done = 1; R->time = G.tick / 60.0f; }
    if (R->bump > 0) R->bump--;
    if (G.state == RS_RACING) {
        int rr = (int)floorf(R->pz);
        if (R->lastBox != rr && isBoxRow(rr) && !R->done && boxTake(rr, R->wx)) { R->lastBox = rr; if (R->item < 0) { R->item = aiRoll(R); R->hold = 0; } }
        aiItems(R);
    }
}

// ---- urti tra concorrenti (in coordinate del mondo) ----
static void bumps(void) {
    for (int i = 0; i < G.nRacers; i++) for (int j = i + 1; j < G.nRacers; j++) {
        Racer *A = &G.r[i], *B = &G.r[j];
        if (A->fall > 0 || B->fall > 0 || A->bump > 0 || B->bump > 0 || A->done || B->done || G.state != RS_RACING) continue;
        if (A->y < -.4f || B->y < -.4f) continue;
        float dz = B->pz - A->pz, dx = B->wx - A->wx;
        if (fabsf(dz) >= .9f || fabsf(dx) >= .8f) continue;
        float push = (dx >= 0 ? 1 : -1) * BUMP_PUSH;   // B viene spinto verso +push, A verso -push
        A->bump = B->bump = 40;
        if (!A->human && !B->human) { A->x -= push * .8f; A->tx = A->x; B->x += push * .8f; B->tx = B->x; continue; }
        if (A->star > 0 || B->star > 0) {
            Racer *S = A->star > 0 ? A : B, *O = S == A ? B : A; float sg = O == B ? 1 : -1;
            if (O->star <= 0) { O->spin = O->spin > 70 ? O->spin : 70; O->x += sg * push * 1.6f; if (!O->human) O->tx = O->x; }
        } else {
            Racer *rear = dz >= 0 ? A : B, *front = rear == A ? B : A; float sr = rear == B ? 1 : -1;
            if (rear->human) rear->stun = rear->stun > 24 ? rear->stun : 24; else rear->spin = rear->spin > 30 ? rear->spin : 30;
            rear->x += sr * push * .9f; front->x -= sr * push * .7f;
            if (!rear->human) rear->tx = rear->x;
            if (!front->human) front->tx = front->x;
        }
        Toast(A, E_BOOM, "Urto!"); Toast(B, E_BOOM, "Urto!");
        if (A->human || B->human) Sfx(SFX_HIT);
    }
}

static void stepShells(void) {
    for (int i = 0; i < 24; i++) {
        Shell *s = &G.shells[i]; if (!s->active) continue;
        s->life++;
        if (s->target >= 0) {
            Racer *T = &G.r[s->target];
            float th = T->y + .4f, dz = T->pz - s->pz, dx = T->wx - s->wx, dh = th - s->h;
            float dist = sqrtf(dz * dz + dx * dx);
            if ((dist < .6f && fabsf(dh) < 1.2f) || s->life > 150 || T->fall > 0) {
                if (T->fall <= 0) { explosion(T->pz, T->wx, T->y); hitBy(T, 0); }
                s->active = 0; continue;
            }
            float step = fmaxf(.08f + s->life * .012f, RaceBaseSpeed(T->pz) * 1.4f); if (step > fmaxf(.55f, RaceBaseSpeed(T->pz) * 1.8f)) step = fmaxf(.55f, RaceBaseSpeed(T->pz) * 1.8f);
            if (step > dist) step = dist;
            s->pz += dz / dist * step; s->wx += dx / dist * step; s->h += dh * .2f;
        } else {   // guscio lanciato dritto: segue la sua pista per circa 40 righe
            s->pz += .62f; s->wx = worldOff(s->trk, s->pz) + s->x;
            if (s->life > 70) { explosion(s->pz, s->wx, .1f); s->active = 0; continue; }
            for (int k = 0; k < G.nRacers; k++) {
                Racer *T = &G.r[k]; if (k == s->owner || T->fall > 0) continue;
                if (fabsf(T->pz - s->pz) < .6f && fabsf(T->wx - s->wx) < .6f && T->y < 1) { explosion(T->pz, T->wx, T->y); hitBy(T, 0); s->active = 0; break; }
            }
        }
    }
}

static void stepBananas(void) {
    float minZ = 1e9f; for (int i = 0; i < G.nRacers; i++) minZ = fminf(minZ, G.r[i].pz);
    for (int b = 0; b < 20; b++) {
        Banana *bn = &G.bananas[b]; if (!bn->active) continue;
        if (bn->row < minZ - 2) { bn->active = 0; continue; }
        for (int i = 0; i < G.nRacers; i++) {
            Racer *R = &G.r[i]; if (R->fall > 0) continue;
            if ((int)floorf(R->pz) == bn->row && fabsf(R->wx - bn->W) < .6f && R->y < .3f) { hitBy(R, 1); bn->active = 0; break; }
        }
    }
}

static void stepParticles(void) {
    for (int i = 0; i < (int)(sizeof G.parts / sizeof G.parts[0]); i++) {
        Particle *p = &G.parts[i]; if (!p->active) continue;
        if (++p->life >= p->max) { p->active = 0; continue; }
        p->pz += p->vz; p->wx += p->vx; p->h += p->vh; p->size *= p->grow; p->rot += .15f;
    }
}

void RaceStep(void) {
    if (!G.inRace || G.paused) return;
    G.tick++;
    if (G.state == RS_COUNTDOWN) {
        G.cd--;
        if (G.cd > 40 && (G.cd - 40) % 60 == 0) Sfx(SFX_BEEP);
        if (G.cd <= 40) { G.state = RS_RACING; G.tick = 0; Sfx(SFX_GO); }
    }
    G.boxClock++;
    float lead = 0; int single = G.nHumans == 1;
    for (int h = 0; h < G.nHumans; h++) lead = fmaxf(lead, G.r[G.humanIdx[h]].pz);
    for (int i = 0; i < G.nRacers; i++) {
        Racer *R = &G.r[i];
        if (R->human) stepHuman(R, R->pid); else stepAI(R, lead, single, G.r[G.humanIdx[0]].pz);
        // inclinazione in curva (grafica)
        float dx = R->x - R->prevX;
        if (R->human) { R->bank += (clampf(-dx * 4, -.4f, .4f) - R->bank) * .2f; R->pitch = clampf(-R->vy * 3, -.35f, .35f); }
        else R->bank += (clampf(-(R->x - R->lastLX) * 4, -.4f, .4f) - R->bank) * .2f;
        R->prevX = R->x; R->lastLX = R->x;
    }
    bumps();
    stepShells();
    stepBananas();
    stepParticles();
    int allDone = 1; for (int h = 0; h < G.nHumans; h++) if (!G.r[G.humanIdx[h]].done) allDone = 0;
    if (G.state == RS_RACING && allDone) { G.state = RS_FINISHED; G.resultsAt = G.tick + 100; }
    if (G.state == RS_FINISHED && G.tick == G.resultsAt) {
        G.results = 1;
        Racer *H0 = &G.r[G.humanIdx[0]];
        if (G.nHumans == 1 && RacePlace(H0) == 1) { G.wins++; if (!G.bestTime || H0->time < G.bestTime) G.bestTime = H0->time; }
        SaveStats();
    }
}
