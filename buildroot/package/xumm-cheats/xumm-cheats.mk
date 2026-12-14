################################################################################
# xumm-cheats — libretro-database data for our systems: the cheat lists (text, ~80 MB
# raw, a few MB after squashfs-zstd) and the game catalogue (year, developer, publisher,
# genre, players), turned into small text tables for the launcher's game info by
# rdb2tsv.py. Sparse, blobless clone: only these systems' cht/ folders and rdb/ files.
################################################################################
XUMM_CHEATS_VERSION = 2
XUMM_CHEATS_SOURCE =
XUMM_CHEATS_LICENSE = CC-BY-SA-4.0 (libretro-database)

# every Mochi system the database has data for (Pokemon mini, Game & Watch, Vectrex and
# PICO-8 have no cheats there; their catalogue is taken when it exists)
XUMM_CHEATS_DBS = \
	"Nintendo - Nintendo Entertainment System" \
	"Nintendo - Super Nintendo Entertainment System" \
	"Nintendo - Game Boy" \
	"Nintendo - Game Boy Color" \
	"Nintendo - Game Boy Advance" \
	"Nintendo - Nintendo DS" \
	"Nintendo - Nintendo 64" \
	"Nintendo - Virtual Boy" \
	"Nintendo - Pokemon Mini" \
	"Sega - Mega Drive - Genesis" \
	"Sega - Master System - Mark III" \
	"Sega - Game Gear" \
	"Sega - Mega-CD - Sega CD" \
	"Sega - 32X" \
	"Sega - SG-1000" \
	"Sony - PlayStation" \
	"Sony - PlayStation Portable" \
	"NEC - PC Engine - TurboGrafx 16" \
	"NEC - PC Engine CD - TurboGrafx-CD" \
	"SNK - Neo Geo Pocket" \
	"SNK - Neo Geo Pocket Color" \
	"Bandai - WonderSwan" \
	"Bandai - WonderSwan Color" \
	"Atari - 2600" \
	"Atari - 7800" \
	"Atari - Lynx" \
	"FBNeo - Arcade Games" \
	"Microsoft - MSX" \
	"Coleco - ColecoVision" \
	"GCE - Vectrex" \
	"DOS"

define XUMM_CHEATS_BUILD_CMDS
	test -d $(@D)/db || git clone -q --depth 1 --filter=blob:none --sparse \
		https://github.com/libretro/libretro-database $(@D)/db
	cd $(@D)/db && for d in $(XUMM_CHEATS_DBS); do printf '/cht/%s/\n/rdb/%s.rdb\n' "$$d" "$$d"; done | \
		git sparse-checkout set --no-cone --stdin
	# a sparse checkout keeps the old file list when the clone is reused: refresh it
	cd $(@D)/db && git checkout -q
endef

define XUMM_CHEATS_INSTALL_TARGET_CMDS
	mkdir -p $(TARGET_DIR)/usr/share/xumm/cheats $(TARGET_DIR)/usr/share/xumm/gameinfo
	cp -r $(@D)/db/cht/. $(TARGET_DIR)/usr/share/xumm/cheats/
	for f in $(@D)/db/rdb/*.rdb; do \
		test -f "$$f" || continue; \
		python3 -I $(XUMM_CHEATS_PKGDIR)/rdb2tsv.py "$$f" \
			"$(TARGET_DIR)/usr/share/xumm/gameinfo/$$(basename "$$f" .rdb).tsv" || exit 1; \
	done
endef

$(eval $(generic-package))
