// Disegno di una visuale: cielo e piste in 2D (stessa proiezione P() del gioco web),
// veicoli e oggetti in 3D sopra la pista, con la luce già "cotta" nei colori (niente shader).
#include "game.h"
#include "track.h"

const unsigned char *AssetData(const char *name, int *len);

typedef struct { Mesh m[2]; int has[2]; Vector3 mn, mx; } VModel;
static VModel VM[V_COUNT], RAINBOW;
static Material MAT, MATBOX;
static Mesh mBox, mBow, mKnot, mBanana, mShellDome, mShellRim, mShellBelly, mOcta, mTetra, mRing, mSphere, mSpring, mAura, mPlank;
static int ready;

// ---------------------------------------------------------------- utilità
static Color hsl(float h, float s, float l, float a) {
    h = fmodf(h, 360); if (h < 0) h += 360; s /= 100; l /= 100;
    float c = (1 - fabsf(2 * l - 1)) * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = l - c / 2, r, g, b;
    if (h < 60) { r = c; g = x; b = 0; } else if (h < 120) { r = x; g = c; b = 0; } else if (h < 180) { r = 0; g = c; b = x; }
    else if (h < 240) { r = 0; g = x; b = c; } else if (h < 300) { r = x; g = 0; b = c; } else { r = c; g = 0; b = x; }
    return (Color){ (unsigned char)((r + m) * 255 + .5f), (unsigned char)((g + m) * 255 + .5f), (unsigned char)((b + m) * 255 + .5f), (unsigned char)(a * 255) };
}

// stato della visuale corrente
static float VW, VH, CX, CZ; static int REF;
static inline float rel(float W, float row) { return W - worldOff(REF, row); }
static inline Vector3 Pp(float px, float py, float dz) {
    float k = VH * F_FOCAL / dz;
    return (Vector3){ VW / 2 + (px - CX + (dz - CAM_FRONT) * (dz - CAM_FRONT) / 50 * cosf((CZ + dz) / 49)) * k, VH / 2 - (py - 2 + dz * dz / 50) * k, k };
}
Vector3 Project3D(float sx, float sy, float s, int W, int H) {
    float sRef = H * F_FOCAL / CAM_FRONT, D = CAR_DIST * sRef / s;
    float ndcX = sx / W * 2 - 1, ndcY = -(sy / H * 2 - 1);
    float halfH = D * tanf(CAR_FOV * DEG2RAD / 2), halfW = halfH * W / H;
    return (Vector3){ ndcX * halfW, ndcY * halfH, -D };
}
static Vector3 W3(float px, float py, float dz) { Vector3 p = Pp(px, py, dz); return Project3D(p.x, p.y, p.z, (int)VW, (int)VH); }

Matrix CarMatrix(float px, float py, float pz, float scale, float pitch, float bank, float yaw) {
    Matrix m = MatrixRotateX(pitch);
    m = MatrixMultiply(m, MatrixRotateZ(bank));
    m = MatrixMultiply(m, MatrixRotateY(yaw));
    m = MatrixMultiply(m, MatrixScale(scale, scale, scale));
    return MatrixMultiply(m, MatrixTranslate(px, py, pz));
}

