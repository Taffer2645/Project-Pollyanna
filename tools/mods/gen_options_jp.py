import io, os, re, sys
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(root, "tools", "disasm", "tools"))
src = io.open(os.path.join(root, "tools", "disasm", "tools", "ebToString.py"), encoding="utf-8").read()
m = re.search(r"table_jp = \{(.*?)\n\}", src, re.S)
pairs = re.findall(r'(0x[0-9A-Fa-f]+):\s*"([^"]*)"', m.group(1))
kana = {}
for code, ch in pairs:
    if len(ch) == 1 and ord(ch) >= 0x3000:
        kana.setdefault(ord(ch), int(code, 16))
kana[ord("ー")] = 0xD0  # the long vowel bar is the dash tile

T = [
 # labels
 ("Aspect ratio", "アスペクトひ"), ("Scaling", "かくだい"), ("Screen filter", "がめん フィルター"),
 ("Scanline strength", "スキャンラインの こさ"), ("Screen curve", "がめんの まがり"),
 ("Colours", "いろあい"), ("Motion smoothing", "なめらか ひょうじ"), ("Pixel shape", "ドットの かたち"),
 ("Fullscreen", "フルスクリーン"), ("Sprite flicker", "スプライトの ちらつき"), ("Video signal", "えいぞう しんごう"), ("Composite", "コンポジット"), ("TV cable: colours bleed", "テレビの ケーブル: いろが にじむ"), ("Removed", "なくす"),
 ("Sprites never flicker", "ちらつかない"), ("Sprites flicker, as on NES", "ファミコンと おなじく ちらつく"), ("Window size", "ウィンドウサイズ"), ("Cutscenes", "イベントシーン"),
 ("Master volume", "ぜんたいの おんりょう"), ("Music volume", "おんがくの おんりょう"),
 ("Sound volume", "こうかおんの おんりょう"), ("Sound output", "しゅつりょく"), ("Tone", "おんしつ"),
 ("In background", "うらに いる とき"), ("B action", "Bボタン"), ("Start action", "スタートボタン"),
 ("Select action", "セレクトボタン"), ("Message speed", "メッセージスピード"), ("Autosave", "オートセーブ"),
 ("Running", "はしる"), ("Instant win", "そくしょう"), ("Party catch-up", "なかまの レベルあわせ"), ("Encounters", "てきと であう ひんど"), ("EXP", "けいけんち"), ("Money", "おかね"),
 ("Pass on items", "もちものを なかまへ"), ("Info bar", "じょうほうバー"), ("Unequip", "そうびを はずす"),
 ("Talk button", "はなすボタン"), ("Preset names", "なまえの こうほ"), ("Reduce flashing", "てんめつを おさえる"),
 ("Screen shake", "がめんの ゆれ"), ("Rumble", "しんどう"), ("Pad rumbles on hits, quakes", "こうげきや じしんで パッドが ふるえる"), ("Touch controls", "タッチボタン"), ("Shown even with a gamepad", "コントローラが あっても だす"), ("Never shown", "ださない"), ("Shown on a touch", "タッチで でる"), ("Colour filter", "しきかく ほせい"), ("Run button", "はしるボタン"),
 ("No, keep playing", "いいえ つづける"), ("Yes, quit", "はい おわる"), ("Yes, go to title", "はい タイトルへ"),
 ("Gameplay", "ゲーム"), ("Graphics", "がめん"), ("Audio", "サウンド"), ("Accessibility", "アクセシビリティ"),
 ("Controls", "そうさ"), ("Return to title screen", "タイトルへ もどる"), ("Quit game", "ゲームを おわる"),
 ("Mods", "MOD"), ("EarthBound Features", "MOTHER2の きのう"), ("Battles", "せんとう"),
 ("Remove battle delay", "せんとうの まちを なくす"), ("Back", "もどる"), ("Settings", "せってい"),
 # values
 ("Auto", "じどう"), ("Pixel perfect", "せいすうばい"), ("Fit", "ぴったり"), ("None", "なし"),
 ("Smooth", "なめらか"), ("Scanlines", "スキャンライン"), ("Stats", "ステータス"), ("Map", "マップ"),
 ("Run", "はしる"), ("Slowest", "とても おそい"), ("Slow", "おそい"), ("Normal", "ふつう"), ("Fast", "はやい"),
 ("Fastest", "とても はやい"), ("Original", "オリジナル"), ("NTSC TV", "NTSCテレビ"), ("Sony TV", "ソニーテレビ"),
 ("Flat", "たいら"), ("NES 8:7", "ファミコン 8:7"), ("Square", "せいほうけい"), ("On", "オン"), ("Off", "オフ"), ("Rare", "めったにない"), ("Fewer", "すくなめ"), ("More", "おおめ"), ("Half", "はんぶん"), ("Double", "2ばい"), ("Triple", "3ばい"),
 ("Extended", "ひろげる"), ("Default", "ひょうじゅん"), ("Stereo", "ステレオ"), ("Mono", "モノラル"),
 ("Soft", "やわらか"), ("Enhanced", "きょうか"), ("Mute", "けす"), ("Play", "ならす"),
 ("Protanopia", "Pがた"), ("Deuteranopia", "Dがた"), ("Tritanopia", "Tがた"), ("Toggle", "きりかえ"),
 ("Hold", "おしつづける"), ("Fixed", "かいりょう"),
 # hints
 ("Crisp, unfiltered pixels", "くっきりした ドット"), ("Softens the pixel edges", "ドットの ふちを なめらかに"),  ("Dark lines like an old TV", "むかしの テレビの よこじま"),  ("Sharp, may leave borders", "くっきり ふちが のこることも"),
 ("Fills window, less sharp", "ウィンドウいっぱい すこし ぼやける"), ("How dark the scanlines are", "よこじまの こさ"),
 ("How curved the screen is", "がめんの まがりぐあい"), ("Standard emulator colours", "エミュレータの ふつうの いろ"),
 ("Colours of the NES signal", "ファミコンの しんごうの いろ"), ("Sony TV: warmer, richer", "ソニーテレビ: あたたかく こい いろ"),
 ("Smoother on 120Hz+ screens", "120HZいじょうの がめんで なめらか"), ("Original 60 fps motion", "もとの 60FPSの うごき"),
 ("NES pixels, as on a CRT TV", "テレビと おなじ ファミコンの ドット"), ("Square pixels, no stretch", "せいほうけいの ドット"),
 ("Cutscenes fill wide screens", "イベントシーンも ワイドで みる"),
 ("Black bars beside cutscenes", "イベントシーンは りょうはしに くろい おび"), ("Shows your party stats", "なかまの ステータスを みる"),
 ("Opens the map outdoors", "そとで マップを ひらく"), ("Opens the map", "マップを ひらく"), ("Hold it to run", "おしている あいだ はしる"),
 
 ("Clear NES sound", "すんだ ファミコンの おと"),
 ("Softer, like an old TV", "むかしの テレビのような やわらかい おと"), ("Fuller, with a slight echo", "すこし ひびく ゆたかな おと"),
 ("Silent when in another window", "うらに いる ときは けす"), ("Plays on in another window", "うらに いても ならす"),
 ("Drums in menus", "メニューの ドラム"), ("Drums keep playing in menus", "メニューでも ドラムを ならす"),
 ("Menus mute drums, as on NES", "メニューでは ドラムを けす"),
 ("Remove delay in battles", "せんとうの まちじかんを なくす"), ("Set it while playing a game", "ゲームちゅうに かえられます"),
 
 ("Encounters, rewards and pace", "てきとの であい ほうしゅう はやさ"), ("Features from EarthBound", "MOTHER2から きた きのう"), 
 ("Flashes dimmed and slowed", "てんめつを くらく ゆっくりに"), ("Flashes as in the original", "もとの ままの てんめつ"),
 ("The screen shakes when hit", "こうげきを うけると がめんが ゆれる"), ("The screen stays still", "がめんは ゆれない"),
 ("Original colours", "もとの いろ"), ("For red colour blindness", "Pがた しきかくの ひと むけ"),
 ("For green colour blindness", "Dがた しきかくの ひと むけ"), ("For blue colour blindness", "Tがた しきかくの ひと むけ"),
 ("Press to run, again to walk", "おすと はしる もういちど おすと あるく"),
 ("Select or Start: only you run", "セレクトか スタート: じぶんだけ はやく"),
 ("Select or Start: all speed up", "セレクトか スタート: ぜんぶ はやく"),
 ("No running, as the original", "もとの ように はしれない"), ("Run speeds up only you", "はしると じぶんだけ はやくなる"),
 ("Run speeds up the whole game", "はしると ゲーム ぜんたいが はやくなる"), ("Beat weak enemies at once", "よわい てきには すぐに かつ"),
 ("Allies join near your level", "なかまが ちかい レベルで くわわる"),
  ("Show more info in menus", "メニューに くわしい じょうほうを だす"),  ("Unequip from the State menu", "つよさの がめんで そうびを はずせる"),  ("Talk or check with one button", "ひとつの ボタンで はなす しらべる"),
 ("Preset names on name select", "なまえを えらぶ ときに こうほを だす"), 
 ("Unsaved progress will be lost", "セーブしていない ところは きえます!"),
 ("Rounded", "まるみ"), ("LCD", "えきしょう"), ("Rounds off jagged edges", "ギザギザを まるく"),
 ("A thin grid, like a handheld", "けいたいきの ような こまかい ます"),
 ("Screen style", "がめんの みため"), ("Colours, filters and TV look", "いろ フィルター テレビ"),
 ("Fills the whole screen", "がめん いっぱいに ひょうじ"), ("Plays in a window", "ウィンドウで ひょうじ"),
 ("Window size, in NES screens", "ウィンドウの おおきさ"), ("No tearing, may add lag", "ずれないが すこし おくれる"),
 ("Less lag, may tear", "おくれないが ずれることも"), ("Follows the window shape", "ウィンドウの かたちに あわせる"),
 ("How wide the view is", "みえる はばの ひろさ"), ("Saves on new areas and wins", "あたらしい ばしょや しょうりで セーブ"),
 ("Saves only when you call Dad", "パパに でんわした ときだけ セーブ"), ("Lead parts a little apart", "メロディが すこし さゆうに"),
 ("One channel, as the NES", "ファミコンと おなじ モノラル"), ("Volume of everything", "ぜんたいの おおきさ"),
 ("Volume of the music", "おんがくの おおきさ"), ("Volume of sound effects", "こうかおんの おおきさ"),
 ("How fast text appears", "もじが でる はやさ"),
 ("Window flavour", "ウィンドウの いろ"), ("Plain", "ふつう"), ("Mint", "ミント"), ("Strawberry", "いちご"),
 ("Banana", "バナナ"), ("Peanut", "ピーナッツ"), ("Colour inside text windows", "ウィンドウの なかの いろ"),
 ("Save game", "セーブする"), ("Saved!", "セーブしました!"), ("Can't save right now", "いまは セーブできない"),
 ("Save to this game's slot", "この ゲームに セーブする"), ("Only while walking around", "あるいている ときだけ"),
 # controls
 ("Up", "うえ"), ("Down", "した"), ("Left", "ひだり"), ("Right", "みぎ"), ("Start", "スタート"),
 ("Select", "セレクト"), ("Talk", "はなす"), ("Fast fwd", "はやおくり"), ("Keys", "キー"), ("Pad", "パッド"),
 ("Reset to defaults", "しょきせっていに もどす"), ("Press a key. Esc: cancel", "キーを おしてね ESC: やめる"),
 ("Press button. Wait: cancel", "ボタンを おしてね まつと やめる"), ("%s: change  %s: clear", "%s: かえる  %s: けす"),
 ("No gamepad found.", "ゲームパッドが ありません"), ("How often battles happen", "てきに であう ひんど"), ("Increase/Decrease money and EXP gained", "もらえる おかねと けいけんちを かえる"), ("New", "あたらしい"), ("A map of every area", "どこでも くわしい ちず"), ("Town maps, as on NES", "まちの ちず ファミコンと おなじ"), ("%s always opens settings.", "%sで いつでも せってい"),
 ("%s or %s: Settings", "%sか %s: せってい"), ("Saved", "セーブしました"),
 # mods page
 ("None in the mods folder", "MODSフォルダは からです"),
   # language
 ("Language", "ことば"), ("English", "えいご"), ("Language of Settings and the port's own text", "せっていなどの ことば"),
 # second screen (the State window's words as MOTHER's own: window_tiles.asm;
 # Goods and the item actions as its command and item windows)
 ("Second screen", "2つめの がめん"), ("Map, State, Goods on another screen", "マップ STATE グッズを べつの がめんに"),
 ("Only the game's screen", "ゲームの がめんだけ"), ("Goods", "グッズ"), ("Follow", "げんざいち"),
 ("No map here", "ここの マップは ない"), ("No game yet", "ゲームを はじめていない"), ("Drawing the map", "マップを かいている"),
 ("Can't do that now", "いまは できない"), ("Use", "つかう"), ("Eat", "たべる"), ("Give", "わたす"), ("Drop", "すてる"),
 ("Lvl", "LV"), ("Offense", "オフェンス"), ("Defense", "ディフェンス"), ("Fight", "ファイト"), ("Speed", "スピード"),
 ("Wisdom", "かしこさ"), ("Strength", "たいりょく"), ("Force", "フォース"), ("Exp", "EX"), ("Next level", "つぎの LVまで"),
 ("Equipped", "そうび"), ("Melodies", "メロディ"), ("Cash", "おかね"), ("Prev", "まえ"), ("Next", "つぎ"), ("State", "STATE"), ("Look", "みる"),
 # (missing before: the US-only pages, Unequip and How many?)
 ("A: Unequip item", "A: そうびを はずす"), ("Aerial lead: soft and noisy", "アンテナせん: ぼやけて ノイズ"),
 ("Always on with Rolling HP", "ローリングHPでは つねに オン"), ("Old TV: glow, mask, signal", "むかしの テレビ: ひかり マスク しんごう"),
 ("Buy multiple items", "まとめがい"), ("Buy up to 9 of an item", "いちどに 9こまで かえる"),
 ("Weapon", "ぶき"), ("Coin", "コイン"), ("Ring", "リング"), ("Pendant", "ペンダント"),
 ("Enemies appear on the map", "てきが マップに あらわれる"), ("Items go to whoever has room", "もちものが いっぱいなら なかまへ"),
 ("Gentler, softer colours", "やさしく やわらかい いろ"), ("HP rolls down: heal in time", "HPが へっていく: まにあえば たすかる"),
 ("How many?", "いくつ?"), ("Loses its protection", "まもりが なくなる"),
 ("Phones let Minnie keep items", "でんわで ミニーが あずかる"), ("No room in Goods", "もちものが いっぱい"),
 ("Nothing worn there", "なにも そうびしていない"), ("Phone storage", "でんわで あずける"),
 ("Put away in Goods", "もちものに もどした"), ("RGB chip: crisp, bright", "RGBチップ: くっきり あかるい"),
 ("Rolling HP", "ローリングHP"), ("Sharp pixels, RGB cable", "くっきりした ドット RGBケーブル"),
 ("Sharper colour, no rainbows", "いろが くっきり にじまない"), ("Studio monitor: deeper", "スタジオモニター: ふかい いろ"),
 ("Total %u", "ごうけい %u"), ("Using more than one mod at once may cause problems", "MODを いくつも つかうと ふぐあいが でることも"),
 ("Visible enemies", "みえる てき"),
]

