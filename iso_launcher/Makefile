# Brick & Mortal's ISO launcher: a default.xbe that sits beside Brick_and_Mortal.iso, mounts it as the DVD drive and
# starts the game from it. It carries the game's name and title ID, so dashboards list the game itself.
XODK_TITLE := Brick & Mortal
XODK_TITLE_ID := BM-001
XODK_SOURCES := src/main.cpp
# The SDK the game's Makefile fetched (it passes XODK_SDK down to make package's launcher build).
XODK_SDK ?= $(CURDIR)/../third_party/xodk_sdk/xodk_v0.1.14_linux_x86_64/xodk
include $(XODK_SDK)/xodk.mk