// ---------------------------------------------------------------- costruzione delle mesh (luce cotta)
typedef struct { float *v, *t; unsigned char *c; int n, cap; } MB;
static Vector3 lightOf(Vector3 n) {   // stesse luci della scena web (emisfero + principale + controluce azzurra)
    Vector3 key = Vector3Normalize((Vector3){ 3, 5, 4 }), rim = Vector3Normalize((Vector3){ -4, 2, -3 });
    float t = n.y * .5f + .5f, hemi = (.125f * (1 - t) + t) * 1.1f;
    float k = fmaxf(0, Vector3DotProduct(n, key)), r = fmaxf(0, Vector3DotProduct(n, rim)) * .6f;
    return (Vector3){ hemi * .55f + k * .75f + r * .5f * .53f, hemi * .55f + k * .75f + r * .5f * .8f, hemi * .55f + k * .75f + r * .5f };
}
static void mbV(MB *b, Vector3 p, Vector3 n, Vector2 uv, Color base, float emis) {
    if (b->n >= b->cap) { b->cap = b->cap ? b->cap * 2 : 768; b->v = realloc(b->v, b->cap * 12); b->t = realloc(b->t, b->cap * 8); b->c = realloc(b->c, b->cap * 4); }
    Vector3 L = lightOf(Vector3Normalize(n));
    float cc[3] = { base.r / 255.f, base.g / 255.f, base.b / 255.f }, ll[3] = { L.x, L.y, L.z };
    for (int i = 0; i < 3; i++) { float v = cc[i] * (ll[i] + emis); v = powf(fminf(1, v), 1 / 1.15f); b->c[b->n * 4 + i] = (unsigned char)(v * 255); }
    b->c[b->n * 4 + 3] = base.a;
    b->v[b->n * 3] = p.x; b->v[b->n * 3 + 1] = p.y; b->v[b->n * 3 + 2] = p.z; b->t[b->n * 2] = uv.x; b->t[b->n * 2 + 1] = uv.y; b->n++;
}
static Mesh mbDone(MB *b) {
    Mesh m = { 0 };
    m.vertexCount = b->n; m.triangleCount = b->n / 3;
    m.vertices = MemAlloc(b->n * 12); memcpy(m.vertices, b->v, b->n * 12);
    m.texcoords = MemAlloc(b->n * 8); memcpy(m.texcoords, b->t, b->n * 8);
    m.colors = MemAlloc(b->n * 4); memcpy(m.colors, b->c, b->n * 4);
    free(b->v); free(b->t); free(b->c); memset(b, 0, sizeof *b);
    UploadMesh(&m, false);
    return m;
}
static void mbQuad(MB *b, Vector3 a, Vector3 c1, Vector3 c2, Vector3 d, Vector3 n, Color col, float e) {
    Vector2 u0 = { 0, 0 }, u1 = { 1, 0 }, u2 = { 1, 1 }, u3 = { 0, 1 };
    mbV(b, a, n, u0, col, e); mbV(b, c1, n, u1, col, e); mbV(b, c2, n, u2, col, e);
    mbV(b, a, n, u0, col, e); mbV(b, c2, n, u2, col, e); mbV(b, d, n, u3, col, e);
}
static Mesh meshBox(float h, Color col, float e) {
    MB b = { 0 };
    for (int f = 0; f < 6; f++) {
        int ax = f >> 1; float s = (f & 1) ? 1 : -1;
        Vector3 n = { 0 }; ((float *)&n)[ax] = s;
        Vector3 u = { 0 }, v = { 0 }; ((float *)&u)[(ax + 1) % 3] = 1; ((float *)&v)[(ax + 2) % 3] = 1;
        Vector3 c = Vector3Scale(n, h), U = Vector3Scale(u, h), V = Vector3Scale(v, h);
        mbQuad(&b, Vector3Subtract(Vector3Subtract(c, U), V), Vector3Subtract(Vector3Add(c, U), V), Vector3Add(Vector3Add(c, U), V), Vector3Add(Vector3Subtract(c, U), V), n, col, e);
    }
    return mbDone(&b);
}
static Mesh meshTorus(float R, float r, int su, int sv, float arc, Color col, float e) {
    MB b = { 0 };
    for (int i = 0; i < su; i++) for (int j = 0; j < sv; j++) {
        Vector3 P[4], N[4];
        for (int k = 0; k < 4; k++) {
            float u = (i + (k == 1 || k == 2)) / (float)su * arc, v = (j + (k >= 2)) / (float)sv * 2 * PI;
            Vector3 c = { cosf(u) * R, sinf(u) * R, 0 };
            N[k] = (Vector3){ cosf(u) * cosf(v), sinf(u) * cosf(v), sinf(v) };
            P[k] = Vector3Add(c, Vector3Scale(N[k], r));
        }
        Vector2 z = { 0, 0 };
        mbV(&b, P[0], N[0], z, col, e); mbV(&b, P[1], N[1], z, col, e); mbV(&b, P[2], N[2], z, col, e);
        mbV(&b, P[0], N[0], z, col, e); mbV(&b, P[2], N[2], z, col, e); mbV(&b, P[3], N[3], z, col, e);
    }
    return mbDone(&b);
}
static Mesh meshSphere(float r, int seg, int rings, float maxTheta, Color col, float e) {   // maxTheta = PI per sfera intera, PI/2 cupola
    MB b = { 0 };
    for (int i = 0; i < rings; i++) for (int j = 0; j < seg; j++) {
        Vector3 P[4];
        for (int k = 0; k < 4; k++) {
            float th = (i + (k >= 2)) / (float)rings * maxTheta, ph = (j + (k == 1 || k == 2)) / (float)seg * 2 * PI;
            P[k] = (Vector3){ sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph) };
        }
        Vector2 z = { 0, 0 };
        for (int t = 0; t < 2; t++) { int ids[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } }; for (int q = 0; q < 3; q++) mbV(&b, Vector3Scale(P[ids[t][q]], r), P[ids[t][q]], z, col, e); }
    }
    return mbDone(&b);
}
static Mesh meshDisk(float r, int seg, float y, Color col, float e) {
    MB b = { 0 }; Vector2 z = { 0, 0 };
    for (int j = 0; j < seg; j++) {
        float a0 = j / (float)seg * 2 * PI, a1 = (j + 1) / (float)seg * 2 * PI;
        mbV(&b, (Vector3){ 0, y, 0 }, (Vector3){ 0, 1, 0 }, z, col, e);
        mbV(&b, (Vector3){ cosf(a0) * r, y, sinf(a0) * r }, (Vector3){ 0, 1, 0 }, z, col, e);
        mbV(&b, (Vector3){ cosf(a1) * r, y, sinf(a1) * r }, (Vector3){ 0, 1, 0 }, z, col, e);
    }
    return mbDone(&b);
}
static Mesh meshPoly(const Vector3 *v, const int *f, int nf, Color col, float e) {   // facce piane
    MB b = { 0 }; Vector2 z = { 0, 0 };
    for (int i = 0; i < nf; i++) {
        Vector3 a = v[f[i * 3]], c1 = v[f[i * 3 + 1]], c2 = v[f[i * 3 + 2]];
        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(c1, a), Vector3Subtract(c2, a)));
        mbV(&b, a, n, z, col, e); mbV(&b, c1, n, z, col, e); mbV(&b, c2, n, z, col, e);
    }
    return mbDone(&b);
}
static Mesh meshRing(float r0, float r1, int seg, Color col) {
    MB b = { 0 }; Vector2 z = { 0, 0 }; Vector3 n = { 0, 1, 0 };
    for (int j = 0; j < seg; j++) {
        float a0 = j / (float)seg * 2 * PI, a1 = (j + 1) / (float)seg * 2 * PI;
        Vector3 p0 = { cosf(a0) * r0, 0, sinf(a0) * r0 }, p1 = { cosf(a0) * r1, 0, sinf(a0) * r1 }, p2 = { cosf(a1) * r1, 0, sinf(a1) * r1 }, p3 = { cosf(a1) * r0, 0, sinf(a1) * r0 };
        mbV(&b, p0, n, z, col, 1); mbV(&b, p1, n, z, col, 1); mbV(&b, p2, n, z, col, 1);
        mbV(&b, p0, n, z, col, 1); mbV(&b, p2, n, z, col, 1); mbV(&b, p3, n, z, col, 1);
    }
    return mbDone(&b);
}
static Mesh meshSpring(void) {   // molla: elica di 5 giri, alta 1, raggio .5
    MB b = { 0 }; Vector2 z = { 0, 0 }; Color col = { 0x29, 0xe0, 0xff, 255 };
    int N = 90, S = 5; float tr = .09f;
    for (int i = 0; i < N; i++) for (int j = 0; j < S; j++) {
        Vector3 P[4], Nn[4];
        for (int k = 0; k < 4; k++) {
            float t = (i + (k == 1 || k == 2)) / (float)N, a = t * 2 * PI * 5, v = (j + (k >= 2)) / (float)S * 2 * PI;
            Vector3 c = { cosf(a) * .5f, -t, sinf(a) * .5f }, out = { cosf(a), 0, sinf(a) };
            Nn[k] = Vector3Add(Vector3Scale(out, cosf(v)), (Vector3){ 0, sinf(v), 0 });
            P[k] = Vector3Add(c, Vector3Scale(Nn[k], tr));
        }
        mbV(&b, P[0], Nn[0], z, col, .5f); mbV(&b, P[1], Nn[1], z, col, .5f); mbV(&b, P[2], Nn[2], z, col, .5f);
        mbV(&b, P[0], Nn[0], z, col, .5f); mbV(&b, P[2], Nn[2], z, col, .5f); mbV(&b, P[3], Nn[3], z, col, .5f);
    }
    return mbDone(&b);
}

