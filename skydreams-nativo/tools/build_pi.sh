#!/usr/bin/env bash
# Raspberry Pi 3 B+ con RetroPie 4.8: compila il gioco SUL Pi e lo aggiunge a "Ports".
# uso (dal Pi, con la cartella del gioco copiata in ~/skydreams-src):  bash tools/build_pi.sh
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
echo "== pacchetti =="
sudo apt-get update
sudo apt-get install -y git build-essential python3 libdrm-dev libgbm-dev libegl1-mesa-dev libgles2-mesa-dev libasound2-dev
if [ ! -e /dev/dri/card0 ] && [ ! -e /dev/dri/card1 ]; then
  echo
  echo "ATTENZIONE: manca /dev/dri (driver grafico KMS non attivo)."
  CFG=/boot/config.txt; [ -f /boot/firmware/config.txt ] && CFG=/boot/firmware/config.txt
  read -r -p "Aggiungo 'dtoverlay=vc4-fkms-v3d' a $CFG? (s/n) " a
  if [ "$a" = "s" ]; then echo "dtoverlay=vc4-fkms-v3d" | sudo tee -a "$CFG" >/dev/null; echo "Fatto: riavvia il Pi (sudo reboot) e poi rilancia questo script."; exit 0; fi
fi
echo "== raylib 5.5 (DRM, senza desktop) =="
[ -d build/raylib ] || git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib build/raylib
make -C build/raylib/src -j"$(nproc)" PLATFORM=PLATFORM_DRM RAYLIB_BUILD_MODE=RELEASE
echo "== gioco =="
make RAYLIB="$ROOT/build/raylib/src" PLATFORM=PLATFORM_DRM
mkdir -p "$HOME/skydreams"
cp skydreams "$HOME/skydreams/"
PORTS="$HOME/RetroPie/roms/ports"; mkdir -p "$PORTS"
cat > "$PORTS/Skydreams Gara.sh" <<EOS
#!/bin/bash
cd "\$HOME/skydreams" && ./skydreams
EOS
chmod +x "$PORTS/Skydreams Gara.sh"
echo
echo "Fatto! Riavvia EmulationStation: il gioco è in Ports > Skydreams Gara."
echo "Per uscire dal gioco: menu del gioco > Esci (oppure Esc sulla tastiera)."
