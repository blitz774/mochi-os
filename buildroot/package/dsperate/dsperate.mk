################################################################################
# dsperate - Nintendo DS emulator (Mochi's DS system since 2026-12-08)
# Reimplements DraStic's ARM64 recompiler and NEON 2D/3D kernels (clean room, GPL-3.0),
# made for ARM handhelds. melonDS DS ran SoulSilver at 39 % on the RK3326 (speed.log).
# Everything it needs is vendored; ALSA (microphone) is dlopen'ed at run time.
################################################################################
DSPERATE_VERSION = v4.4.2
DSPERATE_SITE = https://github.com/beebono/DSperate.git
DSPERATE_SITE_METHOD = git
DSPERATE_LICENSE = GPL-3.0+
DSPERATE_LICENSE_FILES = LICENSE
DSPERATE_SUPPORTS_IN_SOURCE_BUILD = NO
DSPERATE_DEPENDENCIES = sdl2

# Release at -O3 (its CMake swaps -O2 for -O3 only in the *_RELEASE flags, which
# Buildroot empties), tuned for the RK3326's Cortex-A35. No PGO: its committed profile is
# tied to the exact compiler + flags it was made with. No tests, headless harness,
# Wayland (KMS only here) or RetroAchievements (needs libcurl).
DSPERATE_CONF_OPTS = \
	-DCMAKE_C_FLAGS_RELEASE="-O3 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG" \
	-DDSPERATE_TUNE="-mcpu=cortex-a35" -DDSPERATE_PGO=OFF \
	-DDSPERATE_TESTS=OFF -DDSPERATE_HEADLESS=OFF -DDSPERATE_WAYLAND=OFF \
	-DDSPERATE_CHEEVOS=OFF -DDSPERATE_NET=ON -DBUILD_SHARED_LIBS=OFF

define DSPERATE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $$(find $(@D)/buildroot-build -type f -name dsperate -perm -u+x | head -1) \
		$(TARGET_DIR)/usr/bin/dsperate
	$(INSTALL) -D -m 0644 $(DSPERATE_PKGDIR)/dsperate.ini $(TARGET_DIR)/usr/share/xumm/dsperate.ini
endef

$(eval $(cmake-package))
