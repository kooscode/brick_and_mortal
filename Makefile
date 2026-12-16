# Brick & Mortal: a voxel dungeon crawler for the original Xbox, built with XODK.
XODK_TITLE := Brick & Mortal
XODK_TITLE_ID := BM-001
XODK_SOURCES := src/main.cpp src/console/console.cpp src/world/world.cpp src/render/render.cpp src/render/nv2a_effects.cpp \
    src/render/textures.cpp src/scene/scene.cpp src/game/game.cpp src/game/effects.cpp src/game/loot.cpp src/game/combat.cpp \
    src/game/player.cpp src/game/enemies.cpp src/game/guardians.cpp src/game/projectiles.cpp src/game/cornerstones.cpp \
    src/game/ending.cpp src/game/autoplay.cpp src/audio/audio.cpp src/hud/hud.cpp src/menus/menus.cpp src/runs/runs.cpp \
    src/story/story.cpp
# The title's headers are included by their path under src/ ("world/world.hpp").
XODK_CXXFLAGS_EXTRA += -I$(CURDIR)/src
# make BRICK_AND_MORTAL_AUTOPLAY=yes: a bot plays every floor by itself, for testing with nobody at the pad.
ifeq ($(BRICK_AND_MORTAL_AUTOPLAY),yes)
XODK_CXXFLAGS_EXTRA += -DBRICK_AND_MORTAL_AUTOPLAY
endif
# make BRICK_AND_MORTAL_GALLERY=yes: instead of the title screen, every mob from four views, one after another (for
# screenshots of them all).
ifeq ($(BRICK_AND_MORTAL_GALLERY),yes)
XODK_CXXFLAGS_EXTRA += -DBRICK_AND_MORTAL_GALLERY
endif
# make BRICK_AND_MORTAL_START_FLOOR=4: runs start on that floor, with gear to match.
ifneq ($(BRICK_AND_MORTAL_START_FLOOR),)
XODK_CXXFLAGS_EXTRA += -DBRICK_AND_MORTAL_START_FLOOR=$(BRICK_AND_MORTAL_START_FLOOR)
endif

# Built with XODK (https://github.com/kooscode/xodk), the SDK release named here: the first make downloads it, checks
# its SHA-256 and unpacks it into third_party/xodk_sdk (not in git); make XODK_ZIP=FILE uses a zip you already have.
# To build against another SDK, set XODK_SDK to its folder (the one with xodk.mk) in local.mk or on the command line.
# XODK needs LLVM 21.
XODK_VERSION := 0.1.14
XODK_SDK_SHA256 := 895f8cb2e728f1355ce6da1dd6d696e5a1b39ea0f3185187d6eaf7e2cfe97199
XODK_SDK_DIR := $(CURDIR)/third_party/xodk_sdk
-include local.mk
XODK_SDK ?= $(XODK_SDK_DIR)/xodk_v$(XODK_VERSION)_linux_x86_64/xodk
export XODK_SDK
ifeq ($(wildcard $(XODK_SDK)/xodk.mk),)
ifeq ($(XODK_SDK),$(XODK_SDK_DIR)/xodk_v$(XODK_VERSION)_linux_x86_64/xodk)
$(shell tools/fetch_xodk.sh $(XODK_VERSION) $(XODK_SDK_SHA256) $(XODK_SDK_DIR) $(XODK_ZIP) >&2)
endif
endif
ifeq ($(wildcard $(XODK_SDK)/xodk.mk),)
$(error XODK is missing: XODK_SDK ($(XODK_SDK)) has no xodk.mk)
endif
include $(XODK_SDK)/xodk.mk

# make package: the release, build/package/Brick_and_Mortal_v$(VERSION).zip, holding the folder "Brick & Mortal" with
# the disc image (Brick_and_Mortal.iso), its launcher as default.xbe, dashboard artwork and a README.txt from
# docs/package_readme.txt with Windows line ends. Copy the folder to the console and start it from the dashboard:
# the launcher mounts the image as the DVD drive (the BIOS's virtual disc device, as OXOS has) and starts the game.
# The ISO is named here: the SDK's own name would hold the title's "&", which the shell splits. It gets a folder of its
# own: the SDK empties the ISO's folder before writing it.
VERSION := 1.0
PACKAGE_ISO := $(CURDIR)/build/disc/Brick_and_Mortal.iso
.PHONY: package
package: all
	$(MAKE) iso ISO=$(PACKAGE_ISO)
	$(MAKE) -C iso_launcher
	rm -rf build/package && mkdir -p "build/package/Brick & Mortal/_resources/artwork"
	cp $(PACKAGE_ISO) iso_launcher/build/xbox/default.xbe "build/package/Brick & Mortal/"
	cp artwork/poster.jpg artwork/poster_small.jpg artwork/COPYING.txt "build/package/Brick & Mortal/_resources/artwork/"
	sed 's/$$/\r/' docs/package_readme.txt > "build/package/Brick & Mortal/README.txt"
	cd build/package && zip -q -r -X Brick_and_Mortal_v$(VERSION).zip "Brick & Mortal"
