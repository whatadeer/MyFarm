# Host-native unit tests for the pure-logic core/ modules - no
# <3ds.h>/citro2d/citro3d dependency at all, so they're compiled with the
# system g++ (NOT devkitARM, no Podman) and run directly on the host. See
# ../Makefile for the actual 3DS build, which this does not touch or
# depend on.
#
# Usage: make -C tests            (build + run all tests)
#        make -C tests coverage   (build + run with gcov line coverage)
#        make -C tests clean
CXX      := g++
CXXFLAGS := -std=c++23 -Wall -Wextra -I../source -g

CORE := ../source/core

# name -> its own test file + whichever core/*.cpp it actually exercises.
SRCS_test_tile      := test_tile.cpp $(CORE)/tile.cpp
SRCS_test_crop      := test_crop.cpp $(CORE)/crop.cpp $(CORE)/tile.cpp
SRCS_test_chunk     := test_chunk.cpp $(CORE)/chunk.cpp $(CORE)/tile.cpp
SRCS_test_world     := test_world.cpp $(CORE)/world.cpp $(CORE)/chunk.cpp $(CORE)/tile.cpp
SRCS_test_inventory := test_inventory.cpp $(CORE)/inventory.cpp $(CORE)/item_db.cpp
SRCS_test_skills    := test_skills.cpp $(CORE)/skills.cpp
SRCS_test_daylight  := test_daylight.cpp $(CORE)/daylight.cpp
SRCS_test_clock     := test_clock.cpp $(CORE)/clock.cpp
# Audio: the mixer, the music composer/synth, the ambience bed and the sfx
# table all share the synth/mixer primitives.
AUDIO_CORE := $(CORE)/audio_mix.cpp $(CORE)/synth.cpp
SRCS_test_music      := test_music.cpp $(CORE)/music.cpp $(AUDIO_CORE)
SRCS_test_ambience   := test_ambience.cpp $(CORE)/ambience.cpp $(AUDIO_CORE)
SRCS_test_sfx_bank   := test_sfx_bank.cpp $(CORE)/sfx_bank.cpp $(CORE)/music.cpp $(AUDIO_CORE)
SRCS_test_audio_mix  := test_audio_mix.cpp $(CORE)/audio_engine.cpp $(CORE)/sfx_bank.cpp                         $(CORE)/music.cpp $(CORE)/ambience.cpp $(AUDIO_CORE)
# wall_cases.inc is generated from the wall lab's verified rule by
# tools/wall_lab/gen_cpp_cases.js - regenerate it there, don't hand-edit.
SRCS_test_wall_autotile := test_wall_autotile.cpp $(CORE)/wall_autotile.cpp
SRCS_test_mine_gen  := test_mine_gen.cpp $(CORE)/mine_gen.cpp $(CORE)/item_db.cpp
SRCS_test_interior  := test_interior.cpp $(CORE)/interior.cpp $(CORE)/world.cpp \
                       $(CORE)/chunk.cpp $(CORE)/tile.cpp
SRCS_test_actions   := test_actions.cpp $(CORE)/actions.cpp $(CORE)/tile.cpp \
                       $(CORE)/crop.cpp $(CORE)/daylight.cpp $(CORE)/item_db.cpp \
                       $(CORE)/house_art.cpp
SRCS_test_house_art := test_house_art.cpp $(CORE)/house_art.cpp
SRCS_test_fishing   := test_fishing.cpp $(CORE)/fishing.cpp $(CORE)/item_db.cpp
SRCS_test_critters  := test_critters.cpp $(CORE)/critters.cpp $(CORE)/item_db.cpp
SRCS_test_mine_combat := test_mine_combat.cpp $(CORE)/mine_combat.cpp $(CORE)/item_db.cpp
SRCS_test_clone_brain := test_clone_brain.cpp $(CORE)/clone_brain.cpp $(CORE)/job_board.cpp $(CORE)/tile.cpp \
                       $(CORE)/crop.cpp $(CORE)/item_db.cpp
