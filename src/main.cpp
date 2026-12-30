// MK8 Save Editor for Wii U (Aroma). Also builds on PC for testing: see tools/build_pc.sh
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <map>
#include <string>
#ifdef __WIIU__
#include <coreinit/filesystem_fsa.h>
#include <mocha/mocha.h>
#include <nn/act.h>
#include <vpad/input.h>
#include <whb/proc.h>
#endif
#include "data.h"
#include "save.h"
using std::string;
template <class T, int N> constexpr int len(T (&)[N]) { return N; }
static string fmt(const char *f, ...) { char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }

// ---------------------------------------------------------------- files
#ifdef __WIIU__
#define FSYNC(f) fsync(fileno(f))
static const string SD = "fs:/vol/external01/wiiu/apps/mk8-save-editor", CONTENT = "/vol/content/";
#else
#define FSYNC(f)
static const string SD = "build-pc/sd", CONTENT = "content/";
#endif
struct Entry { string path, id, region, store, mii; Save s; bool ok; };
static std::vector<Entry> files;

static bool readFile(const string &p, uint8_t *out) {
    uint8_t b[Save::SIZE + 1]; FILE *f = fopen(p.c_str(), "rb"); if (!f) return false;
    size_t n = fread(b, 1, sizeof b, f); fclose(f); if (n != (size_t)Save::SIZE) return false;
    memcpy(out, b, Save::SIZE); return true;
}
static bool writeFile(const string &p, const uint8_t *d, const char *mode) {   // "r+b" keeps the owner and rights of the game's file
    FILE *f = fopen(p.c_str(), mode); if (!f) return false;
    bool ok = fwrite(d, 1, Save::SIZE, f) == (size_t)Save::SIZE; ok = !fflush(f) && ok; FSYNC(f); ok = !fclose(f) && ok;
    uint8_t back[Save::SIZE]; return ok && readFile(p, back) && !memcmp(back, d, Save::SIZE);
}
static std::vector<string> list(const string &dir) {
    std::vector<string> r; DIR *d = opendir(dir.c_str()); if (!d) return r;
    while (dirent *e = readdir(d)) if (e->d_name[0] != '.') r.push_back(e->d_name);
    closedir(d); std::sort(r.begin(), r.end()); return r;
}
static void makeDirs(const string &p) { for (size_t i = p.find('/'); (i = p.find('/', i + 1)) != string::npos;) mkdir(p.substr(0, i).c_str()
#ifndef _WIN32
    , 0777
#endif
    ); }
static string miiName(const string &id) {
#ifdef __WIIU__
    for (int s = 1; s <= 12; s++) if (nn::act::IsSlotOccupied(s) && fmt("%08x", (unsigned)nn::act::GetPersistentIdEx(s)) == id) {
        int16_t n[nn::act::MiiNameSize + 1] = {}; nn::act::GetMiiNameEx(n, s); string r;
        for (int i = 0; i < (int)nn::act::MiiNameSize && n[i]; i++) { unsigned c = (uint16_t)n[i]; if (c < 0x80) r += c; else if (c < 0x800) { r += 0xC0 | c >> 6; r += 0x80 | (c & 63); } else { r += 0xE0 | c >> 12; r += 0x80 | (c >> 6 & 63); r += 0x80 | (c & 63); } }
        return r;
    }
#endif
    return "Joueur " + id.substr(id.size() > 2 ? id.size() - 2 : 0);
}
static void scan(const char *pcRoot) {
    files.clear(); std::vector<std::pair<string, string>> roots;
#ifdef __WIIU__
    roots = {{"mlc:", "console"}, {"usb:", "USB"}, {"fs:/vol/storage_mlc01", "console"}};   // the last one is for Cemu, where Mocha does not exist
#else
    roots = {{pcRoot, "console"}};
#endif
    static const char *const TITLES[][2] = {{"1010ed00", "Europe"}, {"1010ec00", "USA"}, {"1010eb00", "Japon"}};
    for (auto &r : roots) {
        for (auto &t : TITLES) { string dir = r.first + "/usr/save/00050000/" + t[0] + "/user"; for (auto &id : list(dir)) {
            Entry e; e.path = dir + "/" + id + "/userdata.dat"; uint8_t b[Save::SIZE]; if (!readFile(e.path, b)) continue;
            e.id = id; e.region = t[1]; e.store = r.second; e.mii = miiName(id); e.ok = e.s.load(b); files.push_back(e);
        } }
        if (r.first == "usb:" && !files.empty()) break;
    }
}

