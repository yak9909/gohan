.SUFFIXES:
.DEFAULT_GOAL := all

ifeq ($(strip $(DEVKITARM)),)
$(error DEVKITARM を devkitARM の場所に設定してください)
endif
include $(DEVKITARM)/3ds_rules

DEV ?= 0
LTO ?= 0
BUILD ?= build
ifeq ($(filter build build/%,$(BUILD)),)
$(error BUILD は build または build/ 以下にしてください)
endif
PYTHON ?= python
THREEGXTOOL ?= 3gxtool
# 配布物は本体に集約する。オブジェクトは別の版と混ぜない。
override OUT := $(shell $(PYTHON) tools/gohan_tools/output.py)
ifneq ($(.SHELLSTATUS),0)
$(error 配布先を確認できません)
endif
ifneq ($(words $(OUT)),1)
$(error 配布先には空白を含まないパスを使ってください)
endif
# 設定を切り替えても古いオブジェクトを再利用しない。
OBJDIR := $(BUILD)/plugin-dev$(DEV)-lto$(LTO)
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -marm
GEN := $(BUILD)/gen
CPPFLAGS := -D__3DS__ -Isrc -I$(GEN) -isystem third_party/libctrpf/include -isystem $(CTRULIB)/include
CFLAGS := $(ARCH) -Os -Wall -Wextra -ffunction-sections -fdata-sections -mword-relocations
CXXFLAGS := $(CFLAGS) -std=gnu++20 -fno-rtti -fno-exceptions
LDFLAGS := $(ARCH) -Os -T plugin/3gx.ld -Wl,--gc-sections,-Map,$(BUILD)/gohan.map
ifeq ($(DEV),1)
CPPFLAGS += -DGOHAN_DEV=1
endif
ifeq ($(LTO),1)
CFLAGS += -flto
CXXFLAGS += -flto
LDFLAGS += -flto
endif
CPP_SOURCES := $(shell find src -type f -name '*.cpp' | LC_ALL=C sort)
C_SOURCES := $(shell find src -type f -name '*.c' | LC_ALL=C sort)
ASM_SOURCES := $(shell find src -type f -name '*.S' | LC_ALL=C sort)
ASM_RAW_SOURCES := $(shell find src -type f -name '*.s' | LC_ALL=C sort)
# make が spec から作る C++（メニューの表）。
GEN_SOURCES := $(GEN)/menu_table.cpp
OBJECTS := $(addprefix $(OBJDIR)/,$(CPP_SOURCES:.cpp=.o) $(GEN_SOURCES:.cpp=.o) $(C_SOURCES:.c=.o) $(ASM_SOURCES:.S=.o) $(ASM_RAW_SOURCES:.s=.o))
LIBRARY := build/libctrpf/libctrpf.a
FONT_HEADER := $(GEN)/font_atlas.hpp
FONT_INPUTS := third_party/fonts/misaki/misaki_gothic_2nd.bdf third_party/fonts/pixelmplus/mplus_j10r-iso-W5.bdf
FONT_CODEGEN := tools/gohan_tools/codegen/font_atlas.py
UI_HEADERS := $(GEN)/ui_values.hpp $(GEN)/ui_parts.hpp $(GEN)/ui_atlas.hpp
UI_CODEGEN := tools/gohan_tools/codegen/ui.py tools/gohan_tools/codegen/ui_shapes.py

.PHONY: all libctrpf clean FORCE host-test
all: $(OUT)/gohan.3gx

libctrpf:
	@$(MAKE) --no-print-directory -C third_party/libctrpf release

# メニューの表と docs/menu.md を spec/menu.toml から作る。
$(GEN)/menu_ids.hpp $(GEN)/menu_table.cpp docs/menu.md &: spec/menu.toml tools/gohan_tools/codegen/menu.py
	@mkdir -p $(GEN)
	$(PYTHON) tools/gohan_tools/codegen/menu.py --spec spec/menu.toml --out $(GEN) --docs docs/menu.md

# 地形エディターの下画面のレイアウト。
$(GEN)/terrain_layout.hpp: tools/gohan_tools/codegen/terrain_layout.py
	$(PYTHON) $< --out $@
$(OBJDIR)/src/game/terrain_assets.o $(OBJDIR)/src/game/terrain_board.o: $(GEN)/terrain_layout.hpp
# 草エディターの下画面のレイアウト。
$(GEN)/grass_layout.hpp: tools/gohan_tools/codegen/grass_layout.py tools/gohan_tools/codegen/terrain_layout.py
	$(PYTHON) $< --out $@