// ---------------------------------------------------------------- modelli .vm
static void loadVM(VModel *M, const char *name) {
    int len = 0; const unsigned char *d = AssetData(name, &len);
    memset(M, 0, sizeof *M);
    if (!d || len < 8 || memcmp(d, "SDVM", 4)) { TraceLog(LOG_WARNING, "modello mancante: %s", name); return; }
    unsigned int ns; memcpy(&ns, d + 4, 4); int o = 8;
    M->mn = (Vector3){ 1e9f, 1e9f, 1e9f }; M->mx = (Vector3){ -1e9f, -1e9f, -1e9f };
    for (unsigned s = 0; s < ns && s < 2; s++) {
        unsigned int kind, n; memcpy(&kind, d + o, 4); memcpy(&n, d + o + 4, 4); o += 8;
        Mesh m = { 0 }; m.vertexCount = (int)n; m.triangleCount = (int)n / 3;
        m.vertices = MemAlloc(n * 12); memcpy(m.vertices, d + o, n * 12); o += n * 12;
        m.colors = MemAlloc(n * 4); memcpy(m.colors, d + o, n * 4); o += n * 4;
        for (unsigned i = 0; i < n; i++) { Vector3 p = { m.vertices[i * 3], m.vertices[i * 3 + 1], m.vertices[i * 3 + 2] }; M->mn = Vector3Min(M->mn, p); M->mx = Vector3Max(M->mx, p); }
        UploadMesh(&m, false);
        int k = kind ? 1 : 0; M->m[k] = m; M->has[k] = 1;
    }
}

