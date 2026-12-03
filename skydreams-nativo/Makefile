# Skydreams Gara - compilazione per PC Linux / Raspberry Pi (DRM) / Windows (MinGW)
#   make RAYLIB=/percorso/raylib/src                      -> Linux desktop
#   make RAYLIB=... PLATFORM=PLATFORM_DRM                 -> Raspberry Pi senza desktop (RetroPie)
#   make RAYLIB=... PLATFORM=PLATFORM_DESKTOP OS=Windows  -> Windows (con MinGW)
RAYLIB ?= ../raylib/src
PLATFORM ?= PLATFORM_DESKTOP
GLES ?= 0
OS ?= Linux
CC ?= cc
SRC = src/main.c src/race.c src/draw.c src/ui.c src/audio.c src/track.c src/net.c src/qrcodegen.c
CFLAGS += -O2 -std=gnu99 -Wall -Wno-missing-braces -Wno-unused-result -Wno-misleading-indentation -I$(RAYLIB) -Isrc -D$(PLATFORM)
OUT = skydreams

ifeq ($(PLATFORM),PLATFORM_DRM)
  LIBS = $(RAYLIB)/libraylib.a -lGLESv2 -lEGL -ldrm -lgbm -lpthread -lrt -lm -ldl
  CFLAGS += -I/usr/include/libdrm
else ifeq ($(OS),Windows)
  OUT = skydreams.exe
  LIBS = $(RAYLIB)/libraylib.a -lopengl32 -lgdi32 -lwinmm -lws2_32 -mwindows -static
  CFLAGS += -D_WIN32_WINNT=0x0601
else
  ifeq ($(GLES),1)
    LIBS = $(RAYLIB)/libraylib.a -lGLESv2 -lEGL -lpthread -lm -ldl -lrt -lX11
  else
    LIBS = $(RAYLIB)/libraylib.a -lGL -lpthread -lm -ldl -lrt -lX11
  endif
endif

all: $(OUT)

src/assets_gen.h: tools/embed.py src/pad.html $(wildcard assets/*.vm assets/*.ttf assets/emoji/*.png)
	python3 tools/embed.py

$(OUT): src/assets_gen.h $(SRC) src/*.h
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LIBS)

clean:
	rm -f skydreams skydreams.exe
