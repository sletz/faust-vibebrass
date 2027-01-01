# The port against VibeBrass, part by part. Each target stands alone: make -j4 parity runs four at a time
PARITY = kernel performer players band room stress page
.PHONY: parity $(PARITY:%=parity-%)
parity: $(PARITY:%=parity-%)

# The names of the files of VibeBrass
THEIR_trumpet = trumpet_bb
THEIR_horn = horn_double
THEIR_tenor_trombone = trombone_tenor
THEIR_bass_trombone = trombone_bass
THEIR_tuba = tuba_bb

# From the lips to the bell, with the controls of the kernel
parity-kernel: $(INSTRUMENTS:%=build/compare_kernel_%)
	printf '%s\n' $(foreach x,$(INSTRUMENTS),"build/compare_kernel_$(x) $(VIBEBRASS)/instruments/$(THEIR_$(x)).vbinst") | xargs -P 5 -I{} sh -c '{}'
# A musician, message by message
parity-performer: build/original_play_performer build/port_play_performer
	$(PYTHON) tests/compare_performer.py $^ $(VIBEBRASS)
# The player whose hands are in Faust
parity-players: build/original_play_performer $(INSTRUMENTS:%=build/port_player_%)
	$(PYTHON) tests/compare_players.py $< build/port_player_ $(VIBEBRASS)
# A band, dry and in the halls
parity-band: build/original_play_band build/port_play_band
	$(PYTHON) tests/compare_band.py $^ $(VIBEBRASS)
parity-room: build/original_room build/port_room build/soloist
	$(PYTHON) tests/compare_room.py $^
# The test of VibeBrass that plays at random
parity-stress: build/port_stress
	printf '%s\n' "10 1 96000" "10 2 48000" "10 3 44100" "10 4 192000" | xargs -P 4 -I{} sh -c '$< {} $(INSTRUMENTS:%=instruments/%.vbinst)'
# The page against the host of the plugin
parity-page: build/render_demo web/wasm/band.wasm web/band.json
	$(NODE) tests/compare_page.mjs build/render_demo

