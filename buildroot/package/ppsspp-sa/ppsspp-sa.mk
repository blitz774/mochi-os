################################################################################
# ppsspp-sa - PPSSPP standalone (SDL2 + GLES on KMS), experimental PSP emulator
# Same source and flags as libretro-ppsspp (ROCKNIX's GLES set), minus the libretro
# build; ROCKNIX runs this one by default. The download is shared with libretro-ppsspp.
################################################################################
PPSSPP_SA_VERSION = v1.20.4
PPSSPP_SA_SITE = https://github.com/hrydgard/ppsspp.git
PPSSPP_SA_SITE_METHOD = git
PPSSPP_SA_GIT_SUBMODULES = YES
PPSSPP_SA_DL_SUBDIR = libretro-ppsspp
PPSSPP_SA_SOURCE = libretro-ppsspp-$(PPSSPP_SA_VERSION)-git4.tar.gz
PPSSPP_SA_LICENSE = GPL-2.0+
PPSSPP_SA_DEPENDENCIES = mesa3d sdl2 sdl2_ttf zlib
PPSSPP_SA_SUPPORTS_IN_SOURCE_BUILD = NO

PPSSPP_SA_CONF_OPTS = -DLIBRETRO=OFF -DFORCED_CPU=aarch64 \
	-DUSING_FBDEV=ON -DUSING_EGL=OFF -DUSING_GLES2=ON -DVULKAN=OFF \
	-DUSE_VULKAN_DISPLAY_KHR=OFF -DUSING_X11_VULKAN=OFF -DUSE_WAYLAND_WSI=OFF \
	-DUSE_FFMPEG=ON -DUSE_SYSTEM_FFMPEG=OFF -DBUILD_SHARED_LIBS=OFF \
	-DANDROID=OFF -DWIN32=OFF -DAPPLE=OFF -DCMAKE_CROSSCOMPILING=ON \
	-DUSING_QT_UI=OFF -DUNITTEST=OFF -DSIMULATOR=OFF -DHEADLESS=OFF \
	-DUSE_DISCORD=OFF -DUSE_MINIUPNPC=OFF -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_DISABLE_FIND_PACKAGE_SDL2_ttf=TRUE
# ^ Buildroot's SDL2_ttf has no CMake target (SDL2_ttf::SDL2_ttf): PPSSPP then takes it
#   through pkg-config (its menu font)

# Speed: -O3 (Buildroot's -O2 replaced PPSSPP's own Release level) without
# _FORTIFY_SOURCE's checks on every memcpy, plus profile-guided optimisation (PGO):
#   MOCHI_PGO=generate  an instrumented build writes its profile to the card (mochi/pgo/ppsspp/);
#                       copy that folder here as pgo/
#   (otherwise)         built with the profile in pgo/ when there is one
PPSSPP_SA_PGO = $(if $(filter generate,$(MOCHI_PGO)),\
	-fprofile-generate=/media/sd1/mochi/pgo/ppsspp -fprofile-update=atomic -fprofile-prefix-path=$(PPSSPP_SA_DIR),\
	$(if $(wildcard $(PPSSPP_SA_PKGDIR)/pgo/*.gcda),\
	-fprofile-use=$(PPSSPP_SA_PKGDIR)/pgo -fprofile-partial-training -Wno-missing-profile -fprofile-prefix-path=$(PPSSPP_SA_DIR)))
PPSSPP_SA_CONF_OPTS += \
	-DCMAKE_C_FLAGS="$(filter-out -O2 -D_FORTIFY_SOURCE=%,$(TARGET_CFLAGS)) -O3 -U_FORTIFY_SOURCE $(PPSSPP_SA_PGO)" \
	-DCMAKE_CXX_FLAGS="$(filter-out -O2 -D_FORTIFY_SOURCE=%,$(TARGET_CXXFLAGS)) -O3 -U_FORTIFY_SOURCE $(PPSSPP_SA_PGO)" \
	-DCMAKE_EXE_LINKER_FLAGS="$(TARGET_LDFLAGS) $(PPSSPP_SA_PGO)"

# KMS has no desktop to be "fullscreen desktop" on: a real fullscreen mode (as ROCKNIX's
# 002-fullscreen-drm.patch does)
define PPSSPP_SA_FULLSCREEN_KMS
	sed -i 's/SDL_WINDOW_FULLSCREEN_DESKTOP/SDL_WINDOW_FULLSCREEN/g' $(@D)/SDL/SDLMain.cpp
endef
PPSSPP_SA_PRE_CONFIGURE_HOOKS += PPSSPP_SA_FULLSCREEN_KMS

# the program + its assets (the same files libretro-ppsspp installs; PPSSPPSDL looks for
# "assets" next to itself)
define PPSSPP_SA_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $$(find $(@D)/buildroot-build -type f -name PPSSPPSDL | head -1) \
		$(TARGET_DIR)/usr/bin/ppsspp-sa
	mkdir -p $(TARGET_DIR)/usr/share/xumm/ppsspp/PPSSPP
	cp -r $(@D)/assets/. $(TARGET_DIR)/usr/share/xumm/ppsspp/PPSSPP/
	ln -sfn ../share/xumm/ppsspp/PPSSPP $(TARGET_DIR)/usr/bin/assets
	$(INSTALL) -D -m 0644 $(PPSSPP_SA_PKGDIR)/ppsspp.ini $(TARGET_DIR)/usr/share/xumm/ppsspp-sa.ini
endef

$(eval $(cmake-package))
