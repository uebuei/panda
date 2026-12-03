// Interfaccia: menu (navigabile con telecomando, joypad, tastiera o telefono), HUD di gara, pausa, classifica, crediti, QR
#include "game.h"
#include "net.h"
#include "track.h"
#include "qrcodegen.h"

const unsigned char *AssetData(const char *name, int *len);
const char *InputDescr(int p);

Font FTitle, FBody;
static Texture2D EM[E_COUNT];
static RenderTexture2D PORT[V_COUNT], PED;
static Texture2D QRT; static char qrFor[96] = "";
static const Color C_NAVY = { 0x13, 0x31, 0x5c, 255 }, C_YEL = { 0xff, 0xd2, 0x1f, 255 }, C_PINK = { 0xff, 0x4f, 0xa3, 255 }, C_GOLD = { 0xff, 0xd2, 0x4d, 255 };

Texture2D EmojiTex(int e) { return e >= 0 && e < E_COUNT ? EM[e] : (Texture2D){ 0 }; }

// ---------------------------------------------------------------- testo
float TextW(Font f, const char *t, float size) { return MeasureTextEx(f, t, size, size * .02f).x; }
void TextOut(Font f, const char *t, float x, float y, float size, Color c, Color outline, float ow, int align) {
    float w = align ? TextW(f, t, size) : 0;
    if (align == 1) x -= w / 2; else if (align == 2) x -= w;
    if (ow > 0) {
        static const float d[8][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { -.7f, -.7f }, { .7f, -.7f }, { -.7f, .7f }, { .7f, .7f } };
        for (int i = 0; i < 8; i++) DrawTextEx(f, t, (Vector2){ x + d[i][0] * ow, y + d[i][1] * ow }, size, size * .02f, outline);
    }
    DrawTextEx(f, t, (Vector2){ x, y }, size, size * .02f, c);
}
static void emoji(int e, float x, float y, float s) {
    if (e < 0 || e >= E_COUNT || !EM[e].id) return;
    DrawTexturePro(EM[e], (Rectangle){ 0, 0, EM[e].width, EM[e].height }, (Rectangle){ x, y, s, s }, (Vector2){ 0 }, 0, WHITE);
}
static void card(Rectangle r, float u, Color fill) {
    DrawRectangleRounded((Rectangle){ r.x, r.y + 6 * u, r.width, r.height }, .12f, 8, C_NAVY);
    DrawRectangleRounded(r, .12f, 8, fill);
    DrawRectangleRoundedLinesEx(r, .12f, 8, 3.5f * u, C_NAVY);
}
static void button(Rectangle r, float u, const char *t, int on, int focus, Color onCol) {
    float lift = focus ? 3 * u : 0; r.y -= lift;
    DrawRectangleRounded((Rectangle){ r.x, r.y + 4 * u + lift, r.width, r.height }, .3f, 8, C_NAVY);
    DrawRectangleRounded(r, .3f, 8, on ? onCol : WHITE);
    DrawRectangleRoundedLinesEx(r, .3f, 8, 3 * u, C_NAVY);
    if (focus) {
        float k = .5f + .5f * sinf((float)GetTime() * 11);
        DrawRectangleRoundedLinesEx((Rectangle){ r.x - 5 * u, r.y - 5 * u, r.width + 10 * u, r.height + 10 * u }, .3f, 8, 4 * u, ColorLerp(C_PINK, C_YEL, k));
    }
    float fs = fminf(r.height * .55f, 26 * u);
    TextOut(FTitle, t, r.x + r.width / 2, r.y + (r.height - fs) / 2, fs, C_NAVY, BLANK, 0, 1);
}

// ---------------------------------------------------------------- 3D nei riquadri del menu
static void begin3DIn(float w, float h) {
    rlDrawRenderBatchActive();
    rlMatrixMode(RL_PROJECTION); rlPushMatrix(); rlLoadIdentity();
    double n = .3, t = n * tan(30 * DEG2RAD * .5), r = t * w / h;
    rlFrustum(-r, r, -t, t, n, 50);
    rlMatrixMode(RL_MODELVIEW); rlPushMatrix(); rlLoadIdentity();
    rlEnableDepthTest();
}
static void end3DIn(void) { rlDrawRenderBatchActive(); rlMatrixMode(RL_PROJECTION); rlPopMatrix(); rlMatrixMode(RL_MODELVIEW); rlPopMatrix(); rlDisableDepthTest(); }
static void renderVeh(RenderTexture2D rt, int veh, Color paint, int painted, float yaw) {
    BeginTextureMode(rt); ClearBackground(BLANK);
    begin3DIn((float)rt.texture.width, (float)rt.texture.height);
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateY(yaw), MatrixRotateX(.32f)), MatrixMultiply(MatrixScale(1.1f, 1.1f, 1.1f), MatrixTranslate(0, -.06f, -3.0f)));
    DrawVehicleModel(veh, paint, painted, m);
    end3DIn();
    EndTextureMode();
}

void UIExportVehicle(const char *path, int veh, float yaw) {   // per icona e banner (strumento di sviluppo)
    RenderTexture2D rt = LoadRenderTexture(768, 576);
    renderVeh(rt, veh, PANDA_COLORS[0], veh == V_PANDA, yaw);
    Image im = LoadImageFromTexture(rt.texture); ImageFlipVertical(&im); ExportImage(im, path); UnloadImage(im); UnloadRenderTexture(rt);
}
void UIInit(void) {
    int n; const unsigned char *d;
    int ncp = 0; int *cps = LoadCodepoints(" !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~àèéìòùÀÈÉÌÒÙ°·…—–’«»×", &ncp);
    d = AssetData("LilitaOne.ttf", &n); FTitle = LoadFontFromMemory(".ttf", d, n, 72, cps, ncp);
    d = AssetData("Nunito.ttf", &n); FBody = LoadFontFromMemory(".ttf", d, n, 48, cps, ncp);
    UnloadCodepoints(cps);
    SetTextureFilter(FTitle.texture, TEXTURE_FILTER_BILINEAR); SetTextureFilter(FBody.texture, TEXTURE_FILTER_BILINEAR);
    static const char *en[E_COUNT] = { "1f344", "2b50", "1f422", "1f34c", "1f309", "1f998", "1fabd", "1f3c6", "1f4a5", "1f3c1", "1f3af", "1f4f1", "1f3ae", "1f4a8", "1f6e1", "1f381" };
    for (int i = 0; i < E_COUNT; i++) {
        char nm[32]; snprintf(nm, sizeof nm, "e_%s.png", en[i]);
        d = AssetData(nm, &n); if (!d) continue;
        Image im = LoadImageFromMemory(".png", d, n); EM[i] = LoadTextureFromImage(im); UnloadImage(im);
        SetTextureFilter(EM[i], TEXTURE_FILTER_BILINEAR);
    }
    for (int v = 0; v < V_COUNT; v++) { PORT[v] = LoadRenderTexture(256, 192); SetTextureFilter(PORT[v].texture, TEXTURE_FILTER_BILINEAR); renderVeh(PORT[v], v, PANDA_COLORS[0], v == V_PANDA, PI * .78f); }
    PED = LoadRenderTexture(560, 400); SetTextureFilter(PED.texture, TEXTURE_FILTER_BILINEAR);
}

