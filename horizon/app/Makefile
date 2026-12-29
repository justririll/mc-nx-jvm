#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# ROMFS is the directory containing data to be added to RomFS, relative to the Makefile (Optional)
#
# NO_ICON: if set to anything, do not use icon.
# NO_NACP: if set to anything, no .nacp file is generated.
# APP_TITLE is the name of the app stored in the .nacp file (Optional)
# APP_AUTHOR is the author of the app stored in the .nacp file (Optional)
# APP_VERSION is the version of the app stored in the .nacp file (Optional)
# APP_TITLEID is the titleID of the app stored in the .nacp file (Optional)
# ICON is the filename of the icon (.jpg), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.jpg
#     - icon.jpg
#     - <libnx folder>/default_icon.jpg
#
# CONFIG_JSON is the filename of the NPDM config file (.json), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.json
#     - config.json
#   If a JSON file is provided or autodetected, an ExeFS PFS0 (.nsp) is built instead
#   of a homebrew executable (.nro). This is intended to be used for sysmodules.
#   NACP building is skipped as well.
#---------------------------------------------------------------------------------
TARGET		:=	$(if $(NAME),$(NAME),$(notdir $(CURDIR)))
APP_TITLE	:=	$(if $(TITLE),$(TITLE),$(TARGET))
APP_AUTHOR	:=	etonedemid
BUILD		:=	build
SOURCES		:=	../lxnx
DATA		:=	data
INCLUDES	:=	include
ROMFS		:=	build/romfs
MODULES_FILE	?=	$(abspath $(TOPDIR)/../../modules)
MODULES_SIZE	:=	140991672
MODULES_SHA256	:=	3e995dd92e6269ee5c6880615eeaaf13a92eb448a53b773f0f3be8cad35db30b
JRE_DIR		?=	$(abspath $(TOPDIR)/../../switch-release/mc/jre)

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
DEFINES	:=	-DLX_ROOT='"sdmc:/mc"'
ARCH	:=	-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS	:=	-g -Wall -O2 -Wno-unused-function -ffunction-sections -fdata-sections \
			$(ARCH) $(DEFINES)

CFLAGS	+=	$(INCLUDE) -D__SWITCH__ $(EXTRA_CFLAGS)

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	$(EXTRA_LDFLAGS) -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

RENDERPEARL_DIR	?=	/home/kirill/HDD/renderpearl-switch-build/install
ifneq ($(wildcard $(RENDERPEARL_DIR)/include),)
CFLAGS	+=	-I$(RENDERPEARL_DIR)/include
endif
RENDERPEARL_LIBS := -Wl,--start-group $(RENDERPEARL_DIR)/lib/libshaderc_combined.a $(RENDERPEARL_DIR)/lib/libspirv-cross-c.a $(RENDERPEARL_DIR)/lib/libspirv-cross-glsl.a $(RENDERPEARL_DIR)/lib/libspirv-cross-reflect.a $(RENDERPEARL_DIR)/lib/libspirv-cross-core.a $(RENDERPEARL_DIR)/lib/libspirv-cross-util.a -Wl,--end-group

GL_LIBS	?= -lEGL -lglapi -ldrm_nouveau
LAUNCHER_LIBS := -Wl,--start-group -lSDL2_ttf -lSDL2 -lharfbuzz -lfreetype -lbz2 -lpng16 -lcurl -ljansson -lmbedtls -lmbedx509 -lmbedcrypto -lz -Wl,--end-group
LIBS	:= $(J_OBJ) $(LAUNCHER_LIBS) $(if $(GL),$(GL_LIBS) $(RENDERPEARL_LIBS) -lstdc++ -lm) -lnx

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(LIBNX)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(filter-out fontconfig.properties,$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))) legacy152.bin preload.bin

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES_SRC	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES 	:=	$(OFILES_BIN) $(OFILES_SRC)
export HFILES_BIN	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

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

ifneq ($(ROMFS),)
	export NROFLAGS += --romfsdir=$(CURDIR)/$(ROMFS)
endif

.PHONY: $(BUILD) clean all modules-romfs jre-romfs deko3d-demo

#---------------------------------------------------------------------------------
all: $(BUILD)

deko3d-demo:
	@$(MAKE) -C $(CURDIR)/../deko3d

jre-romfs:
	@if [ ! -d "$(JRE_DIR)" ] || [ ! -f "$(JRE_DIR)/conf/security/java.security" ] || [ ! -f "$(JRE_DIR)/lib/tzdb.dat" ] || [ ! -f "$(JRE_DIR)/lib/jvm.cfg" ]; then \
		echo "ERROR: JRE support files not found under $(JRE_DIR)"; \
		echo "Need conf/security/java.security, lib/tzdb.dat, and lib/jvm.cfg (set JRE_DIR=<path>)."; \
		exit 1; \
	fi
	@set -e; \
	dest="$(BUILD)/romfs/jre"; \
	required="conf/security/java.security conf/logging.properties conf/net.properties conf/sound.properties conf/jaxp.properties conf/jaxp-strict.properties.template conf/management/management.properties conf/management/jmxremote.access conf/management/jmxremote.password.template conf/sdp/sdp.conf.template conf/security/policy/README.txt conf/security/policy/unlimited/default_local.policy conf/security/policy/unlimited/default_US_export.policy conf/security/policy/limited/default_local.policy conf/security/policy/limited/default_US_export.policy conf/security/policy/limited/exempt_local.policy lib/tzdb.dat lib/jvm.cfg"; \
	for rel in $$required; do \
		if [ ! -f "$(JRE_DIR)/$$rel" ]; then \
			echo "ERROR: missing JRE support file: $(JRE_DIR)/$$rel"; \
			exit 1; \
		fi; \
		mkdir -p "$$dest/$$(dirname "$$rel")"; \
		cp -fL "$(JRE_DIR)/$$rel" "$$dest/$$rel"; \
	done; \
	mkdir -p "$(CURDIR)/$(ROMFS)/jre/lib/fonts"; \
	cp -f "$(TOPDIR)/data/fontconfig.properties" "$(CURDIR)/$(ROMFS)/jre/lib/fontconfig.properties"; \
	cp -f "$(TOPDIR)/data/font.bin" "$(CURDIR)/$(ROMFS)/jre/lib/fonts/fallback.ttf"; \
	cacerts=""; \
	if [ -f "$(JRE_DIR)/lib/security/cacerts" ]; then cacerts="$(JRE_DIR)/lib/security/cacerts"; \
	elif [ -e "/etc/ssl/certs/java/cacerts" ]; then cacerts="/etc/ssl/certs/java/cacerts"; fi; \
	if [ -n "$cacerts" ]; then \
		mkdir -p "$$dest/lib/security"; \
		cp -fL "$$cacerts" "$$dest/lib/security/cacerts"; \
	else \
		echo "WARNING: no cacerts source found; skipping JRE cacerts"; \
	fi; \
	echo "Packaged JRE support files from $(JRE_DIR)"

