# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
THOUGHTCRIME_VERSION = 0.1.0
THOUGHTCRIME_SITE = $(BR2_EXTERNAL_THOUGHTCRIME_PATH)/..
THOUGHTCRIME_SITE_METHOD = local
THOUGHTCRIME_SUPPORTS_IN_SOURCE_BUILD = NO
THOUGHTCRIME_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude=/dist --exclude=/.git
THOUGHTCRIME_DEPENDENCIES = host-pkgconf alsa-lib mesa3d
THOUGHTCRIME_LICENSE = PolyForm-Noncommercial-1.0.0
THOUGHTCRIME_LICENSE_FILES = LICENSE.md NOTICE
THOUGHTCRIME_CONF_OPTS = -DTC_BUILD_UI=ON -DTC_BUILD_TESTS=OFF \
	-DTC_FRAMEBUFFER_OUTPUT=ON

define THOUGHTCRIME_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/mom $(TARGET_DIR)/usr/bin/mom
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/moth $(TARGET_DIR)/usr/bin/moth
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/tpd $(TARGET_DIR)/usr/bin/tpd
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/prefd $(TARGET_DIR)/usr/bin/prefd
	$(INSTALL) -D -m 0644 $(@D)/LICENSE.md $(TARGET_DIR)/usr/share/licenses/thoughtcrime/LICENSE.md
	$(INSTALL) -D -m 0644 $(@D)/NOTICE $(TARGET_DIR)/usr/share/licenses/thoughtcrime/NOTICE
	mkdir -p $(TARGET_DIR)/usr/share/licenses/thoughtcrime/third_party
	cp -a $(@D)/third_party/licenses/. $(@D)/third_party/licenses-exempt/. $(TARGET_DIR)/usr/share/licenses/thoughtcrime/third_party/
endef
$(eval $(cmake-package))
