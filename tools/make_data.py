"""Downloads the icons from the Super Mario Wiki article "Mario Kart 8" (mariowiki.com, one request per second), builds content/icons.png and src/data.h.
usage: python make_data.py [MK8 update content folder]   (names come from the game's own texts, order = the game's own ids)"""
import html, os, re, struct, sys, time, urllib.parse, urllib.request
from io import BytesIO
from PIL import Image
sys.stdout.reconfigure(encoding='utf-8')
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = sys.argv[1] if len(sys.argv) > 1 else os.path.expandvars(r'%APPDATA%\Cemu\mlc01\usr\title\0005000e\1010ed00\content')
UA = {'User-Agent': 'mk8-save-editor-icons/1.0'}
B, T, G, I = 'BodyMK8', 'TiresMK8', 'GliderMK8', 'MK8 %s Icon'
# (message id, wiki file) in the order of the ids in the save
CHARS = [(1001, 'Mario'), (1002, 'Luigi'), (1003, 'Peach'), (1013, 'Daisy'), (1004, 'Yoshi'), (1007, 'Toad'), (1021, 'Toadette'), (1008, 'Koopa'), (1005, 'Bowser'), (1006, 'DKong'),
         (1014, 'Wario'), (1015, 'Waluigi'), (1016, 'Rosalina'), (1019, 'MMario'), (1022, 'PGPeach'), (1018, 'Lakitu'), (1017, 'ShyGuy'), (1009, 'BabyMario'), (1010, 'BabyLuigi'),
         (1011, 'BabyPeach'), (1012, 'BabyDaisy'), (1030, 'BabyRosalina'), (1023, 'Larry'), (1028, 'Lemmy'), (1025, 'Wendy'), (1029, 'Ludwig'), (1026, 'Iggy'), (1027, 'Roy'), (1024, 'Morton'),
         (1020, 'Mii MK8.png'), (1031, 'Tanooki Mario'), (1034, 'Link'), (1035, 'VillagerMale-Icon-MK8.png'), (1036, 'Isabelle'),
         (1032, 'Cat Peach'), (1033, 'Dry Bowser'), (1053, 'VillagerFemale-Icon-MK8.png')]
CHARS = [(m, f if '.' in f else I % f) for m, f in CHARS]
BODIES = [(1101, 'StandardKart' + B), (1102, 'MK8 Icon Pipe Frame Mario'), (1104, 'Mach8' + B), (1105, 'Steel Driver'), (1106, 'CatCruiser' + B), (1107, 'CircuitSpecial' + B), (1108, 'Trispeeder' + B),
          (1109, 'Badwagon' + B), (1110, 'Prancer' + B), (1111, 'Biddybuggy' + B), (1112, 'Landship' + B), (1113, 'Sneaker' + B), (1115, 'SportsCoupeMK8'), (1114, 'Gold Standard'),
          (1151, 'StandardBike' + B), (1153, 'Comet' + B), (1154, 'SportBike' + B), (1155, 'TheDuke' + B), (1156, 'FlameRider' + B), (1157, 'Varmint' + B), (1158, 'MrScooty' + B), (1159, 'JetBike' + B),
          (1160, 'YoshiBike' + B), (1181, 'StandardATV' + B), (1182, 'WildWiggler' + B), (1183, 'TeddyBuggy' + B), (1116, 'GLA-MK8'), (1117, 'W25SilverArrow-MK8'), (1118, '300SLRoadster MK8'),
          (1119, 'MK8BlueFalcon'), (1120, 'MK8 Tanooki Buggy Sprite'), (1121, 'ZeldaMK8Bdasher'), (1122, 'MK8MasterCycle'), (1123, 'MK8Streetle'), (1124, 'MK8PWing'), (1161, 'MK8 Light-Green City Tripper'), (1184, 'MK8BoneRattler')]
TIRES = [(1201, 'Standard' + T), (1202, 'Monster' + T), (1203, 'Roller' + T), (1204, 'Slim' + T), (1205, 'Slick' + T), (1206, 'Metal' + T), (1207, 'Button' + T), (1208, 'Off-Road'), (1209, 'Sponge' + T),
         (1210, 'Wood' + T), (1211, 'Cushion' + T), (1212, 'Blue Standard'), (1213, 'HotMonster' + T), (1214, 'AzureRoller' + T), (1215, 'CrimsonSlim' + T), (1216, 'CyberSlick' + T), (1217, 'Retro Off-Road'),
         (1218, 'Gold Tires MK8'), (1219, 'GLATires-MK8'), (1220, 'MK8-TriforceTires'), (1221, 'Leaf Tires MK8')]
