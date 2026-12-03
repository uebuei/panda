// Skydreams Gara - versione nativa (raylib): Fire TV (Android 5.1+), Raspberry Pi (RetroPie), Linux, Windows
#include "game.h"
#include "track.h"
#include "net.h"
#include "assets_gen.h"
#if defined(PLATFORM_ANDROID)
  #include <android_native_app_glue.h>
  #include <android/window.h>
  #ifndef AWINDOW_FLAG_KEEP_SCREEN_ON
  #define AWINDOW_FLAG_KEEP_SCREEN_ON 0x00000080
  #endif
  #ifndef AWINDOW_FLAG_FULLSCREEN
  #define AWINDOW_FLAG_FULLSCREEN 0x00000400
  #endif
  #include <sys/system_properties.h>
  struct android_app *GetAndroidApp(void);
#endif

const unsigned char *AssetData(const char *name, int *len) {
    for (int i = 0; EMBEDDED[i].name; i++) if (!strcmp(EMBEDDED[i].name, name)) { if (len) *len = EMBEDDED[i].len; return EMBEDDED[i].data; }
    if (len) *len = 0; return 0;
}

float QSCALE[3] = { 1.0f, .75f, .5f };
int gQuit = 0;
int gTouchUI = 0;   // diventa 1 al primo tocco dello schermo (telefono/tablet)
char gNetURL[96] = "";
static float autoScale = .75f, devScale = .75f;
static RenderTexture2D RT[MAX_HUMANS]; static int rtW[MAX_HUMANS], rtH[MAX_HUMANS];
static int netOK = 0;

// ---------------------------------------------------------------- telefoni (server locale)
static int phoneKey[NET_SLOTS][NETK_COUNT], phoneSteerOn[NET_SLOTS]; static float phoneSteer[NET_SLOTS];
static int phoneNav[16], phoneNavN = 0, phoneItemEdge[NET_SLOTS];
static void onPhoneKey(int s, int k, int down) {
    if (s < 0 || s >= NET_SLOTS || k < 0 || k >= NETK_COUNT) return;
    if (down && !phoneKey[s][k]) {
        int nav = k == NETK_LEFT ? NAV_L : k == NETK_RIGHT ? NAV_R : k == NETK_UP ? NAV_U : k == NETK_DOWN ? NAV_D : k == NETK_OK || k == NETK_A ? NAV_OK : k == NETK_BACK ? NAV_BACK : 0;
        if (k == NETK_B && !G.inRace) nav = NAV_BACK;
        if (nav && phoneNavN < 16) phoneNav[phoneNavN++] = nav;
        if (k == NETK_B || k == NETK_DOWN) phoneItemEdge[s] = 1;
    }
    phoneKey[s][k] = down;
}
static void onPhoneSteer(int s, int on, float v) { if (s >= 0 && s < NET_SLOTS) { phoneSteerOn[s] = on; phoneSteer[s] = v; } }
static void onPhoneSlot(int s, int c) { (void)s; (void)c; Sfx(SFX_SELECT); }
int PhoneConnected(int s) { return netOK && NetSlotConnected(s); }

