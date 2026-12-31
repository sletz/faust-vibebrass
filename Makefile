.DEFAULT_GOAL := help

FAUSTRS ?= faust-rs
FAUSTPROBE ?= faustprobe
FAUST ?= faust
PYTHON ?= python3
NODE ?= node
CMAKE ?= cmake
CXX ?= c++
EMCXX ?= em++
PORT ?= 8092
JOBS ?= 6
# The folders of faust that have faust/gui/UI.h, faust/gui/meta.h and faust/dsp/dsp.h
FAUST_INC_DIR ?= $(shell $(FAUST) --includedir)
FAUST_ARCH_DIR ?= $(shell $(FAUST) --archdir)
# A checkout of VibeBrass at the commit of reference/UPSTREAM_COMMIT, for the instruments and parity
VIBEBRASS ?= build/vibebrass

INSTRUMENTS = trumpet horn tenor_trombone bass_trombone tuba
ROOM = seat hall
LIB = dsp/vibebrass.lib dsp/host.lib dsp/halls.lib
# -ct 0: no test of the indices of the tables, which the library keeps in range; a fifth of the time. Delays are addressed (-mcd 0)
CPP = $(FAUSTRS) -lang cpp -double -mcd 0 -ct 0 -i --timeout 0 -A "$(FAUST_ARCH_DIR)" -I "$(FAUST_INC_DIR)" -I dsp -a plugin/faust-class.cpp
HANDS = plugin/third_party/vibebrass
ENGINE = $(addprefix $(HANDS)/,Instrument.cpp Performer.cpp Musician.cpp Helper.cpp Ensemble.cpp Resampler.cpp Placement.cpp Band.cpp) \
  plugin/FaustBrass.cpp plugin/FaustRoom.cpp plugin/Instruments.cpp plugin/BrassHost.cpp
INCLUDES = -iquote plugin -iquote $(HANDS) -isystem generated
# a*b + c in one step: 10 % less time
OPT = -std=c++20 -O3 -ffp-contract=fast

.PHONY: help check check-lib lib-doc diagrams check-robust cpp instruments web web-serve iplug2 plugin
.DELETE_ON_ERROR:
.SECONDARY:

help:
	@printf '%s\n' \
	  'Faust VibeBrass: the Faust port of VibeBrass, physically modelled brass instruments' '' \
	  '  make check         The version, every program of dsp/ compiled, the library (check-lib)' \
	  '  make check-lib     dsp/vibebrass.lib: every public function documented, its Usage, Example and Test compiled and run' \
	  '  make lib-doc       Rewrite docs/vibebrass.md and tests/vibebrass_tests.dsp from the documentation of the library' \
	  '  make diagrams      Redraw the two diagrams of docs/images' \
	  '  make check-robust  faustcheck: extremes, jumps, reinit, precision, pitch, clicks, long (faustcheck.json), some 10 min; -j3 for three at a time' \
	  '  make parity        Kernel, musicians, players, bands, halls and page against VibeBrass, some 3 min with -j4' \
	  '  make web           Compile the page to web/wasm (committed), with emscripten' \
	  '  make web-serve     Serve the page on http://127.0.0.1:$(PORT)/web/' \
	  '  make cpp           Write the C++ of the programs and the instruments to generated/' \
	  '  make iplug2        Download iPlug2 and the VST3 and CLAP SDKs to build/iPlug2, at pinned versions' \
	  '  make plugin        Build the plugin: build/plugin/out/FaustVibeBrass.{app,vst3,clap,component}' \
	  '  make instruments   Rewrite dsp/<instrument>.lib, dsp/halls.lib and instruments/ from the files of VibeBrass' '' \
	  'VIBEBRASS=DIR for parity and instruments: a checkout of VibeBrass at the commit of reference/UPSTREAM_COMMIT.' \
	  'Needs faust-rs 0.11.2 (the bells use ondemand) and faustprobe; for make cpp the headers of faust; for the plugin CMake and' \
	  'a C++20 compiler; for parity and instruments numpy; for the page emscripten, whose em++ needs Python 3.10 or later' \
	  '(EMSDK_PYTHON); for check-robust: python3 -m pip install faustcheck, and FAUST_RS, a faust-rs checkout with its faustprobe'

