"""Eki Log 0.7: add every station code known to Metrodroid (GPL-3) and
soltia48/suica-viewer (MIT) that the station tables still lack.
Usage: python tools/add_stations.py <data folder> [--write]; then gen_jp.py, gen_font.py. English names
from Metrodroid, else Wikidata (CC0). Writes 6-field rows; tools/gen_jp.py adds
the station numbers and Japanese names afterwards."""

import collections, csv, glob, json, os, re, sys, unicodedata

sys.stdout.reconfigure(encoding="utf8")
FILES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "files", "suica")
D = sys.argv[1].rstrip("/\\") + "/"  # folder with the source data

JR = {
    "東日本旅客鉄道": "JRE",
    "東海旅客鉄道": "JRC",
    "西日本旅客鉄道": "JRW",
    "九州旅客鉄道": "JRK",
    "四国旅客鉄道": "JRS",
    "北海道旅客鉄道": "JRH",
}
# company -> (prefix for the line name, badge)
CO = {
    "名古屋鉄道": ("Meitetsu", "MT"),
    "東武鉄道": ("Tobu", "TB"),
    "西武鉄道": ("Seibu", "SI"),
    "名古屋市交通局": ("Nagoya Sub", "NS"),
    "京王電鉄": ("Keio", "KO"),
    "小田急電鉄": ("Odakyu", "OH"),
    "京成電鉄": ("Keisei", "KS"),
    "京成電鉄（成田スカイアクセス）": ("Keisei", "KS"),
    "西日本鉄道": ("Nishitetsu", "NT"),
    "高松琴平電気鉄道": ("Kotoden", "KD"),
    "横浜市交通局": ("Yokohama Sub", "YS"),
    "福岡市交通局": ("Fukuoka Sub", "FS"),
    "天竜浜名湖鉄道": ("Tenhama", "TH"),
    "しなの鉄道": ("Shinano", "SR"),
    "仙台市交通局": ("Sendai Sub", "SS"),
    "関東鉄道": ("Kantetsu", "KT"),
    "秩父鉄道": ("Chichibu", "CR"),
    "相模鉄道": ("Sotetsu", "SO"),
    "伊豆箱根鉄道": ("Izuhakone", "IZ"),
    "阿武隈急行": ("Abukyu", "AB"),
    "新京成電鉄": ("Shin-Keisei", "SL"),
    "愛知環状鉄道": ("Aikanto", "AK"),
    "広島高速交通": ("Astram", "AS"),
    "千葉都市モノレール": ("Chiba Mono", "CM"),
    "京浜急行電鉄": ("Keikyu", "KK"),
    "首都圏新都市鉄道": ("Tsukuba Exp", "TX"),
    "IGRいわて銀河鉄道": ("IGR", "IG"),
    "アイジーアールいわて銀河鉄道": ("IGR", "IG"),
    "多摩都市モノレール": ("Tama Mono", "TT"),
    "沖縄都市モノレール": ("Yui Rail", "YR"),
    "真岡鐵道": ("Moka", "MO"),
    "富士山麓電気鉄道": ("Fujikyu", "FJ"),
    "富士急行": ("Fujikyu", "FJ"),
    "伊豆急行": ("Izukyu", "IK"),
    "北総鉄道": ("Hokuso", "HS"),
    "江ノ島電鉄": ("Enoden", "EN"),
    "富山地方鉄道": ("Chitetsu", "TC"),
    "井原鉄道": ("Ibara", "IB"),
    "鹿島臨海鉄道": ("Kashima Rinkai", "KR"),
    "静岡鉄道": ("Shizutetsu", "SZ"),
    "わたらせ渓谷鐵道": ("Watarase", "WK"),
    "アルピコ交通": ("Alpico", "AL"),
    "豊橋鉄道": ("Toyotetsu", "TY"),
    "埼玉新都市交通": ("New Shuttle", "NS"),
    "横浜新都市交通": ("Seaside", "SL"),
    "北近畿タンゴ鉄道": ("Tango", "KT"),
    "東京都交通局": ("Toei", "TO"),
    "北九州高速鉄道": ("Kitakyu Mono", "KM"),
    "樽見鉄道": ("Tarumi", "TR"),
    "箱根登山鉄道": ("Hakone Tozan", "OH"),
    "青い森鉄道": ("Aoimori", "AO"),
    "伊勢鉄道": ("Ise", "IS"),
    "三陸鉄道": ("Sanriku", "SR"),
    "四日市あすなろう鉄道": ("Asunarou", "AS"),
    "東京地下鉄": ("Tokyo Metro", "TM"),
    "愛知高速交通": ("Linimo", "L"),
    "東葉高速鉄道": ("Toyo Rapid", "TR"),
    "横浜高速鉄道": ("Minatomirai", "MM"),
    "埼玉高速鉄道": ("Saitama Rly", "SR"),
    "北越急行": ("Hokuetsu", "HK"),
    "湘南モノレール": ("Shonan Mono", "SM"),
    "桃花台新交通": ("Peach Liner", "PL"),
    "岳南電車": ("Gakunan", "GK"),
    "東海交通事業": ("Johoku", "TK"),
    "信楽高原鐵道": ("Shigaraki", "SK"),
    "智頭急行": ("Chizukyu", "CK"),
    "名古屋臨海高速鉄道": ("Aonami", "AN"),
    "山万": ("Yukarigaoka", "YM"),
    "上信電鉄": ("Joshin", "JD"),
    "舞浜リゾートライン": ("Disney Rsrt", "DR"),
    "肥薩おれんじ鉄道": ("Hisatsu Orng", "HO"),
    "北海道ちほく高原鉄道": ("Chihoku", "CH"),
    "仙台空港鉄道": ("Sendai Apt", "SA"),
    "平成筑豊鉄道": ("Heichiku", "HC"),
    "土佐くろしお鉄道": ("Kuroshio", "TK"),
    "WILLER TRAINS": ("Tango", "KT"),
    "明知鉄道": ("Akechi", "AT"),
    "大井川鐵道": ("Oigawa", "OR"),
    "芝山鉄道": ("Shibayama", "SR"),
    "島原鉄道": ("Shimatetsu", "SH"),
    "のと鉄道": ("Noto", "NT"),
    "水間鉄道": ("Mizuma", "MZ"),
    "野岩鉄道": ("Yagan", "YG"),
    "大阪市交通局": ("Osaka Metro", "OM"),
    "銚子電気鉄道": ("Choshi", "CD"),
    "東急電鉄": ("Tokyu", "TK"),
    "錦川鉄道": ("Nishikigawa", "NR"),
    "小湊鐵道": ("Kominato", "KM"),
    "小湊鉄道": ("Kominato", "KM"),
    "会津鉄道": ("Aizu", "AT"),
    "北条鉄道": ("Hojo", "HJ"),
    "茨城交通": ("Ibaraki Kotsu", "IK"),
    "鹿島鉄道": ("Kashima", "KT"),
    "阪神電気鉄道": ("Hanshin", "HS"),
    "総武流山電鉄": ("Ryutetsu", "RN"),
    "流鉄": ("Ryutetsu", "RN"),
    "東京モノレール": ("Tokyo Mono", "MO"),
    "岡山電気軌道": ("Okaden", "OK"),
    "横浜シーサイドライン": ("Seaside", "SL"),
    "蒲原鉄道": ("Kambara", "KB"),
    "連絡駅": ("Transfer", "TR"),
}


