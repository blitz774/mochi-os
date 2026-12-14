################################################################################
# xumm-fonts — Inter (SIL OFL 1.1), the UI typeface. Static TTFs for the weights
# the launcher uses; DejaVu stays installed as the fallback.
################################################################################
XUMM_FONTS_VERSION = 4.1
XUMM_FONTS_SOURCE = Inter-$(XUMM_FONTS_VERSION).zip
XUMM_FONTS_SITE = https://github.com/rsms/inter/releases/download/v$(XUMM_FONTS_VERSION)
XUMM_FONTS_LICENSE = OFL-1.1
XUMM_FONTS_LICENSE_FILES = LICENSE.txt

define XUMM_FONTS_EXTRACT_CMDS
	cd $(@D) && unzip -q -o $(XUMM_FONTS_DL_DIR)/$(XUMM_FONTS_SOURCE) \
		LICENSE.txt 'extras/ttf/Inter-Regular.ttf' 'extras/ttf/Inter-Medium.ttf' \
		'extras/ttf/Inter-SemiBold.ttf' 'extras/ttf/Inter-Bold.ttf'
endef

define XUMM_FONTS_INSTALL_TARGET_CMDS
	mkdir -p $(TARGET_DIR)/usr/share/fonts/inter
	$(INSTALL) -m 0644 $(@D)/extras/ttf/Inter-*.ttf $(TARGET_DIR)/usr/share/fonts/inter/
endef

$(eval $(generic-package))