// ---------------------------------------------------------------- menu (pensato per la TV)
// Una sola schermata, niente scorrimento. Il telecomando fa sempre le stesse cose:
//   ◀ ▶ = cambia il valore della riga evidenziata   ▲ ▼ = cambia riga (al massimo 3 passi)
//   OK = VIA! da qualunque riga                       Indietro = torna al pilota · ☰ = Opzioni
// Le impostazioni che si cambiano di rado (avversari, grafica, musica, crediti, esci) stanno in "Opzioni".
// Il QR per i telefoni è sempre visibile a destra: nessun menu da aprire.
enum { Z_VEH, Z_COL, Z_PLAY, Z_BAR, Z_N };
enum { P_NONE, P_OPT, P_CREDITS, P_QUIT };
enum { O_DIFF, O_GFX, O_MUSIC, O_BTNS, O_N };
static int zone = Z_VEH, barSel = 0, panel = P_NONE, optRow = 0, optCol = 0;
static float vehPop = 0;
static const char *OPT_BTN[3] = { "Crediti", "Esci", "Chiudi" };
static int zoneShown(int z) { return z != Z_COL || G.veh == V_PANDA; }
static void startRace(void) { SaveStats(); RaceStart(); Sfx(SFX_GO); }
// zone cliccabili del menu: registrate mentre si disegna, usate al fotogramma dopo (mouse su PC, dita sul telefono)
enum { HT_VEH, HT_COL, HT_PLAY, HT_GO, HT_OPTS, HT_OPTV, HT_CRED, HT_QUIT };
typedef struct { Rectangle r; int t, a, b; } Hit;
static Hit hits[48]; static int nHit = 0;
static void hit(Rectangle r, int t, int a, int b) { if (nHit < 48) hits[nHit++] = (Hit){ r, t, a, b }; }
static int optLen(int r) { return r == O_DIFF ? 3 : r == O_GFX ? 4 : r == O_MUSIC ? 2 : 3; }
static int optValue(int r) { return r == O_DIFF ? G.diff : r == O_GFX ? G.quality + 1 : r == O_MUSIC ? (G.music ? 0 : 1) : optCol; }
static void optSet(int r, int v) { if (r == O_DIFF) G.diff = v; else if (r == O_GFX) { G.quality = v - 1; ApplyQuality(); } else if (r == O_MUSIC) { G.music = v == 0; SetMusic(G.music); } }
static void openOptions(void) { panel = P_OPT; optRow = O_DIFF; optCol = optValue(O_DIFF); }
static void closeOptions(void) { panel = P_NONE; SaveStats(); }
static int quitSel = 0;   // finestra "Vuoi uscire?": 0 = No (predefinito), 1 = Sì

static void menuHit(const Hit *h) {
    Sfx(SFX_SELECT);
    switch (h->t) {
    case HT_VEH: zone = Z_VEH; G.veh = (G.veh + h->a + V_COUNT) % V_COUNT; vehPop = 1; break;
    case HT_COL: zone = Z_COL; G.pandaCol = h->a; vehPop = .6f; break;
    case HT_PLAY: zone = Z_PLAY; G.nHumans = h->a; break;
    case HT_GO: zone = Z_BAR; barSel = 0; startRace(); break;
    case HT_OPTS: zone = Z_BAR; barSel = 1; openOptions(); break;
    case HT_OPTV:
        optRow = h->a; optCol = h->b;
        if (h->a != O_BTNS) optSet(h->a, h->b);
        else if (h->b == 0) panel = P_CREDITS; else if (h->b == 1) { SaveStats(); gQuit = 1; } else closeOptions();
        break;
    case HT_CRED: panel = P_OPT; break;
    case HT_QUIT: if (h->a) { SaveStats(); gQuit = 1; } else panel = P_NONE; break;
    }
}
void UIMenuUpdate(void) {
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        for (int i = nHit - 1; i >= 0; i--) if (CheckCollisionPointRec(m, hits[i].r)) { menuHit(&hits[i]); if (G.inRace) return; break; }
    }
    { static int once = 0; if (!once) { once = 1; if (getenv("SD_PANEL")) { panel = atoi(getenv("SD_PANEL")); optCol = optValue(0); } if (getenv("SD_ZONE")) zone = atoi(getenv("SD_ZONE")); if (getenv("SD_QUIT")) panel = P_QUIT; } }
    if (!panel && IsKeyPressed(KEY_MENU)) { openOptions(); Sfx(SFX_SELECT); }
    int nav;
    while ((nav = NavPoll()) != NAV_NONE) {
        Sfx(SFX_SELECT);
        if (panel == P_QUIT) {
            if (nav == NAV_L || nav == NAV_R || nav == NAV_U || nav == NAV_D) quitSel = !quitSel;
            else if (nav == NAV_BACK) panel = P_NONE;
            else if (nav == NAV_OK) { if (quitSel) { SaveStats(); gQuit = 1; } else panel = P_NONE; }
            continue;
        }
        if (panel == P_CREDITS) { if (nav == NAV_OK || nav == NAV_BACK) panel = P_OPT; continue; }
        if (panel == P_OPT) {
            if (nav == NAV_BACK) closeOptions();
            else if (nav == NAV_U || nav == NAV_D) {
                int r = optRow + (nav == NAV_D ? 1 : -1); if (r < 0 || r >= O_N) continue;
                optRow = r; optCol = r == O_BTNS ? 2 : optValue(r);
            } else if (nav == NAV_L || nav == NAV_R) {
                int n = optLen(optRow); optCol = (optCol + (nav == NAV_R ? 1 : n - 1)) % n;
                if (optRow != O_BTNS) optSet(optRow, optCol);
            } else if (nav == NAV_OK) {
                if (optRow != O_BTNS) { optRow = O_BTNS; optCol = 2; }
                else if (optCol == 0) panel = P_CREDITS;
                else if (optCol == 1) gQuit = 1;
                else closeOptions();
            }
            continue;
        }
        if (nav == NAV_U || nav == NAV_D) {   // niente giro dal fondo all'inizio: sul telecomando disorienta
            int z = zone, d = nav == NAV_D ? 1 : -1;
            do z += d; while (z >= 0 && z < Z_N && !zoneShown(z));
            if (z >= 0 && z < Z_N) { zone = z; if (z == Z_BAR) barSel = 0; }
        } else if (nav == NAV_L || nav == NAV_R) {
            int d = nav == NAV_R ? 1 : -1;
            if (zone == Z_VEH) { G.veh = (G.veh + d + V_COUNT) % V_COUNT; vehPop = 1; }
            else if (zone == Z_COL) { G.pandaCol = (G.pandaCol + d + 4) % 4; vehPop = .6f; }
            else if (zone == Z_PLAY) { int n = G.nHumans + d; G.nHumans = n < 1 ? 1 : n > 4 ? 4 : n; }
            else barSel = !barSel;
        } else if (nav == NAV_OK) {
            if (zone == Z_BAR && barSel == 1) openOptions();
            else startRace();
        } else if (nav == NAV_BACK) {
            if (zone != Z_VEH) zone = Z_VEH;
            else { panel = P_QUIT; quitSel = 0; }
        }
        if (G.inRace) return;
    }
    if (!zoneShown(zone)) zone = Z_VEH;
}