MANUAL = {
    "廚川": "Kuriyagawa",
    "飛騨国府": "Hida-Kokufu",
    "豊前桝田": "Buzen-Masuda",
    "筑前岩屋": "Chikuzen-Iwaya",
    "動物園": "Dobutsuen",
    "武蔵溝ノ口": "Musashi-Mizonokuchi",
    "北朝霞": "Kita-Asaka",
    "南越谷": "Minami-Koshigaya",
    "新八柱": "Shin-Yahashira",
    "立川": "Tachikawa",
    "北新地": "Kitashinchi",
    "野田阪神": "Noda-Hanshin",
    "大阪": "Osaka",
    "JR難波": "JR Namba",
    "天王寺": "Tennoji",
    "三ノ宮": "Sannomiya",
    "神戸高速線": "Kobe Kosoku",
    "JR淡路": "JR Awaji",
    "祇園四条": "Gion-Shijo",
    "丹波橋": "Tambabashi",
    "東西線": "Tozai Line",
    "京津線": "Keishin Line",
    "名古屋": "Nagoya",
    "富山": "Toyama",
    "黒部宇奈月温泉": "Kurobe-Unazukionsen",
}


def ascii_name(s):
    for a, b in (
        ("\u2010", "-"),
        ("\u2011", "-"),
        ("\u2013", "-"),
        ("\u00b7", "-"),
        ("\u30fb", "-"),
        ("\u2019", "'"),
    ):
        s = s.replace(a, b)
    s = re.sub(r"\s+(Station|station|Stop|stop)\b", "", s)
    s = re.sub(r"\s*\(.*?\)", "", s)
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    return re.sub(r"\s+", " ", s.replace(",", " ")).strip()


def line_word(en):
    en = ascii_name(en)
    en = re.sub(r"hon$", "", en) if len(en) > 5 else en
    return en[:1].upper() + en[1:]


# ---- what the tables already have
have = set()
for f in glob.glob(FILES + "/Area*/line_*.txt"):
    a = int(re.search(r"Area(\d)", f).group(1))
    for ln in open(f, encoding="utf8"):
        p = ln.split(",")
        if len(p) > 2 and p[0].startswith("0x"):
            have.add((a, int(p[0], 16), int(p[1], 16)))