// ---------------------------------------------------------------- impostazioni e record
static const char *CFG = "skydreams.cfg";
static void loadCfg(void) {
    G.veh = V_PANDA; G.pandaCol = 0; G.nHumans = 1; G.diff = 1; G.quality = -1; G.music = 1; G.sfx = 1;
#if !defined(PLATFORM_ANDROID)   // su Android il file sta nella cartella interna dell'app: lo apre LoadFileText
    if (!FileExists(CFG)) return;
#endif
    char *t = LoadFileText(CFG); if (!t) return;
    char *p = t;
    while (*p) {
        char k[32]; float v; int n = 0;
        if (sscanf(p, "%31[^=]=%f%n", k, &v, &n) == 2) {
            if (!strcmp(k, "veh")) G.veh = (int)v; else if (!strcmp(k, "col")) G.pandaCol = (int)v; else if (!strcmp(k, "players")) G.nHumans = (int)v;
            else if (!strcmp(k, "diff")) G.diff = (int)v; else if (!strcmp(k, "quality")) G.quality = (int)v; else if (!strcmp(k, "music")) G.music = (int)v; else if (!strcmp(k, "sfx")) G.sfx = (int)v;
            else if (!strcmp(k, "best")) G.bestTime = v; else if (!strcmp(k, "plays")) G.plays = (int)v; else if (!strcmp(k, "wins")) G.wins = (int)v;
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    UnloadFileText(t);
    if (G.veh < 0 || G.veh >= V_COUNT) G.veh = 0;
    if (G.pandaCol < 0 || G.pandaCol > 3) G.pandaCol = 0;
    if (G.nHumans < 1 || G.nHumans > 4) G.nHumans = 1;
    if (G.diff < 0 || G.diff > 2) G.diff = 1;
    if (G.quality < -1 || G.quality > 2) G.quality = -1;
}
void SaveStats(void) {
    char b[256];
    snprintf(b, sizeof b, "veh=%d\ncol=%d\nplayers=%d\ndiff=%d\nquality=%d\nmusic=%d\nsfx=%d\nbest=%.2f\nplays=%d\nwins=%d\n", G.veh, G.pandaCol, G.nHumans, G.diff, G.quality, G.music, G.sfx, G.bestTime, G.plays, G.wins);
    SaveFileText(CFG, b);
}

// ---------------------------------------------------------------- qualità grafica
static float viewScale(void) { return G.quality < 0 ? autoScale : QSCALE[G.quality]; }
void ApplyQuality(void) { autoScale = devScale; }
static void ensureRT(int i, int w, int h) {
    if (w < 16) w = 16; if (h < 16) h = 16;
    if (RT[i].id && rtW[i] == w && rtH[i] == h) return;
    if (RT[i].id) UnloadRenderTexture(RT[i]);
    RT[i] = LoadRenderTexture(w, h); rtW[i] = w; rtH[i] = h;
    SetTextureFilter(RT[i].texture, TEXTURE_FILTER_BILINEAR);
}
static void viewRects(Rectangle *out, int n, int W, int H) {
    if (n <= 1) { out[0] = (Rectangle){ 0, 0, W, H }; return; }
    if (n == 2) { out[0] = (Rectangle){ 0, 0, W, H / 2 }; out[1] = (Rectangle){ 0, H / 2, W, H - H / 2 }; return; }
    int w2 = W / 2, h2 = H / 2;
    out[0] = (Rectangle){ 0, 0, w2, h2 }; out[1] = (Rectangle){ w2, 0, W - w2, h2 }; out[2] = (Rectangle){ 0, h2, w2, H - h2 }; out[3] = (Rectangle){ w2, h2, W - w2, H - h2 };
}

// ---------------------------------------------------------------- comandi
// a chi va ogni dispositivo: il telefono N è sempre del giocatore N; telecomando/frecce e joypad
// vanno, in ordine, ai giocatori che non hanno un telefono.
static int padOwner[4], arrowsOwner;
static void assignInputs(void) {
    int L[4], nl = 0, ng = 0;
    for (int p = 0; p < G.nHumans; p++) if (!PhoneConnected(p)) L[nl++] = p;
    for (int g = 0; g < 4; g++) padOwner[g] = -1;
    int pads[4], np = 0; for (int g = 0; g < 4; g++) if (IsGamepadAvailable(g)) pads[np++] = g;
    arrowsOwner = nl ? L[0] : 0;
    if (nl > np) { for (int i = 1; i < nl && ng < np; i++) padOwner[pads[ng++]] = L[i]; }
    else for (int i = 0; i < nl; i++) padOwner[pads[i]] = L[i];
    for (int g = 0; g < np; g++) if (padOwner[pads[g]] < 0) padOwner[pads[g]] = 0;
}
const char *InputDescr(int p) {   // per il menu
    static char b[4][96]; char *o = b[p]; o[0] = 0;
    assignInputs();
    if (PhoneConnected(p)) strcat(o, "telefono");
    #if defined(PLATFORM_ANDROID)
    if (p == 0 && gTouchUI) { if (o[0]) strcat(o, " + "); strcat(o, "schermo"); }
    else if (arrowsOwner == p) { if (o[0]) strcat(o, " + "); strcat(o, "telecomando"); }
#else
    if (arrowsOwner == p) { if (o[0]) strcat(o, " + "); strcat(o, "frecce"); }
#endif
    for (int g = 0; g < 4; g++) if (padOwner[g] == p) { char t[24]; snprintf(t, sizeof t, "%sjoypad %d", o[0] ? " + " : "", g + 1); strcat(o, t); }
#if !defined(PLATFORM_ANDROID)
    static const char *kb[4] = { "", "W A S D", "I J K L", "tastierino 8 4 6 5" };
    if (p > 0) { if (o[0]) strcat(o, " + "); strcat(o, kb[p]); }
#endif
    if (!o[0]) strcpy(o, "inquadra il QR col telefono");
    return o;
}
static int keyDown(const int *ks) { for (; *ks; ks++) if (IsKeyDown(*ks)) return 1; return 0; }
static int keyPressed(const int *ks) { for (; *ks; ks++) if (IsKeyPressed(*ks)) return 1; return 0; }
static const int K_LEFT[4][3] = { { KEY_LEFT, 0 }, { KEY_A, 0 }, { KEY_J, 0 }, { KEY_KP_4, 0 } };
static const int K_RIGHT[4][3] = { { KEY_RIGHT, 0 }, { KEY_D, 0 }, { KEY_L, 0 }, { KEY_KP_6, 0 } };
static const int K_JUMP[4][5] = { { KEY_UP, KEY_SPACE, KEY_ENTER, KEY_KP_ENTER, 0 }, { KEY_W, 0 }, { KEY_I, 0 }, { KEY_KP_8, 0 } };
static const int K_ITEM[4][6] = { { KEY_DOWN, KEY_RIGHT_SHIFT, KEY_E, KEY_F5, KEY_LEFT_SHIFT, 0 }, { KEY_S, KEY_Q, 0 }, { KEY_K, KEY_U, 0 }, { KEY_KP_5, KEY_KP_0, 0 } };

static int mouseMode = 0;
static void pollRaceInput(void) {
    assignInputs();
    for (int p = 0; p < G.nHumans; p++) {
        HumanInput *in = &G.in[p];
        float st = 0; int jump = 0, item = 0;
        int ks = (p == 0) ? arrowsOwner : p;   // set di tasti: frecce a chi le possiede, gli altri fissi
        (void)ks;
        int set = -1;
        if (arrowsOwner == p) set = 0;
        if (set == 0) { if (keyDown(K_LEFT[0])) st -= 1; if (keyDown(K_RIGHT[0])) st += 1; if (keyDown(K_JUMP[0])) jump = 1; if (keyPressed(K_ITEM[0])) item = 1; }
#if !defined(PLATFORM_ANDROID)
        // mouse, come nel gioco web: la posizione orizzontale del puntatore sterza (centro = dritto),
        // tasto sinistro = salto, tasto destro o centrale = oggetto. Si attiva muovendo il mouse, le frecce lo spengono.
        if (set == 0) {
            Vector2 md = GetMouseDelta();
            if (fabsf(md.x) + fabsf(md.y) > 3 || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) mouseMode = 1;
            if (keyDown(K_LEFT[0]) || keyDown(K_RIGHT[0])) mouseMode = 0;
            if (mouseMode) {
                float w = (float)GetScreenWidth(), mx = (float)GetMouseX();
                if (mx < 0) mx = 0; if (mx > w) mx = w;
                st += (mx / w - .5f) * 5;     // web: x += mouseX/w/2 - .25 per frame (bordo = 2,5 volte le frecce)
                if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(GetMousePosition(), UIPauseButton())) jump = 1;
                if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) item = 1;
            }
        }
#endif
#if !defined(PLATFORM_ANDROID)
        if (p > 0) { if (keyDown(K_LEFT[p])) st -= 1; if (keyDown(K_RIGHT[p])) st += 1; if (keyDown(K_JUMP[p])) jump = 1; if (keyPressed(K_ITEM[p])) item = 1; }
#endif
#if defined(PLATFORM_ANDROID)
        // telefono: tasti a schermo per il G1 (compaiono dal primo tocco)
        if (p == 0) {
            static int prevItemT = 0; int itemT = 0;
            int nt = GetTouchPointCount();
            if (nt > 0) gTouchUI = 1;
            for (int t = 0; t < nt; t++) {
                Vector2 tp = GetTouchPosition(t);
                if (CheckCollisionPointRec(tp, UITouchButton(0))) st -= 1;
                if (CheckCollisionPointRec(tp, UITouchButton(1))) st += 1;
                if (CheckCollisionPointRec(tp, UITouchButton(2))) itemT = 1;
                if (CheckCollisionPointRec(tp, UITouchButton(3))) jump = 1;
            }
            if (itemT && !prevItemT) item = 1;
            prevItemT = itemT;
        }
#endif
        for (int g = 0; g < 4; g++) if (padOwner[g] == p && IsGamepadAvailable(g)) {
            float ax = GetGamepadAxisMovement(g, GAMEPAD_AXIS_LEFT_X);
            if (fabsf(ax) > .25f) st += (ax - (ax > 0 ? .25f : -.25f)) / .55f;
            if (IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) st -= 1;
            if (IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) st += 1;
            if (IsGamepadButtonDown(g, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_UP)) jump = 1;
            if (IsGamepadButtonPressed(g, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || IsGamepadButtonPressed(g, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || IsGamepadButtonPressed(g, GAMEPAD_BUTTON_LEFT_FACE_DOWN) || IsGamepadButtonPressed(g, GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) item = 1;
        }
        if (PhoneConnected(p)) {
            if (phoneSteerOn[p]) st += phoneSteer[p] * 1.2f;
            if (phoneKey[p][NETK_LEFT]) st -= 1;
            if (phoneKey[p][NETK_RIGHT]) st += 1;
            if (phoneKey[p][NETK_A] || phoneKey[p][NETK_UP]) jump = 1;
            if (phoneItemEdge[p]) item = 1;
        }
        phoneItemEdge[p] = 0;
        { float lim = mouseMode && arrowsOwner == p ? 2.5f : 1; in->steer = st < -lim ? -lim : st > lim ? lim : st; }
        in->jump = jump;
        if (item) in->itemPress = 1;
    }
    for (int s = G.nHumans; s < NET_SLOTS; s++) phoneItemEdge[s] = 0;
}

// navigazione dell'interfaccia: somma di tutti i dispositivi (con ripetizione tenendo premuto)
static double repT[8]; static int repHeld[8];
int NavPoll(void) {
    if (phoneNavN) { int n = phoneNav[0]; memmove(phoneNav, phoneNav + 1, (--phoneNavN) * sizeof(int)); return n; }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE)) return NAV_OK;
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACK) || IsKeyPressed(KEY_BACKSPACE)) return NAV_BACK;
    int held[5] = { 0 };   // L R U D
    held[1] = IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A); held[2] = IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D);
    held[3] = IsKeyDown(KEY_UP) || IsKeyDown(KEY_W); held[4] = IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S);
    for (int g = 0; g < 4; g++) if (IsGamepadAvailable(g)) {
        float ax = GetGamepadAxisMovement(g, GAMEPAD_AXIS_LEFT_X), ay = GetGamepadAxisMovement(g, GAMEPAD_AXIS_LEFT_Y);
        held[1] |= ax < -.5f || IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
        held[2] |= ax > .5f || IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
        held[3] |= ay < -.5f || IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_UP);
        held[4] |= ay > .5f || IsGamepadButtonDown(g, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
        if (IsGamepadButtonPressed(g, GAMEPAD_BUTTON_RIGHT_FACE_DOWN) || IsGamepadButtonPressed(g, GAMEPAD_BUTTON_MIDDLE_RIGHT)) return NAV_OK;
        if (IsGamepadButtonPressed(g, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || IsGamepadButtonPressed(g, GAMEPAD_BUTTON_MIDDLE_LEFT)) return NAV_BACK;
    }
    double now = GetTime();
    for (int k = 1; k <= 4; k++) {
        if (!held[k]) { repHeld[k] = 0; continue; }
        if (!repHeld[k] || now - repT[k] > (repHeld[k] == 1 ? .38 : .13)) {
            repHeld[k] = repHeld[k] ? 2 : 1; repT[k] = now;
            return k == 1 ? NAV_L : k == 2 ? NAV_R : k == 3 ? NAV_U : NAV_D;
        }
    }
    return NAV_NONE;
}
static int pausePressed(void) {
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P) || IsKeyPressed(KEY_MENU)) return 1;
    for (int g = 0; g < 4; g++) if (IsGamepadAvailable(g) && (IsGamepadButtonPressed(g, GAMEPAD_BUTTON_MIDDLE_RIGHT) || IsGamepadButtonPressed(g, GAMEPAD_BUTTON_MIDDLE_LEFT))) return 1;
    for (int s = 0; s < NET_SLOTS; s++) if (phoneKey[s][NETK_BACK]) { phoneKey[s][NETK_BACK] = 0; return 1; }
    return 0;
}

