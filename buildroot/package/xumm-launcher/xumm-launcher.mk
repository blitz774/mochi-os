################################################################################
# xumm-launcher — Home UI, built from launcher/ in this repository
################################################################################
XUMM_LAUNCHER_VERSION = 1
XUMM_LAUNCHER_SITE = $(BR2_EXTERNAL_XUMM_PATH)/../launcher
XUMM_LAUNCHER_SITE_METHOD = local
XUMM_LAUNCHER_LICENSE = GPL-2.0+
XUMM_LAUNCHER_DEPENDENCIES = host-pkgconf sdl2 sdl2_ttf sdl2_image sdl2_mixer

define XUMM_LAUNCHER_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -Wall -DMOCHI_MIXER -o $(@D)/xumm-launcher $(@D)/xumm-launcher.c \
		`$(PKG_CONFIG_HOST_BINARY) --cflags --libs sdl2 SDL2_ttf SDL2_image SDL2_mixer` -lm
endef

define XUMM_LAUNCHER_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/xumm-launcher $(TARGET_DIR)/usr/bin/xumm-launcher
endef

$(eval $(generic-package))
