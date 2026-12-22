# Xylem-specific Makefile
# Cross-compiles SDLReader for Leaf 1.0 on Xylem (mlp1-xylem, rgdsplus-xylem).
# Uses the aarch64-buildroot-linux-gnu toolchain in xylem-toolchain via Docker.
# Static dependencies (MuPDF, libarchive, libwebp, bzip2, xz, lz4, zstd, Nuklear)
# are board-independent and built once under ports/xylem/.

# Determine base path
ifneq ($(wildcard ../../src),)
  BASE_PATH := .
  WORKSPACE_PATH := ../..
else
  BASE_PATH := ports/xylem
  WORKSPACE_PATH := .
endif

XYLEM_PLATFORM ?= mlp1-xylem

ifeq ($(XYLEM_PLATFORM),mlp1-xylem)
  BOARD_DEFINE := PLATFORM_MLP1
else ifeq ($(XYLEM_PLATFORM),rgdsplus-xylem)
  BOARD_DEFINE := PLATFORM_RGDSPLUS
else
  $(error Unsupported XYLEM_PLATFORM '$(XYLEM_PLATFORM)'; choose mlp1-xylem or rgdsplus-xylem)
endif

# Toolchain configuration (resolved via TOOLCHAIN_DIR exported by the container)
TOOLCHAIN_DIR ?= /opt/xylem-toolchain
CROSS_TRIPLE ?= aarch64-buildroot-linux-gnu
CROSS_COMPILE ?= $(CROSS_TRIPLE)-
PKG_CONFIG ?= pkg-config
SYSROOT ?= $(TOOLCHAIN_DIR)/$(CROSS_TRIPLE)/sysroot

MLP1_BUILD_PROFILE ?= size
-include $(TOOLCHAIN_DIR)/umrk/mlp1-build-flags.mk

UMRK_MLP1_PROFILE_CXXFLAGS ?= -Os -mcpu=cortex-a55 -mtune=cortex-a55 -ffunction-sections -fdata-sections -DNDEBUG
UMRK_MLP1_PROFILE_LDFLAGS ?= -Wl,--gc-sections

ifeq ($(origin CC),default)
  CC := $(CROSS_COMPILE)gcc
endif
ifeq ($(origin CXX),default)
  CXX := $(CROSS_COMPILE)g++
endif
ifeq ($(origin AR),default)
  AR := $(CROSS_COMPILE)ar
endif
RANLIB ?= $(CROSS_COMPILE)ranlib

# Compiler and flags
CXXFLAGS = -MMD -MP -std=c++17 -Wall -Wextra $(UMRK_MLP1_PROFILE_CXXFLAGS) \
            -DPLATFORM_XYLEM -D$(BOARD_DEFINE) \
            -I$(WORKSPACE_PATH)/src -I$(WORKSPACE_PATH)/include -I$(BASE_PATH)/mupdf/include \
            -I$(BASE_PATH)/nuklear-xylem -I$(BASE_PATH)/nuklear-xylem/demo/sdl_renderer \
            -I$(LIBARCHIVE_PREFIX)/include -I$(WEBP_PREFIX)/include -D_REENTRANT \
            $(shell $(PKG_CONFIG) --cflags sdl2 SDL2_ttf)

# Source directories
SRC_DIR = $(WORKSPACE_PATH)/src
CLI_DIR = $(WORKSPACE_PATH)/cli

# Output locations
BUILD_DIR := $(WORKSPACE_PATH)/build/$(XYLEM_PLATFORM)
TARGET    := $(BUILD_DIR)/sdl_reader_cli