void GoMenu(void) { G.inRace = 0; G.paused = 0; G.results = 0; phoneNavN = 0; if (netOK) NetSetMode('m'); }

// ---------------------------------------------------------------- prove automatiche (SD_AUTO=secondi, SD_SHOT=prefisso)
static int autoFrames = 0, autoShotEvery = 0; static const char *autoShot = 0;

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    unsigned flags = FLAG_VSYNC_HINT;
#if defined(PLATFORM_DESKTOP)
    flags |= FLAG_WINDOW_RESIZABLE;
#endif
    SetConfigFlags(flags);
    SetTraceLogLevel(LOG_WARNING);
#if defined(PLATFORM_ANDROID) || defined(PLATFORM_DRM)
    InitWindow(0, 0, "Skydreams Gara");
#else
    const char *ws = getenv("SD_SIZE"); int w0 = 1280, h0 = 720; if (ws) sscanf(ws, "%dx%d", &w0, &h0);
    InitWindow(w0, h0, "Skydreams Gara");
#endif
    // le impostazioni si leggono DOPO InitWindow: su Android i file passano dall'AssetManager,
    // che raylib prepara solo dentro InitWindow (prima era un puntatore nullo e l'app si chiudeva subito)
    loadCfg();
    SetExitKey(0);
    SetTargetFPS(60);
    devScale = .75f;
