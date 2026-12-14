################################################################################
# xumm-cheats — libretro-database cheat lists for our systems (text, ~80 MB raw,
# a few MB after squashfs-zstd). Sparse, blobless clone: only cht/<system> dirs.
################################################################################
XUMM_CHEATS_VERSION = 1
XUMM_CHEATS_SOURCE =
XUMM_CHEATS_LICENSE = CC-BY-SA-4.0 (libretro-database)

define XUMM_CHEATS_BUILD_CMDS
	test -d $(@D)/db || git clone -q --depth 1 --filter=blob:none --sparse \
		https://github.com/libretro/libretro-database $(@D)/db
	cd $(@D)/db && git sparse-checkout set --no-cone \
		"/cht/Nintendo - Nintendo Entertainment System/" \
		"/cht/Nintendo - Super Nintendo Entertainment System/" \
		"/cht/Nintendo - Game Boy/" \
		"/cht/Nintendo - Game Boy Color/" \
		"/cht/Nintendo - Game Boy Advance/" \
		"/cht/Nintendo - Nintendo DS/" \
		"/cht/Sega - Mega Drive - Genesis/" \
		"/cht/Sega - Master System - Mark III/" \
		"/cht/Sega - Game Gear/" \
		"/cht/Sony - PlayStation/" \
		"/cht/Sony - PlayStation Portable/" \
		"/cht/Nintendo - Nintendo 64/" \
		"/cht/Nintendo - Virtual Boy/" \
		"/cht/Sega - Mega-CD - Sega CD/" \
		"/cht/Sega - 32X/" \
		"/cht/Sega - SG-1000/" \
		"/cht/NEC - PC Engine - TurboGrafx 16/" \
		"/cht/NEC - PC Engine CD - TurboGrafx-CD/" \
		"/cht/SNK - Neo Geo Pocket/" \
		"/cht/SNK - Neo Geo Pocket Color/" \
		"/cht/Bandai - WonderSwan/" \
		"/cht/Bandai - WonderSwan Color/" \
		"/cht/Atari - 2600/" \
		"/cht/Atari - 7800/" \
		"/cht/Atari - Lynx/" \
		"/cht/FBNeo - Arcade Games/" \
		"/cht/Microsoft - MSX/" \
		"/cht/Coleco - ColecoVision/" \
		"/cht/DOS/"
	# (every Mochi system the database has cheats for; Pokemon mini, Game & Watch,
	# Vectrex and PICO-8 have none there)
	# a sparse checkout keeps the old file list when the clone is reused: refresh it
	cd $(@D)/db && git checkout -q
endef

define XUMM_CHEATS_INSTALL_TARGET_CMDS
	mkdir -p $(TARGET_DIR)/usr/share/xumm/cheats
	cp -r $(@D)/db/cht/. $(TARGET_DIR)/usr/share/xumm/cheats/
endef

$(eval $(generic-package))
