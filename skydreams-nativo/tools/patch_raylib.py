# Corregge raylib 5.5 per il telecomando Fire TV: il tasto centrale e Play/Pausa altrimenti non arrivano al gioco.
# uso: python3 tools/patch_raylib.py /percorso/raylib
import sys, re, os
p = os.path.join(sys.argv[1] if len(sys.argv) > 1 else 'raylib', 'src', 'platforms', 'rcore_android.c')
s = open(p, encoding='utf-8').read()
rep = {'AKEYCODE_DPAD_CENTER': 'KEY_ENTER', 'AKEYCODE_MEDIA_PLAY_PAUSE': 'KEY_F5', 'AKEYCODE_MEDIA_FAST_FORWARD': 'KEY_F6', 'AKEYCODE_MEDIA_REWIND': 'KEY_F7'}
n = 0
for code, key in rep.items():
    s, k = re.subn(r'(\n\s*)0,(\s*)// ' + code + r'\b', r'\g<1>' + key + r',\g<2>// ' + code, s)
    n += k
# musica muta quando l'app va in secondo piano (tasto Home del telecomando) e di nuovo attiva al rientro
s = s.replace('//ResumeMusicStream();', 'SetMasterVolume(1.0f);').replace('//PauseMusicStream();', 'SetMasterVolume(0.0f);')
open(p, 'w', encoding='utf-8').write(s)
print('raylib: tasti del telecomando mappati:', n, 'di', len(rep))
if n < len(rep) and 'KEY_ENTER,          // AKEYCODE_DPAD_CENTER' not in s: sys.exit('correzione non applicata: versione di raylib diversa?')
# NDK recenti (r26+): "-target aarch64" senza versione sovrascrive quella giusta del compilatore
# (aarch64-linux-android22-clang) e fa fallire la compilazione a 64 bit. Basta toglierlo.
mk = os.path.join(sys.argv[1] if len(sys.argv) > 1 else 'raylib', 'src', 'Makefile')
m = open(mk, encoding='utf-8').read()
m2 = m.replace('CFLAGS += -target aarch64 -mfix-cortex-a53-835769', 'CFLAGS += -mfix-cortex-a53-835769')
if m2 != m: open(mk, 'w', encoding='utf-8').write(m2); print('raylib: Makefile arm64 corretto')