#if defined(PLATFORM_ANDROID)
    ANativeActivity_setWindowFlags(GetAndroidApp()->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    { char model[96] = ""; __system_property_get("ro.product.model", model);
      // Fire TV Stick 1ª gen (AFTM) e 2ª gen / Basic Edition (AFTT): grafica bassa
      if (!strncmp(model, "AFTM", 4) || !strncmp(model, "AFTT", 4) || !strncmp(model, "AFTB", 4) || !strncmp(model, "AFTS", 4)) devScale = .5f;
      else if (GetScreenHeight() > 1200) devScale = .5f; else devScale = .75f;
      TraceLog(LOG_WARNING, "modello %s scala %.2f", model, devScale); }
#elif defined(PLATFORM_DRM)
    devScale = .5f;
#else
    devScale = 1.0f;
#endif
    autoScale = devScale;
    DrawInit();
    UIInit();
    if (getenv("SD_EXPORT")) { void UIExportVehicle(const char *, int, float); for (int v = 0; v < V_COUNT; v++) { char f[256]; snprintf(f, sizeof f, "%s_%d.png", getenv("SD_EXPORT"), v); UIExportVehicle(f, v, PI * .78f); } CloseWindow(); return 0; }
    AudioStart(); SetMusic(G.music); SetSfx(G.sfx);
    { int len = 0; const unsigned char *pad = AssetData("pad.html", &len);
      netOK = NetStart((const char *)pad, len, onPhoneKey, onPhoneSteer, onPhoneSlot);
      if (netOK) snprintf(gNetURL, sizeof gNetURL, "%s", NetURL()); NetSetMode('m'); }
    const char *aenv = getenv("SD_AUTO");
    if (aenv) {
        autoFrames = atoi(aenv) * 60; autoShot = getenv("SD_SHOT"); autoShotEvery = getenv("SD_SHOT_EVERY") ? atoi(getenv("SD_SHOT_EVERY")) : 0;
        if (getenv("SD_PLAYERS")) G.nHumans = atoi(getenv("SD_PLAYERS"));
        if (getenv("SD_VEH")) G.veh = atoi(getenv("SD_VEH"));
        if (getenv("SD_Q")) G.quality = atoi(getenv("SD_Q"));
        if (!getenv("SD_MENU")) { G.autoDrive = 1; RaceStart(); NetSetMode('r'); }
        if (getenv("SD_PAUSE")) { G.paused = 1; G.state = RS_RACING; }
    }
    double acc = 0, ftAvg = 1 / 60.0, lastIPt = 0; int frame = 0, autoQT = 0;
    while (!WindowShouldClose() && !gQuit) {
        double dt = GetFrameTime();
#if defined(PLATFORM_ANDROID)
        if (GetTouchPointCount() > 0) gTouchUI = 1;
#endif
        if (dt > .5 && G.inRace && !G.results && !G.paused && G.state != RS_COUNTDOWN) G.paused = 1;   // rientro dopo Home: pausa
        if (dt > .25) dt = .25;
        ftAvg = ftAvg * .97 + dt * .03;
        if (netOK) { NetPoll(GetTime()); if (GetTime() - lastIPt > 10) { lastIPt = GetTime(); if (!G.inRace) { NetRefreshIP(); snprintf(gNetURL, sizeof gNetURL, "%s", NetURL()); } } }
        if (G.inRace) {
            if (G.results || G.paused) UIOverlayUpdate();
            else if (IsKeyPressed(KEY_BACK)) { while (NavPoll() != NAV_NONE) {} Sfx(SFX_SELECT); GoMenu(); }   // Indietro della Fire TV: torna al menu
            else if (pausePressed() || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), UIPauseButton()))) { G.paused = 1; Sfx(SFX_SELECT); }
            if (G.inRace && !G.paused && !G.results) {
                pollRaceInput();
                acc += dt; int steps = 0;
                static int fast = -1; if (fast < 0) fast = getenv("SD_FAST") ? atoi(getenv("SD_FAST")) : 0;
                if (fast) { for (int k = 0; k < fast; k++) RaceStep(); acc = 0; }
                while (acc >= 1 / 60.0 && steps < 4) { RaceStep(); acc -= 1 / 60.0; steps++; }
                if (steps == 4) acc = 0;
            } else acc = 0;
            if (netOK) NetSetMode(G.paused || G.results ? 'm' : 'r');
            // qualità automatica: se i fotogrammi sono lenti abbassa la risoluzione interna
            if (G.quality < 0 && G.inRace && !G.paused) {
                if (++autoQT > 120) {
                    if (ftAvg > 1 / 45.0 && autoScale > .36f) { autoScale -= .1f; autoQT = 0; }
                    else if (ftAvg < 1 / 58.0 && autoScale < devScale - .01f && autoQT > 600) { autoScale += .05f; autoQT = 0; }
                }
            }
        } else { UIMenuUpdate(); if (G.inRace && netOK) NetSetMode('r'); }

        int SW = GetScreenWidth(), SH = GetScreenHeight();
        Rectangle vr[4];
        if (G.inRace) {
            viewRects(vr, G.nHumans, SW, SH);
            float sc = viewScale();
            for (int v = 0; v < G.nHumans; v++) {
                int w = (int)(vr[v].width * sc), h = (int)(vr[v].height * sc);
                ensureRT(v, w, h);
                BeginTextureMode(RT[v]);
                ClearBackground(BLACK);
                DrawView(G.humanIdx[v], rtW[v], rtH[v]);
                EndTextureMode();
            }
        }
        else UIMenuPrepare();
        BeginDrawing();
        ClearBackground((Color){ 7, 5, 15, 255 });
        if (G.inRace) {
            for (int v = 0; v < G.nHumans; v++)
                DrawTexturePro(RT[v].texture, (Rectangle){ 0, 0, (float)rtW[v], -(float)rtH[v] }, vr[v], (Vector2){ 0, 0 }, 0, WHITE);
            for (int v = 0; v < G.nHumans; v++) UIHud(v, vr[v]);
            if (G.nHumans == 3) UIHud(-1, (Rectangle){ SW / 2, SH / 2, SW - SW / 2, SH - SH / 2 });
            if (G.nHumans > 1) { for (int v = 0; v < G.nHumans; v++) DrawRectangleLinesEx(vr[v], 2, (Color){ 0, 0, 0, 220 }); }
            UIOverlay();
        } else UIMenuDraw();
        if (getenv("SD_FPS")) DrawFPS(10, SH - 30);
        EndDrawing();
        frame++;
        if (autoFrames) {
            if (autoShot && autoShotEvery && frame % autoShotEvery == 0) { char f[256]; snprintf(f, sizeof f, "%s_%05d.png", autoShot, frame); TakeScreenshot(f); }
            if (frame >= autoFrames) {
                if (autoShot) { char f[256]; snprintf(f, sizeof f, "%s_end.png", autoShot); TakeScreenshot(f); }
                printf("AUTO fine: frame=%d tick=%d stato=%d ft=%.2fms scala=%.2f\n", frame, G.tick, G.state, ftAvg * 1000, viewScale());
                for (int i = 0; i < G.nRacers; i++) printf("  %-22s pz=%7.1f done=%d t=%6.1f cadute=%d posto=%d trk=%d\n", G.r[i].name, G.r[i].pz, G.r[i].done, G.r[i].time, G.r[i].falls, RacePlace(&G.r[i]), G.r[i].trk);
                break;
            }
        }
    }
    SaveStats();
    if (netOK) NetStop();
    AudioStop();
    CloseWindow();
    return 0;
}
