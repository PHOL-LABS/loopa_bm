SOURCE_DIR ?= .
CIRCLE_STDLIB_DIR ?= ../build/deps/circle-stdlib
OBJS = main.o boot.o kernel.o engine.o storage.o sh1106device.o
OPTIMIZE = -O3
BUILD_TYPE ?= release
ifeq ($(BUILD_TYPE),debug)
OPTIMIZE = -Og
DEFINE += -DLOOPA_BOOT_DEBUG=1
endif
VPATH = $(SOURCE_DIR)
include $(CIRCLE_STDLIB_DIR)/Config.mk
NEWLIBDIR = $(CIRCLE_STDLIB_DIR)/install/$(NEWLIB_ARCH)
CIRCLEHOME = $(CIRCLE_STDLIB_DIR)/libs/circle
include $(CIRCLEHOME)/Rules.mk
INCLUDE += -I$(SOURCE_DIR) -I$(CIRCLE_STDLIB_DIR)/include -I$(NEWLIBDIR)/include
LIBS += $(NEWLIBDIR)/lib/libm.a $(NEWLIBDIR)/lib/libc.a \
    $(NEWLIBDIR)/lib/libcirclenewlib.a \
    $(CIRCLEHOME)/addon/display/libdisplay.a \
    $(CIRCLEHOME)/addon/Properties/libproperties.a \
    $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
    $(CIRCLEHOME)/lib/usb/libusb.a \
    $(CIRCLEHOME)/lib/input/libinput.a \
    $(CIRCLEHOME)/lib/sound/libsound.a \
    $(CIRCLEHOME)/addon/fatfs/libfatfs.a \
    $(CIRCLEHOME)/lib/fs/libfs.a \
    $(CIRCLEHOME)/lib/sched/libsched.a $(CIRCLEHOME)/lib/libcircle.a
-include $(DEPS)

# Preserve hardware-tested startup/display code generation in both variants.
# Release audio rendering and subsequent control code remain optimized.
main.o boot.o sh1106device.o: OPTIMIZE = -Og
$(OBJS): $(SOURCE_DIR)/Makefile