md = {}
for r in csv.DictReader(open(D + "metrodroid_rail.csv", encoding="utf8")):
    if r["oper_en"] != "Test" and r["name"] and not r["name"].startswith("*"):
        md[(int(r["area"]), int(r["line"], 16), int(r["station"], 16))] = r
sc = {}
for r in list(csv.reader(open(D + "station_codes.csv", encoding="utf8")))[1:]:
    if r and r[0] and not r[5].startswith("*") and r[3] != "試験":
        sc[(int(r[0], 16), int(r[1], 16), int(r[2], 16))] = r

# English names: Metrodroid, then Wikidata by Japanese name (most common reading)
import math


def dist(a, b):
    x = math.radians(b[1] - a[1]) * math.cos(math.radians((a[0] + b[0]) / 2))
    return 6371000 * math.hypot(x, math.radians(b[0] - a[0]))


wd = collections.defaultdict(collections.Counter)
wdc = collections.defaultdict(list)
for x in json.load(open(D + "wd_en.json", encoding="utf8")):
    if "en" in x:
        ja = re.sub(r"[（(].*?[)）]", "", x["ja"])
        ja = re.sub(r"(駅|停留場|停留所)$", "", ja).strip()
        en = ascii_name(x["en"])
        if (
            re.search(r"[^\x20-\x7e]", x["en"].encode("ascii", "ignore").decode())
            or not en
        ):
            continue
        wd[ja][en] += 1
        m = re.match(r"Point\(([-\d.]+) ([-\d.]+)\)", x.get("coord", ""))
        if m:
            wdc[ja].append(((float(m.group(2)), float(m.group(1))), en))


def wd_name(ja, k):
    r = md.get(k)
    try:
        here = (float(r["lat"]), float(r["lon"])) if r and float(r["lat"]) else None
    except ValueError:
        here = None
    if here and wdc.get(ja):
        d, en = min((dist(here, c), en) for c, en in wdc[ja])
        if d < 3000:
            return en
    if wd.get(ja) and len(wd[ja]) == 1:
        return next(iter(wd[ja]))
    return None


LN = collections.defaultdict(collections.Counter)


def lnorm(s):
    s = re.sub(r"[（(].*?[)）]", "", s).strip()
    return re.sub(r"(本線|線)$", "", s)


for x in json.load(open(D + "wd_lines.json", encoding="utf8")):
    en = ascii_name(x["en"])
    en = re.sub(r"\s+(Main Line|Line|Branch Line|Railway Line)$", "", en)
    en = re.sub(
        r"^(JR|Meitetsu|Tobu|Keio|Odakyu|Seibu|Keisei|Nishitetsu|Kotoden|Toei|Tokyu|Keikyu|Kintetsu|Sotetsu|Kantetsu|Chichibu Railway|Izuhakone|Shizuoka Railway|Toyohashi Railway|Hakone Tozan|Fujikyu) ",
        "",
        en,
    )
    LN[(x.get("opja"), lnorm(x["ja"]))][en] += 1
    LN[(None, lnorm(x["ja"]))][en] += 1
OPS = collections.defaultdict(set)
for op, key in list(LN):
    if op:
        OPS[op].add(key)
LINE_FIX = {
    "秩父本線": "Main",
    "常総線": "Joso",
    "常磐新線": "",
    "天竜浜名湖線": "",
    "天竜浜名湖": "",
    "真岡線": "",
    "わたらせ渓谷線": "",
    "大洗鹿島線": "Oarai-Kashima",
    "北総線": "",
    "大月線": "Otsuki",
    "河口湖線": "Kawaguchiko",
    "上高地線": "Kamikochi",
    "駿豆線": "Sunzu",
    "大雄山線": "Daiyuzan",
    "鉄道線": "",
    "西名古屋港線": "",
    "樽見線": "",
    "樽見鉄道": "",
    "智頭線": "",
    "桃花台線": "",
    "岳南鉄道線": "",
    "城北": "Johoku",
    "宮地岳線": "Kaizuka",
    "ディズニーリゾートライン": "",
    "上信": "",
    "竜ヶ崎線": "Ryugasaki",
    "モンキーパークモノレール線": "Monorail",
    "モノレール": "Monorail",
    "共通": "Kotohira",
    "中村": "Nakamura",
    "阿佐": "Asa",
    "ごめんなはり": "Asa",
    "会津鉄道": "",
    "小倉線": "",
    "野田線": "Urban Park",
    "副都心線": "Fukutoshin",
    ("横浜市交通局", "1号線"): "Blue",
    ("横浜市交通局", "3号線"): "Blue",
    ("横浜市交通局", "4号線"): "Green",
    ("千葉都市モノレール", "1号線"): "#1",
    ("千葉都市モノレール", "１号"): "#1",
    ("千葉都市モノレール", "2号線"): "#2",
    ("京成電鉄", "本線"): "Main",
    ("相模鉄道", "本線"): "Main",
    ("富山地方鉄道", "本線"): "Main",
}


