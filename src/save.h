// Mario Kart 8 (Wii U) userdata.dat. Offsets are file offsets, everything is big endian.
// Limits below copy the checks the game does at load (EUR v64: 24dc524): one bad value and it rejects the whole save.
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

struct Unlock { int off, base, total; std::initializer_list<int> defaults; };   // ids base..total-1 = DLC, never written
static const Unlock U_CUPS{0x1a70, 8, 32, {0, 4}}, U_CC{0x1a90, 5, 8, {0, 1, 2}}, U_CHARS{0x1a98, 30, 64, {0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 16, 17, 18, 19, 20}},
    U_BODIES{0x1ad8, 26, 64, {0, 2, 7, 9, 14, 16, 23}}, U_TIRES{0x1b18, 18, 64, {0, 1, 2, 3, 9}}, U_WINGS{0x1b58, 12, 64, {0, 5, 6}}, U_STAMPS{0x1b98, 100, 128, {}};
static const Unlock *const UNLOCKS[] = {&U_CUPS, &U_CC, &U_CHARS, &U_BODIES, &U_TIRES, &U_WINGS, &U_STAMPS};
enum { STARS = 0x514, TROPHIES = 0x614, TIMES = 0x141c, COINS = 0x1530, WINS = 0x1a60, LOSSES = 0x1a64, VR = 0x1a68, BR = 0x1a6c, MIRROR = 0x1a94, COMBO = 0x1c28, MAX_COUNT = 9999999, MAX_VR = 99999 };

typedef std::vector<int> Arrays;   // one counter = sum of the same index in several u16 tables (one per game mode)
static const Arrays N_COURSES{0x714, 0x794, 0x50, 0x117c}, N_CHARS{0x814, 0xd0, 0x2f0, 0xa34, 0xd28, 0xf48, 0x11fc}, N_BODIES{0x894, 0x150, 0x370, 0xab4, 0xda8, 0xfc8, 0x127c},
    N_TIRES{0x914, 0x1d0, 0x3f0, 0xb34, 0xe28, 0x1048, 0x12fc}, N_WINGS{0x994, 0x250, 0x470, 0xbb4, 0xea8, 0x10c8, 0x137c};

struct Save {
    static const int SIZE = 0x6638;
    uint8_t d[SIZE], ref[SIZE];   // ref = as loaded, DLC bytes must stay equal to it

    uint32_t u32(int o) const { return (uint32_t)d[o] << 24 | d[o + 1] << 16 | d[o + 2] << 8 | d[o + 3]; }
    void set32(int o, uint32_t v) { for (int i = 0; i < 4; i++) d[o + i] = v >> (24 - 8 * i); }
    int u16(int o) const { return d[o] << 8 | d[o + 1]; }
    void set16(int o, int v) { d[o] = v >> 8; d[o + 1] = v; }

    uint32_t crc() const {
        uint32_t c = ~0u;
        for (int i = 0x48; i < SIZE; i++) { c ^= d[i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); }
        return ~c;
    }
    void seal() { set32(0x38, crc()); }

    static bool isDefault(const Unlock &u, int i) { for (int k : u.defaults) if (k == i) return true; return false; }
    // nullptr = the game will accept it, else the reason (checksum not included)
    const char *problem() const {
        if (memcmp(d, "CTUS", 4) || memcmp(d + 0x48, "CTUS", 4)) return "ce n'est pas une sauvegarde MK8";
        if (u32(VR) - 1 >= MAX_VR || u32(BR) - 1 >= MAX_VR) return "les points doivent aller de 1 à 99999";
        if (u32(WINS) > MAX_COUNT || u32(LOSSES) > MAX_COUNT) return "victoires ou défaites au-dessus de 9999999";
        for (int t : {(int)STARS, (int)TROPHIES}) for (int i = 0; i < 0x100; i++) if (d[t + i] > (i / 32 < 5 && i % 32 < 12 ? 3 : 0)) return "trophée ou étoile impossible";
        for (auto u : UNLOCKS) for (int i = 0; i < u->total; i++) {
            int v = d[u->off + i];
            if (i >= u->base ? v != ref[u->off + i] : v == 2 || v > 3) return "valeur de déblocage impossible";
            if (isDefault(*u, i) && !v && ref[u->off + i]) return "un élément de départ est verrouillé";
        }
        uint32_t c = u32(COMBO);
        if (c >> 26 > 0x24 || (c >> 20 & 63) > 0x26 || (c >> 14 & 63) > 0x14 || (c >> 8 & 63) > 0xd) return "dernier véhicule utilisé impossible";
        return nullptr;
    }
    bool load(const uint8_t *p) { memmove(d, p, SIZE); memcpy(ref, p, SIZE); return !problem() && u32(0x38) == crc(); }

    bool unlocked(const Unlock &u, int i) const { return d[u.off + i]; }
    bool setUnlocked(const Unlock &u, int i, bool on) {   // false = not allowed (DLC, or available from the start)
        if (i >= u.base || (!on && isDefault(u, i))) return false;
        if (on != unlocked(u, i)) d[u.off + i] = on ? 3 : 0;
        return true;
    }
    void unlockAll(const Unlock &u) { for (int i = 0; i < u.base; i++) if (&u != &U_CC || i != 3) setUnlocked(u, i, true); }   // cc 3 (200cc) is not stored here
    int count(const Unlock &u) const { int n = 0; for (int i = 0; i < u.base; i++) n += unlocked(u, i); return n; }

    int sum(const Arrays &a, int i) const { int s = 0; for (int o : a) s += u16(o + 2 * i); return s; }
    void setSum(const Arrays &a, int i, int want) {   // spreads the difference, first table first
        int diff = want - sum(a, i);
        for (int o : a) { int v = u16(o + 2 * i), n = v + diff; n = n < 0 ? 0 : n > 65535 ? 65535 : n; set16(o + 2 * i, n); diff -= n - v; }
    }
    uint32_t lakitu() const { uint32_t s = 0; for (int i = 0; i < 96; i++) s += u32(0x1658 + 4 * i); return s; }
    void setLakitu(uint32_t v) { for (int i = 0; i < 96; i++) set32(0x1658 + 4 * i, 0); set32(0x1658, v); }
};
