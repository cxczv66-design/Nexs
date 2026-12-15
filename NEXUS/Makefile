#---------------------------------------------------------------------------------
# NEXUS — PlayStation 3 Homebrew Makefile (PSL1GHT / PS3DEV + Host Test Suite)
#---------------------------------------------------------------------------------

.SUFFIXES:
.DEFAULT_GOAL := all

TARGET      := NEXUS
BUILD       := build
SOURCES     := source \
               source/core \
               source/graphics \
               source/font \
               source/image \
               source/theme \
               source/ui \
               source/navigation \
               source/localization \
               source/storage \
               source/network \
               source/compatibility \
               modules/dashboard \
               modules/game_library \
               modules/system_center \
               modules/store \
               modules/free_play \
               modules/pkg_center
INCLUDES    := source modules
DATA        :=

TITLE       := NEXUS
APPID       := NEXUS0001
CONTENTID   := UP0001-NEXUS0001_00-0000000000000001
PKGFILES    := release_pkg

#---------------------------------------------------------------------------------
# Host Unit Test Target (Runs natively on Linux/macOS without PS3DEV toolchain)
#---------------------------------------------------------------------------------
HOST_CXX      := g++
HOST_CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD -Isource -Imodules
HOST_LDFLAGS  := -pthread
HOST_SRCS     := \
	source/core/nexus_error.cpp \
	source/core/nexus_config.cpp \
	source/core/nexus_engine.cpp \
	source/compatibility/compat_layer.cpp \
	source/storage/storage_engine.cpp \
	source/network/network_engine.cpp \
	source/network/download_job.cpp \
	source/localization/json_reader.cpp \
	source/localization/arabic_shaper.cpp \
	source/localization/localization_engine.cpp \
	source/graphics/font_atlas.cpp \
	source/graphics/graphics_engine.cpp \
	source/font/font_engine.cpp \
	source/image/image_loader.cpp \
	source/theme/theme_engine.cpp \
	source/ui/ui_renderer.cpp \
	source/navigation/pad_input.cpp \
	source/navigation/navigation_engine.cpp \
	modules/game_library/param_sfo.cpp \
	modules/game_library/game_library.cpp \
	modules/system_center/system_center.cpp \
	modules/store/catalog_provider.cpp \
	modules/store/store_module.cpp \
	modules/free_play/free_play_module.cpp \
	modules/pkg_center/pkg_parser.cpp \
	modules/pkg_center/pkg_center_module.cpp \
	modules/dashboard/dashboard_module.cpp \
	tests/test_main.cpp

.PHONY: test-host clean-host
test-host:
	@mkdir -p $(BUILD)
	$(HOST_CXX) $(HOST_CXXFLAGS) $(HOST_SRCS) $(HOST_LDFLAGS) -o $(BUILD)/nexus_host_tests
	./$(BUILD)/nexus_host_tests

clean-host:
	rm -f $(BUILD)/nexus_host_tests

#---------------------------------------------------------------------------------
# PS3 PSL1GHT Build Rules (Skipped when running test-host)
#---------------------------------------------------------------------------------
ifneq ($(MAKECMDGOALS),test-host)
ifneq ($(MAKECMDGOALS),clean-host)

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path to>/ps3dev")
endif