$(OBJDIR)/src/game/grass_assets.o $(OBJDIR)/src/game/grass_board.o $(OBJDIR)/src/features/grass/editor.o: $(GEN)/grass_layout.hpp
$(OBJDIR)/src/game/terrain_acres.o: $(GEN)/terrain_layout.hpp
# マップエディターの下画面のレイアウト。
$(GEN)/map_layout.hpp: tools/gohan_tools/codegen/map_layout.py tools/gohan_tools/codegen/grass_layout.py tools/gohan_tools/codegen/terrain_layout.py
	$(PYTHON) $< --out $@
$(OBJDIR)/src/game/map_assets.o $(OBJDIR)/src/game/map_board.o $(OBJDIR)/src/features/map_editor/map_editor.o: $(GEN)/map_layout.hpp
# モデルを選ぶカタログに重ねる物のレイアウト。
$(GEN)/turn_layout.hpp: tools/gohan_tools/codegen/turn_layout.py tools/gohan_tools/codegen/terrain_layout.py
	$(PYTHON) $< --out $@
$(OBJDIR)/src/game/turn_panel.o: $(GEN)/turn_layout.hpp
# ラジアルメニューの上画面のレイアウトと絵。
$(GEN)/radial_layout.hpp: tools/gohan_tools/codegen/radial_layout.py tools/gohan_tools/codegen/radial_icons.py tools/gohan_tools/codegen/terrain_layout.py
	$(PYTHON) $< --out $@
$(OBJDIR)/src/game/radial_board.o: $(GEN)/radial_layout.hpp

# サブ make 完了後に書庫の更新時刻を判定する。
$(LIBRARY): libctrpf
	@test -f $@

$(FONT_HEADER): $(FONT_CODEGEN) $(FONT_INPUTS) tools/gohan_tools/codegen/glyph_overrides.py tools/gohan_tools/codegen/misaki_characters.txt tools/gohan_tools/codegen/numeric_characters.txt
	$(PYTHON) $(FONT_CODEGEN) --output $@

$(UI_HEADERS) &: spec/ui.toml $(UI_CODEGEN) $(FONT_CODEGEN)
	$(PYTHON) tools/gohan_tools/codegen/ui.py --spec spec/ui.toml --out $(GEN)

# マウスの効果音（assets/sfx の WAV → BCWAV の配列）。
SFX_HEADER := $(GEN)/sfx_data.hpp
$(SFX_HEADER): tools/gohan_tools/codegen/sfx.py $(wildcard assets/sfx/*.wav)
	@mkdir -p $(GEN)
	$(PYTHON) tools/gohan_tools/codegen/sfx.py --source assets/sfx --output $@
$(OBJDIR)/src/ui/sfx/sfx.o: $(SFX_HEADER)

$(OBJDIR)/src/ui/renderer/font_resource.o: $(FONT_HEADER)
$(OBJDIR)/src/ui/renderer/font_resource.o: $(UI_HEADERS)

$(OBJDIR)/%.o: %.cpp Makefile | libctrpf $(GEN)/menu_ids.hpp $(UI_HEADERS)
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/%.o: %.c Makefile | libctrpf
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/%.o: %.S Makefile | libctrpf
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(ARCH) -MMD -MP -c $< -o $@

$(OBJDIR)/%.o: %.s Makefile | libctrpf
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(ARCH) -x assembler-with-cpp -MMD -MP -c $< -o $@

# 共通の出力名なので、設定変更・入力の削除も含めてリンクし直す。
$(OUT)/gohan.elf: $(OBJECTS) $(LIBRARY) plugin/3gx.ld Makefile FORCE
	@mkdir -p $(OUT) $(BUILD)
	$(CXX) $(LDFLAGS) $(OBJECTS) $(LIBRARY) -L$(CTRULIB)/lib -lctru -lm -o $@

$(OUT)/gohan.3gx: $(OUT)/gohan.elf plugin/gohan.plgInfo tools/size_report.py
	$(THREEGXTOOL) -s $< plugin/gohan.plgInfo $@
	$(PYTHON) tools/size_report.py $< --size-tool $(PREFIX)size --last $(BUILD)/size_last.json

host-test:
	$(PYTHON) tests/host/run.py

# 削除は既定の生成先に限定する。
clean:
	rm -rf build
ifeq ($(OUT),out)
	rm -rf out
endif

FORCE:
include third_party/libctrpf/depfix.mk
$(call fix_deps,$(OBJECTS:.o=.d))
-include $(OBJECTS:.o=.d)