missing = set()
for en, ja in T:
    for ch in ja:
        if ord(ch) >= 0x3000 and ord(ch) not in kana:
            missing.add(ch)
if missing:
    print("MISSING", missing); sys.exit(1)
menu = io.open(os.path.join(root, "src/gfx/options_menu.c"), encoding="utf-8").read().replace("'\"'", "")  # a '"' char
labels = set(re.findall(r'"([^"]*)"', menu))
labels |= set(re.findall(r'"([^"]*)"', io.open(os.path.join(root, "src/gfx/companion.c"), encoding="utf-8").read()))
for en, _ in T:
    if en not in labels and en != "English": print("not in menu:", en)  # English: lang.c's
# Hints (they wrap onto two lines): the strings hint_text returns.
body = menu[menu.index("static const char *hint_text(int item) {"):]
body = body[:body.index("\n}\n")]
hints = set(re.findall(r'"([^"]*)"', body))
hints |= set(re.findall(r'draw_hint\([^;]*?"([^"]*)"', menu))

def cstr(s):
    return '"' + "".join(c if ord(c) < 128 else "".join("\\x%02x" % b for b in c.encode("utf-8")) + '""' for c in s) + '"'

out = ['/* MOTHER (Japan): Settings in Japanese. Generated by', ' * tools/mods/gen_options_jp.py (kana codes from the disassembly\'s', ' * tools/ebToString.py table_jp). */',
       '#include "gfx/options_jp.h"', '#include <string.h>', '',
       'static const struct { unsigned cp; unsigned char code; } k_kana[] = {']