void UIMenuPrepare(void) {   // anteprima del mezzo che gira (prima di BeginDrawing)
    renderVeh(PED, G.veh, PANDA_COLORS[G.pandaCol], G.veh == V_PANDA, (float)GetTime() * .8f + PI * .8f);
}
static void drawBackground(int W, int H, float u) {
    DrawRectangleGradientV(0, 0, W, H / 2, (Color){ 0x9c, 0xf0, 0xff, 255 }, (Color){ 0x35, 0xbd, 0xf5, 255 });
    DrawRectangleGradientV(0, H / 2, W, H - H / 2, (Color){ 0x35, 0xbd, 0xf5, 255 }, (Color){ 0x0d, 0x5f, 0xc9, 255 });
    float st = 92 * u, off = fmodf((float)GetTime() * 20 * u, st * 2);
    rlBegin(RL_QUADS); rlColor4ub(255, 255, 255, 30);
    for (float x = -H - st * 2 + off; x < W + st; x += st * 2) { rlVertex2f(x, 0); rlVertex2f(x + H, H); rlVertex2f(x + H + st, H); rlVertex2f(x + st, 0); }
    rlEnd();
}
static void drawQR(Rectangle r) {
    if (strcmp(qrFor, gNetURL)) {
        if (QRT.id) UnloadTexture(QRT); QRT.id = 0;
        snprintf(qrFor, sizeof qrFor, "%s", gNetURL);
        static uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
        if (gNetURL[0] && qrcodegen_encodeText(gNetURL, tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 10, qrcodegen_Mask_AUTO, true)) {
            int n = qrcodegen_getSize(qr), q = 2;
            Image im = GenImageColor(n + q * 2, n + q * 2, WHITE);
            for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (qrcodegen_getModule(qr, x, y)) ImageDrawPixel(&im, x + q, y + q, BLACK);
            QRT = LoadTextureFromImage(im); UnloadImage(im); SetTextureFilter(QRT, TEXTURE_FILTER_POINT);
        }
    }
    if (QRT.id) DrawTexturePro(QRT, (Rectangle){ 0, 0, QRT.width, QRT.height }, r, (Vector2){ 0 }, 0, WHITE);
}
static void panelBox(int W, int H, float u, float pw, float ph, const char *title, Rectangle *inner) {
    DrawRectangle(0, 0, W, H, (Color){ 10, 28, 56, 170 });
    Rectangle r = { (W - pw * u) / 2, (H - ph * u) / 2, pw * u, ph * u };
    card(r, u, WHITE);
    TextOut(FTitle, title, r.x + r.width / 2, r.y + 18 * u, 44 * u, C_NAVY, BLANK, 0, 1);
    *inner = (Rectangle){ r.x + 32 * u, r.y + 84 * u, r.width - 64 * u, r.height - 104 * u };
}
static float pulseK(void) { return .5f + .5f * sinf((float)GetTime() * 7); }
static void focusRing(Rectangle r, float round, float u) {   // anello di evidenziazione ben visibile da lontano
    Color c = ColorLerp(C_PINK, C_YEL, pulseK());
    DrawRectangleRoundedLinesEx((Rectangle){ r.x - 7 * u, r.y - 7 * u, r.width + 14 * u, r.height + 14 * u }, round, 10, 6 * u, c);
}
static void chevron(float cx, float cy, float s, int dir, int on, float u) {
    DrawCircleV((Vector2){ cx, cy + 4 * u }, s, C_NAVY);
    DrawCircleV((Vector2){ cx, cy }, s, on ? C_YEL : WHITE);
    DrawRing((Vector2){ cx, cy }, s - 3 * u, s, 0, 360, 32, C_NAVY);
    float a = s * .42f;
    Vector2 p1 = { cx + dir * a, cy }, p2 = { cx - dir * a * .7f, cy - a }, p3 = { cx - dir * a * .7f, cy + a };
    if (dir > 0) DrawTriangle(p2, p3, p1, C_NAVY); else DrawTriangle(p1, p3, p2, C_NAVY);
}
static void fitText(Font f, const char *t, float x, float y, float size, float maxw, Color c) {
    float w = TextW(f, t, size); if (w > maxw) size *= maxw / w;
    TextOut(f, t, x, y, size, c, BLANK, 0, 0);
}
static const Color C_MUTED = { 0x4a, 0x5f, 0x88, 255 }, C_GREEN = { 0x5e, 0xf0, 0x8a, 255 }, C_GREEN_D = { 0x1f, 0x9a, 0x49, 255 };

static void drawOptions(int W, int H, float u) {
    Rectangle in; panelBox(W, H, u, 760, 430, "Opzioni", &in);
    static const char *DF[3] = { "Facile", "Normale", "Difficile" }, *GF[4] = { "Auto", "Alta", "Media", "Bassa" }, *MU[2] = { "Sì", "No" };
    struct { const char *label; const char **it; int n; float w; } R[3] = { { "Avversari", DF, 3, 150 }, { "Grafica", GF, 4, 112 }, { "Musica", MU, 2, 112 } };
    float y = in.y, lw = 200 * u, bh = 56 * u;
    for (int k = 0; k < 3; k++) {
        TextOut(FTitle, R[k].label, in.x, y + 12 * u, 30 * u, C_NAVY, BLANK, 0, 0);
        for (int i = 0; i < R[k].n; i++) {
            Rectangle b = { in.x + lw + i * (R[k].w + 12) * u, y, R[k].w * u, bh };
            button(b, u, R[k].it[i], optValue(k) == i, optRow == k && optCol == i, C_YEL);
            hit(b, HT_OPTV, k, i);
        }
        y += 80 * u;
    }
    if (G.quality < 0) TextOut(FBody, "Auto: si adatta da sola alla velocità del dispositivo", in.x + lw, y - 18 * u, 19 * u, C_MUTED, BLANK, 0, 0);
    y += 18 * u;
    for (int i = 0; i < 3; i++) { Rectangle b = { in.x + i * 236 * u, y, 220 * u, bh }; button(b, u, OPT_BTN[i], i == 2, optRow == O_BTNS && optCol == i, C_GREEN); hit(b, HT_OPTV, O_BTNS, i); }
}

