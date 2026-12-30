#!/bin/sh
# PC test build (msys64 mingw64): sh tools/build_pc.sh
cd "$(dirname "$0")/.." && export PATH=/c/msys64/mingw64/bin:$PATH && mkdir -p build-pc
g++ -std=c++17 -O2 -Wall tests/test_save.cpp -o build-pc/test_save && ./build-pc/test_save samples/80000001.dat samples/80000002.dat &&
g++ -std=c++17 -O2 -Wall -Wno-misleading-indentation src/main.cpp -o build-pc/mk8se $(sdl2-config --cflags) -DSDL_MAIN_HANDLED -Umain -lSDL2_image -lSDL2_ttf -lSDL2
