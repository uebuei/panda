// Skydreams Gara (nativo, raylib) - dichiarazioni comuni
#ifndef SD_GAME_H
#define SD_GAME_H
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define F_FOCAL .7f
#define CAM_FRONT 3.0f
#define CAR_DIST 6.0f
#define CAR_FOV 45.0f
#define RACE_LENGTH 2200
#define ROWS_MAX (RACE_LENGTH + 260)
#define LANES 7
#define MAX_TRACKS 8          // 4 piste + 4 diramazioni
#define MAX_RACERS 8
#define MAX_HUMANS 4
#define VIEW_ROWS 40

enum { IT_NONE = -1, IT_TURBO, IT_STAR, IT_SHELL, IT_BANANA, IT_BRIDGE, IT_JUMP, IT_WINGS, IT_COUNT };
enum { V_PANDA, V_SEBETO, V_APE, V_MATIZ, V_TUK, V_COUNT };
enum { RS_COUNTDOWN, RS_RACING, RS_FINISHED };
enum { E_MUSHROOM, E_STAR, E_TURTLE, E_BANANA, E_BRIDGE, E_KANGAROO, E_WING, E_TROPHY, E_BOOM, E_FLAG, E_TARGET, E_PHONE, E_GAMEPAD, E_DASH, E_SHIELD, E_GIFT, E_COUNT, E_NONE = -1 };

typedef struct {
    int human, pid;              // pid = indice giocatore (0..3) se umano
    int veh; Color paint; int painted; Color dot; char name[28];
    int trk, homeTrk;
    float x, tx, pz, y, vy, wx;  // x relativa alla propria pista, pz = riga dell'auto, wx = posizione laterale nel mondo
    float jumpHeld;
    float prevX, bank, lastLX, pitch;
    float safeZ, safeX, lastFallZ; int safeTrk, fallCount;
    int boost, stun, spin, star, jumpT, wingsT, wingHold, roulette, item;
    int air, fall, cool, bump, hold, lastBox; float skill; int falls;
    int done; float time;
    int place;
    // solo umani
    int toastT, toastIcon; char toast[64];
    int fxT;
} Racer;

typedef struct { int active; int row; float W; } Banana;
typedef struct { int active, target, owner, life, trk; float pz, wx, h, x; Color col; } Shell;
typedef struct { int active, kind, life, max; float pz, wx, h, vz, vx, vh, size, grow, rot; Color col; } Particle;
enum { PK_OCTA, PK_TETRA, PK_RING, PK_FEATHER };

typedef struct {
    float steer;        // -1..1
    int jump;           // tenuto premuto
    int itemPress;      // fronte di salita
    int tiltOn; float tilt;
} HumanInput;

typedef struct {
    // impostazioni
    int nHumans, diff, veh, pandaCol, quality, music, sfx, autoQ;
    // gara
    int inRace, paused, results, tick, state, cd, resultsAt;
    int nRacers; Racer r[MAX_RACERS];
    int humanIdx[MAX_HUMANS];
    Banana bananas[20];
    Shell shells[24];
    Particle parts[160];
    int boxClock;
    int boxTaken[(RACE_LENGTH / 150) + 4][16];
    HumanInput in[MAX_HUMANS];
    int autoDrive;      // prove: il computer guida anche gli umani
    float bestTime; int plays, wins;
} Game;
extern Game G;

typedef struct { const char *label, *tag, *name, *shortName; float scale; Color dot; } VehDef;
extern const VehDef VEH[V_COUNT];
extern const Color PANDA_COLORS[4];
extern const char *PANDA_COLOR_NAMES[4];
extern const Color HUMAN_COLORS[4];

// pista (track.c)
float worldOff(int k, float row);
int rowSolidT(int k, int row, int lane);
int tileAt(int k, int row, int lane);
int solidAt(int row, float wx);

// race.c
void RaceStart(void);
void RaceStep(void);
void RaceUseItem(int hi);
int RacePlace(const Racer *R);
int TrackAtF(float pz, float wx, int pref);
int SolidAtF(float pz, float wx);
int BoxCount(int row, float *out);
int BoxTakenUntil(int row, int i);
void Toast(Racer *R, int icon, const char *txt);
int RollItemFor(int place);
float RaceBaseSpeed(float pz);
const char *FmtTime(float t);
void SpawnParticle(int kind, float pz, float wx, float h, float vz, float vx, float vh, int life, float size, float grow, Color col);
int ItemIcon(int it);
void SaveStats(void);

// draw.c
void DrawInit(void);
void DrawView(int viewer, int W, int H);
void DrawVehicleModel(int veh, Color paint, int painted, Matrix m);
Matrix CarMatrix(float px, float py, float pz, float scale, float pitch, float bank, float yaw);
Vector3 Project3D(float sx, float sy, float s, int W, int H);

// audio.c
void AudioStart(void);
void AudioUpdate(void);
void AudioStop(void);
void SetMusic(int on);
void SetSfx(int on);
Rectangle UIPauseButton(void);
Rectangle UITouchButton(int i);   // comandi a schermo sul telefono: 0 sinistra, 1 destra, 2 oggetto, 3 salto
extern int gTouchUI;   // pulsante "Pausa" in gara (anche col mouse)
enum { SFX_SELECT, SFX_BOX, SFX_ITEM, SFX_HIT, SFX_FALL, SFX_BEEP, SFX_GO, SFX_FINISH, SFX_BONUS, SFX_COUNT };
void Sfx(int id);

// ui.c
void UIInit(void);
void UIMenuUpdate(void);
void UIMenuDraw(void);
void UIMenuPrepare(void);
void UIHud(int viewer, Rectangle vr);
void UIOverlay(void);
void UIOverlayUpdate(void);
Texture2D EmojiTex(int e);
extern Font FTitle, FBody;
void TextOut(Font f, const char *t, float x, float y, float size, Color c, Color outline, float ow, int align);
float TextW(Font f, const char *t, float size);

// main.c: input dell'interfaccia (somma di tutti i dispositivi)
enum { NAV_NONE, NAV_L, NAV_R, NAV_U, NAV_D, NAV_OK, NAV_BACK };
int NavPoll(void);
void GoMenu(void);
void ApplyQuality(void);
extern float QSCALE[3];
extern int gQuit;
extern char gNetURL[96];
int PhoneConnected(int slot);

#endif