static void drawCredits(int W, int H, float u) {
    Rectangle in; panelBox(W, H, u, 980, 640, "Crediti", &in);
    hit((Rectangle){ 0, 0, (float)W, (float)H }, HT_CRED, 0, 0);
    const char *L[] = {
        "Skydreams: gioco originale di Frank Force (KilledByAPixel). Questa \"Gara\" ne è una modifica.",
        "Fiat Panda: \"FIAT panda en cours\" di Configcars / maxipub · CC-BY-4.0",
        "Sebeto Fantasma su Vespa: \"Vespa 50 Special\" di danilo2222255 · CC-BY-4.0",
        "Ape Car: \"Ape Car Piaggio - Threewheel - Game ready\" di arca_done · CC-BY-4.0",
        "Daewoo Matiz: \"Goofy looking car - Daewoo Matiz\" di SketchFabFan · CC-BY-4.0",
        "Tuk Tuk: \"Chennai Auto\" di Mithun_Rajan · CC-BY-4.0",
        "Arcobaleno del traguardo: \"Rainbow\" di sirkitree · CC-BY-4.0",
        "Icone: Twemoji (Twitter) · CC-BY-4.0",
        "Caratteri: Lilita One e Nunito (Google Fonts) · OFL",
        "Librerie: raylib (zlib), QR Code generator di Nayuki (MIT)",
        "Licenza CC-BY-4.0: creativecommons.org/licenses/by/4.0",
    };
    for (int i = 0; i < 11; i++) {
        fitText(FBody, L[i], in.x, in.y + i * 44 * u, 22 * u, in.width, C_NAVY);
        if (i < 10) DrawLineEx((Vector2){ in.x, in.y + i * 44 * u + 35 * u }, (Vector2){ in.x + in.width, in.y + i * 44 * u + 35 * u }, 1.5f * u, (Color){ 0xcf, 0xe3, 0xf7, 255 });
    }
    TextOut(FTitle, "OK (o tocca) per tornare", in.x + in.width / 2, in.y + in.height - 18 * u, 24 * u, C_PINK, BLANK, 0, 1);
}

void UIMenuDraw(void) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    float u = fminf(W / 1280.0f, H / 720.0f), ox = (W - 1280 * u) / 2, oy = (H - 720 * u) / 2;
    vehPop = fmaxf(0, vehPop - GetFrameTime() * 5);
    nHit = 0;
    drawBackground(W, H, u);