export TOPDIR := $(or $(TOPDIR),$(CURDIR))

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT  := $(TOPDIR)/$(BUILD)/$(TARGET)
export DEPSDIR := $(TOPDIR)/$(BUILD)
export VPATH   := $(foreach dir,$(SOURCES),$(TOPDIR)/$(dir))
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(TOPDIR)/$(dir))

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(TOPDIR)/$(dir)/*.c)))
CXXFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(TOPDIR)/$(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(TOPDIR)/$(dir)/*.S)))

export CFILES
export CXXFILES
export SFILES
export OFILES := $(CFILES:.c=.o) $(CXXFILES:.cpp=.o) $(SFILES:.S=.o)

.PHONY: all pkg release clean $(BUILD)

all: $(BUILD)

$(BUILD):
	@mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(TOPDIR)/Makefile all

pkg: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(TOPDIR)/Makefile pkg

release: pkg
	@mkdir -p $(TOPDIR)/release
	@for f in \
		"$(TOPDIR)/$(BUILD)/$(TARGET).elf" \
		"$(TOPDIR)/$(BUILD)/$(TARGET).self" \
		"$(TOPDIR)/$(BUILD)/$(TARGET).pkg" \
		"$(TOPDIR)/$(BUILD)/$(PKGFILES)/ICON0.PNG" \
		"$(TOPDIR)/$(BUILD)/$(PKGFILES)/PARAM.SFO"; do \
		if [ ! -s "$$f" ]; then \
			echo "[ERROR] Missing or empty release artifact: $$f" >&2; \
			exit 1; \
		fi; \
	done
	@cp "$(TOPDIR)/$(BUILD)/$(TARGET).elf" "$(TOPDIR)/release/$(TARGET).elf"
	@cp "$(TOPDIR)/$(BUILD)/$(TARGET).self" "$(TOPDIR)/release/$(TARGET).self"
	@cp "$(TOPDIR)/$(BUILD)/$(TARGET).pkg" "$(TOPDIR)/release/$(TARGET).pkg"
	@cp "$(TOPDIR)/$(BUILD)/$(PKGFILES)/ICON0.PNG" "$(TOPDIR)/release/ICON0.PNG"
	@cp "$(TOPDIR)/$(BUILD)/$(PKGFILES)/PARAM.SFO" "$(TOPDIR)/release/PARAM.SFO"
	@(cd "$(TOPDIR)/release" && sha256sum $(TARGET).pkg $(TARGET).elf $(TARGET).self ICON0.PNG PARAM.SFO > SHA256SUMS.txt)
	@echo "[RELEASE] Staged native PS3 artifacts into $(TOPDIR)/release/"

clean:
	@echo "[CLEAN] $(BUILD)"
	@rm -rf $(BUILD)

else

include $(PSL1GHT)/ppu_rules

# Auto-detect PPU portlibs across PS3DEV/PSL1GHT container layouts
PORTLIBS_PPU   := $(firstword $(wildcard $(PORTLIBS_PPU) $(PORTLIBS) $(PS3DEV)/portlibs/ppu $(PSL1GHT)/portlibs/ppu))
PORTLIB_CFLAGS :=
PORTLIB_LIBS   :=
PORTLIB_INC    :=
PORTLIB_LIB    :=
NEEDS_ZLIB     :=

ifneq ($(strip $(PORTLIBS_PPU)),)
PORTLIB_INC    := -I$(PORTLIBS_PPU)/include
PORTLIB_LIB    := -L$(PORTLIBS_PPU)/lib

ifneq ($(wildcard $(PORTLIBS_PPU)/include/ft2build.h),)
PORTLIB_CFLAGS += -DNEXUS_HAS_FREETYPE -I$(PORTLIBS_PPU)/include/freetype2
PORTLIB_LIBS   += -lfreetype
NEEDS_ZLIB     := 1
endif

ifneq ($(wildcard $(PORTLIBS_PPU)/include/png.h),)
PORTLIB_CFLAGS += -DNEXUS_HAS_LIBPNG
ifneq ($(wildcard $(PORTLIBS_PPU)/lib/libpng16.a),)
PORTLIB_LIBS   += -lpng16
else
PORTLIB_LIBS   += -lpng
endif
NEEDS_ZLIB     := 1
endif

ifneq ($(wildcard $(PORTLIBS_PPU)/include/curl/curl.h),)
PORTLIB_CFLAGS += -DNEXUS_HAS_CURL
PORTLIB_LIBS   += -lcurl
ifneq ($(wildcard $(PORTLIBS_PPU)/lib/libmbedtls.a),)
PORTLIB_LIBS   += -lmbedtls -lmbedx509 -lmbedcrypto
else ifneq ($(wildcard $(PORTLIBS_PPU)/lib/libpolarssl.a),)
PORTLIB_LIBS   += -lpolarssl
else ifneq ($(wildcard $(PORTLIBS_PPU)/lib/libwolfssl.a),)
PORTLIB_LIBS   += -lwolfssl
else ifneq ($(wildcard $(PORTLIBS_PPU)/lib/libssl.a),)
PORTLIB_LIBS   += -lssl -lcrypto
endif
NEEDS_ZLIB     := 1
endif

ifneq ($(wildcard $(PORTLIBS_PPU)/lib/libbz2.a),)
PORTLIB_LIBS   += -lbz2
endif

ifdef NEEDS_ZLIB
PORTLIB_LIBS   += -lz
endif
endif

# Detect supported GNU C++ standard on the installed ppu-g++ (avoids __STRICT_ANSI__ hiding C99 stdio in Newlib)
CXX_STD_FLAG := $(shell printf '\043include <cstdio>\n\043include <string>\nint main(){return 0;}\n' | $(CXX) -std=gnu++17 -D_GNU_SOURCE $(CXXFLAGS_INIT) -x c++ - -fsyntax-only >/dev/null 2>&1 && echo -std=gnu++17 || ( printf '\043include <cstdio>\n\043include <string>\nint main(){return 0;}\n' | $(CXX) -std=gnu++14 -D_GNU_SOURCE $(CXXFLAGS_INIT) -x c++ - -fsyntax-only >/dev/null 2>&1 && echo -std=gnu++14 || echo -std=gnu++11 ))

export LD := $(CXX)

export INCLUDE := $(INCLUDE) \
                  $(LIBPSL1GHT_INC) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  $(PORTLIB_INC) \
                  -I$(TOPDIR)/$(BUILD)

CFLAGS   := -g -O2 -Wall -Wextra -D_GNU_SOURCE $(MACHDEP) $(INCLUDE) $(PORTLIB_CFLAGS)
CXXFLAGS := -g -O2 -Wall -Wextra $(CXX_STD_FLAG) -D_GNU_SOURCE -fno-exceptions -fno-rtti $(CXXFLAGS_INIT) $(MACHDEP) $(INCLUDE) $(PORTLIB_CFLAGS)
LDFLAGS  := $(MACHDEP) $(LIBPSL1GHT_LIB) $(PORTLIB_LIB) -Wl,-Map,$(notdir $@).map

LIBS     := -Wl,--start-group $(PORTLIB_LIBS) -lrsx -lgcm_sys -lnet -lnetctl -lio -lsysutil -lsysmodule -lrt -llv2 -lm -Wl,--end-group

STRIP_BIN    := $(or $(STRIP),ppu-strip)
SPRX_BIN     := $(or $(SPRX),sprxlinker)
SELF_BIN     := $(or $(SELF),make_self)
FSELF_BIN    := $(or $(FSELF),fself)
NPDRM_BIN    := $(or $(SELF_NPDRM),make_self_npdrm)
SFO_BIN      := $(or $(SFO),sfo.py)
PKG_BIN      := $(or $(PKG),pkg.py)
SFO_TEMPLATE := $(if $(wildcard $(TOPDIR)/config/sfo.xml),$(TOPDIR)/config/sfo.xml,$(if $(SFOXML),$(SFOXML),$(PSL1GHT)/bin/sfo.xml))

.PHONY: all pkg

all: $(OUTPUT).self

$(OUTPUT).elf: $(OFILES)

$(OUTPUT).stripped.elf: $(OUTPUT).elf
	@echo "[PREP] $< -> $@"
	@cp "$<" "$@"
	@if command -v $(word 1,$(SPRX_BIN)) >/dev/null 2>&1; then $(SPRX_BIN) "$@"; fi
	@$(STRIP_BIN) "$@"

$(OUTPUT).self: $(OUTPUT).stripped.elf
	@echo "[SELF] $< -> $@"
	@if command -v $(word 1,$(SELF_BIN)) >/dev/null 2>&1; then \
		$(SELF_BIN) "$<" "$@"; \
	else \
		$(FSELF_BIN) "$<" "$@"; \
	fi

pkg: $(OUTPUT).self $(OUTPUT).stripped.elf
	@rm -rf "$(TOPDIR)/$(BUILD)/$(PKGFILES)"
	@mkdir -p "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/localization"
	@mkdir -p "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/config"
	@mkdir -p "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/assets/fonts"
	@mkdir -p "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/assets/covers"
	@mkdir -p "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/assets/catalog"
	$(NPDRM_BIN) "$(OUTPUT).stripped.elf" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/EBOOT.BIN" "$(CONTENTID)"
	cp "$(TOPDIR)/assets/icons/ICON0.PNG" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/ICON0.PNG"
	cp "$(TOPDIR)/localization/en.json" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/localization/"
	cp "$(TOPDIR)/localization/ar.json" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/localization/"
	cp "$(TOPDIR)/config/nexus.default.cfg" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/config/"
	@if ls "$(TOPDIR)"/assets/catalog/*.json >/dev/null 2>&1; then cp "$(TOPDIR)"/assets/catalog/*.json "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/assets/catalog/"; fi
	@if ls "$(TOPDIR)"/assets/fonts/*.ttf >/dev/null 2>&1; then cp "$(TOPDIR)"/assets/fonts/*.ttf "$(TOPDIR)/$(BUILD)/$(PKGFILES)/USRDIR/assets/fonts/"; fi
	$(SFO_BIN) --title "$(TITLE)" --appid "$(APPID)" -f "$(SFO_TEMPLATE)" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/PARAM.SFO"
	$(PKG_BIN) --contentid "$(CONTENTID)" "$(TOPDIR)/$(BUILD)/$(PKGFILES)/" "$(TOPDIR)/$(BUILD)/$(TARGET).pkg"
	@echo "[PKG] Created $(TOPDIR)/$(BUILD)/$(TARGET).pkg"

endif
endif
endif
