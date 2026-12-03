#!/usr/bin/env bash
# Costruisce l'APK per Fire TV / Android (armeabi-v7a per le Stick a 32 bit, arm64-v8a per i modelli recenti).
# Serve l'SDK Android con NDK, build-tools e una piattaforma (android.jar). Su GitHub Actions è già tutto installato.
# uso: ANDROID_HOME=/percorso/sdk ANDROID_NDK_HOME=/percorso/ndk tools/build_android.sh [versione]
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
VERSION=${1:-1.0}
VCODE=${VCODE:-$(date +%y%m%d%H)}
MIN_API=22                # Fire OS 5 (Android 5.1)
TARGET_API=${TARGET_API:-34}
SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}
NDK=${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-${ANDROID_NDK_ROOT:-}}}
[ -z "$NDK" ] && [ -n "$SDK" ] && NDK=$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)
[ -d "$SDK" ] || { echo "ANDROID_HOME non trovato"; exit 1; }
[ -d "$NDK" ] || { echo "NDK non trovato (imposta ANDROID_NDK_HOME)"; exit 1; }
BT=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)
JAR=$(ls "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)
HOST=$(ls -d "$NDK"/toolchains/llvm/prebuilt/* | head -1)
echo "NDK: $NDK"; echo "build-tools: $BT"; echo "piattaforma: $JAR"
RAYLIB=${RAYLIB_DIR:-$ROOT/build/raylib}
if [ ! -d "$RAYLIB" ]; then git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib "$RAYLIB"; fi
python3 tools/patch_raylib.py "$RAYLIB"
python3 tools/embed.py
OUT=$ROOT/build/apk; rm -rf "$OUT"; mkdir -p "$OUT/lib"
GLUE=$NDK/sources/android/native_app_glue
SRC="src/main.c src/race.c src/draw.c src/ui.c src/audio.c src/track.c src/net.c src/qrcodegen.c"

for ABI in armeabi-v7a arm64-v8a; do
  case $ABI in
    armeabi-v7a) ARCH=arm; CC=$HOST/bin/armv7a-linux-androideabi$MIN_API-clang; EXTRA="-march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16"; LDX="" ;;
    arm64-v8a)   ARCH=arm64; CC=$HOST/bin/aarch64-linux-android$MIN_API-clang; EXTRA=""; LDX="-Wl,-z,max-page-size=16384" ;;
  esac
  echo "== $ABI =="
  B=$ROOT/build/rl-$ABI; rm -rf "$B"; cp -r "$RAYLIB/src" "$B"
  make -C "$B" -j"$(nproc)" RAYLIB_RELEASE_PATH="$B" PLATFORM=PLATFORM_ANDROID ANDROID_NDK="$NDK" ANDROID_ARCH=$ARCH ANDROID_API_VERSION=$MIN_API RAYLIB_BUILD_MODE=RELEASE >/dev/null
  mkdir -p "$OUT/lib/$ABI"
  "$CC" -O2 -std=gnu99 -fPIC -shared $EXTRA -DPLATFORM_ANDROID -ffunction-sections -fdata-sections \
    -I"$B" -I"$GLUE" -Isrc $SRC -o "$OUT/lib/$ABI/libmain.so" \
    -L"$B" -lraylib -llog -landroid -lEGL -lGLESv2 -lOpenSLES -lm -ldl \
    -Wl,-u,ANativeActivity_onCreate -Wl,--gc-sections -Wl,--no-undefined -Wl,-soname,libmain.so $LDX
  "$HOST/bin/llvm-strip" --strip-unneeded "$OUT/lib/$ABI/libmain.so"
  ls -la "$OUT/lib/$ABI/libmain.so"
done

echo "== pacchetto =="
"$BT/aapt2" compile --dir android/res -o "$OUT/res.zip"
"$BT/aapt2" link -o "$OUT/base.apk" -I "$JAR" --manifest android/AndroidManifest.xml "$OUT/res.zip" \
  --min-sdk-version $MIN_API --target-sdk-version $TARGET_API --version-code "$VCODE" --version-name "$VERSION"
(cd "$OUT" && zip -q -r base.apk lib)
"$BT/zipalign" -p -f 4 "$OUT/base.apk" "$OUT/aligned.apk"
mkdir -p dist
"$BT/apksigner" sign --ks android/skydreams.keystore --ks-pass pass:skydreams --key-pass pass:skydreams --ks-key-alias skydreams \
  --min-sdk-version $MIN_API --out dist/SkydreamsGara.apk "$OUT/aligned.apk"
"$BT/apksigner" verify --min-sdk-version $MIN_API dist/SkydreamsGara.apk
ls -la dist/SkydreamsGara.apk
echo "APK pronto: dist/SkydreamsGara.apk"