WINGS = [(1251, 'Super' + G), (1252, 'Cloud Glider'), (1253, 'WarioWingMK8'), (1254, 'WaddleWingMK8'), (1255, 'PeachParasol' + G), (1257, 'Parachute' + G), (1258, 'Parafoil' + G), (1259, 'Flower' + G),
         (1260, 'BowserKiteMK8'), (1256, 'Plane' + G), (1262, 'MKTVParafoil' + G), (1261, 'Gold' + G), (1263, 'MK8-HylianKite'), (1264, 'PaperGliderIcon-MK8')]
CUPS = [(1301 + i, 'MK8 MushroomCup' if i == 0 else 'MK8 FlowerCup' if i == 1 else f'MK8 {n} Cup Emblem') for i, n in enumerate('Mushroom Flower Star Special Shell Banana Leaf Lightning Egg Triforce Crossing Bell'.split())]
# (message id, wiki file, course id, console) in the order of the menus; the save uses course id - 16
COURSES = [(1401, 'Mario Kart Stadium', 27, 0), (1402, 'Water Park', 28, 0), (1403, 'Sweet Sweet Canyon', 19, 0), (1404, 'Thwomp Ruins', 17, 0), (1406, 'Mario Circuit', 16, 0), (1405, 'Toad Harbor', 18, 0),
           (1408, 'Twisted Mansion', 20, 0), (1411, 'Shy Guy Falls', 21, 0), (1409, 'Sunshine Airport', 26, 0), (1410, 'Dolphin Shoals', 29, 0), (1407, 'Electrodrome', 25, 0), (1412, 'Mount Wario', 24, 0),
           (1414, 'Cloudtop Cruise', 23, 0), (1413, 'Bone-Dry Dunes', 22, 0), (1415, "Bowser's Castle", 30, 0), (1416, 'Rainbow Road', 31, 0), (1441, 'Wii Moo Moo Meadows', 33, 1461),
           (1442, 'GBA Mario Circuit', 38, 1462), (1443, 'DS Cheep Cheep Beach', 36, 1463), (1445, "N64 Toad's Turnpike", 35, 1465), (1447, 'GCN Dry Dry Desert', 42, 1467), (1446, 'SNES Donut Plains 3', 41, 1466),
           (1451, 'N64 Royal Raceway', 34, 1465), (1448, '3DS DK Jungle', 32, 1464), (1454, 'DS Wario Stadium', 46, 1463), (1449, 'GCN Sherbet Land', 37, 1467), (1452, '3DS Music Park', 39, 1464),
           (1453, 'N64 Yoshi Valley', 45, 1465), (1450, 'DS Tick-Tock Clock', 44, 1463), (1444, '3DS Piranha Plant Slide', 43, 1464), (1455, 'Wii Grumble Volcano', 40, 1461), (1456, 'N64 Rainbow Road', 47, 1465),
           (1485, 'GCN Yoshi Circuit', 56, 1467), (1482, 'Excitebike Arena', 53, 0), (1483, 'Dragon Driftway', 50, 0), (1484, 'Mute City', 49, 0), (1481, "Wii Wario's Gold Mine", 57, 1461),
           (1486, 'SNES Rainbow Road', 58, 1466), (1487, 'Ice Ice Outpost', 55, 0), (1488, 'Hyrule Circuit', 51, 0), (1490, 'GCN Baby Park', 61, 1467), (1489, 'GBA Cheese Land', 62, 1462),
           (1491, 'Wild Woods', 54, 0), (1492, 'Animal Crossing', 52, 0), (1493, '3DS Neo Bowser City', 60, 1464), (1494, 'GBA Ribbon Road', 59, 1462), (1495, 'Super Bell Subway', 48, 0),
           (1496, 'Big Blue', 63, 0)]
COURSES = [(m, f'MK8D {f} Course Icon Full', i, c) for m, f, i, c in COURSES]
MISC = [('COIN', 'CoinMK8'), ('STAR', 'StarMK8'), ('MUSHROOM', 'MushroomMarioKart8'), ('GOLDSHROOM', 'GoldenMushroomMK8'), ('BLUESHELL', 'SpinyShellMK8'), ('BULLET', 'BulletBillMK8'),
        ('LIGHTNING', 'LightningBoltMK8'), ('BANANA', 'BananaMK8'), ('BOBOMB', 'Bob-ombMK8'), ('REDSHELL', 'RedShellMK8'), ('GREENSHELL', 'GreenShellMK8'), ('HORN', 'SuperHornMK8'), ('BLOOPER', 'BlooperMK8'), ('ITEMBOX', 'ItemBoxMK8')]