// ---------------------------------------------------------------- drawing
static SDL_Renderer *R; static SDL_Texture *atlas; static TTF_Font *font[3];   // 18, 24, 34 px
static const SDL_Color WHITE{255, 255, 255, 255}, GREY{150, 158, 176, 255}, RED{230, 40, 50, 255}, YELLOW{255, 205, 50, 255}, GREEN{90, 210, 120, 255}, CARD{38, 42, 58, 255}, BG{20, 22, 32, 255};
struct Hit { SDL_Rect r; int act, i; }; static std::vector<Hit> hits;
static void box(int x, int y, int w, int h, SDL_Color c) { SDL_SetRenderDrawColor(R, c.r, c.g, c.b, c.a); SDL_Rect r{x, y, w, h}; SDL_RenderFillRect(R, &r); }
static void frame(int x, int y, int w, int h, SDL_Color c) { box(x, y, w, 4, c); box(x, y + h - 4, w, 4, c); box(x, y, 4, h, c); box(x + w - 4, y, 4, h, c); }
static void disc(int cx, int cy, int r, SDL_Color c) { for (int y = -r; y <= r; y++) { int w = SDL_sqrt(r * r - y * y); box(cx - w, cy + y, 2 * w, 1, c); } }
static int text(const string &s, int x, int y, int f = 1, SDL_Color c = WHITE, int align = 0, int maxw = 0) {   // align: 0 left, 1 center, 2 right
    struct T { SDL_Texture *t; int w, h; }; static std::map<string, T> cache; if (s.empty()) return 0;
    if (cache.size() > 500) { for (auto &k : cache) SDL_DestroyTexture(k.second.t); cache.clear(); }
    T &t = cache[fmt("%d%02x%02x%02x", f, c.r, c.g, c.b) + s];
    if (!t.t) { SDL_Surface *u = TTF_RenderUTF8_Blended(font[f], s.c_str(), c); if (!u) return 0; t = {SDL_CreateTextureFromSurface(R, u), u->w, u->h}; SDL_FreeSurface(u); }
    int w = maxw && t.w > maxw ? maxw : t.w; SDL_Rect r{x - (align == 1 ? w / 2 : align == 2 ? w : 0), y, w, t.h}; SDL_RenderCopy(R, t.t, nullptr, &r); return w;
}
static void icon(int k, int x, int y, int s, bool lit = true) {
    SDL_Rect a{k % ICON_COLS * ICON_SIZE, k / ICON_COLS * ICON_SIZE, ICON_SIZE, ICON_SIZE}, b{x, y, s, s};
    SDL_SetTextureColorMod(atlas, lit ? 255 : 45, lit ? 255 : 48, lit ? 255 : 62); SDL_RenderCopy(R, atlas, &a, &b);
}

static void wide(int k, int x, int y, int w, int h) {   // course pictures are 16:9 inside their square
    SDL_Rect a{k % ICON_COLS * ICON_SIZE + 2, k / ICON_COLS * ICON_SIZE + 30, ICON_SIZE - 4, 68}, b{x, y, w, h}; SDL_SetTextureColorMod(atlas, 255, 255, 255); SDL_RenderCopy(R, atlas, &a, &b);
}

// ---------------------------------------------------------------- state
enum { A = 1, B_ = 2, X = 4, Y = 8, LEFT = 16, RIGHT = 32, UP = 64, DOWN = 128, PLUS = 256, MINUS = 512, L_ = 1024, R_ = 2048, ZL = 4096, ZR = 8192, ANYDIR = LEFT | RIGHT | UP | DOWN };
enum Screen { FILES, EDIT }; static Screen screen = FILES;
static Entry *cur; static Save &S() { return cur->s; }
static int tab, sel, fileSel, repeats; static bool dirty; static string toast; static Uint32 toastEnd;
static std::vector<string> backups;
static void say(const string &s) { toast = s; toastEnd = SDL_GetTicks() + 4500; }
static string backupDir() { return SD + "/backups/" + (cur->region == "Europe" ? "EUR" : cur->region == "USA" ? "USA" : "JPN") + "-" + cur->id + "/"; }

