// g++ -std=c++17 -O2 tests/test_save.cpp -o test_save && ./test_save samples/80000001.dat samples/80000002.dat
#undef NDEBUG
#include "../src/save.h"
#include "../src/data.h"
#include <cassert>
#include <cstdio>
template <class T, int N> constexpr int len(T (&)[N]) { return N; }
int main(int c, char **v) {
    assert(len(CHARS) == 37 && len(BODIES) == 37 && len(TIRES) == 21 && len(WINGS) == 14 && len(CUPS) == 12 && len(COURSES) == 48 && c > 1);
    for (int f = 1; f < c; f++) {
        uint8_t b[Save::SIZE + 1]; FILE *h = fopen(v[f], "rb"); assert(h && fread(b, 1, sizeof b, h) == Save::SIZE); fclose(h);
        static Save s; assert(s.load(b));                      // the game's own file passes our checks and our checksum
        s.seal(); assert(!memcmp(s.d, b, Save::SIZE));         // sealing an untouched save changes nothing
        for (auto u : UNLOCKS) { s.unlockAll(*u); assert(!s.setUnlocked(*u, u->base, true)); }
        assert(!s.setUnlocked(U_CHARS, 0, false) && s.setUnlocked(U_CHARS, 6, false) && s.setUnlocked(U_CHARS, 6, true) && s.count(U_STAMPS) == 100);
        for (int a : {0, 5, 70000, 200000, 12, 0}) for (auto t : {&N_COURSES, &N_CHARS, &N_WINGS}) { s.setSum(*t, 3, a); assert(s.sum(*t, 3) == a); }
        s.setLakitu(123); assert(s.lakitu() == 123); s.set32(VR, 99999); s.set32(TIMES, 61234); assert(!s.problem());
        for (auto u : UNLOCKS) for (int i = u->base; i < u->total; i++) assert(s.d[u->off + i] == b[u->off + i]);
        assert(!s.load(s.d)); s.seal(); static Save k; assert(k.load(s.d));
        auto bad = [&](int o, int x) { uint8_t old = s.d[o]; s.d[o] = x; bool r = s.problem(); s.d[o] = old; return r; };
        assert(bad(0, 0) && bad(VR + 1, 2) && bad(TROPHIES, 4) && bad(TROPHIES + 12, 1) && bad(U_CHARS.off, 0) && bad(U_CHARS.off + 6, 2) && bad(U_CHARS.off + 31, s.d[U_CHARS.off + 31] ^ 1) && bad(COMBO, 0xff));
        s.set32(VR, 0); assert(s.problem()); s.set32(VR, 100000); assert(s.problem());
    }
    puts("ok");
}
