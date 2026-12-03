// Generazione delle piste: stesso generatore del gioco web (Skydreams di Frank Force + piste incrociate)
#include "game.h"
#include "track.h"

TrackSet TS;

static unsigned int rng = 12345u;
float frand(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / 16777216.0f; }
void fseed(unsigned int s) { rng = s ? s : 1u; }

static float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static const MergeZone ZONES[2] = { { 0, 650, 750, 1000, 1100 }, { 1, 1400, 1480, 1700, 1780 } };
static const struct { int zone, group, side, from, to; } BRANCHES[4] = {
    { 0, 0, -1, 770, 965 }, { 0, 0, 1, 800, 990 }, { 1, 0, -1, 1495, 1690 }, { 1, 1, 1, 1505, 1695 } };
#define TRACK_SPACING 16
#define SOLO_ROWS 220
#define SWAY_RAMP 260
#define CROSS_DIST 3
#define FINISH_MERGE 320
#define BRANCH_OUT 9

static float zoneW(const MergeZone *Z, float row) {
    if (row <= Z->a || row >= Z->d) return 0;
    return smooth01(row < Z->b ? (row - Z->a) / (Z->b - Z->a) : row > Z->c ? (Z->d - row) / (Z->d - Z->c) : 1);
}
static int groupOf(const MergeZone *Z, int i) { return Z->kind == 0 ? 0 : (i < 2 ? 0 : 1); }
static float groupCenter(const MergeZone *Z, int g) { return Z->kind == 0 ? 0 : (g ? 1 : -1) * 9.0f; }

static float worldOffBase(Track *T, float row) {
    float k = (row - SOLO_ROWS) / SWAY_RAMP; k = k < 0 ? 0 : k > 1 ? 1 : k; float sm = k * k * (3 - 2 * k);
    float q = (row - (RACE_LENGTH - FINISH_MERGE)) / (FINISH_MERGE - 40.0f); q = q < 0 ? 0 : q > 1 ? 1 : q; float merge = 1 - q * q * (3 - 2 * q);
    return merge * (T->base + sm * (T->amp * sinf(row * T->freq + T->phase) + T->amp2 * sinf(row * T->freq2 + T->phase * 2.3f)));
}
float worldOff(int k, float row) {
    if (!TS.multi) return 0;
    Track *T = &TS.t[k];
    if (T->branch) {
        const MergeZone *Z = &ZONES[T->zone];
        float t = smooth01(fminf((row - T->from) / 70.0f, (T->to - row) / 70.0f));
        return groupCenter(Z, T->group) + T->side * BRANCH_OUT * t;
    }
    float o = worldOffBase(T, row);
    for (int z = 0; z < 2; z++) { float w = zoneW(&ZONES[z], row); if (w > 0) o = o * (1 - w) + groupCenter(&ZONES[z], groupOf(&ZONES[z], T->idx)) * w; }
    return o;
}
static int inMergeZone(float row) { if (!TS.multi) return 0; for (int z = 0; z < 2; z++) if (zoneW(&ZONES[z], row) > 0) return 1; return 0; }
static int inFinishMerge(int row) { return TS.multi && row >= RACE_LENGTH - FINISH_MERGE; }

// strade comuni nelle zone di fusione: righe identiche per tutte le piste del gruppo
static struct { unsigned char rows[ROWS_MAX][LANES]; int next, gap, sx, sw, init; } MERGED[2][2];
static const unsigned char *mergedRow(int zi, int g, int row) {
    const MergeZone *Z = &ZONES[zi];
    typeof(MERGED[0][0]) *M = &MERGED[zi][g];
    if (!M->init) { M->init = 1; M->next = Z->a; M->gap = 0; M->sx = 2; M->sw = 4; }
    for (; M->next <= row && M->next < ROWS_MAX; M->next++) {
        if (M->gap < -6 && frand() < .16f) M->gap = 2 + (int)(frand() * 2);
        if (frand() < .1f) { M->sw = 3 + (int)(frand() * 2); int v = M->sx - 1 + (int)(frand() * 3); M->sx = v < 1 ? 1 : v > 6 - M->sw ? 6 - M->sw : v; }
        M->gap--;
        for (int j = 0; j < LANES; j++) M->rows[M->next][j] = ((M->gap < 0 && j >= M->sx && j < M->sx + M->sw && frand() > .05f) || frand() > .95f) ? 1 : 0;
    }
    return M->rows[row];
}
static const unsigned char *mergedFor(int idx, int row) {
    if (!TS.multi) return 0;
    for (int z = 0; z < 2; z++) if (zoneW(&ZONES[z], row) >= .98f) return mergedRow(z, groupOf(&ZONES[z], idx), row);
    return 0;
}

int isBoxRow(int r) { return r >= BOX_FIRST && r < RACE_LENGTH - 360 && (r - BOX_FIRST) % BOX_EVERY == 0; }
static int boxZone(int r) { return isBoxRow(r - 1) || isBoxRow(r) || isBoxRow(r + 1); }

static int isCrossing(int k, int row) {
    if (row < 40 || row >= RACE_LENGTH - FINISH_MERGE) return 0;
    if (inMergeZone(row) || TS.t[k].branch) return 0;
    float me = worldOff(k, row);
    for (int j = 0; j < TS.nRace; j++) if (j != k && fabsf(worldOff(j, row) - me) < CROSS_DIST) return 1;
    return 0;
}