# Source files: shared src/ and cli/ without any PowerHandler (Leaf owns power on Xylem)
SRC_FILES = $(filter-out $(SRC_DIR)/power_handler.cpp, $(wildcard $(SRC_DIR)/*.cpp))
SRCS = $(SRC_FILES) $(wildcard $(CLI_DIR)/*.cpp)

OBJS = $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(filter $(SRC_DIR)/%,$(SRCS))) \
       $(patsubst $(CLI_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(filter $(CLI_DIR)/%,$(SRCS)))

# Path to minimal libarchive static library (workspace-relative prefix for Buildroot wrapper)
LIBARCHIVE_PREFIX := $(abspath $(BASE_PATH)/libarchive-install)
LIBARCHIVE_MINIMAL := $(LIBARCHIVE_PREFIX)/lib/libarchive.a
LIBARCHIVE_VERSION := 3.7.2
LIBARCHIVE_SRC_DIR := libarchive-$(LIBARCHIVE_VERSION)
LIBARCHIVE_TARBALL := libarchive-$(LIBARCHIVE_VERSION).tar.gz
LIBARCHIVE_URL := https://www.libarchive.org/downloads/$(LIBARCHIVE_TARBALL)

# Static compression libraries for libarchive format parity.
# Built static so the binary never dynamically links PortMaster-floor-only libs (like libzstd).
BZIP2_VERSION := 1.0.8
BZIP2_SRC_DIR := bzip2-$(BZIP2_VERSION)
BZIP2_URL := https://sourceware.org/pub/bzip2/bzip2-$(BZIP2_VERSION).tar.gz
BZIP2_PREFIX := $(abspath $(BASE_PATH)/bzip2-install)
BZIP2_LIB := $(BZIP2_PREFIX)/lib/libbz2.a

XZ_VERSION := 5.4.6
XZ_SRC_DIR := xz-$(XZ_VERSION)
XZ_URL := https://github.com/tukaani-project/xz/releases/download/v$(XZ_VERSION)/xz-$(XZ_VERSION).tar.gz
XZ_PREFIX := $(abspath $(BASE_PATH)/xz-install)
XZ_LIB := $(XZ_PREFIX)/lib/liblzma.a

LZ4_VERSION := 1.9.4
LZ4_SRC_DIR := lz4-$(LZ4_VERSION)
LZ4_URL := https://github.com/lz4/lz4/releases/download/v$(LZ4_VERSION)/lz4-$(LZ4_VERSION).tar.gz
LZ4_PREFIX := $(abspath $(BASE_PATH)/lz4-install)
LZ4_LIB := $(LZ4_PREFIX)/lib/liblz4.a

ZSTD_VERSION := 1.5.6
ZSTD_SRC_DIR := zstd-$(ZSTD_VERSION)
ZSTD_URL := https://github.com/facebook/zstd/releases/download/v$(ZSTD_VERSION)/zstd-$(ZSTD_VERSION).tar.gz
ZSTD_PREFIX := $(abspath $(BASE_PATH)/zstd-install)
ZSTD_LIB := $(ZSTD_PREFIX)/lib/libzstd.a

COMP_CPPFLAGS := -I$(BZIP2_PREFIX)/include -I$(XZ_PREFIX)/include -I$(LZ4_PREFIX)/include -I$(ZSTD_PREFIX)/include
COMP_LDFLAGS := -L$(BZIP2_PREFIX)/lib -L$(XZ_PREFIX)/lib -L$(LZ4_PREFIX)/lib -L$(ZSTD_PREFIX)/lib

# WebP (static build for MuPDF)
WEBP_VERSION := 1.3.2
WEBP_SRC_DIR := libwebp-$(WEBP_VERSION)
WEBP_TARBALL := libwebp-$(WEBP_VERSION).tar.gz
WEBP_URL := https://storage.googleapis.com/downloads.webmproject.org/releases/webp/$(WEBP_TARBALL)
WEBP_PREFIX := $(abspath $(BASE_PATH)/webp-install)
WEBP_LIB := $(WEBP_PREFIX)/lib/libwebp.a
WEBPDEMUX_LIB := $(WEBP_PREFIX)/lib/libwebpdemux.a
GUMBO_INCLUDE := $(abspath $(BASE_PATH)/mupdf/thirdparty/gumbo-parser/src)

# Libraries (link order matters).
# SDL2 and SDL2_ttf come from Xylem's sysroot via pkg-config and are provided by Xylem's rootfs.
# Pass exact .a paths for static archives so the linker never picks up shared sysroot copies.
LIBS := $(shell $(PKG_CONFIG) --libs sdl2 SDL2_ttf) \
  $(BASE_PATH)/mupdf/build/release/libmupdf.a \
  $(BASE_PATH)/mupdf/build/release/libmupdf-third.a \
  $(WEBPDEMUX_LIB) \
  $(WEBP_LIB) \
  $(LIBARCHIVE_MINIMAL) \
  $(BZIP2_LIB) \
  $(XZ_LIB) \
  $(LZ4_LIB) \
  $(ZSTD_LIB) \
  -lz -lm -lpthread -ldl

.PHONY: all clean build-mupdf setup-mupdf clean-mupdf build-libarchive clean-libarchive \
        build-webp clean-webp setup-nuklear clean-nuklear check-libarchive \
        build-bzip2 build-xz build-lz4 build-zstd build-comp clean-comp clean-all

# Default goal. What has to come before what is in the rules below, so this
# also works with make -j.
all: $(TARGET)

build-comp: $(BZIP2_LIB) $(XZ_LIB) $(LZ4_LIB) $(ZSTD_LIB)

check-libarchive:
	@if [ ! -f "$(LIBARCHIVE_MINIMAL)" ]; then \
		echo "ERROR: Minimal libarchive not found at $(LIBARCHIVE_MINIMAL)"; \
		echo "Run 'make build-libarchive' first or 'make all' to build everything"; \
		exit 1; \
	else \
		echo "Minimal libarchive found at $(LIBARCHIVE_MINIMAL)"; \
	fi

# Setup Nuklear GUI library (header-only)
setup-nuklear:
	@cd $(BASE_PATH) && \
	if [ ! -f "nuklear-xylem/nuklear.h" ] || [ ! -f "nuklear-xylem/demo/sdl_renderer/nuklear_sdl_renderer.h" ]; then \
		echo "Setting up Nuklear GUI library (v4.12.8) for Xylem..."; \
		rm -rf nuklear-xylem; \
		git clone --depth 1 --branch 4.12.8 https://github.com/Immediate-Mode-UI/Nuklear.git nuklear-xylem || { echo "Failed to clone Nuklear for Xylem"; exit 1; }; \
		test -f "nuklear-xylem/nuklear.h" && test -f "nuklear-xylem/demo/sdl_renderer/nuklear_sdl_renderer.h" || { echo "Nuklear checkout is incomplete for Xylem"; exit 1; }; \
		echo "Nuklear repository cloned for Xylem"; \
	else \
		echo "Nuklear repository already present for Xylem"; \
	fi

# Setup MuPDF repository (idempotent so the second board reuses built libs without recompiling)
setup-mupdf:
	@if [ ! -d "$(BASE_PATH)/mupdf" ]; then \
		echo "Cloning MuPDF repository (shallow clone for faster setup)..."; \
		git clone --depth 1 --branch 1.26.7 https://github.com/ArtifexSoftware/mupdf.git $(BASE_PATH)/mupdf; \
		echo "Downloading and applying WebP patch for enhanced image format support..."; \
		if [ ! -f $(BASE_PATH)/webp-upstream-697749.patch ]; then \
			if command -v curl >/dev/null 2>&1; then \
				curl -o $(BASE_PATH)/webp-upstream-697749.patch \
					https://raw.githubusercontent.com/koreader/koreader-base/30ddfa05d67a8db1118326141b02bb002e2e11c4/thirdparty/mupdf/webp-upstream-697749.patch; \
			elif command -v wget >/dev/null 2>&1; then \
				wget -O $(BASE_PATH)/webp-upstream-697749.patch \
					https://raw.githubusercontent.com/koreader/koreader-base/30ddfa05d67a8db1118326141b02bb002e2e11c4/thirdparty/mupdf/webp-upstream-697749.patch; \
			else \
				echo "Error: neither curl nor wget found"; exit 1; \
			fi; \
		fi; \
		cd $(BASE_PATH)/mupdf && patch -p1 < ../webp-upstream-697749.patch; \
	fi
	@TMP_USER_MAKE="$$(mktemp)"; \
	{ \
		echo "USE_LIBARCHIVE=yes"; \
		echo "HAVE_WEBP=yes"; \
		echo "XCFLAGS += -DHAVE_LIBARCHIVE -I$(LIBARCHIVE_PREFIX)/include"; \
		echo "XCFLAGS += -DHAVE_WEBP -I$(WEBP_PREFIX)/include"; \
		echo "SYS_LIBARCHIVE_CFLAGS := -I$(LIBARCHIVE_PREFIX)/include"; \
		echo "SYS_LIBARCHIVE_LIBS := -L$(LIBARCHIVE_PREFIX)/lib -larchive"; \
		echo "SYS_WEBP_CFLAGS := -I$(WEBP_PREFIX)/include"; \
		echo "SYS_WEBP_LIBS := -L$(WEBP_PREFIX)/lib -lwebp -lwebpdemux"; \
	} > "$$TMP_USER_MAKE"; \
	if [ ! -f "$(BASE_PATH)/mupdf/user.make" ] || ! cmp -s "$$TMP_USER_MAKE" "$(BASE_PATH)/mupdf/user.make"; then \
		echo "Setting up MuPDF user.make for CBR and WebP support..."; \
		mv "$$TMP_USER_MAKE" "$(BASE_PATH)/mupdf/user.make"; \
	else \
		rm -f "$$TMP_USER_MAKE"; \
	fi
	@if [ ! -d "$(BASE_PATH)/mupdf/thirdparty/freetype/include" ]; then \
		echo "Initializing minimal required submodules..."; \
		cd $(BASE_PATH)/mupdf && git submodule update --init --depth 1 thirdparty/freetype thirdparty/harfbuzz thirdparty/jbig2dec thirdparty/libjpeg thirdparty/openjpeg thirdparty/zlib thirdparty/lcms2 thirdparty/gumbo-parser; \
	fi
	@if grep -q -- '-std=c++20' "$(BASE_PATH)/mupdf/Makelists"; then \
		echo "Applying patches to disable barcode compilation when barcode=no..."; \
		sed -i 's/-std=c++20/-std=c++17/g' "$(BASE_PATH)/mupdf/Makelists"; \
	fi

# Build minimal libarchive (after the compression libs it links against)
build-libarchive: $(LIBARCHIVE_MINIMAL)

$(LIBARCHIVE_MINIMAL): $(BZIP2_LIB) $(XZ_LIB) $(LZ4_LIB) $(ZSTD_LIB)
	@echo "Building minimal libarchive without ICU dependencies..."
	@if [ ! -f "$(LIBARCHIVE_MINIMAL)" ]; then \
		echo "Minimal libarchive not found, building from source..."; \
		cd $(BASE_PATH) && \
		if [ ! -d "$(LIBARCHIVE_SRC_DIR)" ]; then \
			echo "Downloading libarchive $(LIBARCHIVE_VERSION)..."; \
			if command -v curl >/dev/null 2>&1; then \
				curl -L $(LIBARCHIVE_URL) | tar -xzf -; \
			else \
				wget -O - $(LIBARCHIVE_URL) | tar -xzf -; \
			fi; \
		fi && \
		cd $(LIBARCHIVE_SRC_DIR) && \
		echo "Configuring minimal libarchive build (includes RAR5 support)..."; \
		CPPFLAGS="$(COMP_CPPFLAGS)" LDFLAGS="$(COMP_LDFLAGS)" \
		./configure --host=$(CROSS_TRIPLE) --prefix=$(LIBARCHIVE_PREFIX) \
			--disable-shared --enable-static \
			--without-xml2 --without-expat \
			--without-iconv --without-libiconv-prefix \
			--without-nettle --without-openssl \
			--disable-bsdtar --disable-bsdcat --disable-bsdcpio \
			--disable-xattr --disable-acl \
			--with-zlib --with-bz2lib --with-lzma --with-lz4 --with-zstd \
			CC="$(CC)" AR="$(AR)" RANLIB="$(RANLIB)" && \
		echo "Compiling libarchive..." && \
		$(MAKE) -j$$(nproc) && \
		echo "Installing to $(LIBARCHIVE_PREFIX)..." && \
		$(MAKE) install && \
		echo "Minimal libarchive built successfully at $(LIBARCHIVE_MINIMAL)"; \
	else \
		echo "Minimal libarchive already exists at $(LIBARCHIVE_MINIMAL)"; \
	fi

# --- Compression libraries (static, -fPIC for linking into the PIE binary) ---

build-bzip2: $(BZIP2_LIB)

$(BZIP2_LIB):
	@echo "Building static libbz2 $(BZIP2_VERSION)..."
	@cd $(BASE_PATH) && \
	if [ ! -d "$(BZIP2_SRC_DIR)" ]; then \
		echo "Downloading bzip2 $(BZIP2_VERSION)..."; \
		curl -L $(BZIP2_URL) | tar -xzf -; \
	fi && \
	cd $(BZIP2_SRC_DIR) && \
	$(MAKE) libbz2.a CC="$(CC)" AR="$(AR)" RANLIB="$(RANLIB)" \
		CFLAGS="-fPIC -O2 -D_FILE_OFFSET_BITS=64" && \
	mkdir -p $(BZIP2_PREFIX)/lib $(BZIP2_PREFIX)/include && \
	cp -f libbz2.a $(BZIP2_PREFIX)/lib/ && \
	cp -f bzlib.h $(BZIP2_PREFIX)/include/

build-xz: $(XZ_LIB)

$(XZ_LIB):
	@echo "Building static liblzma $(XZ_VERSION)..."
	@cd $(BASE_PATH) && \
	if [ ! -d "$(XZ_SRC_DIR)" ]; then \
		echo "Downloading xz $(XZ_VERSION)..."; \
		curl -L $(XZ_URL) | tar -xzf -; \
	fi && \
	cd $(XZ_SRC_DIR) && \
	./configure --host=$(CROSS_TRIPLE) --prefix=$(XZ_PREFIX) \
		--disable-shared --enable-static --with-pic \
		--disable-xz --disable-xzdec --disable-lzmadec --disable-lzmainfo \
		--disable-lzma-links --disable-scripts --disable-doc --disable-nls \
		CC="$(CC)" CFLAGS="-fPIC -O2" && \
	$(MAKE) -j$$(nproc) && \
	$(MAKE) install

build-lz4: $(LZ4_LIB)

$(LZ4_LIB):
	@echo "Building static liblz4 $(LZ4_VERSION)..."
	@cd $(BASE_PATH) && \
	if [ ! -d "$(LZ4_SRC_DIR)" ]; then \
		echo "Downloading lz4 $(LZ4_VERSION)..."; \
		curl -L $(LZ4_URL) | tar -xzf -; \
	fi && \
	cd $(LZ4_SRC_DIR) && \
	$(MAKE) -C lib install prefix=$(LZ4_PREFIX) BUILD_SHARED=no BUILD_STATIC=yes \
		CC="$(CC)" AR="$(AR)" CFLAGS="-O3 -fPIC"

build-zstd: $(ZSTD_LIB)

$(ZSTD_LIB):
	@echo "Building static libzstd $(ZSTD_VERSION)..."
	@cd $(BASE_PATH) && \
	if [ ! -d "$(ZSTD_SRC_DIR)" ]; then \
		echo "Downloading zstd $(ZSTD_VERSION)..."; \
		curl -L $(ZSTD_URL) | tar -xzf -; \
	fi && \
	cd $(ZSTD_SRC_DIR) && \
	$(MAKE) -C lib install-static install-includes PREFIX=$(ZSTD_PREFIX) \
		CC="$(CC)" AR="$(AR)" CFLAGS="-O3 -fPIC"

# Build static libwebp
build-webp: $(WEBP_LIB)

$(WEBP_LIB):
	@echo "Building static libwebp $(WEBP_VERSION)..."
	@cd $(BASE_PATH) && \
	if [ ! -d "$(WEBP_SRC_DIR)" ]; then \
		echo "Downloading libwebp $(WEBP_VERSION)..."; \
		if command -v curl >/dev/null 2>&1; then \
			curl -L $(WEBP_URL) | tar -xzf -; \
		else \
			wget -O - $(WEBP_URL) | tar -xzf -; \
		fi; \
	fi && \
	cd $(WEBP_SRC_DIR) && \
	./configure --host=$(CROSS_TRIPLE) --prefix=$(WEBP_PREFIX) --disable-shared --enable-static \
		--disable-png --disable-jpeg --disable-tiff --disable-gif \
		--enable-libwebpdecoder --disable-libwebpextras \
		CC="$(CC)" CXX="$(CXX)" && \
	$(MAKE) -j$$(nproc) && \
	$(MAKE) install

# Build MuPDF
build-mupdf: setup-mupdf build-libarchive build-webp
	@echo "Building MuPDF with custom libarchive support for CBR/CBZ files, WebP support, and HTML engine..."
	@cd $(BASE_PATH)/mupdf && $(MAKE) libs \
		XCFLAGS="-D_GNU_SOURCE -DFZ_ENABLE_BARCODE=0 -DFZ_ENABLE_BROTLI=0 -DFZ_ENABLE_SVG=0 -DFZ_ENABLE_EXTRACT=0 -DFZ_ENABLE_DOCX_OUTPUT=0 -DFZ_ENABLE_JS=0 -DFZ_ENABLE_XPS=0 -DHAVE_LIBARCHIVE -DHAVE_WEBP -I$(WEBP_PREFIX)/include -I$(GUMBO_INCLUDE) -DTOFU_CJK_EXT" \
		XCXXFLAGS="-D_GNU_SOURCE -DFZ_ENABLE_BARCODE=0 -DFZ_ENABLE_BROTLI=0 -DFZ_ENABLE_SVG=0 -DFZ_ENABLE_EXTRACT=0 -DFZ_ENABLE_DOCX_OUTPUT=0 -DFZ_ENABLE_JS=0 -DFZ_ENABLE_XPS=0 -DHAVE_LIBARCHIVE -DHAVE_WEBP -I$(WEBP_PREFIX)/include -I$(GUMBO_INCLUDE) -DTOFU_CJK_EXT" \
		HAVE_LIBARCHIVE=yes \
		HAVE_WEBP=yes \
		mujs=no \
		tesseract=no \
		barcode=no \
		extract=no \
		svg=no \
		brotli=no \
		xps=no \
		USE_SYSTEM_LIBS=no \
		USE_SYSTEM_FREETYPE=no \
		USE_SYSTEM_HARFBUZZ=no \
		USE_SYSTEM_JBIG2DEC=no \
		USE_SYSTEM_LIBJPEG=no \
		USE_SYSTEM_OPENJPEG=no \
		USE_SYSTEM_ZLIB=no \
		USE_SYSTEM_BROTLI=no \
		USE_ZXINGCPP=no \
		USE_SYSTEM_LCMS2=no

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

# Link final binary (no RPATH: all dynamic deps come from Xylem's rootfs)
$(TARGET): $(OBJS) $(LIBARCHIVE_MINIMAL) | build-mupdf build-webp build-comp $(BUILD_DIR)
	@echo "Linking sdl_reader_cli ($(XYLEM_PLATFORM))..."
	$(CXX) $(OBJS) $(LIBS) $(UMRK_MLP1_PROFILE_LDFLAGS) -o $@
	@echo "Binary built successfully: $@"

# Every source may include these libraries' headers. Order only: they don't make
# an object out of date.
$(OBJS): | setup-nuklear setup-mupdf build-libarchive build-webp

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(CLI_DIR)/%.cpp | $(BUILD_DIR)
	@mkdir -p $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	@echo "Cleaning Xylem build artifacts..."
	rm -rf $(WORKSPACE_PATH)/build/mlp1-xylem/*.o $(WORKSPACE_PATH)/build/mlp1-xylem/*.d $(WORKSPACE_PATH)/build/mlp1-xylem/sdl_reader_cli
	rm -rf $(WORKSPACE_PATH)/build/rgdsplus-xylem/*.o $(WORKSPACE_PATH)/build/rgdsplus-xylem/*.d $(WORKSPACE_PATH)/build/rgdsplus-xylem/sdl_reader_cli

clean-mupdf:
	@echo "Cleaning MuPDF build..."
	@if [ -d "$(BASE_PATH)/mupdf" ]; then \
		cd $(BASE_PATH)/mupdf && $(MAKE) clean; \
	fi

clean-libarchive:
	@echo "Cleaning minimal libarchive..."
	@if [ -d "$(BASE_PATH)/$(LIBARCHIVE_SRC_DIR)" ]; then \
		cd $(BASE_PATH)/$(LIBARCHIVE_SRC_DIR) && make clean 2>/dev/null || true; \
	fi
	rm -rf $(LIBARCHIVE_PREFIX)

clean-webp:
	@echo "Cleaning libwebp..."
	rm -rf $(BASE_PATH)/$(WEBP_SRC_DIR) $(WEBP_PREFIX)

clean-nuklear:
	@echo "Removing Nuklear checkout..."
	rm -rf $(BASE_PATH)/nuklear-xylem

clean-comp:
	@echo "Cleaning compression libraries (bzip2/xz/lz4/zstd)..."
	rm -rf $(BZIP2_PREFIX) $(XZ_PREFIX) $(LZ4_PREFIX) $(ZSTD_PREFIX)
	rm -rf $(BASE_PATH)/$(BZIP2_SRC_DIR) $(BASE_PATH)/$(XZ_SRC_DIR) \
		$(BASE_PATH)/$(LZ4_SRC_DIR) $(BASE_PATH)/$(ZSTD_SRC_DIR)

clean-all: clean clean-mupdf clean-libarchive clean-comp clean-webp clean-nuklear
	@echo "Removing downloaded dependencies..."
	rm -rf $(BASE_PATH)/$(LIBARCHIVE_SRC_DIR)
	rm -rf $(BASE_PATH)/$(WEBP_SRC_DIR) $(WEBP_PREFIX)
	rm -rf $(BASE_PATH)/mupdf
	rm -f $(BASE_PATH)/webp-upstream-697749.patch
	@echo "Deep clean completed"

-include $(OBJS:.o=.d)