// one question box and one number pad, used everywhere
static struct { string msg; void (*yes)() = nullptr; } ask;
static struct Pad { bool on = false; int mode, k; string title, s; uint32_t min, max; void (*done)(uint32_t); } pad;   // mode 0 decimal, 1 time, 2 hexadecimal
static void number(const string &title, int mode, uint32_t min, uint32_t max, void (*done)(uint32_t)) { pad.on = true; pad.mode = mode; pad.k = 0; pad.title = title; pad.s = ""; pad.min = min; pad.max = max; pad.done = done; }
static string timeText(int32_t ms) { return ms < 0 ? "--:--.---" : fmt("%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000); }
static const char *const KEYS[3] = {"123456789<0=", "123456789<0=", "0123456789ABCDEF<="};
static uint32_t padValue() {
    if (pad.mode == 1) { uint32_t v = strtoul(pad.s.c_str(), nullptr, 10); return pad.s.empty() ? ~0u : v / 100000 * 60000 + v % 100000; }
    return strtoul(pad.s.c_str(), nullptr, pad.mode ? 16 : 10);
}
static void padKey(char c) {
    if (c == '<') { if (pad.s.empty()) pad.on = false; else pad.s.pop_back(); }
    else if (c == '=') {
        if (pad.s.empty() && pad.mode != 1) { pad.on = false; return; }
        uint32_t v = padValue();
        if (pad.mode == 1 && v != ~0u && strtoul(pad.s.c_str(), nullptr, 10) % 100000 >= 60000) { say("Les secondes doivent être entre 00 et 59."); return; }
        if (!(pad.mode == 1 && v == ~0u) && (v < pad.min || v > pad.max)) { say(pad.mode == 2 ? fmt("Valeur possible : %X à %X", pad.min, pad.max) : pad.mode ? "Temps possible : de 0:00.001 à 9:59.999" : fmt("Valeur possible : %u à %u", pad.min, pad.max)); return; }
        pad.on = false; pad.done(v);
    } else if (pad.s.size() < (pad.mode == 1 ? 6u : pad.mode == 2 ? 4u : 7u)) { pad.s += c; if (pad.mode != 1 && pad.s[0] == '0' && pad.s.size() > 1 && pad.mode == 0) pad.s.erase(0, 1); }
}

// ---------------------------------------------------------------- tabs
static const char *const TABS[] = {"Points", "Trophées", "Pilotes", "Véhicules", "Roues", "Ailes", "Circuits", "Coupes", "Copies", "Octets"};
enum { T_POINTS, T_TROPHY, T_CHARS, T_BODIES, T_TIRES, T_WINGS, T_COURSES, T_CUPS, T_BACKUP, T_HEX };
struct Grid { const Item *it; int n, cols, w, h; const Unlock *u; const Arrays *uses; };
static const Grid GRIDS[] = {{}, {}, {CHARS, len(CHARS), 10, 122, 126, &U_CHARS, &N_CHARS}, {BODIES, len(BODIES), 10, 122, 126, &U_BODIES, &N_BODIES}, {TIRES, len(TIRES), 7, 174, 166, &U_TIRES, &N_TIRES},
    {WINGS, len(WINGS), 7, 174, 200, &U_WINGS, &N_WINGS}, {COURSES, len(COURSES), 8, 152, 84, nullptr, &N_COURSES}, {CUPS, len(CUPS), 4, 260, 160, &U_CUPS, nullptr}};
struct Row { const char *name; int icon, off, min, max; };   // off 0 = special
enum { ALL = -1, LAKITU = -2, STAMPS_ = -3, MIRROR_ = -4 };
static const Row ROWS[] = {{"TOUT DÉBLOQUER, 3 étoiles partout", ICON_STAR, ALL, 0, 0}, {"Points de course (VR)", ICON_LIGHTNING, VR, 1, MAX_VR}, {"Points de bataille (BR)", ICON_BOBOMB, BR, 1, MAX_VR},
    {"Pièces", ICON_COIN, COINS, 0, MAX_COUNT}, {"Victoires en ligne", ICON_GOLDSHROOM, WINS, 0, MAX_COUNT}, {"Défaites en ligne", ICON_BLUESHELL, LOSSES, 0, MAX_COUNT}, {"Courses jouées", ICON_ITEMBOX, 0x151c, 0, MAX_COUNT},
    {"Dérapages", ICON_BANANA, 0x153c, 0, MAX_COUNT}, {"Mini-turbos", ICON_MUSHROOM, 0x1544, 0, MAX_COUNT}, {"Super mini-turbos", ICON_BULLET, 0x1548, 0, MAX_COUNT}, {"Sauts synchro", ICON_HORN, 0x1538, 0, MAX_COUNT},
    {"Ballons adverses éclatés", ICON_REDSHELL, 0x154c, 0, MAX_COUNT}, {"Ballons perdus", ICON_BLOOPER, 0x1550, 0, MAX_COUNT}, {"Sauvetages de Lakitu", CHARS[15].icon, LAKITU, 0, MAX_COUNT},
    {"Mode miroir", ICON_GREENSHELL, MIRROR_, 0, 0}, {"Tampons Miiverse", CHARS[0].icon, STAMPS_, 0, 0}};
static const char *const CC[] = {"50cc", "100cc", "150cc", "200cc", "Miroir"};
static uint32_t rowValue(const Row &r) { return r.off == LAKITU ? S().lakitu() : S().u32(r.off); }
static void setRow(const Row &r, uint32_t v) { r.off == LAKITU ? S().setLakitu(v) : S().set32(r.off, v); dirty = true; }
static int count() { return tab == T_POINTS ? len(ROWS) : tab == T_TROPHY ? 60 : tab == T_BACKUP ? (int)backups.size() : tab == T_HEX ? Save::SIZE : GRIDS[tab].n; }
static int columns() { return tab == T_TROPHY ? 12 : tab == T_HEX ? 16 : tab == T_POINTS || tab == T_BACKUP ? 1 : GRIDS[tab].cols; }
static void setTrophies() { for (int c = 0; c < 5; c++) for (int k = 0; k < 12; k++) if (k < 8 || S().unlocked(U_CUPS, k)) S().d[TROPHIES + 32 * c + k] = S().d[STARS + 32 * c + k] = 3; dirty = true; }
static void unlockEverything() { for (auto u : UNLOCKS) S().unlockAll(*u); setTrophies(); say("Tout est débloqué. Appuie sur + pour enregistrer."); }
static void openTab(int t) { tab = (t + len(TABS)) % len(TABS); sel = 0; if (tab == T_BACKUP) { backups = list(backupDir()); std::reverse(backups.begin(), backups.end()); } }

static void restore() {
    uint8_t b[Save::SIZE]; static Save t;
    if (!readFile(backupDir() + backups[sel], b) || !t.load(b)) { say("Cette copie est illisible."); return; }
    S() = t; dirty = true; say("Copie chargée. Appuie sur + pour l'enregistrer dans le jeu.");
}
static void store() {
    if (const char *p = S().problem()) { say(string("Rien n'a été écrit : ") + p + "."); return; }
    uint8_t old[Save::SIZE]; if (!readFile(cur->path, old)) { say("Rien n'a été écrit : la sauvegarde du jeu est illisible."); return; }
    char name[64]; time_t now = time(nullptr); strftime(name, sizeof name, "%Y-%m-%d_%Hh%Mm%S.dat", localtime(&now)); string dir = backupDir(); makeDirs(dir);
    if (!writeFile(dir + name, old, "wb")) { say("Rien n'a été écrit : impossible de faire la copie de secours sur la carte SD."); return; }
    S().seal();
    if (!writeFile(cur->path, S().d, "r+b")) { say(writeFile(cur->path, old, "r+b") ? "Échec : l'ancienne sauvegarde a été remise." : string("ÉCHEC ! Ta copie de secours : ") + dir + name); return; }
#ifdef __WIIU__
    FSAClientHandle h = FSAAddClient(nullptr); if (h > 0) { if (Mocha_UnlockFSClientEx(h) == MOCHA_RESULT_SUCCESS) FSAFlushVolume(h, cur->store == "USB" ? "/vol/storage_usb01" : "/vol/storage_mlc01"); FSADelClient(h); }
#endif
    memcpy(S().ref, S().d, Save::SIZE); dirty = false; say("Enregistré ! L'ancienne version est dans l'onglet Copies.");
}

static void act(int p) {   // one press in the editor
    Save &s = S(); int n = count(), c = columns();
    if (p & (L_ | R_)) { openTab(tab + (p & R_ ? 1 : -1)); return; }
    if (p & PLUS) { ask = {dirty ? "Enregistrer les modifications dans le jeu ?" : "Rien n'a changé. Enregistrer quand même ?", store}; return; }
    if (p & B_) { if (dirty) ask = {"Quitter sans enregistrer les modifications ?", [] { scan(getenv("MK8_ROOT")); screen = FILES; cur = nullptr; dirty = false; }}; else { screen = FILES; cur = nullptr; } return; }
    if (!n) return;
    if (tab == T_POINTS && p & (LEFT | RIGHT) && ROWS[sel].off != ALL && ROWS[sel].max) {
        const Row &r = ROWS[sel]; int64_t step = repeats > 40 ? 1000 : repeats > 20 ? 100 : repeats > 8 ? 10 : 1, v = (int64_t)rowValue(r) + (p & RIGHT ? step : -step);
        setRow(r, std::min<int64_t>(r.max, std::max<int64_t>(r.min, v))); return;
    }
    if (p & LEFT && sel % c) sel--;
    if (p & RIGHT && sel % c < c - 1 && sel < n - 1) sel++;
    if (p & UP) sel = sel >= c ? sel - c : sel;
    if (p & DOWN) sel = sel + c < n ? sel + c : sel / c < (n - 1) / c ? n - 1 : sel;
    if (tab == T_HEX && p & (ZL | ZR)) sel = std::max(0, std::min(n - 1, sel + (p & ZR ? 256 : -256)));
    if (!(p & (A | X | Y))) return;
    if (tab == T_POINTS) {
        const Row &r = ROWS[sel];
        if (p & X || (p & A && r.off == ALL)) { ask = {"Tout débloquer, avec l'or et 3 étoiles partout ?", unlockEverything}; return; }
        if (!(p & A)) return;
        if (r.off == MIRROR_) { s.setUnlocked(U_CC, 4, !s.unlocked(U_CC, 4)); dirty = true; }
        else if (r.off == STAMPS_) { bool on = s.count(U_STAMPS) < 100; for (int i = 0; i < 100; i++) s.setUnlocked(U_STAMPS, i, on); dirty = true; }
        else number(r.name, 0, r.min, r.max, [](uint32_t v) { setRow(ROWS[sel], v); });
    } else if (tab == T_TROPHY) {
        int o = sel / 12 * 32 + sel % 12;
        if (p & X) setTrophies(); else { uint8_t &v = s.d[(p & A ? TROPHIES : STARS) + o]; v = (v + 1) % 4; dirty = true; }
    } else if (tab == T_BACKUP) { if (p & A) ask = {"Recharger la copie du " + backups[sel].substr(0, backups[sel].size() - 4) + " ?", restore}; }
    else if (tab == T_HEX) {
        if (p & A) number(fmt("Octet 0x%04X", sel), 2, 0, 0xFF, [](uint32_t v) { S().d[sel] = v; dirty = true; });
        if (p & Y) number("Aller à l'adresse", 2, 0, Save::SIZE - 1, [](uint32_t v) { sel = v; });
    } else {
        const Grid &g = GRIDS[tab]; const Item &it = g.it[sel];
        if (p & Y && g.uses) number(fmt("%s : nombre d'utilisations", it.name), 0, 0, 60000, [](uint32_t v) { S().setSum(*GRIDS[tab].uses, GRIDS[tab].it[sel].id, v); dirty = true; });
        else if (tab == T_COURSES) { if (p & A) number(string(it.name) + " : ton record", 1, 1, 599999, [](uint32_t v) { S().set32(TIMES + 4 * COURSES[sel].id, v); dirty = true; }); }
        else if (p & X) { s.unlockAll(*g.u); dirty = true; say("Tout est débloqué dans cet onglet."); }
        else if (p & A) { if (s.setUnlocked(*g.u, it.id, !s.unlocked(*g.u, it.id))) dirty = true; else say(it.id >= g.u->base ? "Contenu DLC : le jeu refuse la sauvegarde si on le change ici." : "Disponible dès le début : on ne peut pas le verrouiller."); }
    }
}

// ---------------------------------------------------------------- screens
enum { H_FILE = 1, H_TAB, H_ITEM, H_KEY, H_YES, H_NO, H_BTN };
static void hints(std::initializer_list<std::pair<const char *, int>> l) {
    box(0, 664, 1280, 56, CARD); int x = 24;
    for (auto &h : l) { int w = text(h.first, x, 678, 0, WHITE); hits.push_back({{x - 10, 664, w + 20, 56}, H_BTN, h.second}); x += w + 34; }
}
static int favourite(const Save &s, const Item *it, int n, const Arrays &a) { int b = 0; for (int i = 1; i < n; i++) if (s.sum(a, it[i].id) > s.sum(a, it[b].id)) b = i; return it[b].icon; }
static void drawFiles() {
    text("MK8 Save Editor", 40, 24, 2); text("Choisis une sauvegarde", 40, 72, 1, GREY);
    if (files.empty()) { text("Aucune sauvegarde de Mario Kart 8 trouvée.", 640, 320, 1, WHITE, 1); text("Lance le jeu une fois avec ton compte, puis reviens ici.", 640, 360, 0, GREY, 1); }
    int first = std::max(0, fileSel - 4);
    for (int i = first; i < (int)files.size() && i < first + 5; i++) {
        Entry &e = files[i]; int y = 124 + (i - first) * 106; box(40, y, 1200, 96, CARD); if (i == fileSel) frame(40, y, 1200, 96, RED); hits.push_back({{40, y, 1200, 96}, H_FILE, i});
        if (!e.ok) { text(e.mii + " : sauvegarde illisible ou abîmée", 160, y + 32, 1, YELLOW); continue; }
        icon(favourite(e.s, CHARS, len(CHARS), N_CHARS), 56, y + 8, 80); text(e.mii, 160, y + 16, 1); text(e.region + ", " + e.store + ", " + e.id, 160, y + 54, 0, GREY);
        icon(favourite(e.s, BODIES, len(BODIES), N_BODIES), 640, y + 8, 80); icon(favourite(e.s, TIRES, len(TIRES), N_TIRES), 730, y + 8, 80); icon(favourite(e.s, WINGS, len(WINGS), N_WINGS), 820, y + 8, 80);
        text(fmt("%u VR", e.s.u32(VR)), 1216, y + 16, 1, YELLOW, 2); text(fmt("%u pièces", e.s.u32(COINS)), 1216, y + 54, 0, GREY, 2);
    }
    hints({{"A  Ouvrir", A}, {"HOME  Quitter", 0}});
}
static void drawEdit() {
    Save &s = S(); static const SDL_Color MEDAL[] = {{0, 0, 0, 0}, {205, 127, 60, 255}, {200, 208, 220, 255}, {255, 205, 50, 255}};
    int x = 12; for (int i = 0; i < len(TABS); i++) { box(x, 8, 122, 44, i == tab ? RED : CARD); text(TABS[i], x + 61, 19, 0, WHITE, 1, 114); hits.push_back({{x, 8, 122, 44}, H_TAB, i}); x += 126; }
    string info; if (tab == T_POINTS) {
        for (int i = 0; i < len(ROWS); i++) {
            const Row &r = ROWS[i]; int y = 62 + i * 35; box(40, y, 1200, 33, CARD); if (i == sel) frame(38, y - 2, 1204, 37, RED); hits.push_back({{40, y, 1200, 33}, H_ITEM, i});
            icon(r.icon, 52, y + 1, 31); text(r.name, 100, y + 5, 0, r.off == ALL ? YELLOW : WHITE);
            if (r.off == ALL) continue;
            bool m = s.unlocked(U_CC, 4); string v = r.off == MIRROR_ ? m ? "débloqué" : "verrouillé" : r.off == STAMPS_ ? fmt("%d / 100", s.count(U_STAMPS)) : fmt("%u", rowValue(r));
            text(v, 1216, y + 5, 0, r.off == MIRROR_ && !m ? GREY : YELLOW, 2);
        }
        info = cur->mii + ", " + cur->region;
    } else if (tab == T_TROPHY) {
        for (int i = 0; i < 60; i++) {
            int c = i / 12, k = i % 12, px = 118 + k * 96, y = 66 + c * 108, t = s.d[TROPHIES + 32 * c + k], st = s.d[STARS + 32 * c + k]; if (!k) text(CC[c], 104, y + 36, 1, WHITE, 2);
            box(px, y, 92, 102, CARD); if (i == sel) frame(px - 2, y - 2, 96, 106, RED); hits.push_back({{px, y, 92, 102}, H_ITEM, i});
            icon(CUPS[k].icon, px + 12, y + 4, 68, t); if (t) disc(px + 76, y + 16, 11, MEDAL[t]); for (int j = 0; j < 3; j++) icon(ICON_STAR, px + 10 + j * 25, y + 75, 23, j < st);
        }
        int t = s.d[TROPHIES + sel / 12 * 32 + sel % 12]; info = fmt("%s, %s : %s, %d étoile(s)", CUPS[sel % 12].name, CC[sel / 12], t == 3 ? "or" : t == 2 ? "argent" : t ? "bronze" : "pas de trophée", s.d[STARS + sel / 12 * 32 + sel % 12]);
    } else if (tab == T_BACKUP) {
        if (backups.empty()) text("Aucune copie : une copie est faite à chaque enregistrement.", 640, 320, 1, GREY, 1);
        int first = std::max(0, sel - 9); for (int i = first; i < (int)backups.size() && i < first + 10; i++) { int y = 70 + (i - first) * 54; box(40, y, 1200, 48, CARD); if (i == sel) frame(38, y - 2, 1204, 52, RED); text(backups[i], 64, y + 10, 1); hits.push_back({{40, y, 1200, 48}, H_ITEM, i}); }
    } else if (tab == T_HEX) {
        int first = std::max(0, std::min(sel / 16 - 8, (Save::SIZE + 15) / 16 - 17));
        for (int r = 0; r < 17; r++) { int o = (first + r) * 16, y = 64 + r * 32; text(fmt("%04X", o), 90, y + 4, 0, GREY); for (int k = 0; k < 16 && o + k < Save::SIZE; k++) { int px = 180 + k * 64; bool ch = s.d[o + k] != s.ref[o + k]; if (o + k == sel) box(px - 8, y, 56, 30, RED); text(fmt("%02X", s.d[o + k]), px + 20, y + 4, 0, ch ? YELLOW : s.d[o + k] ? WHITE : GREY, 1); hits.push_back({{px - 8, y, 56, 30}, H_ITEM, o + k}); } }
        info = fmt("Adresse 0x%04X = %d (réservé aux curieux)", sel, s.d[sel]);
    } else {
        const Grid &g = GRIDS[tab]; int x0 = (1280 - g.cols * g.w) / 2, best = 0; if (g.uses) for (int i = 0; i < g.n; i++) if (s.sum(*g.uses, g.it[i].id) > s.sum(*g.uses, g.it[best].id)) best = i;
        for (int i = 0; i < g.n; i++) {
            const Item &it = g.it[i]; int px = x0 + i % g.cols * g.w, y = 64 + i / g.cols * g.h, w = g.w - 6, h = g.h - 6, z = std::min(w, h - 24); bool on = !g.u || s.unlocked(*g.u, it.id);
            box(px, y, w, h, CARD); if (i == sel) frame(px - 2, y - 2, w + 4, h + 4, RED); hits.push_back({{px, y, w, h}, H_ITEM, i}); if (tab == T_COURSES) wide(it.icon, px + (w - 96) / 2, y + 3, 96, 52); else icon(it.icon, px + (w - z) / 2, y + 2, z, on);
            int used = g.uses ? s.sum(*g.uses, it.id) : 0; int32_t ms = tab == T_COURSES ? (int32_t)s.u32(TIMES + 4 * it.id) : 0;
            text(tab == T_COURSES ? timeText(ms) : !on ? it.id >= g.u->base ? "DLC" : "verrouillé" : g.uses ? fmt("%d", used) : "débloqué", px + w / 2, y + h - 23, 0, tab == T_COURSES ? ms < 0 ? GREY : YELLOW : on ? YELLOW : GREY, 1, w - 6);
            if (g.uses && i == best && used) icon(ICON_STAR, px + w - 30, y + 4, 26);
        }
        const Item &it = g.it[sel]; info = it.name; if (g.uses) info += fmt(tab == T_COURSES ? " : joué %d fois" : " : utilisé %d fois", s.sum(*g.uses, it.id)); if (tab == T_COURSES) info += ", record " + timeText(s.u32(TIMES + 4 * it.id));
    }
    text(info, 24, 630, 1, WHITE, 0, 1000); if (dirty) text("modifié, pas encore enregistré", 1256, 634, 0, YELLOW, 2);
    static const std::pair<const char *, int> S_{"+  Enregistrer", PLUS}, Q{"B  Retour", B_}, T{"L / R  Onglet", R_};
    switch (tab) {
    case T_POINTS: hints({{"A  Taper la valeur", A}, {"Gauche / Droite  Ajuster", 0}, {"X  Tout débloquer", X}, S_, Q, T}); break;
    case T_TROPHY: hints({{"A  Trophée", A}, {"Y  Étoiles", Y}, {"X  Tout en or, 3 étoiles", X}, S_, Q, T}); break;
    case T_COURSES: hints({{"A  Changer le record", A}, {"Y  Nombre de parties", Y}, S_, Q, T}); break;
    case T_CUPS: hints({{"A  Débloquer / verrouiller", A}, {"X  Tout débloquer", X}, S_, Q, T}); break;
    case T_BACKUP: hints({{"A  Recharger cette copie", A}, S_, Q, T}); break;
    case T_HEX: hints({{"A  Changer", A}, {"Y  Aller à", Y}, {"ZL", ZL}, {"ZR  Page", ZR}, S_, Q, T}); break;
    default: hints({{"A  Débloquer / verrouiller", A}, {"Y  Nombre d'utilisations", Y}, {"X  Tout débloquer", X}, S_, Q, T});
    }
}
static void drawModal() {
    if (!ask.yes && !pad.on) return;
    hits.clear(); box(0, 0, 1280, 720, {0, 0, 0, 190});
    if (ask.yes) { box(240, 240, 800, 230, CARD); text(ask.msg, 640, 280, 1, WHITE, 1, 760); box(300, 370, 320, 64, RED); text("A  Oui", 460, 387, 1, WHITE, 1); box(660, 370, 320, 64, BG); text("B  Non", 820, 387, 1, WHITE, 1); hits.push_back({{300, 370, 320, 64}, H_YES, 0}); hits.push_back({{660, 370, 320, 64}, H_NO, 0}); return; }
    int cols = pad.mode == 2 ? 6 : 3, w = 120, h = 80, n = strlen(KEYS[pad.mode]), x0 = 640 - cols * w / 2; box(x0 - 30 - (pad.mode == 2 ? 0 : 160), 60, cols * w + 60 + (pad.mode == 2 ? 0 : 320), 590, CARD); text(pad.title, 640, 80, 1, GREY, 1, 700);
    string v = pad.s; if (pad.mode == 1) { v = string(6 - v.size(), '0') + v; v = v.substr(0, 1) + ":" + v.substr(1, 2) + "." + v.substr(3); if (pad.s.empty()) v = "aucun record"; } text(v.empty() ? "_" : v, 640, 130, 2, YELLOW, 1);
    for (int i = 0; i < n; i++) { char c = KEYS[pad.mode][i]; int x = x0 + i % cols * w, y = 200 + i / cols * h; box(x + 4, y + 4, w - 8, h - 8, i == pad.k ? RED : BG); text(c == '<' ? "Effacer" : c == '=' ? "OK" : string(1, c), x + w / 2, y + 24, 1, WHITE, 1); hits.push_back({{x, y, w, h}, H_KEY, i}); }
    text("B  Effacer / annuler      +  Valider", 640, 600, 0, GREY, 1);
}
static void press(int p) {
    if (p & ~ANYDIR) toastEnd = 0;
    if (ask.yes) { auto f = ask.yes; if (p & A) { ask.yes = nullptr; f(); } else if (p & B_) ask.yes = nullptr; return; }
    if (pad.on) {
        int c = pad.mode == 2 ? 6 : 3, n = strlen(KEYS[pad.mode]);
        if (p & LEFT && pad.k % c) pad.k--; if (p & RIGHT && pad.k % c < c - 1) pad.k++; if (p & UP && pad.k >= c) pad.k -= c; if (p & DOWN && pad.k + c < n) pad.k += c;
        if (p & A) padKey(KEYS[pad.mode][pad.k]); else if (p & B_) padKey('<'); else if (p & PLUS) padKey('='); return;
    }
    if (screen == EDIT) { act(p); return; }
    int n = files.size(); if (p & UP && fileSel) fileSel--; if (p & DOWN && fileSel < n - 1) fileSel++;
    if (p & A && n) { if (!files[fileSel].ok) { say("Je n'ouvre pas une sauvegarde abîmée."); return; } cur = &files[fileSel]; screen = EDIT; dirty = false; openTab(0); }
}
static void tap(int x, int y) {
    for (int i = (int)hits.size(); i--;) { SDL_Point q{x, y}; if (!SDL_PointInRect(&q, &hits[i].r)) continue; Hit h = hits[i];
        switch (h.act) {
        case H_FILE: fileSel = h.i; press(A); break;
        case H_TAB: openTab(h.i); break;
        case H_ITEM: if (sel == h.i) press(A); else sel = h.i; break;
        case H_KEY: padKey(KEYS[pad.mode][h.i]); break;
        case H_YES: press(A); break; case H_NO: press(B_); break;
        case H_BTN: if (h.i) press(h.i);
        } return; }
}
static void draw() {
    hits.clear(); SDL_SetRenderDrawColor(R, BG.r, BG.g, BG.b, 255); SDL_RenderClear(R); if (screen == FILES) drawFiles(); else drawEdit(); drawModal();
    if (SDL_GetTicks() < toastEnd) { int w = 0, h; TTF_SizeUTF8(font[1], toast.c_str(), &w, &h); w = std::min(w, 1200); box(640 - w / 2 - 20, 556, w + 40, 56, RED); text(toast, 640, 569, 1, WHITE, 1, 1200); }
}

int main(int argc, char **argv) {
#ifdef __WIIU__
    WHBProcInit(); nn::act::Initialize(); const char *root = nullptr;
    bool mocha = Mocha_InitLibrary() == MOCHA_RESULT_SUCCESS; if (mocha) { Mocha_MountFS("mlc", nullptr, "/vol/storage_mlc01"); Mocha_MountFS("usb", nullptr, "/vol/storage_usb01"); }
#else
    const char *root = getenv("MK8_ROOT"); if (!root) { puts("set MK8_ROOT to a folder that contains usr/save/00050000/..."); return 1; }
#endif
    SDL_Init(SDL_INIT_VIDEO); TTF_Init(); IMG_Init(IMG_INIT_PNG); SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_Window *w = SDL_CreateWindow("MK8 Save Editor", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, argc > 1 ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    R = SDL_CreateRenderer(w, -1, argc > 1 ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC); SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
    atlas = IMG_LoadTexture(R, (CONTENT + "icons.png").c_str()); int sizes[] = {18, 24, 34}; bool ok = atlas; for (int i = 0; i < 3; i++) ok = (font[i] = TTF_OpenFont((CONTENT + "font.ttf").c_str(), sizes[i])) && ok;
    if (ok) scan(root);
#ifndef __WIIU__
    if (argc > 1) {   // test mode: "keys out.bmp keys out.bmp ..." (a b x y l r u d < > + e f)
        for (int i = 1; i < argc; i++) { string s = argv[i]; if (s.size() > 4 && s.substr(s.size() - 4) == ".bmp") { draw(); SDL_Surface *f = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_ARGB8888); SDL_RenderReadPixels(R, nullptr, f->format->format, f->pixels, f->pitch); SDL_SaveBMP(f, s.c_str()); SDL_FreeSurface(f); }
            else for (char c : s) { static const char K[] = "abxy<>ud+-lref"; if (const char *q = strchr(K, c)) press(1 << (q - K)); } } return 0; }
#endif
    int held = 0, touching = 0, tx = 0, ty = 0; (void)tx; (void)ty; Uint32 next = 0;
#ifdef __WIIU__
    while (ok && WHBProcIsRunning()) {
#else
    bool run = ok; while (run) {
#endif
        int now = held & ~0, touch = 0; SDL_Event e;
        while (SDL_PollEvent(&e)) {
#ifndef __WIIU__
            static const SDL_Keycode K[] = {SDLK_a, SDLK_b, SDLK_x, SDLK_y, SDLK_LEFT, SDLK_RIGHT, SDLK_UP, SDLK_DOWN, SDLK_RETURN, SDLK_MINUS, SDLK_l, SDLK_r, SDLK_e, SDLK_f};
            if (e.type == SDL_QUIT) run = false; if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) for (int i = 0; i < len(K); i++) if (e.key.keysym.sym == K[i]) now = e.type == SDL_KEYDOWN ? now | 1 << i : now & ~(1 << i);
            if (e.type == SDL_MOUSEBUTTONDOWN) tap(e.button.x, e.button.y);
#endif
        }
#ifdef __WIIU__
        VPADStatus v; VPADReadError err; static const uint32_t M[] = {VPAD_BUTTON_A, VPAD_BUTTON_B, VPAD_BUTTON_X, VPAD_BUTTON_Y, VPAD_BUTTON_LEFT | VPAD_STICK_L_EMULATION_LEFT, VPAD_BUTTON_RIGHT | VPAD_STICK_L_EMULATION_RIGHT, VPAD_BUTTON_UP | VPAD_STICK_L_EMULATION_UP, VPAD_BUTTON_DOWN | VPAD_STICK_L_EMULATION_DOWN, VPAD_BUTTON_PLUS, VPAD_BUTTON_MINUS, VPAD_BUTTON_L, VPAD_BUTTON_R, VPAD_BUTTON_ZL, VPAD_BUTTON_ZR};
        touch = touching;
        if (VPADRead(VPAD_CHAN_0, &v, 1, &err) > 0 && err == VPAD_READ_SUCCESS) {
            now = 0; for (int i = 0; i < len(M); i++) if (v.hold & M[i]) now |= 1 << i;
            VPADTouchData t; VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_1280X720, &t, &v.tpNormal); touch = t.touched && !t.validity; if (touch) { tx = t.x; ty = t.y; }
        }
        if (touch && !touching) tap(tx, ty);
#endif
        touching = touch; int trig = now & ~held; held = now; Uint32 tick = SDL_GetTicks();
        if (trig & ANYDIR) { repeats = 0; next = tick + 350; }
        if (trig) press(trig); else if (held & ANYDIR && (Sint32)(tick - next) >= 0) { repeats++; next = tick + 60; press(held & ANYDIR); }
#ifdef SELFTEST   // plays a list of presses on its own, to test in Cemu without a controller
        static int fr; static const char K[] = "abxy<>ud+-lref"; if (++fr > 180 && fr % 12 == 0 && (size_t)(fr / 12 - 16) < strlen(SELFTEST)) press(1 << (strchr(K, SELFTEST[fr / 12 - 16]) - K));
#endif
        draw(); SDL_RenderPresent(R);
    }
    SDL_Quit();
#ifdef __WIIU__
    if (mocha) { Mocha_UnmountFS("mlc"); Mocha_UnmountFS("usb"); Mocha_DeInitLibrary(); }
    nn::act::Finalize(); WHBProcShutdown();
#endif
    return 0;
}