#define X(v) (ox + (v) * u)
#define Y(v) (oy + (v) * u)
    // margini di sicurezza TV: 64 px ai lati, 36 sopra e sotto (su base 1280x720)
    // ---- testata: logo + record
    TextOut(FTitle, "SKYDREAMS", X(64), Y(30), 58 * u, WHITE, C_NAVY, 4 * u, 0);
    float tw = TextW(FTitle, "SKYDREAMS", 58 * u);
    Rectangle bd = { X(64) + tw + 14 * u, Y(42), 112 * u, 42 * u };
    DrawRectangleRounded((Rectangle){ bd.x, bd.y + 4 * u, bd.width, bd.height }, .4f, 6, (Color){ 0xb3, 0x23, 0x6b, 255 });
    DrawRectangleRounded(bd, .4f, 6, C_PINK); DrawRectangleRoundedLinesEx(bd, .4f, 6, 3 * u, WHITE);
    TextOut(FTitle, "GARA", bd.x + bd.width / 2, bd.y + 6 * u, 30 * u, WHITE, BLANK, 0, 1);
    { char s1[48], s2[48];
      snprintf(s1, sizeof s1, "Record %s", G.bestTime > 0 ? FmtTime(G.bestTime) : "--"); snprintf(s2, sizeof s2, "%d %s · %d %s", G.plays, G.plays == 1 ? "gara" : "gare", G.wins, G.wins == 1 ? "vittoria" : "vittorie");
      Rectangle sr = { X(848), Y(32), 368 * u, 62 * u }; card(sr, u, WHITE);
      emoji(E_TROPHY, sr.x + 14 * u, sr.y + 11 * u, 40 * u);
      TextOut(FTitle, s1, sr.x + 66 * u, sr.y + 6 * u, 27 * u, C_NAVY, BLANK, 0, 0);
      TextOut(FBody, s2, sr.x + 66 * u, sr.y + 36 * u, 19 * u, C_MUTED, BLANK, 0, 0); }

    // ---- palco del pilota (carosello)
    Rectangle st = { X(64), Y(112), 760 * u, 340 * u };
    card(st, u, (Color){ 0xee, 0xf5, 0xff, 255 });
    int fz = zone == Z_VEH && !panel;
    float cx = st.x + st.width / 2;
    for (int s = -1; s <= 1; s += 2) {   // mezzi accanto, per far capire che si può scorrere
        int v = (G.veh + s + V_COUNT) % V_COUNT;
        Rectangle t = { s < 0 ? st.x + 92 * u : st.x + st.width - 92 * u - 150 * u, st.y + 92 * u, 150 * u, 112 * u };
        DrawTexturePro(PORT[v].texture, (Rectangle){ 0, 0, 256, -192 }, t, (Vector2){ 0 }, 0, (Color){ 255, 255, 255, 120 });
        if (!panel) hit((Rectangle){ s < 0 ? st.x : st.x + st.width - 190 * u, st.y + 60 * u, 190 * u, 200 * u }, HT_VEH, s, 0);
    }
    chevron(st.x + 46 * u, st.y + 148 * u, 30 * u, -1, fz, u);
    chevron(st.x + st.width - 46 * u, st.y + 148 * u, 30 * u, 1, fz, u);
    DrawEllipse((int)cx, (int)(st.y + 236 * u), 170 * u, 30 * u, (Color){ 0x23, 0x32, 0x4a, 255 });
    DrawEllipse((int)cx, (int)(st.y + 230 * u), 170 * u, 28 * u, (Color){ 0x31, 0x47, 0x6a, 255 });
    DrawEllipseLines((int)cx, (int)(st.y + 230 * u), 170 * u, 28 * u, C_YEL);
    float sc = 1 + vehPop * .12f, pw = 392 * u * sc, ph = 280 * u * sc;
    DrawTexturePro(PED.texture, (Rectangle){ 0, 0, 560, -400 }, (Rectangle){ cx - pw / 2, st.y + 150 * u - ph / 2, pw, ph }, (Vector2){ 0 }, 0, WHITE);
    const char *vn = G.veh == V_PANDA ? PANDA_COLOR_NAMES[G.pandaCol] : VEH[G.veh].label;
    TextOut(FTitle, vn, cx, st.y + 262 * u, 42 * u, C_NAVY, BLANK, 0, 1);
    TextOut(FBody, VEH[G.veh].tag, cx, st.y + 306 * u, 21 * u, C_MUTED, BLANK, 0, 1);
    for (int v = 0; v < V_COUNT; v++) {   // pallini di posizione nel carosello
        Vector2 p = { st.x + 32 * u + v * 22 * u, st.y + 26 * u };
        DrawCircleV(p, (v == G.veh ? 7 : 5) * u, v == G.veh ? C_PINK : (Color){ 0xb5, 0xc6, 0xe6, 255 });
    }
    TextOut(FTitle, "Pilota", st.x + st.width - 28 * u, st.y + 14 * u, 24 * u, C_MUTED, BLANK, 0, 2);
    if (fz) focusRing(st, .12f, u);

    // ---- colore (solo Panda)
    Rectangle cr = { X(64), Y(468), 760 * u, 60 * u };
    card(cr, u, WHITE);
    if (G.veh == V_PANDA) {
        int f = zone == Z_COL && !panel;
        TextOut(FTitle, "Colore", cr.x + 24 * u, cr.y + 14 * u, 28 * u, C_NAVY, BLANK, 0, 0);
        for (int c = 0; c < 4; c++) {
            Vector2 p = { cr.x + 216 * u + c * 70 * u, cr.y + cr.height / 2 };
            DrawCircleV((Vector2){ p.x, p.y + 3 * u }, 20 * u, C_NAVY); DrawCircleV(p, 20 * u, PANDA_COLORS[c]);
            if (!panel) hit((Rectangle){ p.x - 32 * u, cr.y, 64 * u, cr.height }, HT_COL, c, 0);
            DrawRing(p, 17 * u, 21 * u, 0, 360, 28, G.pandaCol == c ? C_YEL : C_NAVY);
            if (G.pandaCol == c) DrawRing(p, 24 * u, 28 * u, 0, 360, 28, f ? ColorLerp(C_PINK, C_YEL, pulseK()) : C_NAVY);
        }
        TextOut(FTitle, PANDA_COLOR_NAMES[G.pandaCol], cr.x + 520 * u, cr.y + 16 * u, 24 * u, C_NAVY, BLANK, 0, 0);
        if (f) focusRing(cr, .3f, u);
    } else TextOut(FBody, "Gli avversari guidano i mezzi rimasti", cr.x + cr.width / 2, cr.y + 17 * u, 22 * u, C_MUTED, BLANK, 0, 1);

    // ---- giocatori: selettore 1-4
    Rectangle pr = { X(64), Y(544), 760 * u, 60 * u };
    card(pr, u, WHITE);
    { int f = zone == Z_PLAY && !panel;
      TextOut(FTitle, "Giocatori", pr.x + 24 * u, pr.y + 14 * u, 28 * u, C_NAVY, BLANK, 0, 0);
      for (int n = 1; n <= 4; n++) {
          Rectangle b = { pr.x + 196 * u + (n - 1) * 70 * u, pr.y + 9 * u, 58 * u, 42 * u };
          int on = G.nHumans == n;
          if (!panel) hit((Rectangle){ b.x - 6 * u, pr.y, b.width + 12 * u, pr.height }, HT_PLAY, n, 0);
          DrawRectangleRounded(b, .35f, 6, on ? (Color){ 0xff, 0xb3, 0xff, 255 } : (Color){ 0xe3, 0xeb, 0xff, 255 });
          DrawRectangleRoundedLinesEx(b, .35f, 6, 3 * u, C_NAVY);
          char t[4]; snprintf(t, sizeof t, "%d", n);
          TextOut(FTitle, t, b.x + b.width / 2, b.y + 6 * u, 30 * u, C_NAVY, BLANK, 0, 1);
      }
      TextOut(FBody, G.nHumans == 1 ? "da solo contro 7 piloti" : G.nHumans == 2 ? "schermo diviso in due" : "schermo diviso in quattro", pr.x + 490 * u, pr.y + 18 * u, 21 * u, C_MUTED, BLANK, 0, 0);
      if (f) focusRing(pr, .3f, u); }

    // ---- barra azioni: VIA! grande + Opzioni
    { int f = zone == Z_BAR && !panel;
      Rectangle go = { X(64), Y(620), 480 * u, 64 * u }, op = { X(560), Y(620), 264 * u, 64 * u };
      float lg = f && barSel == 0 ? 3 * u : 0;
      DrawRectangleRounded((Rectangle){ go.x, go.y + 6 * u, go.width, go.height }, .35f, 8, C_GREEN_D);
      DrawRectangleRounded((Rectangle){ go.x, go.y - lg, go.width, go.height }, .35f, 8, C_GREEN);
      DrawRectangleRoundedLinesEx((Rectangle){ go.x, go.y - lg, go.width, go.height }, .35f, 8, 4 * u, WHITE);
      TextOut(FTitle, "VIA!", go.x + go.width / 2, go.y - lg + 10 * u, 44 * u, WHITE, C_NAVY, 3 * u, 1);
      TextOut(FBody, "(OK)", go.x + go.width - 18 * u, go.y - lg + 22 * u, 20 * u, C_NAVY, BLANK, 0, 2);
      if (f && barSel == 0) focusRing((Rectangle){ go.x, go.y - lg, go.width, go.height }, .35f, u);
      button(op, u, "Opzioni", 0, f && barSel == 1, C_YEL);
      if (!panel) { hit(go, HT_GO, 0, 0); hit(op, HT_OPTS, 0, 0); } }

    // ---- colonna destra: telefoni e chi usa cosa (solo informazioni, non serve navigarla)
    Rectangle rc = { X(848), Y(112), 368 * u, 572 * u };
    card(rc, u, WHITE);
    TextOut(FTitle, "Gioca col telefono", rc.x + rc.width / 2, rc.y + 14 * u, 28 * u, C_NAVY, BLANK, 0, 1);
    { float qs = 188 * u; Rectangle q = { rc.x + (rc.width - qs) / 2, rc.y + 58 * u, qs, qs };
      DrawRectangleRounded((Rectangle){ q.x - 6 * u, q.y - 6 * u, qs + 12 * u, qs + 12 * u }, .06f, 6, C_NAVY);
      if (gNetURL[0]) drawQR(q); else { DrawRectangleRec(q, (Color){ 0xe3, 0xeb, 0xff, 255 }); TextOut(FBody, "rete non disponibile", q.x + qs / 2, q.y + qs / 2 - 11 * u, 20 * u, C_MUTED, BLANK, 0, 1); }
      if (gNetURL[0]) { float w = TextW(FTitle, gNetURL, 24 * u), s = w > rc.width - 32 * u ? 24 * u * (rc.width - 32 * u) / w : 24 * u; TextOut(FTitle, gNetURL, rc.x + rc.width / 2, q.y + qs + 14 * u, s, C_PINK, BLANK, 0, 1); }
      TextOut(FBody, "stessa Wi-Fi · un telefono a giocatore", rc.x + rc.width / 2, q.y + qs + 46 * u, 19 * u, C_MUTED, BLANK, 0, 1);
#ifdef _WIN32
      if (NetCount() == 0) TextOut(FBody, "non si apre? avvia consenti_telefono.bat", rc.x + rc.width / 2, q.y + qs + 70 * u, 18 * u, C_PINK, BLANK, 0, 1);
#endif
    }
    DrawLineEx((Vector2){ rc.x + 20 * u, rc.y + 340 * u }, (Vector2){ rc.x + rc.width - 20 * u, rc.y + 340 * u }, 2 * u, (Color){ 0xcf, 0xe3, 0xf7, 255 });
    for (int p = 0; p < 4; p++) {
        float y = rc.y + 356 * u + p * 52 * u; int act = p < G.nHumans;
        Color dot = act ? HUMAN_COLORS[p] : (Color){ 0xd5, 0xdd, 0xeb, 255 };
        Rectangle tag = { rc.x + 20 * u, y, 58 * u, 38 * u };
        DrawRectangleRounded(tag, .4f, 6, dot); DrawRectangleRoundedLinesEx(tag, .4f, 6, 2.5f * u, act ? C_NAVY : (Color){ 0xb5, 0xc6, 0xe6, 255 });
        char t[6]; snprintf(t, sizeof t, "G%d", p + 1);
        TextOut(FTitle, t, tag.x + tag.width / 2, tag.y + 6 * u, 24 * u, act ? C_NAVY : (Color){ 0x9f, 0xb1, 0xd6, 255 }, BLANK, 0, 1);
        if (act) fitText(FBody, InputDescr(p), tag.x + tag.width + 12 * u, y + 7 * u, 21 * u, rc.width - 110 * u, PhoneConnected(p) ? C_GREEN_D : C_NAVY);
        else TextOut(FBody, "non in gara", tag.x + tag.width + 12 * u, y + 7 * u, 21 * u, (Color){ 0x9f, 0xb1, 0xd6, 255 }, BLANK, 0, 0);
    }
    if (panel == P_QUIT) {
        Rectangle in; panelBox(W, H, u, 640, 300, "Uscire dal gioco?", &in);
        TextOut(FBody, "I record e le impostazioni restano salvati.", in.x + in.width / 2, in.y + 6 * u, 24 * u, C_MUTED, BLANK, 0, 1);
        float bw = 230 * u, bh = 64 * u, by = in.y + 70 * u, cx = in.x + in.width / 2;
        Rectangle bn = { cx - bw - 14 * u, by, bw, bh }, by2 = { cx + 14 * u, by, bw, bh };
        button(bn, u, "No, resta", 1, quitSel == 0, (Color){ 0x5e, 0xf0, 0x8a, 255 });
        button(by2, u, "Sì, esci", 0, quitSel == 1, C_YEL);
        hit(bn, HT_QUIT, 0, 0); hit(by2, HT_QUIT, 1, 0);
    }
    if (panel == P_OPT) drawOptions(W, H, u);
    else if (panel == P_CREDITS) drawCredits(W, H, u);