check:
	$(PYTHON) scripts/version.py
	ls dsp/*.dsp | xargs -P 6 -I{} $(FAUSTRS) --timeout 0 -I dsp {} -o /dev/null
	$(MAKE) check-lib

check-lib:
	FAUSTRS="$(FAUSTRS)" FAUSTPROBE="$(FAUSTPROBE)" FAUST="$(FAUST)" $(PYTHON) scripts/check_lib.py

lib-doc:
	FAUSTRS="$(FAUSTRS)" FAUSTPROBE="$(FAUSTPROBE)" FAUST="$(FAUST)" $(PYTHON) scripts/check_lib.py --write

diagrams:
	$(PYTHON) scripts/gen_diagrams.py

# One target for each suite: make -j3 check-robust runs three at a time
SUITES = extremes jumps reinit precision pitch clicks long
.PHONY: $(SUITES:%=robust-%)
check-robust: $(SUITES:%=robust-%)
$(SUITES:%=robust-%): robust-%:
	$(PYTHON) -m faustcheck $* faustcheck.json

# ---- C++
cpp: $(INSTRUMENTS:%=generated/%.cpp) $(ROOM:%=generated/%.cpp) generated/base.h generated/Embedded.cpp

$(INSTRUMENTS:%=generated/%_dsp.h): generated/%_dsp.h: dsp/%_host.dsp dsp/%.lib $(LIB) plugin/faust-class.cpp
	@mkdir -p generated
	$(CPP) -cn $*_dsp $< -o $@

$(ROOM:%=generated/%_dsp.h): generated/%_dsp.h: dsp/%.dsp $(LIB) plugin/faust-class.cpp
	@mkdir -p generated
	$(CPP) -cn $*_dsp $< -o $@

# What every program needs from the headers of faust (dsp, UI, Meta)
generated/base.h: plugin/faust-class.cpp
	@mkdir -p generated
	@echo 'process = 0;' > generated/base.dsp
	$(CPP) -cn base generated/base.dsp -o $@

$(INSTRUMENTS:%=generated/%.cpp): generated/%.cpp: generated/%_dsp.h Makefile
	@printf '#define FAUSTFLOAT double\n#include <memory>\n#include "$*_dsp.h"\nnamespace faustvibebrass { std::unique_ptr<::dsp> new_$*() { return std::make_unique<::$*_dsp>(); } }\n' > $@

generated/seat.cpp: MAKER = makeSeat
generated/hall.cpp: MAKER = makeHall
$(ROOM:%=generated/%.cpp): generated/%.cpp: generated/%_dsp.h Makefile
	@printf '#define FAUSTFLOAT double\n#include <memory>\n#include "$*_dsp.h"\nnamespace vibebrass { std::unique_ptr<::dsp> $(MAKER)() { return std::make_unique<::$*_dsp>(); } }\n' > $@

generated/Embedded.cpp: scripts/embed_instruments.py $(INSTRUMENTS:%=instruments/%.vbinst) music/pieces.txt
	@mkdir -p generated
	$(PYTHON) scripts/embed_instruments.py $@ $(INSTRUMENTS)

# ---- The page: one WebAssembly module, the band with its five instruments and the halls
WEB_OPT = -std=c++20 -O3 -msimd128 -ffp-contract=fast -DNDEBUG -Wno-unused-command-line-argument
# -O2 at the end keeps the names of the imports, which web/brass-wasm.js gives in the place of the JavaScript of Emscripten
WEB_LINK = -O2 --no-entry -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -sSTACK_SIZE=1MB -sFILESYSTEM=0 -sENVIRONMENT=worker
WEB_OBJ = $(patsubst %.cpp,build/web/%.o,$(notdir web/page.cpp $(ENGINE)) Embedded.cpp $(INSTRUMENTS:%=%.cpp) $(ROOM:%=%.cpp))
vpath %.cpp web plugin $(HANDS) generated

build/web/%.o: %.cpp $(wildcard plugin/*.h $(HANDS)/*.h) generated/base.h
	@mkdir -p build/web
	$(EMCXX) $(WEB_OPT) $(INCLUDES) -c $< -o $@

web/wasm/band.wasm: $(WEB_OBJ)
	@mkdir -p web/wasm
	$(EMCXX) $(WEB_OPT) $^ $(WEB_LINK) -o build/web/band.js
	cp build/web/band.wasm $@

web/band.json: scripts/describe_wasm.mjs web/brass-wasm.js web/wasm/band.wasm
	$(NODE) scripts/describe_wasm.mjs $@

web: web/band.json

web-serve:
	$(PYTHON) scripts/web_serve.py $(PORT)

# ---- Plugin
iplug2:
	scripts/fetch_iplug2.sh

plugin: cpp
	$(CMAKE) -S plugin -B build/plugin -DCMAKE_BUILD_TYPE=Release $(CMAKE_FLAGS)
	$(CMAKE) --build build/plugin --config Release --parallel $(JOBS)

instruments:
	$(PYTHON) scripts/gen_instruments.py $(VIBEBRASS)
	$(PYTHON) scripts/gen_halls.py

include tests/parity.mk