for cp in sorted(kana):
    out.append("    { 0x%04X, 0x%02X }, /* %s */" % (cp, kana[cp], chr(cp)))
out += ['};', '', 'unsigned char jp_kana_code(unsigned cp) {',
        '    for (size_t i = 0; i < sizeof(k_kana) / sizeof(k_kana[0]); i++)',
        '        if (k_kana[i].cp == cp) return k_kana[i].code;', '    return 0;', '}', '',
        'static const char *const k_text[][2] = {']
for en, ja in T:
    out.append("    { %s, %s }, /* %s */" % (cstr(en), cstr(ja), ja))
out += ['};', '', 'const char *jp_text(const char *en) {',
        '    for (size_t i = 0; i < sizeof(k_text) / sizeof(k_text[0]); i++)',
        '        if (!strcmp(k_text[i][0], en)) return k_text[i][1];', '    return NULL;', '}', '',
        'int jp_text_count(void) { return (int)(sizeof(k_text) / sizeof(k_text[0])); }',
        'const char *jp_text_english(int i) { return i >= 0 && i < jp_text_count() ? k_text[i][0] : NULL; }', '',
        '/* The hints (Settings\' bottom lines, which wrap onto two). */',
        'static const char *const k_hints[] = {']
for en, _ in T:
    if en in hints: out.append("    %s," % cstr(en))
out += ['};', '', 'int jp_text_is_hint(const char *en) {',
        '    for (size_t i = 0; i < sizeof(k_hints) / sizeof(k_hints[0]); i++)',
        '        if (!strcmp(k_hints[i], en)) return 1;', '    return 0;', '}', '']
io.open(os.path.join(root, "src/gfx/options_jp.c"), "w", encoding="utf-8", newline="\n").write("\n".join(out))
print("ok", len(kana), len(T))