#undef X
#undef Y
}

// ---------------------------------------------------------------- HUD di gara
static int standings(int *ord) {
    int n = G.nRacers; for (int i = 0; i < n; i++) ord[i] = i;
    for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) {
        Racer *A = &G.r[ord[a]], *B = &G.r[ord[b]];
        int swap = (A->done && B->done) ? B->time < A->time : (!A->done && B->done) ? 1 : (A->done && !B->done) ? 0 : B->pz > A->pz;
        if (swap) { int t = ord[a]; ord[a] = ord[b]; ord[b] = t; }
    }
    return n;
}
static void pill(float cx, float y, float h, int icon, const char *t, float u, Color bg) {
    float fs = h * .55f, w = TextW(FBody, t, fs) + (icon >= 0 ? h : 0) + h * .7f;
    Rectangle r = { cx - w / 2, y, w, h };
    DrawRectangleRounded(r, .5f, 8, bg);
    DrawRectangleRoundedLinesEx(r, .5f, 8, 1.5f * u, (Color){ 255, 255, 255, 80 });
    float x = r.x + h * .35f;
    if (icon >= 0) { emoji(icon, x, y + h * .15f, h * .7f); x += h * .82f; }
    TextOut(FBody, t, x, y + (h - fs) / 2 - fs * .05f, fs, WHITE, BLANK, 0, 0);
}

