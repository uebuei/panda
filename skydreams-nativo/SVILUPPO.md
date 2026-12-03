# Skydreams Gara nativo — note di sviluppo

## Struttura
- `src/main.c` — avvio, risorse incorporate, comandi (telecomando, tastiera, joypad, telefoni), qualità grafica automatica, salvataggi (`skydreams.cfg`), prove automatiche.
- `src/race.c` — logica di gara portata dal web: fisica, piloti del computer, pacchi, oggetti, gusci, banane, urti, cadute e ponte di soccorso. Passo fisso a 60 Hz.
- `src/draw.c` — una visuale: cielo e piste in 2D con la stessa `P()` del web, poi veicoli/oggetti in 3D (luce già cotta nei colori, nessuno shader). Mesh procedurali per pacchi, banane, gusci, ali, molle, particelle.
- `src/ui.c` — menu per TV (schermata unica: carosello Pilota, Colore, Giocatori, barra VIA!/Opzioni; colonna destra con QR e comandi di ogni giocatore; margini di sicurezza 5%; testi ≥ 19 px su base 720p), pannello Opzioni, crediti, HUD, pausa, classifica. Prove: `SD_ZONE=0..3`, `SD_PANEL=1` (Opzioni) o `2` (Crediti).
- `src/audio.c` — musica sintetizzata (128 bpm come il web) ed effetti.
- `src/track.c` — generatore delle piste (4 piste incrociate, fusioni, diramazioni, incroci).
- `src/net.c` — server HTTP + WebSocket per il pad (porte 8080–8099; su Windows SO_EXCLUSIVEADDRUSE), senza librerie. `consenti_telefono.bat` apre il firewall di Windows.
- `src/pad.html` — pagina del pad servita al telefono.
- `tools/convert_models.py` — GLB → `.vm` con la stessa luce di three.js r128 (emisfero 1.1, principale 1.0, controluce 0.6, metalli scuri, texture sRGB→lineare, uscita lineare). La carrozzeria della Panda (`Mat_0`) è salvata come luce/2 e tinta a runtime.
- `tools/embed.py` — genera `src/assets_gen.h` (tutto dentro l'eseguibile).
- `tools/patch_raylib.py` — raylib Android: tasto centrale → KEY_ENTER, Play/Pausa → KEY_F5, avanti/indietro → F6/F7; audio muto quando l'app va in secondo piano.
- `tools/build_android.sh` — APK (armeabi-v7a + arm64-v8a, minSdk 22, targetSdk 34, NativeActivity senza Java), firmato con `android/skydreams.keystore` (password `skydreams`).
- `tools/build_pi.sh` — compilazione sul Raspberry (PLATFORM_DRM) e lanciatore in Ports.
- `.github/workflows/build.yml` — GitHub Actions: APK + Windows + Linux.

## Scelte
- Ogni pilota ha `trk` (pista su cui si trova) e `x` relativa a quella pista; `wx` = posizione nel mondo. La visuale si centra sulla pista del pilota: le altre ondeggiano rispetto a lei. Atterrando su un'altra pista agli incroci si cambia `trk` (senza scatti).
- Schermo diviso: 2 giocatori uno sopra l'altro (come il web), 3–4 in griglia 2×2; una RenderTexture per visuale alla risoluzione interna scelta, poi ingrandita; l'HUD è disegnato a piena risoluzione.
- Qualità Auto: su Android legge `ro.product.model` (AFTM/AFTT/AFTB/AFTS → 0.5), poi abbassa la scala se i fotogrammi superano ~22 ms.

## Prove (Linux)
```
make RAYLIB=../raylib/src
SD_AUTO=40 SD_FAST=8 SD_SHOT=/tmp/s SD_SHOT_EVERY=600 ./skydreams   # gara guidata dal computer, screenshot
SD_AUTO=3 SD_MENU=1 SD_SHOT=/tmp/m ./skydreams                     # menu
SD_PLAYERS=4 ...                                                   # schermo diviso
```

## Da fare / idee
- Modalità "corsa libera" del web (Panda serie 2/3, torretta) non portata.
- Su raylib Android c'è un solo joypad (indice 0): per più giocatori sulla Fire TV usare i telefoni.
- L'inclinazione del telefono in LAN http di solito non è disponibile (i browser la danno solo in https).

## Modifiche 3 dicembre
- Panda: `yaw=0` in `convert_models.py` (prima si vedeva il muso, ora il retro come nel web).
- Rimosso `bonus.bin` (audio preso da YouTube): il suono dell'oggetto ora è sintetizzato.
- Mouse su PC: sterzo con la posizione del puntatore (steer fino a ±2,5 come `x += mouseX/w/2 - .25` del web), sinistro = salto, destro = oggetto.
- Pausa: pulsante visibile in gara (in basso a sinistra, cliccabile), menu con Musica / Effetti sonori (salvati in `skydreams.cfg`, chiavi `music` e `sfx`), Ricomincia, Torna al menu; navigabile anche col mouse.
- Piste: dove due o più piste si sovrappongono (incroci, fusioni, diramazioni) tutte prendono la tinta della pista di priorità maggiore (`computeRowHues` in `draw.c`), e il cambio di tinta ogni 128 righe è sfumato su 16 righe.
- Fire TV: Indietro in gara (e in pausa/classifica) torna al menu; Indietro sul menu principale apre la finestra "Uscire dal gioco?" (No predefinito). La pausa resta su ☰ / Esc / Start.
- Android: loadCfg() spostato dopo InitWindow (l'AssetManager di raylib non era ancora pronto: crash all'avvio). build.yml usa NDK 26.
- Menu cliccabile (mouse / tocco): registro `hits[]` riempito in `UIMenuDraw`/`drawOptions`/finestre, letto in `UIMenuUpdate`.
- Telefono: `gTouchUI` (primo tocco) + `UITouchButton(0..3)` = sinistra, destra, oggetto, salto per il G1.
- net.c: pagina del pad chiusa con `shutdown()` + attesa (niente reset → niente pagina bianca); `NetStop()` all'uscita.
- build_android.sh: tolto `-D__ANDROID_API__` (già nel nome del compilatore, dava solo avvisi).
- Ricontrollo: IP anche senza internet (SIOCGIFCONF, va su Android 5); input azzerati a inizio gara e durante il via; ☰ / P chiudono la pausa.
