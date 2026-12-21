#!/bin/sh
# mister/deps-arm.sh DEPS: the libraries the MiSTer build links, built for the DE10-Nano's ARM (Cortex-A9, armhf,
# glibc 2.31) in the pinedra-arm image (pinedra-driver's driver/docker/Dockerfile: Debian bullseye, gcc 10),
# with podman. DEPS holds the sources (fetched once by this script):
#   src/sdl2-src         SDL2 2.30.9 with Pinedra's patch (pinedra-driver ports/runtime/sdl2-2.30.9-pinedra.patch):
#                        the "pinedra" video driver (SDL_GL_* on Pinedra's libGL.so.1), the MiSTer gamepad, "mraudio".
#                        Configured as Pinedra's runtime build (ports/runtime/build.sh) configures it, so the program
#                        runs on the runtime's own libSDL2-2.0.so.0 on the board (/media/fat/pinedra/lib).
#   src/sdl2-image-src   SDL2_image 2.8.2, stb_image only (the runtime ships the same build).
#   src/sdl2-ttf-src     SDL2_ttf 2.22.0 with its vendored FreeType, static: the runtime has no SDL2_ttf.
# Out: DEPS/arm (include/, lib/: libSDL2-2.0.so.0, libSDL2_image-2.0.so.0, libSDL2_ttf.a, libfreetype.a).
set -e
D=$(mkdir -p "$1" && cd "$1" && pwd)
PINEDRA=${PINEDRA:?set PINEDRA to a pinedra-driver checkout}
S=$D/src; mkdir -p $S
[ -d $S/sdl2-src ] || { git clone -q --depth 1 --branch release-2.30.9 https://github.com/libsdl-org/SDL.git $S/sdl2-src &&
    git -C $S/sdl2-src apply $PINEDRA/ports/runtime/sdl2-2.30.9-pinedra.patch; }
[ -d $S/sdl2-image-src ] || git clone -q --depth 1 --branch release-2.8.2 https://github.com/libsdl-org/SDL_image.git $S/sdl2-image-src
[ -d $S/sdl2-ttf-src ] || { git clone -q --depth 1 --branch release-2.22.0 https://github.com/libsdl-org/SDL_ttf.git $S/sdl2-ttf-src &&
    git -C $S/sdl2-ttf-src submodule update --init --depth 1 external/freetype; }
podman run --rm --userns=keep-id -v "$D:/w" -w /w localhost/pinedra-arm bash -e -c '
CC=arm-linux-gnueabihf-gcc
ARCH="-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard"
P=/w/arm
echo "=== SDL2 2.30.9 + Pinedra patch"
rm -rf /w/b-arm-sdl2 && mkdir -p /w/b-arm-sdl2 && cd /w/b-arm-sdl2
/w/src/sdl2-src/configure -q --host=arm-linux-gnueabihf --prefix=$P CFLAGS="-O2 $ARCH" \
    --disable-static --enable-video-dummy --disable-video-x11 --disable-video-wayland \
    --disable-video-kmsdrm --disable-video-vulkan --enable-video-opengl --disable-video-opengles \
    --disable-video-opengles2 --disable-video-rpi --disable-video-vivante --disable-video-offscreen \
    --disable-video-directfb --enable-libudev --disable-dbus --disable-ime \
    --disable-ibus --disable-fcitx --enable-alsa --enable-alsa-shared --disable-pulseaudio \
    --disable-pipewire --disable-jack --disable-sndio --disable-esd --disable-arts --disable-nas \
    --disable-oss --disable-hidapi
make -s -j16 > /dev/null
make -s install > /dev/null
echo "=== SDL2_image 2.8.2 (stb_image)"
find /w/src/sdl2-image-src \( -name configure.ac -o -name "*.m4" -o -name Makefile.am \) -exec touch -d 2000-01-01 {} +
touch /w/src/sdl2-image-src/aclocal.m4 /w/src/sdl2-image-src/Makefile.in /w/src/sdl2-image-src/configure
rm -rf /w/b-arm-image && mkdir -p /w/b-arm-image && cd /w/b-arm-image
/w/src/sdl2-image-src/configure -q --host=arm-linux-gnueabihf --prefix=$P CFLAGS="-O2 $ARCH" \
    --with-sdl-prefix=$P --disable-static --enable-stb-image --disable-avif --disable-jxl \
    --disable-tif --disable-webp --disable-svg --disable-png-shared --disable-jpg-shared
make -s -j16 > /dev/null
make -s install > /dev/null
echo "=== SDL2_ttf 2.22.0 (vendored FreeType, static)"
rm -rf /w/b-arm-ttf
cmake -S /w/src/sdl2-ttf-src -B /w/b-arm-ttf -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=Linux \
    -DCMAKE_SYSTEM_PROCESSOR=arm -DCMAKE_C_COMPILER=$CC -DCMAKE_CXX_COMPILER=arm-linux-gnueabihf-g++ \
    -DCMAKE_C_FLAGS="-O2 $ARCH" -DCMAKE_INSTALL_PREFIX=$P -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=OFF \
    -DSDL2TTF_VENDORED=ON -DSDL2TTF_HARFBUZZ=OFF -DSDL2TTF_SAMPLES=OFF -DSDL2_DIR=$P/lib/cmake/SDL2 > /dev/null
cmake --build /w/b-arm-ttf -j16 > /dev/null
cmake --install /w/b-arm-ttf > /dev/null
ls $P/lib
'
