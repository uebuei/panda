#ifndef SD_TRACK_H
#define SD_TRACK_H
#include "game.h"
#define BOX_FIRST 130
#define BOX_EVERY 150
#define BOX_RESPAWN 110
typedef struct {
    int idx, branch, zone, group, side, from, to;
    float base, amp, freq, phase, amp2, freq2, hue;
    int n, gap, sx, sw;
    unsigned char rows[ROWS_MAX][LANES];
    unsigned char cross[ROWS_MAX];
} Track;
typedef struct { int kind, a, b, c, d; } MergeZone;
typedef struct { Track t[MAX_TRACKS]; int n, nRace, multi; } TrackSet;
extern TrackSet TS;
void TracksInit(int nTracks, unsigned int seed);
float frand(void);
void fseed(unsigned int s);
int isBoxRow(int r);
int trackAt(int row, float wx, int pref);
void bridgeFill(int k, int from, int to);
#endif
