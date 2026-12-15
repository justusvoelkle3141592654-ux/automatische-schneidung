# Simulator bauen:  make -C host   ->  host/sim
ARDUINOJSON ?= /tmp/claude-0/s/966482531970/scratchpad/libs/ArduinoJson/src
SRC := $(wildcard ../src/*.cpp) plat_host.cpp sim_main.cpp stubs.cpp
CXXFLAGS := -std=gnu++17 -O1 -g -Wall -Wno-unused-function -I../src -I../lib/tjpgd -I$(ARDUINOJSON) -DHOST_SIM -fsanitize=address,undefined
sim: $(SRC) ../lib/tjpgd/tjpgd.c $(wildcard ../src/*.h)
	gcc -c -O1 -g ../lib/tjpgd/tjpgd.c -o tjpgd.o
	g++ $(CXXFLAGS) $(SRC) tjpgd.o -o sim