HEADERS = $(wildcard plugin/*.h) $(wildcard $(HANDS)/*.h) generated/base.h

build/obj/%.o: generated/%.cpp
	@mkdir -p build/obj
	$(CXX) $(OPT) $(INCLUDES) -w -c $< -o $@

build/obj/%.o: plugin/%.cpp $(HEADERS)
	@mkdir -p build/obj
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra -c $< -o $@

build/obj/%.o: $(HANDS)/%.cpp $(HEADERS)
	@mkdir -p build/obj
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra -c $< -o $@

ENGINE_OBJ = $(patsubst %.cpp,build/obj/%.o,$(notdir $(ENGINE)) Embedded.cpp $(INSTRUMENTS:%=%.cpp) $(ROOM:%=%.cpp))

# VibeBrass itself
UP = $(VIBEBRASS)/cpp
UPINC = -I$(UP)/engine -I$(UP)/adapters
UPOBJ = $(patsubst $(UP)/engine/%.cpp,build/up/%.o,$(wildcard $(UP)/engine/*.cpp)) build/up/Band.o
UPHEADERS = $(wildcard $(UP)/engine/*.h) $(wildcard $(UP)/adapters/*.h)

build/up/%.o: $(UP)/engine/%.cpp $(UPHEADERS)
	@mkdir -p build/up
	$(CXX) $(OPT) $(UPINC) -w -c $< -o $@
build/up/%.o: $(UP)/adapters/%.cpp $(UPHEADERS)
	@mkdir -p build/up
	$(CXX) $(OPT) $(UPINC) -w -c $< -o $@

# Its offline players, on both engines. The noise of the breath is not drawn in the same way: that of play_performer is an argument here
build/play_performer.cpp: $(UP)/tools/play_performer.cpp
	@mkdir -p build
	sed 's/player.setNoises(1.0, 0.0)/player.setNoises(argc > 6 ? std::atof(argv[6]) : 1.0, argc > 7 ? std::atof(argv[7]) : 0.0)/' $< > $@
build/play_band.cpp: $(UP)/tools/play_band.cpp
	@mkdir -p build
	cp $< $@

build/original_%: build/%.cpp $(UPOBJ)
	$(CXX) $(OPT) $(UPINC) -I$(UP)/tools -w $^ -o $@
build/port_%: build/%.cpp $(ENGINE_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -I$(UP)/tools -w $^ -o $@

# Its hall, whose reverberation has turned for as long as that of the port: see tests/ready.h
build/ready/Placement.cpp: $(UP)/engine/Placement.cpp
	@mkdir -p build/ready
	sed 's/^  out->life = .*/&\n  ready(*out->room, sources_);/' $< > $@
	grep -q 'ready(' $@
build/ready/Placement.o: build/ready/Placement.cpp tests/ready.h $(UPHEADERS)
	$(CXX) $(OPT) $(UPINC) -Itests -include ready.h -w -c $< -o $@
build/original_play_band: build/play_band.cpp $(filter-out build/up/Placement.o,$(UPOBJ)) build/ready/Placement.o
	$(CXX) $(OPT) $(UPINC) -I$(UP)/tools -w $^ -o $@

# The kernel alone, on both engines
build/kernel_%.dsp: tests/kernel.dsp.in
	@mkdir -p build
	sed 's/INSTRUMENT/$*/' $< > $@
build/kernel_%/kernel_dsp.h: build/kernel_%.dsp $(LIB) dsp/%.lib plugin/faust-class.cpp
	@mkdir -p build/kernel_$*
	$(CPP) -cn kernel_dsp $< -o $@
build/compare_kernel_%: tests/compare_kernel.cpp build/kernel_%/kernel_dsp.h $(UPOBJ)
	$(CXX) $(OPT) $(UPINC) -DFAUSTFLOAT=double -Ibuild/kernel_$* -w $< $(UPOBJ) -o $@

# The hall alone, on both engines
build/original_room: tests/room.cpp $(UPOBJ)
	$(CXX) $(OPT) -DORIGINAL $(UPINC) $^ -o $@
build/port_room: tests/room.cpp $(ENGINE_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra $^ -o $@

# The test of VibeBrass that plays at random, on the port
build/port_stress: $(UP)/tests/stress.cpp $(ENGINE_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -I$(UP)/tools -w $^ -o $@
build/original_stress: $(UP)/tests/stress.cpp $(UPOBJ)
	$(CXX) $(OPT) $(UPINC) -I$(UP)/tools -w $^ -o $@

# The share of the real time that a band takes
build/port_load: $(UP)/tools/measure_load.cpp $(ENGINE_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -I$(UP)/tools -w $^ -o $@
build/original_load: $(UP)/tools/measure_load.cpp $(UPOBJ)
	$(CXX) $(OPT) $(UPINC) -I$(UP)/tools -w $^ -o $@

# The player written in Faust, without what is random
build/player_%.dsp: tests/player.dsp.in
	@mkdir -p build
	sed 's/INSTRUMENT/$*/' $< > $@
build/player_%.h: build/player_%.dsp $(LIB) dsp/%.lib plugin/faust-class.cpp
	$(CPP) -cn player_$* $< -o $@
build/port_player_%: tests/render_player.cpp build/player_%.h plugin/Zones.h generated/base.h
	$(CXX) $(OPT) $(INCLUDES) -Ibuild -DPROGRAM=player_$* -DHEADER='"player_$*.h"' -w $< -o $@

# A soloist in a hall, all in Faust
build/soloist.h: tests/soloist.dsp $(LIB) plugin/faust-class.cpp
	@mkdir -p build
	$(CPP) -cn soloist $< -o $@
build/soloist: tests/render_soloist.cpp build/soloist.h plugin/Zones.h generated/base.h
	$(CXX) $(OPT) $(INCLUDES) -Ibuild -Wall -Wextra -Wno-unused-parameter $< -o $@

# The host of the plugin and of the page plays its demonstrations
build/render_demo: tests/render_demo.cpp $(ENGINE_OBJ)
	$(CXX) $(OPT) $(INCLUDES) -Wall -Wextra $^ -o $@
