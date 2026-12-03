// Musica sintetizzata (stesso giro del gioco web: 128 bpm, basso triangolare + melodia quadra) ed effetti
#include "game.h"

const unsigned char *AssetData(const char *name, int *len);

#define SR 22050
static AudioStream music;
static int musicOn = 1, ok = 0;
static Sound sfx[SFX_COUNT];
static volatile float musicVol = 1;

static const float BASS[16] = { 130.81f, 0, 130.81f, 0, 220, 0, 130.81f, 0, 174.61f, 0, 174.61f, 0, 196, 0, 196, 0 };
static const float MELO[16] = { 523.25f, 0, 659.25f, 0, 783.99f, 659.25f, 0, 0, 440, 0, 523.25f, 0, 587.33f, 493.88f, 0, 0 };
typedef struct { int on, tri; float f, ph, vol; long t, len; } Voice;
static Voice vo[8];
static long sampleT = 0, nextStep = 0; static int step = 0;
static const long STEP = (long)(SR * 60.0 / 128 / 2);

static void addVoice(float f, int tri, float durSteps, float vol) {
    for (int i = 0; i < 8; i++) if (!vo[i].on) { vo[i] = (Voice){ 1, tri, f, 0, vol, 0, (long)(STEP * durSteps) }; return; }
}
static void musicCallback(void *buf, unsigned int frames) {
    short *out = buf;
    for (unsigned int n = 0; n < frames; n++) {
        if (sampleT >= nextStep) {
            if (BASS[step & 15]) addVoice(BASS[step & 15], 1, 1.8f, .09f);
            if (MELO[step & 15]) addVoice(MELO[step & 15], 0, .85f, .045f);
            step++; nextStep += STEP;
        }
        float s = 0;
        for (int i = 0; i < 8; i++) {
            Voice *v = &vo[i]; if (!v->on) continue;
            float t = v->t / (float)SR, d = v->len / (float)SR, g;
            if (t < .01f) g = v->vol * t / .01f;
            else g = v->vol * powf(.001f / v->vol, (t - .01f) / fmaxf(.02f, d - .01f));
            v->ph += v->f / SR; if (v->ph >= 1) v->ph -= 1;
            float w = v->tri ? (v->ph < .5f ? v->ph * 4 - 1 : 3 - v->ph * 4) : (v->ph < .5f ? 1 : -1);
            s += w * g;
            if (++v->t >= v->len) v->on = 0;
        }
        s *= musicVol * 1.6f;
        if (s > 1) s = 1; if (s < -1) s = -1;
        out[n] = (short)(s * 30000);
        sampleT++;
    }
}

// effetti sintetizzati
typedef struct { float f0, f1, dur, vol; int sq; } Tone;
static Sound synth(const Tone *t, int n) {
    float total = 0; for (int i = 0; i < n; i++) total += t[i].dur;
    int len = (int)(total * SR) + 64;
    short *d = MemAlloc(len * 2); int o = 0;
    for (int i = 0; i < n; i++) {
        int L = (int)(t[i].dur * SR); float ph = 0;
        for (int k = 0; k < L && o < len; k++) {
            float u = k / (float)L, f = t[i].f0 + (t[i].f1 - t[i].f0) * u;
            ph += f / SR; ph -= floorf(ph);
            float w = t[i].sq ? (ph < .5f ? 1 : -1) : sinf(ph * 2 * PI);
            float env = fminf(1, k / (SR * .005f)) * powf(1 - u, 1.6f);
            d[o++] = (short)(w * env * t[i].vol * 30000);
        }
    }
    Wave w = { (unsigned)o, SR, 16, 1, d };
    Sound s = LoadSoundFromWave(w); MemFree(d);
    return s;
}

void AudioStart(void) {
    InitAudioDevice();
    ok = IsAudioDeviceReady();
    if (!ok) { TraceLog(LOG_WARNING, "audio non disponibile"); return; }
    SetAudioStreamBufferSizeDefault(2048);
    music = LoadAudioStream(SR, 16, 1);
    SetAudioStreamCallback(music, musicCallback);
    PlayAudioStream(music);
    { Tone t[10]; float n[5] = { 660, 784, 880, 1046, 1318 }; for (int i = 0; i < 10; i++) t[i] = (Tone){ n[i % 5], n[i % 5], .09f, .16f, 1 }; sfx[SFX_BOX] = synth(t, 10); }
    { Tone t[1] = { { 880, 880, .07f, .14f, 1 } }; sfx[SFX_SELECT] = synth(t, 1); }
    { Tone t[2] = { { 300, 900, .12f, .2f, 0 }, { 900, 1200, .08f, .15f, 0 } }; sfx[SFX_ITEM] = synth(t, 2); }
    { Tone t[2] = { { 220, 90, .18f, .3f, 1 }, { 90, 60, .1f, .2f, 1 } }; sfx[SFX_HIT] = synth(t, 2); }
    { Tone t[1] = { { 700, 120, .45f, .22f, 0 } }; sfx[SFX_FALL] = synth(t, 1); }
    { Tone t[1] = { { 440, 440, .18f, .2f, 1 } }; sfx[SFX_BEEP] = synth(t, 1); }
    { Tone t[1] = { { 880, 880, .45f, .22f, 1 } }; sfx[SFX_GO] = synth(t, 1); }
    { Tone t[4] = { { 523, 523, .12f, .18f, 1 }, { 659, 659, .12f, .18f, 1 }, { 784, 784, .12f, .18f, 1 }, { 1046, 1046, .4f, .2f, 1 } }; sfx[SFX_FINISH] = synth(t, 4); }
    { Tone t[3] = { { 784, 784, .08f, .16f, 1 }, { 1046, 1046, .08f, .16f, 1 }, { 1568, 1568, .22f, .18f, 1 } }; sfx[SFX_BONUS] = synth(t, 3); }
    musicVol = musicOn ? 1 : 0;
}
void AudioUpdate(void) { }
void AudioStop(void) {
    if (!ok) return;
    UnloadAudioStream(music);
    for (int i = 0; i < SFX_COUNT; i++) if (sfx[i].frameCount) UnloadSound(sfx[i]);
    CloseAudioDevice();
}
static int sfxOn = 1;
void SetSfx(int on) { sfxOn = on; }
void SetMusic(int on) { musicOn = on; musicVol = on ? 1 : 0; }
void Sfx(int id) { if (ok && sfxOn && id >= 0 && id < SFX_COUNT && sfx[id].frameCount) PlaySound(sfx[id]); }
