################################################################################
# libretro-ppsspp — PSP core (flags follow ROCKNIX's ppsspp-lr for GLES devices)
################################################################################
LIBRETRO_PPSSPP_VERSION = v1.20.4
LIBRETRO_PPSSPP_SITE = https://github.com/hrydgard/ppsspp.git
LIBRETRO_PPSSPP_SITE_METHOD = git
LIBRETRO_PPSSPP_GIT_SUBMODULES = YES
LIBRETRO_PPSSPP_LICENSE = GPL-2.0+
LIBRETRO_PPSSPP_DEPENDENCIES = mesa3d zlib
LIBRETRO_PPSSPP_SUPPORTS_IN_SOURCE_BUILD = NO

# bundled prebuilt FFmpeg (ffmpeg/ submodule, linux/aarch64): no system FFmpeg needed
LIBRETRO_PPSSPP_CONF_OPTS = -DLIBRETRO=ON -DFORCED_CPU=aarch64 \
	-DUSING_FBDEV=ON -DUSING_EGL=OFF -DUSING_GLES2=ON -DVULKAN=OFF \
	-DUSE_VULKAN_DISPLAY_KHR=OFF -DUSING_X11_VULKAN=OFF -DUSE_WAYLAND_WSI=OFF \
	-DUSE_FFMPEG=ON -DUSE_SYSTEM_FFMPEG=OFF -DBUILD_SHARED_LIBS=OFF \
	-DANDROID=OFF -DWIN32=OFF -DAPPLE=OFF -DCMAKE_CROSSCOMPILING=ON \
	-DUSING_QT_UI=OFF -DUNITTEST=OFF -DSIMULATOR=OFF -DHEADLESS=OFF \
	-DUSE_DISCORD=OFF -DUSE_MINIUPNPC=OFF -DCMAKE_BUILD_TYPE=Release

# core + assets (fonts, flash0, shaders) -> copied to <card>/bios/PPSSPP on first PSP launch
define LIBRETRO_PPSSPP_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $$(find $(@D)/buildroot-build -name ppsspp_libretro.so | head -1) \
		$(TARGET_DIR)/usr/lib/libretro/ppsspp_libretro.so
	mkdir -p $(TARGET_DIR)/usr/share/xumm/ppsspp/PPSSPP
	cp -r $(@D)/assets/. $(TARGET_DIR)/usr/share/xumm/ppsspp/PPSSPP/
endef

$(eval $(cmake-package))
