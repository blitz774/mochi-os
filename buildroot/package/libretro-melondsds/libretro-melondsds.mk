################################################################################
# libretro-melondsds — melonDS DS (Nintendo DS) libretro core
# Software renderer (threaded) + ARM64 JIT; no OpenGL: on the Mali-G31 the software
# renderer is the reliable choice and keeps the GPU free for the rotation pass.
# Its CMake fetches its own pinned dependencies (melonDS, fmt, glm, ...) with git.
################################################################################
LIBRETRO_MELONDSDS_VERSION = v1.4.0
LIBRETRO_MELONDSDS_SITE = https://github.com/JesseTG/melonds-ds.git
LIBRETRO_MELONDSDS_SITE_METHOD = git
LIBRETRO_MELONDSDS_LICENSE = GPL-3.0+
LIBRETRO_MELONDSDS_LICENSE_FILES = LICENSE
LIBRETRO_MELONDSDS_SUPPORTS_IN_SOURCE_BUILD = NO

LIBRETRO_MELONDSDS_CONF_OPTS = -DCMAKE_BUILD_TYPE=Release \
	-DENABLE_JIT=ON -DENABLE_OPENGL=OFF -DENABLE_COMPUTE_RENDERER=OFF \
	-DENABLE_THREADED_RENDERER=ON -DENABLE_EGL=OFF \
	-DENABLE_SCCACHE=OFF -DTRACY_ENABLE=OFF -DBUILD_TESTING=OFF -DENABLE_TESTING=OFF \
	-DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON
# ^ the fetched glm/fmt/zlib/slirp must be linked into the core: with Buildroot's default
#   BUILD_SHARED_LIBS=ON they became libglm.so/libfmt.so.12, which never reached the card
#   and RetroArch said "Failed to open libretro core" (found on the device)

# every library the core asks for must be on the card, or the build stops here
define LIBRETRO_MELONDSDS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $$(find $(@D)/buildroot-build -name melondsds_libretro.so | head -1) \
		$(TARGET_DIR)/usr/lib/libretro/melondsds_libretro.so
	for l in `$(TARGET_READELF) -d $(TARGET_DIR)/usr/lib/libretro/melondsds_libretro.so | grep NEEDED | sed 's/.*\[//; s/\].*//'`; do \
		test -e $(TARGET_DIR)/usr/lib/$$l || test -e $(TARGET_DIR)/lib/$$l || \
			{ echo "melondsds: $$l is not on the target"; exit 1; }; \
	done
endef

$(eval $(cmake-package))
