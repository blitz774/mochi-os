################################################################################
# libretro-cores — the cores xumm ships for the RK3326 (4x Cortex-A35, Mali-G31 via
# Panfrost GLES 3.1, 1 GB RAM), built from upstream git. One core per system, picked for
# full speed on this chip (the same choices ArkOS / ROCKNIX make for RK3326 devices).
################################################################################
LIBRETRO_CORES_VERSION = 2
LIBRETRO_CORES_SOURCE =
LIBRETRO_CORES_LICENSE = GPL-2.0+ / per core (see each core's repository)
LIBRETRO_CORES_DEPENDENCIES = mesa3d zlib

# GCC 14+ turns old C pointer/int mismatches into errors; upstream cores still have them
LIBRETRO_CORES_CFLAGS = $(TARGET_CFLAGS) -Wno-error=incompatible-pointer-types \
	-Wno-error=int-conversion -Wno-error=implicit-function-declaration -Wno-error=implicit-int
LIBRETRO_CORES_MAKE_ENV = $(TARGET_MAKE_ENV) CC="$(TARGET_CC)" CXX="$(TARGET_CXX)" \
	AR="$(TARGET_AR)" CFLAGS="$(LIBRETRO_CORES_CFLAGS)" CXXFLAGS="$(TARGET_CXXFLAGS)"

# Speed for the heavy cores (N64, PlayStation): -O3, without _FORTIFY_SOURCE's checks on
# every memcpy, plus profile-guided optimisation (PGO):
#   MOCHI_PGO=generate  an instrumented build: playing writes the profile to the card
#                       (mochi/pgo/<core>/); copy that folder here as pgo/<core>/
#   (otherwise)         built with the profile in pgo/<core>/ when there is one
LIBRETRO_CORES_FAST_CFLAGS = $(filter-out -O2 -D_FORTIFY_SOURCE=%,$(LIBRETRO_CORES_CFLAGS)) -O3 -U_FORTIFY_SOURCE
LIBRETRO_CORES_FAST_CXXFLAGS = $(filter-out -O2 -D_FORTIFY_SOURCE=%,$(TARGET_CXXFLAGS)) -O3 -U_FORTIFY_SOURCE
# $(1) the core's directory name
LIBRETRO_CORES_PGO = $(if $(filter generate,$(MOCHI_PGO)),\
	-fprofile-generate=/media/sd1/mochi/pgo/$(1) -fprofile-update=atomic -fprofile-prefix-path=$(@D)/$(1),\
	$(if $(wildcard $(LIBRETRO_CORES_PKGDIR)/pgo/$(1)/*.gcda),\
	-fprofile-use=$(LIBRETRO_CORES_PKGDIR)/pgo/$(1) -fprofile-partial-training -Wno-missing-profile \
	-fprofile-prefix-path=$(@D)/$(1)))
# make doesn't see changed flags or a new profile: rebuild such a core from clean
# $(1) core dir, $(2) make dir, $(3) makefile
define LIBRETRO_CORES_RESTAMP
	echo '$(MOCHI_PGO) $(LIBRETRO_CORES_FAST_CFLAGS) $(call LIBRETRO_CORES_PGO,$(1))' \
		"$$(cat $(LIBRETRO_CORES_PKGDIR)/pgo/$(1)/*.gcda 2>/dev/null | md5sum)" > $(@D)/.$(1).flags.new
	cmp -s $(@D)/.$(1).flags.new $(@D)/.$(1).flags || { \
		$(MAKE) -C $(@D)/$(1)/$(2) -f $(3) platform=unix clean > /dev/null 2>&1 || true; \
		mv $(@D)/.$(1).flags.new $(@D)/.$(1).flags; }
endef
LIBRETRO_CORES_HOT = CFLAGS="$(LIBRETRO_CORES_FAST_CFLAGS) $(call LIBRETRO_CORES_PGO,$(1)) $(2)" \
	CXXFLAGS="$(LIBRETRO_CORES_FAST_CXXFLAGS) $(call LIBRETRO_CORES_PGO,$(1)) $(3)" \
	LDFLAGS="$(TARGET_LDFLAGS) $(call LIBRETRO_CORES_PGO,$(1))"

# $(1) dir name, $(2) GitHub owner/repo, $(3) make dir, $(4) makefile, $(5) extra make args,
# $(6) extra environment for that core only (later assignments win, e.g. its own CFLAGS).
# A core that fails to build is reported (cores-failed.txt) instead of stopping the others.
# Success = the .so exists (dosbox-pure's makefile ends with a host "strip" that fails on the
# aarch64 file it linked fine; every core is stripped with the target strip at install).
define LIBRETRO_CORES_ONE
	test -d $(@D)/$(1) || git clone -q --depth 1 --recurse-submodules --shallow-submodules \
		https://github.com/$(2).git $(@D)/$(1)
	$(LIBRETRO_CORES_MAKE_ENV) $(6) $(MAKE) -C $(@D)/$(1)/$(3) -f $(4) platform=unix $(5) \
		> $(@D)/build-$(1).log 2>&1 || test -n "$$(find $(@D)/$(1)/$(3) -maxdepth 1 -name '*_libretro.so')" || \
		{ echo "$(1)" >> $(@D)/cores-failed.txt; tail -5 $(@D)/build-$(1).log; }
endef

define LIBRETRO_CORES_BUILD_CMDS
	rm -f $(@D)/cores-failed.txt
	# Nintendo
	$(call LIBRETRO_CORES_ONE,fceumm,libretro/libretro-fceumm,.,Makefile.libretro,)
	$(call LIBRETRO_CORES_ONE,snes9x2010,libretro/snes9x2010,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,gambatte,libretro/gambatte-libretro,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,gpsp,libretro/gpsp,.,Makefile,CPU_ARCH=arm64 HAVE_DYNAREC=1)
	$(call LIBRETRO_CORES_ONE,mupen64plus,libretro/mupen64plus-libretro-nx,.,Makefile,FORCE_GLES3=1 GLES3=1 WITH_DYNAREC=aarch64 HAVE_PARALLEL_RSP=0 HAVE_PARALLEL_RDP=0 HAVE_THR_AL=1 LLE=0 GL_LIB=-lGLESv2)
	# N64 default: ParaLLEl N64 with the Rice renderer (Mupen64Plus-Next's GLideN64 ran
	# a heavy 3D racing game at 62 %, lows 32 %, on the Mali-G31). Pinned to the commit ROCKNIX ships
	# (upstream master is mid-rewrite); its old C needs gnu17, ROCKNIX's aarch64 flags.
	test -d $(@D)/parallel-n64 || { git init -q $(@D)/parallel-n64 && \
		git -C $(@D)/parallel-n64 fetch -q --depth 1 https://github.com/libretro/parallel-n64.git \
			804135cf2fa14e26e73b889c4362c6cda624c842 && git -C $(@D)/parallel-n64 checkout -q FETCH_HEAD; }
	# Mochi: a "CPU Timing: Fast" option (CountPerOp 2 -> 3; .diff so Buildroot doesn't apply it
	# to the package itself)
	grep -q mochi_countperop_fast $(@D)/parallel-n64/libretro/libretro.c || \
		patch -d $(@D)/parallel-n64 -p1 < $(LIBRETRO_CORES_PKGDIR)/parallel-n64-countperop.diff
	# then "fast" = one step lighter for every game (games pinned to 1 go to 2)
	grep -q mochi_countperop_v2 $(@D)/parallel-n64/mupen64plus-core/src/main/main.c || \
		patch -d $(@D)/parallel-n64 -p1 < $(LIBRETRO_CORES_PKGDIR)/parallel-n64-countperop-2.diff
	$(call LIBRETRO_CORES_RESTAMP,parallel-n64,.,Makefile)
	$(call LIBRETRO_CORES_ONE,parallel-n64,libretro/parallel-n64,.,Makefile,GLES=1 GL_LIB=-lGLESv2 WITH_DYNAREC=aarch64 HAVE_PARALLEL=0 HAVE_PARALLEL_RSP=0,$(call LIBRETRO_CORES_HOT,parallel-n64,-std=gnu17 -mno-outline-atomics,-mno-outline-atomics))
	$(call LIBRETRO_CORES_ONE,beetle-vb,libretro/beetle-vb-libretro,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,pokemini,libretro/PokeMini,.,Makefile.libretro,)
	$(call LIBRETRO_CORES_ONE,gw,libretro/gw-libretro,.,Makefile,)
	# Sega (PicoDrive: Master System, Game Gear, SG-1000, Mega Drive, Mega-CD, 32X)
	$(call LIBRETRO_CORES_ONE,picodrive,libretro/picodrive,.,Makefile.libretro,ARCH=aarch64)
	# Sony
	$(call LIBRETRO_CORES_RESTAMP,pcsx_rearmed,.,Makefile.libretro)
	$(call LIBRETRO_CORES_ONE,pcsx_rearmed,libretro/pcsx_rearmed,.,Makefile.libretro,ARCH=arm64 DYNAREC=ari64,$(call LIBRETRO_CORES_HOT,pcsx_rearmed,,))
	# NEC, SNK, Bandai
	$(call LIBRETRO_CORES_ONE,beetle-pce-fast,libretro/beetle-pce-fast-libretro,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,beetle-ngp,libretro/beetle-ngp-libretro,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,beetle-wswan,libretro/beetle-wswan-libretro,.,Makefile,)
	# Atari
	$(call LIBRETRO_CORES_ONE,stella2014,libretro/stella2014-libretro,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,prosystem,libretro/prosystem-libretro,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,handy,libretro/libretro-handy,.,Makefile,)
	# Arcade + Neo Geo
	$(call LIBRETRO_CORES_ONE,fbneo,libretro/FBNeo,src/burner/libretro,Makefile,USE_CYCLONE=0)
	# computers and the rest
	$(call LIBRETRO_CORES_ONE,bluemsx,libretro/blueMSX-libretro,.,Makefile.libretro,)
	$(call LIBRETRO_CORES_ONE,gearcoleco,drhelius/Gearcoleco,platforms/libretro,Makefile,)
	$(call LIBRETRO_CORES_ONE,vecx,libretro/libretro-vecx,.,Makefile,HAS_GPU=0)
	$(call LIBRETRO_CORES_ONE,dosbox-pure,libretro/dosbox-pure,.,Makefile,)
	$(call LIBRETRO_CORES_ONE,fake08,jtothebell/fake-08,platform/libretro,Makefile,)
	test ! -f $(@D)/cores-failed.txt || { echo "cores that did not build:"; cat $(@D)/cores-failed.txt; }
endef

# arcade zip name -> full title, from FBNeo's own DAT (the names libretro-thumbnails uses),
# so "sf2.zip" shows as "Street Fighter II - The World Warrior" and finds its cover
define LIBRETRO_CORES_ARCADE_NAMES
	python3 -c 'import sys,re,html; t=open(sys.argv[1],encoding="utf-8",errors="replace").read(); \
		[print(n+"\t"+("" if "isbios=\"yes\"" in a else html.unescape(d))) for n,a,d in \
		 re.findall(r"<game name=\"([^\"]+)\"([^>]*)>\s*<description>([^<]*)</description>",t)]' \
		"$$(ls $(@D)/fbneo/dats/*Arcade*only*.dat | head -1)" > $(TARGET_DIR)/usr/share/xumm/arcade-names.txt
endef

define LIBRETRO_CORES_INSTALL_TARGET_CMDS
	mkdir -p $(TARGET_DIR)/usr/lib/libretro $(TARGET_DIR)/usr/share/xumm
	find $(@D) -maxdepth 5 -name '*_libretro.so' -exec $(INSTALL) -m 0644 {} $(TARGET_DIR)/usr/lib/libretro/ \;
	$(TARGET_STRIP) $(TARGET_DIR)/usr/lib/libretro/*_libretro.so
	test ! -d $(@D)/fbneo/dats || $(LIBRETRO_CORES_ARCADE_NAMES)
	# blueMSX needs its machine definitions in the BIOS folder (session.sh copies them on first use)
	rm -rf $(TARGET_DIR)/usr/share/xumm/bluemsx
	test ! -d $(@D)/bluemsx/system/bluemsx || cp -r $(@D)/bluemsx/system/bluemsx $(TARGET_DIR)/usr/share/xumm/bluemsx
endef

$(eval $(generic-package))
