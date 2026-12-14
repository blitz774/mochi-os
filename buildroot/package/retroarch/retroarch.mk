################################################################################
# retroarch — libretro frontend for xumm (KMS + EGL + GLES, ALSA, SDL2 input)
################################################################################
RETROARCH_VERSION = v1.20.0
RETROARCH_SITE = $(call github,libretro,RetroArch,$(RETROARCH_VERSION))
RETROARCH_LICENSE = GPL-3.0+
RETROARCH_LICENSE_FILES = COPYING
RETROARCH_DEPENDENCIES = host-pkgconf sdl2 alsa-lib mesa3d libdrm zlib

define RETROARCH_CONFIGURE_CMDS
	(cd $(@D) && $(TARGET_CONFIGURE_OPTS) PKG_CONF_PATH=$(PKG_CONFIG_HOST_BINARY) \
		CROSS_COMPILE=$(TARGET_CROSS) ./configure --prefix=/usr --host=$(GNU_TARGET_NAME) \
		--disable-x11 --disable-wayland --disable-qt --disable-vulkan --disable-opengl1 \
		--enable-kms --enable-egl --enable-opengles --enable-opengles3 \
		--enable-alsa --disable-pulse --disable-oss --disable-jack \
		--enable-sdl2 --disable-udev --disable-ffmpeg --disable-discord \
		--disable-videocore --disable-mali_fbdev)
	# (no --enable-neon/--enable-floathard: those are 32-bit ARM switches; aarch64 has NEON always)
endef

define RETROARCH_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)
endef

define RETROARCH_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/retroarch $(TARGET_DIR)/usr/bin/retroarch
endef

$(eval $(generic-package))
