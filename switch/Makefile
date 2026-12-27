# Chipisizer for the Nintendo Switch.  Needs devkitA64 and the packages switch-sdl2,
# switch-libvorbis, switch-flac and switch-libmodplug.  Output: chipisizer.nro
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := chipisizer
BUILD       := build
PORT        := ../src
# The PC build uses the same list.
SOURCE_LIST := $(shell tr -d '\r' < $(TOPDIR)/../sources.txt)
# Code of others, with its own warnings
OTHERS_LIST := $(shell tr -d '\r' < $(TOPDIR)/../third_party.txt)
DATA        :=
INCLUDES    := $(PORT) .
APP_TITLE   := Chipisizer
APP_AUTHOR  := sodasoba1
APP_VERSION := 1.7.1
ICON        := icon.jpg

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH    := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS  := -g -Wall -O3 -ffunction-sections $(ARCH) $(DEFINES)
CFLAGS  += -D__SWITCH__ -DRECCA_MORE_FORMATS $(INCLUDE) $(shell sdl2-config --cflags)

# hbloader gives the main thread a fixed 1 MiB stack, so large locals crash the
# NRO at run time.  Fail the build instead.
CXXFLAGS := $(CFLAGS) -std=c++17 -fno-rtti -fno-exceptions \
            -Werror=frame-larger-than=32768

# Keep the folders of the PC that builds this out of the program.
CFLAGS += -ffile-prefix-map=$(abspath $(TOPDIR)/..)/=
CXXFLAGS += -ffile-prefix-map=$(abspath $(TOPDIR)/..)/=

# Game_Music_Emu
CFLAGS   += -DBLARGG_LITTLE_ENDIAN=1
CXXFLAGS += -DVGM_YM2612_MAME -DBLARGG_LITTLE_ENDIAN=1

ASFLAGS := -g $(ARCH)
LDFLAGS  = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS    := -lvorbisfile -lvorbis -lFLAC -logg -lmodplug -lGLESv2 $(shell sdl2-config --libs)

#---------------------------------------------------------------------------------
# directories containing libraries: top level containing include and lib
#---------------------------------------------------------------------------------
LIBDIRS := $(PORTLIBS) $(LIBNX)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT := $(CURDIR)/$(TARGET)
export TOPDIR := $(CURDIR)

export VPATH := $(CURDIR) $(addprefix $(CURDIR)/$(PORT)/,$(sort $(dir $(SOURCE_LIST) $(OTHERS_LIST)))) \
                $(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES   := $(notdir $(filter %.c,$(OTHERS_LIST)))
CPPFILES := main.cpp console.cpp $(notdir $(SOURCE_LIST)) $(notdir $(filter %.cpp,$(OTHERS_LIST)))
SFILES   :=
BINFILES := $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

ifeq ($(strip $(CPPFILES)),)
export LD := $(CC)
else
export LD := $(CXX)
endif

export OFILES_BIN := $(addsuffix .o,$(BINFILES))
export OFILES_SRC := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES     := $(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN := $(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)

export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

ifeq ($(strip $(CONFIG_JSON)),)
	jsons := $(wildcard *.json)
ifneq (,$(findstring $(TARGET).json,$(jsons)))
		export APP_JSON := $(TOPDIR)/$(TARGET).json
	else
		ifneq (,$(findstring config.json,$(jsons)))
			export APP_JSON := $(TOPDIR)/config.json
		endif
	endif
else
	export APP_JSON := $(TOPDIR)/$(CONFIG_JSON)
endif

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.jpg)
	ifneq (,$(findstring $(TARGET).jpg,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).jpg
	else
		ifneq (,$(findstring icon.jpg,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.jpg
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_ICON)),)
	export NROFLAGS += --icon=$(APP_ICON)
endif

ifeq ($(strip $(NO_NACP)),)
	export NROFLAGS += --nacp=$(CURDIR)/$(TARGET).nacp
endif

ifneq ($(APP_TITLEID),)
	export NACPFLAGS += --titleid=$(APP_TITLEID)
endif

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
ifeq ($(strip $(APP_JSON)),)
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
else
	@rm -fr $(BUILD) $(TARGET).nsp $(TARGET).nso $(TARGET).npdm $(TARGET).elf
endif

#---------------------------------------------------------------------------------
else
.PHONY: all

DEPENDS := $(OFILES:.o=.d)

all: $(OUTPUT).nro

$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf: $(OFILES)
$(OFILES_SRC): $(HFILES_BIN)
$(patsubst %.cpp,%.o,$(patsubst %.c,%.o,$(notdir $(OTHERS_LIST)))): CFLAGS += -w -fno-strict-aliasing
$(patsubst %.cpp,%.o,$(patsubst %.c,%.o,$(notdir $(OTHERS_LIST)))): CXXFLAGS += -w -fno-strict-aliasing

-include $(DEPENDS)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