void DrawInit(void) {
    static const char *names[V_COUNT] = { "panda.vm", "sebeto.vm", "ape.vm", "matiz.vm", "tuk.vm" };
    for (int v = 0; v < V_COUNT; v++) loadVM(&VM[v], names[v]);
    loadVM(&RAINBOW, "rainbow.vm");
    MAT = LoadMaterialDefault();
    // carta da regalo a pois con nastro dorato a croce
    Image im = GenImageColor(64, 64, (Color){ 0xff, 0x4f, 0xa3, 255 });
    for (int y = 0; y < 5; y++) for (int x = 0; x < 5; x++) ImageDrawCircle(&im, 6 + x * 13 + (y % 2) * 6, 6 + y * 13, 2, WHITE);
    ImageDrawRectangle(&im, 26, 0, 12, 64, (Color){ 0xff, 0xd2, 0x1f, 255 }); ImageDrawRectangle(&im, 0, 26, 64, 12, (Color){ 0xff, 0xd2, 0x1f, 255 });
    ImageDrawRectangle(&im, 30, 0, 4, 64, (Color){ 0xff, 0xf3, 0xa6, 255 }); ImageDrawRectangle(&im, 0, 30, 64, 4, (Color){ 0xff, 0xf3, 0xa6, 255 });
    ImageDrawRectangleLines(&im, (Rectangle){ 1, 1, 62, 62 }, 2, WHITE);
    Texture2D tb = LoadTextureFromImage(im); UnloadImage(im);
    SetTextureFilter(tb, TEXTURE_FILTER_BILINEAR);
    MATBOX = LoadMaterialDefault(); MATBOX.maps[MATERIAL_MAP_DIFFUSE].texture = tb;
    Color gold = { 0xff, 0xd2, 0x1f, 255 };
    mBox = meshBox(.28f, WHITE, .3f);
    mBow = meshTorus(.11f, .035f, 16, 6, 2 * PI, gold, .35f);
    mKnot = meshSphere(.055f, 8, 6, PI, gold, .35f);
    mBanana = meshTorus(.16f, .06f, 14, 7, PI * 1.2f, (Color){ 0xff, 0xd4, 0, 255 }, .2f);
    mShellDome = meshSphere(.2f, 14, 6, PI / 2, WHITE, .25f);
    mShellRim = meshTorus(.204f, .04f, 18, 6, 2 * PI, WHITE, .3f);
    mShellBelly = meshDisk(.2f, 14, -.01f, (Color){ 0xff, 0xd3, 0x4d, 255 }, .2f);
    { Vector3 v[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
      int f[24] = { 0, 2, 4, 4, 2, 1, 1, 2, 5, 5, 2, 0, 4, 3, 0, 1, 3, 4, 5, 3, 1, 0, 3, 5 };
      mOcta = meshPoly(v, f, 8, WHITE, .6f); }
    { Vector3 v[4] = { { 1, 1, 1 }, { -1, -1, 1 }, { -1, 1, -1 }, { 1, -1, -1 } }; int f[12] = { 0, 1, 2, 0, 3, 1, 0, 2, 3, 1, 3, 2 };
      for (int i = 0; i < 4; i++) v[i] = Vector3Scale(v[i], .577f); mTetra = meshPoly(v, f, 4, WHITE, .8f); }
    mRing = meshRing(.8f, 1, 32, WHITE);
    mSphere = meshSphere(1, 10, 6, PI, WHITE, .45f);
    mSpring = meshSpring();
    mAura = meshTorus(1, .035f, 32, 5, 2 * PI, (Color){ 0x7f, 0xf3, 0xff, 255 }, .9f);
    mPlank = meshBox(.5f, (Color){ 0xb0, 0x7a, 0x3e, 255 }, .15f);
    rlDisableBackfaceCulling();
    ready = 1;
}

static void drawMeshCol(Mesh m, Color c, Matrix t) { MAT.maps[MATERIAL_MAP_DIFFUSE].color = c; DrawMesh(m, MAT, t); }

// carrozzeria tinta: colore = tinta x luce (la luce è salvata a metà, 0..2), una copia per tinta
typedef struct { int veh; Color c; Mesh m; } PaintMesh;
static PaintMesh PM[24]; static int nPM = 0;
static Mesh *paintMesh(int veh, Color c) {
    for (int i = 0; i < nPM; i++) if (PM[i].veh == veh && !memcmp(&PM[i].c, &c, sizeof c)) return &PM[i].m;
    if (nPM >= 24) return &PM[0].m;
    Mesh *src = &VM[veh].m[1], m = { 0 };
    m.vertexCount = src->vertexCount; m.triangleCount = src->triangleCount;
    m.vertices = MemAlloc(m.vertexCount * 12); memcpy(m.vertices, src->vertices, m.vertexCount * 12);
    m.colors = MemAlloc(m.vertexCount * 4);
    float tc[3] = { c.r / 255.f, c.g / 255.f, c.b / 255.f };
    for (int i = 0; i < m.vertexCount; i++) {
        for (int k = 0; k < 3; k++) { float v = src->colors[i * 4 + k] / 255.f * 2 * tc[k]; m.colors[i * 4 + k] = (unsigned char)(fminf(1, v) * 255); }
        m.colors[i * 4 + 3] = 255;
    }
    UploadMesh(&m, false);
    PM[nPM] = (PaintMesh){ veh, c, m };
    return &PM[nPM++].m;
}
void DrawVehicleModel(int veh, Color paint, int painted, Matrix m) {
    VModel *M = &VM[veh];
    if (M->has[0]) drawMeshCol(M->m[0], WHITE, m);
    if (M->has[1]) drawMeshCol(*paintMesh(veh, painted ? paint : (Color){ 200, 200, 200, 255 }), WHITE, m);
}

// ---------------------------------------------------------------- 2D: cielo e piste
static inline void quad(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color col) {
    rlCheckRenderBatchLimit(4);
    rlColor4ub(col.r, col.g, col.b, col.a);
    rlVertex2f(a.x, a.y); rlVertex2f(b.x, b.y); rlVertex2f(c.x, c.y); rlVertex2f(d.x, d.y);
}
static inline void rect(float x, float y, float w, float h, Color c) {
    if (y >= VH || w == 0) return;
    if (y + h > VH) h = VH - y;
    if (h <= 0) return;
    if (w < 0) { x += w; w = -w; }
    if (x > VW || x + w < 0) return;
    quad((Vector2){ x, y }, (Vector2){ x, y + h }, (Vector2){ x + w, y + h }, (Vector2){ x + w, y }, c);
}

static void drawSky(void) {
    rlBegin(RL_QUADS);
    const int N = 40;
    for (int i = 0; i < N; i++) {
        float t0 = i * 500.0f / N, t1 = (i + 1) * 500.0f / N;
        Color c0 = hsl(170 + t0 / 9 + CZ, 70, 70 - t0 / 9, 1), c1 = hsl(170 + t1 / 9 + CZ, 70, 70 - t1 / 9, 1);
        float y0 = VH * i / N, y1 = VH * (i + 1) / N;
        rlCheckRenderBatchLimit(4);
        rlColor4ub(c0.r, c0.g, c0.b, 255); rlVertex2f(0, y0);
        rlColor4ub(c1.r, c1.g, c1.b, 255); rlVertex2f(0, y1); rlVertex2f(VW, y1);
        rlColor4ub(c0.r, c0.g, c0.b, 255); rlVertex2f(VW, y0);
    }
    // stelle (stessa formula dell'originale)
    for (int i = 499; i > 0; i--) {
        int sz = i % 4; if (!sz) continue;
        float s = sz * VH / 500;
        double xx = fmod((double)i * i + CZ * i / 99.0, VW), yy = fmod(pow(i, 3.3), VH);
        rect((float)xx, (float)yy, s, s, (Color){ 252, 252, 252, 255 });
    }
    rlEnd();
}

static int finRow(int r) { return r == RACE_LENGTH || r == RACE_LENGTH + 1 || r == 3 || r == 4; }

// Colore di ogni pista per la riga corrente. Dove due piste si sovrappongono (incroci, fusioni, diramazioni)
// le piastrelle dell'una e dell'altra si mescolano: con due tinte diverse si vedeva una scacchiera confusa.
// Lì tutte prendono il colore della pista "più importante" (la tua, poi le altre in ordine): sembra una strada sola.
static float rowHue[MAX_TRACKS];
static int rowHasTiles(int k, int r) { for (int i = 0; i < LANES; i++) if (tileAt(k, r, i)) return 1; return 0; }
static float baseHue(int k, int homeTrk) { return k == homeTrk ? 99 : TS.t[k].hue; }
static void computeRowHues(int r, int homeTrk) {
    float off[MAX_TRACKS]; int has[MAX_TRACKS], own[MAX_TRACKS];
    for (int k = 0; k < TS.n; k++) { off[k] = worldOff(k, (float)r); has[k] = rowHasTiles(k, r); own[k] = k; }
    // priorità: la pista del giocatore vince, poi l'indice più basso
    #define PRIO(j) ((j) == homeTrk ? 1000 : -(j))
    for (int it = 0; it < 2; it++)   // due giri: rende transitiva la catena A-B-C
        for (int k = 0; k < TS.n; k++) for (int j = 0; j < TS.n; j++) {
            if (j == k || !has[j] || !has[k]) continue;
            if (fabsf(off[j] - off[k]) < LANES && PRIO(own[j]) > PRIO(own[k])) own[k] = own[j];
        }
    #undef PRIO
    // cambio di tinta ogni 128 righe (come l'originale) ma sfumato sulle ultime 16, senza "gradino"
    float band = (float)(r >> 7) + fmaxf(0, ((r & 127) - 112) / 16.0f);
    for (int k = 0; k < TS.n; k++) rowHue[k] = baseHue(own[k], homeTrk) + band * 70;
}

static void drawTrackRow(int k, int r, int pass, int homeTrk) {
    Track *T = &TS.t[k];
    float dz0 = r - CZ, dz1 = dz0 + 1;
    if (dz0 < .3f) dz0 = .3f;
    float o0 = worldOff(k, (float)r) - worldOff(REF, (float)r), o1 = worldOff(k, (float)r + 1) - worldOff(REF, (float)r + 1);
    float hue = rowHue[k]; (void)homeTrk;
    float h = (40 - r + CZ) / 30 * VH;
    int fin = finRow(r), gold = r > RACE_LENGTH + 1, cross = T->cross[r < ROWS_MAX ? r : 0] && r < ROWS_MAX;
    for (int i = 6; i >= 0; i--) {
        int t = tileAt(k, r, i); if (!t) continue;
        int ch = (r + i) & 1, br = t == 2;
        Vector3 a = Pp(o0 + i - 3.5f, 0, dz0), b = Pp(o0 + i - 2.5f, 0, dz0), e = Pp(o1 + i - 3.5f, 0, dz1), f = Pp(o1 + i - 2.5f, 0, dz1);
        if ((a.x < 0 && b.x < 0 && e.x < 0 && f.x < 0) || (a.x > VW && b.x > VW && e.x > VW && f.x > VW)) continue;
        if (pass) {
            Color c = fin ? hsl(0, 0, ch ? 96 : 6, 1) : gold ? hsl(48, 75, 38 + ch * 9, 1) : br ? hsl(32, 55, 32 + ch * 9, 1) : hsl(hue, 60, 30 + ch * 9, 1);
            rect(e.x, e.y, f.x - e.x, h, c);
        } else {
            rect(a.x, a.y, b.x - a.x, h, br ? hsl(28, 55, 15 + ch * 5, 1) : hsl(hue, 60, 9 + ch * 5, 1));
            Color c = fin ? hsl(0, 0, ch ? 96 : 6, 1) : gold ? hsl(48, 75, 55 + ch * 20, 1) : br ? hsl(38, 60, 55 + ch * 20, 1) : cross ? hsl(28, 95, 55 + ch * 15, 1) : hsl(hue, 60, 60 + ch * 30, 1);
            if (a.y < VH || e.y < VH) quad((Vector2){ a.x, a.y }, (Vector2){ b.x, b.y }, (Vector2){ f.x, f.y }, (Vector2){ e.x, e.y }, c);
        }
    }
}

static void drawShadow(float px, float dz) {
    Vector3 p = Pp(px, 0, dz);
    rlCheckRenderBatchLimit(64);
    DrawEllipse((int)p.x, (int)p.y, p.z / 4, p.z / 9, (Color){ 0, 0, 0, 128 });
}

// ---------------------------------------------------------------- 3D
static void begin3D(void) {
    rlDrawRenderBatchActive();
    rlMatrixMode(RL_PROJECTION); rlPushMatrix(); rlLoadIdentity();
    double nearP = .5, farP = 200, top = nearP * tan(CAR_FOV * .5 * DEG2RAD), right = top * VW / VH;
    rlFrustum(-right, right, -top, top, nearP, farP);
    rlMatrixMode(RL_MODELVIEW); rlPushMatrix(); rlLoadIdentity();
    rlEnableDepthTest();
}
static void end3D(void) {
    rlDrawRenderBatchActive();
    rlMatrixMode(RL_PROJECTION); rlPopMatrix();
    rlMatrixMode(RL_MODELVIEW); rlPopMatrix();
    rlDisableDepthTest();
}

static void drawHeldItem(const Racer *R, Matrix car, float scale) {
    (void)car;
    int it = R->item; if (it != IT_BANANA && it != IT_SHELL && it != IT_BRIDGE) return;
    if (R->roulette > 0) return;
    Vector3 p = W3(R->x + .1f, R->y + .55f, CAM_FRONT - .55f);
    float bob = sinf(G.tick * .08f) * .04f;
    if (it == IT_BANANA) drawMeshCol(mBanana, WHITE, CarMatrix(p.x, p.y + bob, p.z, 1.5f, .3f, 2.4f, G.tick * .03f));
    else if (it == IT_SHELL) {
        Matrix m = CarMatrix(p.x, p.y + bob, p.z, 1.4f, 0, 0, G.tick * .05f);
        Color c = { 46, 204, 64, 255 };
        drawMeshCol(mShellDome, c, MatrixMultiply(MatrixScale(1, .8f, 1), m)); drawMeshCol(mShellRim, WHITE, MatrixMultiply(MatrixRotateX(PI / 2), m)); drawMeshCol(mShellBelly, WHITE, m);
    } else {
        Matrix m = MatrixMultiply(MatrixScale(.75f, .07f, .3f), CarMatrix(p.x, p.y + bob, p.z, 1, 0, .15f, 0));
        drawMeshCol(mPlank, WHITE, m);
        drawMeshCol(mPlank, (Color){ 220, 220, 220, 255 }, MatrixMultiply(MatrixScale(.75f, .07f, .3f), CarMatrix(p.x, p.y + bob + .1f, p.z, 1, 0, .15f, 0)));
    }
    (void)scale;
}

static void drawWings(const Racer *R, Matrix car) {
    const VModel *M = &VM[R->veh];
    float sx = M->mx.x - M->mn.x, sy = M->mx.y - M->mn.y, len = fmaxf(.35f, sx * .95f);
    int ending = R->wingsT < 60; float sp = ending ? .16f : .3f, amp = ending ? .12f : .32f;
    float f = .28f + sinf(G.tick * sp) * amp;
    for (int side = -1; side <= 1; side += 2) {
        Matrix base = MatrixMultiply(MatrixRotateZ(side * f), MatrixTranslate(side < 0 ? M->mn.x + sx * .1f : M->mx.x - sx * .1f, M->mn.y + sy * .72f, 0));
        for (int i = 0; i < 6; i++) {
            float l = len * (1 - i * .1f);
            Matrix fm = MatrixMultiply(MatrixScale(l * .5f, len * (.1f - i * .006f), len * .03f), MatrixTranslate(side * l * .5f, 0, i * .01f));
            fm = MatrixMultiply(fm, MatrixRotateZ(-side * (i * .16f - .1f)));
            fm = MatrixMultiply(MatrixMultiply(fm, base), car);
            drawMeshCol(mSphere, i < 2 ? (Color){ 0xff, 0xe2, 0x7a, 255 } : WHITE, fm);
        }
    }
}
static void drawSprings(const Racer *R, Matrix car) {
    const VModel *M = &VM[R->veh];
    float sx = M->mx.x - M->mn.x, sy = M->mx.y - M->mn.y, r = sx * .1f, h = sy * .45f;
    float ext = R->y > .02f ? fminf(1.5f, .7f + R->y * 1.4f) : .55f, hy = h * ext;
    for (int s = 0; s < 2; s++) {
        float px = s ? M->mx.x - sx * .22f : M->mn.x + sx * .22f;
        Matrix m = MatrixMultiply(MatrixScale(r * 2, hy, r * 2), MatrixTranslate(px, M->mn.y + hy * .25f, 0));
        drawMeshCol(mSpring, WHITE, MatrixMultiply(m, car));
    }
    float pul = 1 + sinf(G.tick * .25f) * .06f;
    Matrix a = MatrixMultiply(MatrixMultiply(MatrixScale(sx * .55f * pul, sx * .55f * pul, sx * .55f * pul), MatrixRotateX(PI / 2)), MatrixTranslate(0, M->mn.y + sy * .05f, 0));
    drawMeshCol(mAura, (Color){ 255, 255, 255, (unsigned char)(255 * (.45f + sinf(G.tick * .25f) * .25f)) }, MatrixMultiply(a, car));
}

static void drawRacer3D(const Racer *R, int isViewer) {
    float dz = isViewer ? CAM_FRONT : R->pz - CZ;
    float px = isViewer ? R->x : rel(R->wx, R->pz);
    Vector3 p = W3(px + .1f, .35f + R->y, dz);
    float scale = VEH[R->veh].scale * (isViewer ? (1 + fmaxf(0, R->y) * .15f) : fmaxf(.3f, 1 + R->y * .15f));
    if (R->star > 0) scale *= 1 + .06f * sinf(G.tick * .5f);
    float yaw;
    if (isViewer) yaw = R->spin > 0 ? R->spin * .35f : 0;
    else {
        float slope = rel(worldOff(R->trk, R->pz + 1), R->pz + 1) - rel(worldOff(R->trk, R->pz), R->pz);
        yaw = (R->spin > 0 ? R->spin * .5f : 0) - atanf(slope) * .8f;
    }
    Matrix m = CarMatrix(p.x, p.y, p.z, scale, R->pitch, R->bank, yaw);
    Color paint = R->paint;
    if (R->star > 0) {   // stella: colori dell'arcobaleno
        Color rb = hsl((G.tick % 60) * 6.0f, 100, 65, 1);
        if (R->painted) { Color pc = ColorLerp(paint, rb, .6f); pc.r &= 0xF0; pc.g &= 0xF0; pc.b &= 0xF0; DrawVehicleModel(R->veh, pc, 1, m); }
        else drawMeshCol(VM[R->veh].m[0], ColorLerp(WHITE, rb, .5f), m);
    } else DrawVehicleModel(R->veh, paint, R->painted, m);
    if (R->wingsT > 0) drawWings(R, m);
    if (R->jumpT > 0) drawSprings(R, m);
    if (isViewer) drawHeldItem(R, m, scale);
}

void DrawView(int viewer, int W, int H) {
    const Racer *V = &G.r[viewer];
    VW = (float)W; VH = (float)H; CZ = V->pz - CAM_FRONT; CX = V->x; REF = V->trk;
    rlDisableBackfaceCulling();
    drawSky();
    // piste: dal fondo verso il giocatore; prima le altre piste, poi quella su cui si trova
    rlBegin(RL_QUADS);
    for (int r = (int)(CZ + VIEW_ROWS); r > CZ; r--) {
        computeRowHues(r, V->homeTrk);
        for (int pass = 1; pass >= 0; pass--) for (int k = 0; k < TS.n; k++) if (k != REF) drawTrackRow(k, r, pass, V->homeTrk);
        drawTrackRow(REF, r, 1, V->homeTrk); drawTrackRow(REF, r, 0, V->homeTrk);
    }
    rlEnd();
    // ombre
    if (V->y >= 0 && SolidAtF(V->pz, V->wx)) drawShadow(V->x, CAM_FRONT);
    for (int i = 0; i < G.nRacers; i++) {
        const Racer *R = &G.r[i]; if (i == viewer) continue;
        float dz = R->pz - CZ; if (dz < 2.2f || dz > 41 || R->fall > 0) continue;
        if (SolidAtF(R->pz, R->wx)) drawShadow(rel(R->wx, R->pz), dz);
    }
    begin3D();
    // pacchi sorpresa
    float pulse = .2f + .18f * (.5f + .5f * sinf(G.boxClock * .12f));
    float r0 = CZ + 1.2f; int rr = r0 <= BOX_FIRST ? BOX_FIRST : BOX_FIRST + (int)ceilf((r0 - BOX_FIRST) / BOX_EVERY) * BOX_EVERY;
    for (; rr < CZ + 40; rr += BOX_EVERY) {
        if (!isBoxRow(rr)) continue;
        float bs[16]; int n = BoxCount(rr, bs); float dz = rr + .5f - CZ;
        for (int i = 0; i < n; i++) {
            int until = BoxTakenUntil(rr, i), wait = until - G.boxClock; if (wait > 0) continue;
            float sc = until && -wait < 18 ? fmaxf(.05f, -wait / 18.0f) : 1;
            Vector3 p = W3(rel(bs[i], (float)rr), .62f + sinf((G.boxClock + i * 25) * .07f) * .05f, dz);
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixRotateZ(sinf((G.boxClock + i * 30) * .05f) * .12f), MatrixRotateY(G.boxClock * .05f + i)), MatrixRotateX(.18f)), MatrixMultiply(MatrixScale(sc, sc, sc), MatrixTranslate(p.x, p.y, p.z)));
            MATBOX.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, (unsigned char)(235 + pulse * 50), 255, 255 };
            DrawMesh(mBox, MATBOX, m);
            Matrix bow = MatrixMultiply(MatrixTranslate(0, .3f, 0), m);
            drawMeshCol(mBow, WHITE, MatrixMultiply(MatrixMultiply(MatrixScale(1, 1, .8f), MatrixMultiply(MatrixRotateZ(.6f), MatrixTranslate(-.1f, 0, 0))), bow));
            drawMeshCol(mBow, WHITE, MatrixMultiply(MatrixMultiply(MatrixScale(1, 1, .8f), MatrixMultiply(MatrixRotateZ(-.6f), MatrixTranslate(.1f, 0, 0))), bow));
            drawMeshCol(mKnot, WHITE, bow);
        }
    }
    // banane
    for (int i = 0; i < 20; i++) { const Banana *b = &G.bananas[i]; if (!b->active) continue;
        float dz = b->row + .5f - CZ; if (dz <= 1.2f || dz >= 40) continue;
        Vector3 p = W3(rel(b->W, (float)b->row), .2f, dz);
        drawMeshCol(mBanana, WHITE, CarMatrix(p.x, p.y, p.z, 1, .3f, 2.4f, G.tick * .03f)); }
    // arcobaleno sul traguardo
    { float dzr = RACE_LENGTH + .5f - CZ;
      if (RAINBOW.has[0] && dzr > 1.6f && dzr < 44) {
        float c0 = rel(0, RACE_LENGTH);
        Vector3 L = W3(c0 - 6, 0, dzr), R = W3(c0 + 6, 0, dzr), C = W3(c0, 6 * .547f, dzr);
        float sc = Vector3Distance(L, R);
        drawMeshCol(RAINBOW.m[0], WHITE, CarMatrix(C.x, C.y, C.z, sc, 0, sinf(GetTime() / .9) * .015f, 0));
      } }
    // avversari (dal più lontano)
    int ord[MAX_RACERS], no = 0;
    for (int i = 0; i < G.nRacers; i++) { if (i == viewer) continue; float dz = G.r[i].pz - CZ; if (dz < 2.2f || dz > 41) continue; ord[no++] = i; }
    for (int a = 0; a < no; a++) for (int b = a + 1; b < no; b++) if (G.r[ord[b]].pz > G.r[ord[a]].pz) { int t = ord[a]; ord[a] = ord[b]; ord[b] = t; }
    for (int i = 0; i < no; i++) drawRacer3D(&G.r[ord[i]], 0);
    // gusci
    for (int i = 0; i < 24; i++) { const Shell *s = &G.shells[i]; if (!s->active) continue;
        float dz = s->pz - CZ; if (dz < 1 || dz > 42) continue;
        float hop = s->life < 18 ? sinf(s->life / 18.0f * PI) * .7f : fabsf(sinf(s->life * .45f)) * .07f;
        Vector3 p = W3(rel(s->wx, s->pz), s->h + hop - .3f, dz);
        float sc = fminf(1.8f, .5f + s->life * .1f);
        Matrix m = CarMatrix(p.x, p.y, p.z, sc, 0, sinf(s->life * .3f) * .15f, s->life * .55f);
        drawMeshCol(mShellDome, s->col, MatrixMultiply(MatrixScale(1, .8f, 1), m));
        drawMeshCol(mShellRim, WHITE, MatrixMultiply(MatrixRotateX(PI / 2), m));
        drawMeshCol(mShellBelly, WHITE, m); }
    // giocatore della visuale
    drawRacer3D(V, 1);
    // particelle (sempre sopra)
    rlDrawRenderBatchActive(); rlDisableDepthTest();
    for (int i = 0; i < (int)(sizeof G.parts / sizeof G.parts[0]); i++) { const Particle *q = &G.parts[i]; if (!q->active) continue;
        float dz = q->pz - CZ; if (dz < 1.2f || dz > 42) continue;
        Vector3 p = W3(rel(q->wx, q->pz), q->h, dz);
        float t = q->life / (float)q->max, s = q->size;
        Color c = q->col; c.a = (unsigned char)(c.a * (1 - t));
        Matrix m;
        if (q->kind == PK_RING) m = MatrixMultiply(MatrixScale(s * 3, s * 3, s * 3), MatrixTranslate(p.x, p.y, p.z));
        else if (q->kind == PK_FEATHER) m = MatrixMultiply(MatrixScale(s, s * .25f, s * .5f), CarMatrix(p.x, p.y, p.z, 1, 0, q->rot, q->rot));
        else m = CarMatrix(p.x, p.y, p.z, q->kind == PK_TETRA ? s * (1 - t) : s, q->rot, 0, q->rot);
        drawMeshCol(q->kind == PK_TETRA ? mTetra : q->kind == PK_RING ? mRing : q->kind == PK_FEATHER ? mSphere : mOcta, c, m); }
    end3D();
}