def line_name(co, lja):
    if (co, lja) in LINE_FIX:
        return LINE_FIX[(co, lja)] or None
    if lja in LINE_FIX:
        return LINE_FIX[lja] or None
    m = re.search(r"[（(](.*?線)[)）]", lja)
    if m:
        lja = m.group(1)
    lja = re.sub(r"^\d+号線\s*", "", lja).split("及び")[0]
    lja = re.sub(r"本$", "", lja)
    n = lnorm(lja)
    if not n:
        return None
    c = LN.get((co, n))
    if not c:  # Wikidata labels often carry the company: 名鉄名古屋本線, 東武伊勢崎線
        keys = [k for k in OPS.get(co, ()) if k.endswith(n) and len(k) - len(n) <= 3]
        if len(keys) == 1:
            c = LN[(co, keys[0])]
    c = c or LN.get((None, n))
    return c.most_common(1)[0][0] if c else None


for k, v in json.load(open(D + "wikidata_names.json", encoding="utf8")).items():
    wd[k][ascii_name(v)] += 5
md_name = {}
for r in md.values():
    if r["name_en"]:
        md_name.setdefault(r["name"], ascii_name(r["name_en"]))
line_en = {}  # (area, line, company) -> English line word
for (a, l, s), r in md.items():
    if r["line_en"]:
        line_en.setdefault((a, l, r["oper"]), line_word(r["line_en"]))
        line_en.setdefault((a, l, None), line_word(r["line_en"]))

no_line = collections.Counter()
rows, no_name, no_co = collections.defaultdict(list), [], collections.Counter()
for k in sorted((set(md) | set(sc)) - have):
    a, l, s = k
    if k in md:
        r = md[k]
        co, ja = r["oper"], r["name"]
        en = ascii_name(r["name_en"]) if r["name_en"] else None
        lja = sc[k][4] if k in sc else r["line_local"]
    else:
        r = sc[k]
        co, ja, en, lja = r[3], r[5], None, r[4]
    if k in sc:
        co, ja = sc[k][3], sc[k][5]
    if ja.startswith("1日"):
        continue  # a ticket type, not a station
    ja_n = re.sub(r"[（(].*?[)）]", "", ja.split("、")[0]).strip()
    en = MANUAL.get(ja_n) or wd_name(ja_n, k) or en
    en = (
        en
        or md_name.get(ja)
        or (wd[ja_n].most_common(1)[0][0] if wd.get(ja_n) else None)
    )
    if not en:
        no_name.append((k, co, ja))
        continue
    if co in JR:
        pre, badge = JR[co], "JR"
    elif co in CO:
        pre, badge = CO[co]
    else:
        no_co[co] += 1
        continue
    fixed = (co, lja) in LINE_FIX or lja in LINE_FIX
    lw = (
        line_name(co, lja)
        if fixed
        else (
            line_name(co, lja) or line_en.get((a, l, co)) or line_en.get((a, l, None))
        )
    )
    lw = lw or ""
    if not fixed and not line_name(co, lja) and co != "連絡駅":
        no_line[(co, lja, lw)] += 1
    lw = {"Hon": "Main"}.get(lw, lw)
    lw = re.sub(
        r"^(Meitetsu|Tobu|Keio|Odakyu|Seibu|Keisei|Nishitetsu|Kotoden|Toei|Tokyu|Keikyu|Sotetsu|Kanto Railway) ",
        "",
        lw,
    )
    if co == "連絡駅":
        lw = ""
    name = f"{pre} {lw}".strip() if lw.lower() not in ("", "main", pre.lower()) else pre
    rows[(a, l)].append((s, name, en, badge))

print(
    "to add",
    sum(map(len, rows.values())),
    "no English name",
    len(no_name),
    "no company",
    dict(no_co),
)
print("lines without a Wikidata name", len(no_line))
if "--write" in sys.argv:
    for (a, l), sts in rows.items():
        d = f"{FILES}/Area{a:X}"
        os.makedirs(d, exist_ok=True)
        fn = f"{d}/line_0x{l:02X}.txt"
        text = (
            open(fn, encoding="utf8", newline="").read() if os.path.exists(fn) else ""
        )
        nl = "\r\n" if "\r\n" in text else "\n"
        if text and not text.endswith("\n"):
            text += nl
        for s, name, en, badge in sts:
            text += f"0x{l:02X},0x{s:02X},{name},{en},0,{badge}{nl}"
        open(fn, "w", encoding="utf8", newline="").write(text)
    print("written")
