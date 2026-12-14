#!/bin/bash
# Host (x86-64, WSL) SDL2 + SDL2_ttf + SDL2_image for rendering launcher screenshots
# off-screen on the PC (see launcher/preview.sh). Uses the tarballs Buildroot already
# downloaded; installs into ~/xumm/hostsdl only (nothing system-wide).
set -e
DL=$HOME/xumm/src/buildroot/dl
P=$HOME/xumm/hostsdl
W=$HOME/xumm/hostsdl-build
mkdir -p "$W" "$P"
export PATH=$HOME/xumm/gnubin:/usr/local/bin:/usr/bin:/bin
export PKG_CONFIG_PATH=$P/lib/pkgconfig
cd "$W"

if [ ! -f "$P/lib/libSDL2.so" ]; then
  rm -rf SDL2-*/ && tar xf "$DL/sdl2/SDL2-2.32.10.tar.gz" && cd SDL2-2.32.10
  ./configure --prefix="$P" --disable-video-x11 --disable-video-wayland --disable-video-kmsdrm \
    --disable-video-vulkan --disable-video-opengl --disable-video-opengles --enable-video-offscreen \
    --enable-video-dummy --disable-alsa --disable-pulseaudio --disable-pipewire --disable-jack \
    --disable-sndio --disable-esd --disable-arts --disable-nas --enable-diskaudio --enable-dummyaudio \
    --disable-joystick --disable-haptic --disable-hidapi --disable-libudev --disable-dbus \
    --disable-ime --disable-ibus --disable-fcitx > ../sdl.log 2>&1
  make -j"$(nproc)" >> ../sdl.log 2>&1 && make install >> ../sdl.log 2>&1
  cd "$W"
fi

if [ ! -f "$P/lib/libfreetype.so" ]; then
  rm -rf freetype-*/ && tar xf "$DL/freetype/freetype-2.14.3.tar.xz" && cd freetype-2.14.3
  ./configure --prefix="$P" --without-harfbuzz --without-png --without-bzip2 --without-brotli \
    --without-zlib > ../ft.log 2>&1
  make -j"$(nproc)" >> ../ft.log 2>&1 && make install >> ../ft.log 2>&1
  cd "$W"
fi

if [ ! -f "$P/lib/libSDL2_ttf.so" ]; then
  rm -rf SDL2_ttf-*/ && tar xf "$DL/sdl2_ttf/SDL2_ttf-2.24.0.tar.gz" && cd SDL2_ttf-2.24.0
  # no host pkg-config in WSL: hand FreeType's flags to configure directly
  SDL2_CONFIG=$P/bin/sdl2-config FT2_CFLAGS="-I$P/include/freetype2" FT2_LIBS="-L$P/lib -lfreetype" \
    ./configure --prefix="$P" --disable-harfbuzz --disable-freetype-builtin > ../ttf.log 2>&1
  make -j"$(nproc)" >> ../ttf.log 2>&1 && make install >> ../ttf.log 2>&1
  cd "$W"
fi

if [ ! -f "$P/lib/libSDL2_image.so" ]; then
  rm -rf SDL2_image-*/ && tar xf "$DL/sdl2_image/SDL2_image-2.8.12.tar.gz" && cd SDL2_image-2.8.12
  SDL2_CONFIG=$P/bin/sdl2-config ./configure --prefix="$P" --enable-stb-image --disable-avif \
    --disable-jxl --disable-tif --disable-webp --disable-jpg-shared --disable-png-shared \
    --enable-png --enable-png-save > ../img.log 2>&1
  make -j"$(nproc)" >> ../img.log 2>&1 && make install >> ../img.log 2>&1
  cd "$W"
fi

if [ ! -f "$P/fonts/DejaVuSans.ttf" ]; then
  mkdir -p "$P/fonts" && tar xf "$DL/dejavu/dejavu-fonts-ttf-2.37.tar.bz2"
  cp dejavu-fonts-ttf-2.37/ttf/DejaVuSans.ttf dejavu-fonts-ttf-2.37/ttf/DejaVuSans-Bold.ttf "$P/fonts/"
fi
ls "$P"/lib/libSDL2*.so "$P"/fonts