SRCS_test_gathering := test_gathering.cpp $(CORE)/gathering.cpp $(CORE)/item_db.cpp
SRCS_test_cart      := test_cart.cpp $(CORE)/cart.cpp
# Leftover-art mine decor (draw-time hash scatter; checks mine_gen is untouched).
SRCS_test_mine_decor := test_mine_decor.cpp $(CORE)/mine_decor.cpp $(CORE)/mine_gen.cpp \
                       $(CORE)/item_db.cpp
SRCS_test_save      := test_save.cpp $(CORE)/save.cpp $(CORE)/game_state.cpp \
                       $(CORE)/world.cpp $(CORE)/chunk.cpp $(CORE)/crop.cpp \
                       $(CORE)/inventory.cpp $(CORE)/item_db.cpp $(CORE)/tile.cpp \
                       $(CORE)/skills.cpp
# The survival-RPG rules (docs/design/rpg.md) - not wired into any scene yet.
SRCS_test_survival  := test_survival.cpp $(CORE)/survival.cpp $(CORE)/mine_combat.cpp $(CORE)/item_db.cpp $(CORE)/inventory.cpp
SRCS_test_gear      := test_gear.cpp $(CORE)/gear.cpp $(CORE)/item_db.cpp
SRCS_test_recipes   := test_recipes.cpp $(CORE)/recipes.cpp $(CORE)/survival.cpp \
                       $(CORE)/gear.cpp $(CORE)/item_db.cpp $(CORE)/inventory.cpp
SRCS_test_magic     := test_magic.cpp $(CORE)/magic.cpp $(CORE)/skills.cpp $(CORE)/item_db.cpp $(CORE)/inventory.cpp
SRCS_test_shrine_sites := test_shrine_sites.cpp $(CORE)/shrine_sites.cpp $(CORE)/chunk.cpp $(CORE)/tile.cpp
SRCS_test_spirits   := test_spirits.cpp $(CORE)/spirits.cpp $(CORE)/recipes.cpp $(CORE)/item_db.cpp $(CORE)/inventory.cpp

TESTS := test_tile test_crop test_chunk test_world test_inventory test_skills test_daylight test_save test_wall_autotile test_music test_ambience test_sfx_bank test_audio_mix test_mine_gen test_interior test_actions test_fishing test_critters test_mine_combat test_clone_brain test_gathering test_cart \
         test_house_art test_mine_decor \
         test_survival test_gear test_recipes test_magic test_spirits test_shrine_sites test_clock
BUILD := build
BINS  := $(addprefix $(BUILD)/,$(TESTS))

.PHONY: all run js clean coverage coverage-clean demo

all: run js

$(BUILD):
	@mkdir -p $(BUILD)