modules-romfs: jre-romfs
	@if [ ! -f "$(MODULES_FILE)" ]; then \
		echo "ERROR: JDK modules image not found: $(MODULES_FILE)"; \
		echo "Place a matching OpenJDK 25 lib/modules image there or set MODULES_FILE=<path>."; \
		echo "See README.md (Building / Offline NRO installation) for how to generate it."; \
		exit 1; \
	fi
	@actual_size=$$(wc -c < "$(MODULES_FILE)" | tr -d ' '); \
	actual_sha=$$(sha256sum "$(MODULES_FILE)" | awk '{print $$1}'); \
	if [ "$$actual_size" != "$(MODULES_SIZE)" ] || [ "$$actual_sha" != "$(MODULES_SHA256)" ]; then \
		echo "ERROR: JDK modules image does not match the known OpenJDK 25 image"; \
		echo "  file: $(MODULES_FILE)"; \
		echo "  size: $$actual_size (expected $(MODULES_SIZE))"; \
		echo "  sha256: $$actual_sha (expected $(MODULES_SHA256))"; \
		exit 1; \
	fi
	@stamp_file="$(BUILD)/.modules-stamp"; \
	if [ -f "$$stamp_file" ] && [ -f "$(BUILD)/romfs/modules" ] && [ -f "$(BUILD)/modules_meta.h" ] && \
	   [ "$$(cat "$$stamp_file")" = "$(MODULES_SHA256) $(MODULES_SIZE)" ]; then \
		:; \
	else \
		mkdir -p "$(BUILD)/romfs"; \
		cp "$(MODULES_FILE)" "$(BUILD)/romfs/modules.tmp"; \
		cmp -s "$(MODULES_FILE)" "$(BUILD)/romfs/modules.tmp" || { echo "ERROR: copied modules payload differs from input"; rm -f "$(BUILD)/romfs/modules.tmp"; exit 1; }; \
		mv -f "$(BUILD)/romfs/modules.tmp" "$(BUILD)/romfs/modules"; \
		printf '#define LX_BUILTIN_MODULES_SIZE %sLL\n#define LX_BUILTIN_MODULES_SHA256 "%s"\n' "$(MODULES_SIZE)" "$(MODULES_SHA256)" > "$(BUILD)/modules_meta.h.tmp"; \
		mv -f "$(BUILD)/modules_meta.h.tmp" "$(BUILD)/modules_meta.h"; \
		printf '%s %s\n' "$(MODULES_SHA256)" "$(MODULES_SIZE)" > "$$stamp_file"; \
		echo "Packaged verified JDK modules payload ($(MODULES_SIZE) bytes, $(MODULES_SHA256))"; \
	fi

$(BUILD): modules-romfs
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
ifeq ($(strip $(APP_JSON)),)
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
else
	@rm -fr $(BUILD) $(TARGET).nsp $(TARGET).nso $(TARGET).npdm $(TARGET).elf
endif


#---------------------------------------------------------------------------------
else
.PHONY:	all

DEPENDS	:=	$(OFILES:.o=.d)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
ifeq ($(strip $(APP_JSON)),)

all	:	$(OUTPUT).nro

ifeq ($(strip $(NO_NACP)),)
$(OUTPUT).nro	:	$(OUTPUT).elf $(OUTPUT).nacp
else
$(OUTPUT).nro	:	$(OUTPUT).elf
endif

else

all	:	$(OUTPUT).nsp

$(OUTPUT).nsp	:	$(OUTPUT).nso $(OUTPUT).npdm

$(OUTPUT).nso	:	$(OUTPUT).elf

endif

$(OUTPUT).elf	:	$(OFILES)

$(OFILES_SRC)	: $(HFILES_BIN)
lx_modules.o	: $(CURDIR)/modules_meta.h

LEGACY_SRC := $(TOPDIR)/../legacy
legacy152.bin: $(LEGACY_SRC)/build.sh $(shell find $(LEGACY_SRC)/src -name '*.java')
	@echo "Building Minecraft 1.5.2 compatibility jar"
	@$(LEGACY_SRC)/build.sh $@

PRELOAD_SRC := $(TOPDIR)/../preload
preload.bin: $(PRELOAD_SRC)/build.sh $(PRELOAD_SRC)/src/net/mcnx/Preload.java
	@echo "Building LWJGL3 native preload jar"
	@$(PRELOAD_SRC)/build.sh $@

#---------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