void UIHud(int v, Rectangle vr) {
    if (v < 0) {   // quarto riquadro con 3 giocatori: classifica dal vivo
        DrawRectangleRec(vr, (Color){ 7, 5, 15, 255 });
        float u = vr.height / 360; int ord[MAX_RACERS], n = standings(ord);
        TextOut(FTitle, "Classifica", vr.x + vr.width / 2, vr.y + 14 * u, 30 * u, WHITE, BLANK, 0, 1);
        for (int i = 0; i < n; i++) { Racer *R = &G.r[ord[i]]; char t[48]; snprintf(t, sizeof t, "%d° %s", i + 1, R->name);
            TextOut(FBody, t, vr.x + vr.width / 2, vr.y + (56 + i * 36) * u, 22 * u, R->human ? R->dot : (Color){ 200, 200, 200, 255 }, BLANK, 0, 1); }
        return;
    }
    Racer *R = &G.r[G.humanIdx[v]];
    int mp = G.nHumans > 1;
    float u = fmaxf(.42f, fminf(vr.width / 1280.0f, vr.height / 720.0f)) * (mp ? 1.25f : 1);
    float L = vr.x + 18 * u, T = vr.y + 14 * u, Rr = vr.x + vr.width - 18 * u;
    Color ow = { 0, 0, 0, 170 };
    if (mp) { Rectangle tg = { vr.x + 8 * u, vr.y + 6 * u, TextW(FBody, R->name, 16 * u) + 16 * u, 24 * u };
        DrawRectangleRounded(tg, .4f, 6, R->dot); TextOut(FBody, R->name, tg.x + 8 * u, tg.y + 3 * u, 16 * u, (Color){ 26, 11, 46, 255 }, BLANK, 0, 0); T += 26 * u; }
    char b[64];
    int place = RacePlace(R);
    snprintf(b, sizeof b, "%d°", place);
    TextOut(FTitle, b, L, T, 60 * u, C_GOLD, ow, 3 * u, 0);
    snprintf(b, sizeof b, "/%d", G.nRacers);
    TextOut(FTitle, b, L + TextW(FTitle, "8°", 60 * u) + 6 * u, T + 30 * u, 24 * u, WHITE, ow, 2 * u, 0);
    float tm = G.state == RS_COUNTDOWN ? 0 : R->done ? R->time : G.tick / 60.0f;
    TextOut(FTitle, FmtTime(tm), L + 2 * u, T + 64 * u, 22 * u, WHITE, ow, 2 * u, 0);
    // casella oggetto
    float bs = 84 * u; Rectangle ib = { Rr - bs, vr.y + 14 * u, bs, bs };
    int has = R->item >= 0 && R->roulette <= 0;
    DrawRectangleRounded(ib, .25f, 8, (Color){ 0, 0, 0, 100 });
    DrawRectangleRoundedLinesEx(ib, .25f, 8, 3 * u, has ? C_GOLD : (Color){ 255, 255, 255, 140 });
    int ic = R->roulette > 0 ? ItemIcon((R->roulette / 5) % IT_COUNT) : has ? ItemIcon(R->item) : E_NONE;
    if (ic >= 0) emoji(ic, ib.x + bs * .18f, ib.y + bs * .14f, bs * .64f);
    else TextOut(FBody, "oggetto", ib.x + bs / 2, ib.y + bs / 2 - 9 * u, 15 * u, (Color){ 255, 255, 255, 170 }, BLANK, 0, 1);
    // potenziamenti a tempo
    float py = ib.y + bs + 10 * u;
    struct { int t, ic; } bf[3] = { { R->jumpT, E_KANGAROO }, { R->wingsT, E_WING }, { R->star, E_STAR } };
    for (int k = 0; k < 3; k++) if (bf[k].t > 0) {
        int s = (bf[k].t + 59) / 60; snprintf(b, sizeof b, "%d s", s);
        float h = 30 * u; float w = TextW(FBody, b, h * .55f) + h * 1.6f;
        pill(Rr - w / 2, py, h, bf[k].ic, b, u, s <= 2 ? (Color){ 200, 30, 30, 170 } : (Color){ 0, 0, 0, 110 }); py += h + 6 * u;
    }
    // metri al traguardo
    int meters = (int)ceilf((RACE_LENGTH - R->pz) * .06f); if (meters < 0) meters = 0;
    snprintf(b, sizeof b, "%d", meters);
    float dy = mp ? py + 4 * u : vr.y + vr.height - 120 * u;
    TextOut(FBody, "AL TRAGUARDO (M)", Rr, dy, 13 * u, (Color){ 255, 255, 255, 200 }, ow, 1.5f * u, 2);
    TextOut(FTitle, b, Rr, dy + 14 * u, 42 * u, WHITE, ow, 3 * u, 2);
    // barra di avanzamento
    if (!mp || vr.width > 500) {
        float bw = fminf(560 * u, vr.width * .62f), bx = vr.x + (vr.width - bw) / 2, byy = vr.y + vr.height - 30 * u;
        Rectangle bar = { bx, byy, bw, 14 * u };
        DrawRectangleRounded(bar, 1, 8, (Color){ 0, 0, 0, 100 }); DrawRectangleRoundedLinesEx(bar, 1, 8, 1.5f * u, (Color){ 255, 255, 255, 110 });
        emoji(E_FLAG, bx + bw - 4 * u, byy - 22 * u, 22 * u);
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < G.nRacers; i++) {
            Racer *o = &G.r[i]; int me = o == R; if ((pass == 1) != me) continue;
            float f = fminf(1, fmaxf(0, o->pz / RACE_LENGTH));
            Color c = me ? (Color){ 255, 59, 48, 255 } : o->dot;
            DrawCircleV((Vector2){ bx + f * bw, byy + 7 * u }, 9 * u, WHITE); DrawCircleV((Vector2){ bx + f * bw, byy + 7 * u }, 7 * u, c);
        }
    }
    // conto alla rovescia / VIA!
    float cx = vr.x + vr.width / 2, cy = vr.y + vr.height * .24f;
    if (G.state == RS_COUNTDOWN) {
        snprintf(b, sizeof b, "%d", (G.cd - 40 + 59) / 60 < 1 ? 1 : (G.cd - 40 + 59) / 60);
        TextOut(FTitle, b, cx, cy, 130 * u, WHITE, ow, 5 * u, 1);
        TextOut(FBody, "niente salti fino al VIA", cx, cy + 140 * u, 20 * u, WHITE, ow, 2 * u, 1);
    } else if (G.state == RS_RACING && G.tick < 50) TextOut(FTitle, "VIA!", cx, cy, 130 * u, C_GOLD, ow, 5 * u, 1);
    else if (R->done && G.state != RS_FINISHED && mp) { snprintf(b, sizeof b, "%d° posto", place); TextOut(FTitle, b, cx, cy, 70 * u, C_GOLD, ow, 4 * u, 1); TextOut(FBody, "attendi gli altri…", cx, cy + 76 * u, 20 * u, WHITE, ow, 2 * u, 1); }
    // messaggi
    if (R->toastT > 0) {
        float a = fminf(1, R->toastT / 12.0f), h = 44 * u;
        pill(cx, vr.y + (mp ? 40 : 78) * u, h, R->toastIcon, R->toast, u, (Color){ 20, 10, 40, (unsigned char)(200 * a) });
    }
}