# Second expansion lets each binary depend on its own SRCS_<name> list, so
# a changed test or core file rebuilds it (headers rebuild everything).
.SECONDEXPANSION:
$(BUILD)/%: $$(SRCS_$$*) $(wildcard $(CORE)/*.h) bag_helper.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS_$*)

run: $(BINS)
	@status=0; \
	for t in $(BINS); do \
		./$$t || status=1; \
	done; \
	exit $$status

# --- Wall autotiler (JS) --------------------------------------------------
# The dungeon wall rule is authored in tools/wall_lab/scenarios_template.html,
# because it only means anything next to the actual tilesheet - so its test runs
# under node instead of g++. js/rule_harness.js evaluates that page's <script>
# in a stubbed DOM rather than keeping a second copy of the rule here.
#
#   test_wall_rule   the gate: 56 spec cells + 22 whole-render approval snapshots
#   mutation_check   proves the gate bites, by breaking the rule on purpose
#
# HEADS UP: the myfarm-builder container has g++ but NO node, so running
# `make -C tests` in Podman SKIPS these (it prints a notice, it does not fail).
# Run them on the Windows host instead, where node lives:
#
#   node tests/js/test_wall_rule.js
#
JS_TESTS := js/test_wall_rule.js js/test_kit_mirror.js js/mutation_check.js

js:
	@if command -v node >/dev/null 2>&1; then \
		status=0; \
		for t in $(JS_TESTS); do node $$t || status=1; done; \
		exit $$status; \
	else \
		echo "  skip: node not found, wall autotiler tests not run"; \
	fi

clean:
	rm -rf $(BUILD)

# --- Audio demo -------------------------------------------------------------
# Renders ../docs/audio-demo.wav through the real engine (sfx from ../sfx,
# the ambience bed, one music piece). Optimised: it renders ~80s of audio.
DEMO_SRCS := ../tools/audio_demo.cpp $(CORE)/audio_engine.cpp $(CORE)/sfx_bank.cpp              $(CORE)/music.cpp $(CORE)/ambience.cpp $(AUDIO_CORE)
$(BUILD)/audio_demo: $(DEMO_SRCS) | $(BUILD)
	$(CXX) -std=c++17 -Wall -Wextra -I../source -O2 -o $@ $(DEMO_SRCS)

demo: $(BUILD)/audio_demo
	./$(BUILD)/audio_demo ../sfx ../docs/audio-demo.wav

# --- Coverage -------------------------------------------------------------
# Separate object dir + -O0 --coverage build (gcov's line counts get
# unreliable under optimization). Each source is compiled to its own .o
# once (core files are shared across several tests, so this avoids
# recompiling e.g. chunk.cpp three times over), then linked per test.
COV_BUILD := build-cov
COVFLAGS  := -std=c++23 -Wall -Wextra -I../source -g -O0 --coverage

$(COV_BUILD):
	@mkdir -p $(COV_BUILD)

$(COV_BUILD)/%.o: %.cpp | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -c -o $@ $<
$(COV_BUILD)/%.o: $(CORE)/%.cpp | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -c -o $@ $<

obj_for = $(addprefix $(COV_BUILD)/,$(notdir $(subst .cpp,.o,$(SRCS_$1))))

$(COV_BUILD)/test_tile:      $(call obj_for,test_tile)      | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_crop:      $(call obj_for,test_crop)      | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_chunk:     $(call obj_for,test_chunk)     | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_world:     $(call obj_for,test_world)     | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_inventory: $(call obj_for,test_inventory) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_skills:    $(call obj_for,test_skills)    | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_daylight:  $(call obj_for,test_daylight)  | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_save:      $(call obj_for,test_save)      | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_wall_autotile: $(call obj_for,test_wall_autotile) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_music:      $(call obj_for,test_music)      | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_ambience:   $(call obj_for,test_ambience)   | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_sfx_bank:   $(call obj_for,test_sfx_bank)   | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_audio_mix:  $(call obj_for,test_audio_mix)  | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_mine_gen:  $(call obj_for,test_mine_gen)  | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_interior:  $(call obj_for,test_interior)  | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_actions:   $(call obj_for,test_actions)   | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_fishing:   $(call obj_for,test_fishing)   | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_critters:  $(call obj_for,test_critters)  | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_mine_combat: $(call obj_for,test_mine_combat) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_clone_brain: $(call obj_for,test_clone_brain) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_gathering: $(call obj_for,test_gathering) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_cart:      $(call obj_for,test_cart)      | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_house_art: $(call obj_for,test_house_art) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_mine_decor: $(call obj_for,test_mine_decor) | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_survival:  $(call obj_for,test_survival)  | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_gear:      $(call obj_for,test_gear)      | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_recipes:   $(call obj_for,test_recipes)   | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_magic:     $(call obj_for,test_magic)     | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_spirits:   $(call obj_for,test_spirits)   | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^
$(COV_BUILD)/test_clock:     $(call obj_for,test_clock)     | $(COV_BUILD)
	$(CXX) $(COVFLAGS) -o $@ $^

COV_BINS := $(addprefix $(COV_BUILD)/,$(TESTS))

coverage: $(COV_BINS)
	@for t in $(COV_BINS); do ./$$t >/dev/null; done
	@gcov -o $(COV_BUILD) $(wildcard $(CORE)/*.cpp) 2>&1 | grep -A1 "File '$(CORE)/.*\.cpp'"
	@mv -f *.gcov $(COV_BUILD)/ 2>/dev/null || true

coverage-clean:
	rm -rf $(COV_BUILD)