def texts(path):
    d = open(path, 'rb').read(); o, sec = 0x20, {}
    while o < len(d): z = struct.unpack_from('>I', d, o + 4)[0]; sec[d[o:o + 4]] = d[o + 16:o + 16 + z]; o = (o + 31 + z) & ~15
    t, n = sec[b'TXT2'], sec[b'NLI1']; c = struct.unpack_from('>I', t)[0]; of = struct.unpack_from('>%dI' % c, t, 4); r = {}
    for i in range(struct.unpack_from('>I', n)[0]):
        k, j = struct.unpack_from('>II', n, 4 + 8 * i); p, s = of[j], ''
        while (ch := struct.unpack_from('>H', t, p)[0]):
            if ch == 14: p += 8 + struct.unpack_from('>H', t, p + 6)[0]; continue
            s += chr(ch); p += 2
        r[k] = s.strip()
    return r

def fetch(names):
    get = lambda u: urllib.request.urlopen(urllib.request.Request(u, headers=UA), timeout=20).read()
    page = os.path.join(R, 'icons', 'page.html'); best = {}
    if not os.path.exists(page): open(page, 'wb').write(get('https://www.mariowiki.com/Mario_Kart_8'))
    for u in re.findall(r'<img[^>]*?src="(https://mario\.wiki\.gallery/images/[^"]+)"', open(page, encoding='utf-8').read()):  # biggest version the page shows
        u = html.unescape(u); n = urllib.parse.unquote(u).split('/images/')[1].split('/'); w = 9999 if n[0] != 'thumb' else int(n[-1].split('px-')[0]); n = n[2] if n[0] != 'thumb' else n[3]
        if w > best.get(n, (0,))[0]: best[n] = w, u
    miss = [n for n in names if n.replace(' ', '_') not in best]; assert not miss, miss
    for n in names:
        if not os.path.exists(cache(n)): d = get(best[n.replace(' ', '_')][1]); open(cache(n), 'wb').write(d); time.sleep(1)

def cache(n): return os.path.join(R, 'icons', n.replace(' ', '_'))
ext = lambda f: f if f.endswith(('.png', '.webp')) else f + '.png'
esc = lambda s: s.replace('\\', '\\\\').replace('"', '\\"')

if __name__ == '__main__':
    m = texts(os.path.join(GAME, 'ui', 'ef', 'Common.msbt')); N, COLS = 128, 14
    groups = [('CHARS', CHARS), ('BODIES', BODIES), ('TIRES', TIRES), ('WINGS', WINGS), ('CUPS', CUPS), ('COURSES', COURSES)]
    files = [ext(x[1]) for _, g in groups for x in g] + [ext(f) for _, f in MISC]; fetch(files)
    atlas = Image.new('RGBA', (COLS * N, -(-len(files) // COLS) * N))
    for i, f in enumerate(files):
        im = Image.open(BytesIO(open(cache(f), 'rb').read())).convert('RGBA'); im = im.crop(im.getbbox()); s = (N - 4) / max(im.size)
        im = im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)
        atlas.paste(im, (i % COLS * N + (N - im.width) // 2, i // COLS * N + (N - im.height) // 2))
    atlas.save(os.path.join(R, 'content', 'icons.png'), optimize=True)
    o = ['// generated by tools/make_data.py', '#pragma once', f'#define ICON_SIZE {N}', f'#define ICON_COLS {COLS}', 'struct Item { const char *name; int icon, id; };']; k = 0
    for g, L in groups:
        o.append(f'static const Item {g}[] = {{')
        for i, x in enumerate(L):
            name = m[x[0]] + (' (' + m[x[3]] + ')' if g == 'COURSES' and x[3] else ''); o.append(f'    {{"{esc(name)}", {k}, {x[2] - 16 if g == "COURSES" else i}}},'); k += 1
        o.append('};')
    o.append('enum Icon { ' + ', '.join(f'ICON_{n} = {k + i}' for i, (n, _) in enumerate(MISC)) + ' };')
    open(os.path.join(R, 'src', 'data.h'), 'w', encoding='utf-8', newline='\n').write('\n'.join(o) + '\n'); print(len(files), 'icons', atlas.size)