// ---------------------------------------------------------------- pausa e classifica
static int oSel = 0;
#if defined(PLATFORM_ANDROID)
#define PAUSE_HINT "OK conferma  ·  sinistra/destra accende o spegne  ·  Indietro torna al menu"
#else
#define PAUSE_HINT "OK conferma  ·  sinistra/destra accende o spegne  ·  Esc riprende"
#endif
enum { PS_RESUME, PS_MUSIC, PS_SFX, PS_RESTART, PS_MENU, PS_COUNT };
static float ovU(void) { return fminf(GetScreenWidth() / 1280.0f, GetScreenHeight() / 720.0f); }
Rectangle UITouchButton(int i) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight(), bw = W * .17f, bh = H * .36f, y = H * .48f;
    float x[4] = { 0, bw, W - 2 * bw, W - bw };
    return (Rectangle){ x[i], y, bw, bh };
}
Rectangle UIPauseButton(void) {
    float u = ovU(), w = 168 * u, h = 44 * u;
    return (Rectangle){ 14 * u, GetScreenHeight() - h - 14 * u, w, h };   // in basso a sinistra: non copre avvisi, posizione e oggetto
}
static Rectangle overlayRect(int i) {
    int W = GetScreenWidth(), H = GetScreenHeight(); float u = ovU();
    if (G.paused) return (Rectangle){ W / 2.0f - 190 * u, H * .27f + i * 72 * u, 380 * u, 56 * u };
    return (Rectangle){ W / 2.0f - 250 * u + i * 260 * u, H - 100 * u, 240 * u, 58 * u };
}
static void toggleAudio(int s) {
    if (s == PS_MUSIC) { G.music = !G.music; SetMusic(G.music); }
    else { G.sfx = !G.sfx; SetSfx(G.sfx); }
    SaveStats(); Sfx(SFX_SELECT);
}
static void overlayActivate(int s) {
    oSel = 0;
    if (G.results) { Sfx(SFX_SELECT); if (s == 0) RaceStart(); else GoMenu(); return; }
    if (s == PS_MUSIC || s == PS_SFX) { toggleAudio(s); oSel = s; return; }
    Sfx(SFX_SELECT);
    if (s == PS_RESUME) G.paused = 0; else if (s == PS_RESTART) RaceStart(); else GoMenu();
}
void UIOverlayUpdate(void) {
    int nav, nb = G.results ? 2 : PS_COUNT;
    if (oSel >= nb) oSel = 0;
    // mouse: passandoci sopra si seleziona, cliccando si conferma
    { static Vector2 last = { -1, -1 }; Vector2 m = GetMousePosition();
      int moved = last.x >= 0 && (m.x != last.x || m.y != last.y); last = m;
      for (int i = 0; i < nb; i++) if (CheckCollisionPointRec(m, overlayRect(i))) {
          if (moved) oSel = i;
          if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { overlayActivate(i); return; }
      } }
    if (IsKeyPressed(KEY_BACK)) { while (NavPoll() != NAV_NONE) {} oSel = 0; Sfx(SFX_SELECT); GoMenu(); return; }
    if (G.paused && (IsKeyPressed(KEY_MENU) || IsKeyPressed(KEY_P))) { G.paused = 0; oSel = 0; Sfx(SFX_SELECT); return; }   // lo stesso tasto che apre la pausa la chiude   // Indietro della Fire TV: subito al menu
    while ((nav = NavPoll()) != NAV_NONE) {
        int tog = G.paused && (oSel == PS_MUSIC || oSel == PS_SFX);
        if (tog && (nav == NAV_L || nav == NAV_R)) { toggleAudio(oSel); continue; }
        if (nav == NAV_U || nav == NAV_L) { oSel = (oSel + nb - 1) % nb; Sfx(SFX_SELECT); }
        else if (nav == NAV_D || nav == NAV_R) { oSel = (oSel + 1) % nb; Sfx(SFX_SELECT); }
        else if (nav == NAV_BACK) { if (G.paused) { G.paused = 0; oSel = 0; return; } oSel = 1; }
        else if (nav == NAV_OK) { overlayActivate(oSel); return; }
    }
}
void UIOverlay(void) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    float u = ovU();
    if (!G.paused && !G.results) {   // in gara: pulsante Pausa sempre visibile
        Rectangle r = UIPauseButton();
        int hov = CheckCollisionPointRec(GetMousePosition(), r);
        DrawRectangleRounded(r, .5f, 8, hov ? (Color){ 255, 255, 255, 235 } : (Color){ 10, 20, 50, 150 });
        DrawRectangleRoundedLinesEx(r, .5f, 8, 2 * u, (Color){ 255, 255, 255, 200 });
        Color tc = hov ? C_NAVY : WHITE;
        float bx = r.x + 18 * u, by = r.y + 12 * u;
        DrawRectangleRec((Rectangle){ bx, by, 6 * u, 20 * u }, tc); DrawRectangleRec((Rectangle){ bx + 11 * u, by, 6 * u, 20 * u }, tc);
#if defined(PLATFORM_ANDROID)
        const char *lab = gTouchUI ? "Pausa" : "Pausa: Menu";
#else
        const char *lab = "Pausa: Esc";
#endif
        TextOut(FBody, lab, r.x + r.width / 2 + 12 * u, r.y + 10 * u, 21 * u, tc, BLANK, 0, 1);
        if (gTouchUI) {   // telefono: quattro tasti grandi e trasparenti
            static const char *TL[4] = { "<", ">", "OGGETTO", "SALTO" };
            for (int i = 0; i < 4; i++) {
                Rectangle b = UITouchButton(i), in = { b.x + 8 * u, b.y + 8 * u, b.width - 16 * u, b.height - 16 * u };
                int down = 0; for (int t = 0; t < GetTouchPointCount(); t++) if (CheckCollisionPointRec(GetTouchPosition(t), b)) down = 1;
                DrawRectangleRounded(in, .25f, 8, down ? (Color){ 255, 255, 255, 110 } : (Color){ 10, 20, 50, 70 });
                DrawRectangleRoundedLinesEx(in, .25f, 8, 3 * u, (Color){ 255, 255, 255, 150 });
                float fs = i < 2 ? 70 * u : 28 * u;
                TextOut(FTitle, TL[i], in.x + in.width / 2, in.y + (in.height - fs) / 2, fs, (Color){ 255, 255, 255, 220 }, BLANK, 0, 1);
            }
        }
        return;
    }
    DrawRectangle(0, 0, W, H, (Color){ 8, 4, 24, 190 });
    if (G.paused) {
        TextOut(FTitle, "Pausa", W / 2.0f, H * .1f, 76 * u, WHITE, C_NAVY, 4 * u, 1);
        char mu[32], ef[32];
        snprintf(mu, sizeof mu, "Musica: %s", G.music ? "SÌ" : "NO");
        snprintf(ef, sizeof ef, "Effetti sonori: %s", G.sfx ? "SÌ" : "NO");
        const char *b[PS_COUNT] = { "Riprendi", mu, ef, "Ricomincia", "Torna al menu" };
        for (int i = 0; i < PS_COUNT; i++) {
            int on = i == PS_RESUME || (i == PS_MUSIC && G.music) || (i == PS_SFX && G.sfx);
            button(overlayRect(i), u, b[i], on, oSel == i, i == PS_RESUME ? (Color){ 0x5e, 0xf0, 0x8a, 255 } : (Color){ 0x9f, 0xd8, 0xff, 255 });
        }
        Rectangle last = overlayRect(PS_COUNT - 1);
        TextOut(FBody, PAUSE_HINT, W / 2.0f, last.y + last.height + 26 * u, 20 * u, (Color){ 255, 255, 255, 200 }, BLANK, 0, 1);
        return;
    }
    int ord[MAX_RACERS], n = standings(ord);
    char t[96];
    Racer *H0 = &G.r[G.humanIdx[0]];
    if (G.nHumans == 1) { int p = RacePlace(H0); if (p == 1) snprintf(t, sizeof t, "HAI VINTO!"); else snprintf(t, sizeof t, "%d° POSTO", p); }
    else { Racer *w = &G.r[ord[0]]; if (w->human) snprintf(t, sizeof t, "Vince G%d!", w->pid + 1); else snprintf(t, sizeof t, "Vince il computer: %s", w->name); }
    float ty = H * .07f;
    if ((G.nHumans == 1 && RacePlace(H0) == 1) || G.r[ord[0]].human) emoji(E_TROPHY, W / 2.0f - TextW(FTitle, t, 64 * u) / 2 - 76 * u, ty + 4 * u, 64 * u);
    TextOut(FTitle, t, W / 2.0f, ty, 64 * u, C_GOLD, C_NAVY, 4 * u, 1);
    float rowH = 44 * u, tx = W / 2.0f - 260 * u, y = ty + 96 * u;
    for (int i = 0; i < n; i++) {
        Racer *R = &G.r[ord[i]];
        Color c = R->human ? (G.nHumans == 1 ? C_GOLD : R->dot) : WHITE;
        DrawRectangle((int)tx, (int)(y + rowH - 4 * u), (int)(520 * u), (int)(1.5f * u) + 1, (Color){ 255, 255, 255, 60 });
        snprintf(t, sizeof t, "%d°", i + 1); TextOut(FTitle, t, tx, y, 30 * u, c, BLANK, 0, 0);
        TextOut(FBody, R->human && G.nHumans == 1 ? "TU" : R->name, tx + 80 * u, y + 2 * u, 26 * u, c, BLANK, 0, 0);
        TextOut(FTitle, R->done ? FmtTime(R->time) : "in gara", tx + 520 * u, y, 28 * u, c, BLANK, 0, 2);
        y += rowH;
    }
    if (G.bestTime > 0) { snprintf(t, sizeof t, "Miglior tempo (vittorie): %s", FmtTime(G.bestTime)); TextOut(FBody, t, W / 2.0f, y + 8 * u, 22 * u, WHITE, BLANK, 0, 1); }
    static const char *b[2] = { "Rigioca", "Menu" };
    for (int i = 0; i < 2; i++) button(overlayRect(i), u, b[i], i == 0, oSel == i, (Color){ 0x5e, 0xf0, 0x8a, 255 });
}