static void ensure(int k, int upto) {
    Track *T = &TS.t[k];
    if (upto >= ROWS_MAX) upto = ROWS_MAX - 1;
    if (T->branch) {
        for (int i = T->n; i <= upto; i++) { int on = i >= T->from + 8 && i <= T->to - 8; memset(T->rows[i], 0, LANES); if (on) T->rows[i][2] = T->rows[i][3] = T->rows[i][4] = 1; }
        if (upto + 1 > T->n) T->n = upto + 1;
        return;
    }
    for (int i = T->n; i <= upto;) {
        if (TS.multi) {
            if (T->gap < -8 && frand() < fminf(.07f, i / 1e4f)) T->gap = 2 + (int)fminf(2, i / 400.0f);
            if (frand() < .1f) { T->sw = 3 + (int)(frand() * 2); int v = T->sx - 2 + (int)(frand() * 5); T->sx = v < 0 ? 0 : v > 7 - T->sw ? 7 - T->sw : v; }
        } else {
            if (T->gap < -8 && frand() < fminf(.07f, i / 1e4f)) T->gap = 2 + (int)fminf(2, i / 400.0f);
            if (frand() < .1f) { T->sw = 4 + (int)(frand() * 3); int v = T->sx - 2 + (int)(frand() * 5); T->sx = v < 0 ? 0 : v > 7 - T->sw ? 7 - T->sw : v; }
        }
        T->gap--;
        unsigned char *row = T->rows[i]; i++;
        float holeP = TS.multi ? .04f : fminf(.04f, i / 1e4f);
        for (int j = 0; j < LANES; j++)
            row[j] = ((i > RACE_LENGTH + 2) || i < 35 || frand() > .9f || (T->gap < 0 && T->sx <= j && j < T->sx + T->sw && frand() > holeP)) ? 1 : 0;
        int r = i - 1;
        T->cross[r] = 0;
        if (inFinishMerge(r)) memset(row, 1, LANES);
        { const unsigned char *mr = mergedFor(T->idx, r); if (mr) memcpy(row, mr, LANES); }
        if (TS.multi && isCrossing(k, r)) { for (int j = 0; j < LANES; j++) row[j] = (j == 2 || j == 3); T->cross[r] = 1; }
        if (boxZone(r)) memset(row, 1, LANES);
    }
    if (upto + 1 > T->n) T->n = upto + 1;
}
int tileAt(int k, int row, int lane) {
    if (row < 0) return 1;
    if (row >= ROWS_MAX) return 1;
    if (lane < 0 || lane >= LANES) return 0;
    if (row >= TS.t[k].n) ensure(k, row + 8);
    return TS.t[k].rows[row][lane];
}
int rowSolidT(int k, int row, int lane) { return tileAt(k, row, lane) != 0; }
int solidAt(int row, float wx) {
    for (int k = 0; k < TS.n; k++) {
        int l = (int)lroundf(wx - worldOff(k, row) + 3);
        if (l >= 0 && l < LANES && rowSolidT(k, row, l)) return 1;
    }
    return 0;
}
// pista su cui si trova il punto (preferendo "pref"), -1 se nel vuoto
int trackAt(int row, float wx, int pref) {
    int l = (int)lroundf(wx - worldOff(pref, row) + 3);
    if (l >= 0 && l < LANES && rowSolidT(pref, row, l)) return pref;
    for (int k = 0; k < TS.n; k++) {
        if (k == pref) continue;
        l = (int)lroundf(wx - worldOff(k, row) + 3);
        if (l >= 0 && l < LANES && rowSolidT(k, row, l)) return k;
    }
    return -1;
}
void bridgeFill(int k, int from, int to) {
    if (from < 0) from = 0;
    ensure(k, to + 2);
    for (int r = from; r < to && r < ROWS_MAX; r++) for (int j = 0; j < LANES; j++) if (!TS.t[k].rows[r][j]) TS.t[k].rows[r][j] = 2;
}

void TracksInit(int nTracks, unsigned int seed) {
    memset(&TS, 0, sizeof TS);
    memset(MERGED, 0, sizeof MERGED);
    fseed(seed);
    TS.multi = nTracks > 1;
    TS.nRace = TS.multi ? nTracks : 1;
    for (int i = 0; i < TS.nRace; i++) {
        Track *T = &TS.t[i];
        T->idx = i;
        T->base = (i - (TS.nRace - 1) / 2.0f) * TRACK_SPACING; T->amp = 13; T->freq = 1.0f / (40 + (i * 7) % 15); T->phase = i * 1.9f + .4f;
        T->amp2 = 3; T->freq2 = 1.0f / (17 + i * 2); T->hue = fmodf(220 + i * 360.0f / TS.nRace, 360);
        if (TS.multi) { T->sw = 3; T->sx = 2; } else { T->sw = 5; T->sx = 1; }
    }
    TS.n = TS.nRace;
    if (TS.multi) for (int b = 0; b < 4; b++) {
        Track *T = &TS.t[TS.n++];
        T->branch = 1; T->idx = -1; T->zone = BRANCHES[b].zone; T->group = BRANCHES[b].group; T->side = BRANCHES[b].side;
        T->from = BRANCHES[b].from; T->to = BRANCHES[b].to; T->hue = 48;
    }
}
