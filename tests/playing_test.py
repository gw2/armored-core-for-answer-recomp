"""The player instructions against the game they are about: every setting, key, menu name and file in PLAYING.md is really there.

  python -I tests/playing_test.py        (tools\\run_tests.ps1 -Documents runs it; no game is started)

The same file is in both games' repositories. The menu names, the words PLAYING.md has in capitals, are looked up in the game's own menu
texts (the player's copy of the game, game or game_fa beside this repository's README) and in the port's (the texts in its source). Every
name is looked at, so one that is written into PLAYING.md later is checked too."""
import os, re, struct, unittest, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AC4 = os.path.isdir(os.path.join(ROOT, "ac4"))
PORT = "ac4" if AC4 else "acfa"
DOC = os.path.join(ROOT, "PLAYING.md") if AC4 else os.path.join(ROOT, "acfa", "PLAYING.md")
TEXTS = os.path.join(ROOT, "game", "lang", "us", "text", "menu", "menu.fmg") if AC4 else os.path.join(ROOT, "game_fa", "bind", "boot.bnd")

# Capitals that name nothing in a menu.
WORDS = {"AC", "AP", "IP", "PC", "LAN", "UDP", "HTTPS", "USA", "README", "ROADMAP", "CHANGELOG", "VERSION"}
# What a row of the keyboard table is about: the settings that hold its keys, in the order the row gives them.
ROWS = {
    "Move": ["lstick_up", "lstick_left", "lstick_down", "lstick_right"], "Lock on": ["lstick_press"],
    "Aim": ["rstick_up", "rstick_down", "rstick_left", "rstick_right"], "Reset view": ["rstick_press"], "Right weapon": ["a"], "Left weapon": ["x"],
    "Shoulder weapon": ["b"], "Over Boost": ["y"], "Boost": ["left_trigger"], "Quick Boost": ["right_trigger"],
    "Switch left / right weapon": ["left_shoulder", "right_shoulder"], "Pause": ["start"], "Back": ["back"],
} if AC4 else {
    "Left stick": ["lstick_up", "lstick_left", "lstick_down", "lstick_right", "lstick_press"],
    "Right stick": ["rstick_up", "rstick_down", "rstick_left", "rstick_right", "rstick_press"], "A": ["a"], "B": ["b"], "X": ["x"], "Y": ["y"],
    "Left trigger / right trigger": ["left_trigger", "right_trigger"], "Left bumper / right bumper": ["left_shoulder", "right_shoulder"],
    "D-pad": ["dpad_up", "dpad_down", "dpad_left", "dpad_right"], "START": ["start"], "BACK": ["back"],
}
UNTOLD = {"dpad_up", "dpad_down", "dpad_left", "dpad_right"} if AC4 else set()   # (the D-pad has the arrow keys too: the table names them once, for aiming)
KEYS = {"right button": "RMB", "left button": "LMB", "middle button": "MMB", "enter": "Return", "esc": "Escape"}
MOUSE = {"Right click": ("right", "B"), "Middle button": ("Middle", "Y"), "Side button, back": ("X1", "X"), "Side button, forward": ("X2", "START")}


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8", errors="replace") as f:
        return f.read()


def game_texts(data):
    """The texts in a file of the game: UTF-16, each ended by a zero; in an archive (BND3) those of every file in it."""
    if data[:4] == b"BND3":
        found = set()
        (count,), step = struct.unpack_from(">I", data, 0x10), 0x18 if data[0x0C] == 0xE4 else 0x14
        for i in range(count):
            _, size, at = struct.unpack_from(">III", data, 0x20 + i * step)
            part = data[at:at + size]
            try:
                part = zlib.decompress(part)
            except zlib.error:
                pass
            found |= game_texts(part)
        return found
    return {m[1::2].decode("ascii") for m in re.findall(rb"(?:\0[\x20-\x7e]){2,}(?=\0\0)", data)}


def plain(text):
    return re.sub(r"\s+", " ", text).strip().upper()


class Port:
    """What the source says: the texts the port shows, its settings, its keys and what the mouse buttons do."""

    def __init__(self):
        folder = os.path.join(ROOT, PORT, "src")
        whole = "\n".join(read(PORT, "src", f) for f in sorted(os.listdir(folder)))
        self.code = re.sub(r"(?m)(^|\s)//.*$", "", whole)
        self.texts = {plain(s) for s in re.findall(r'"((?:[^"\\\n]|\\.)*)"', self.code)}
        self.settings = {name: (kind, default.strip()) for kind, name, default in
                         re.findall(r'REXCVAR_DEFINE_(\w+)\(\s*(\w+),\s*("[^"]*"|[^,]+),', self.code)}
        self.keys = {name: keys.split(",") for name, keys in re.findall(r'\{"[^"]+", "keybind_(\w+)", "([^"]+)"[,}]', self.code)}
        self.mouse = dict(re.findall(r"Button::k(Middle|X1|X2)\)\s*\{?\s*(?:\+\+\w+;\s*)?QueueKey\(kKey(\w+)\)", self.code))
        right = re.search(r"(?:right > 0\) QueueKey\(|i < right_clicks; \+\+i\) \{[^}]*(?:\{\}[^}]*)?SendKey\(ctx, base, dialog, )kKey(\w+)\)", self.code)
        self.mouse["right"] = right[1] if right else ""
        self.app = (re.search(r"REX_DEFINE_APP\((\w+)", self.code) or [None, ""])[1]   # (its settings file is <app>.toml)
        first = re.search(r"kPlayer1Xuid = 0x(\w+)", self.code)
        self.players = ["%016X" % (int(first[1], 16) + i) for i in range(4)] if first else []   # (the folders of players 1 to 4)
        self.window = {name: key for name, key in re.findall(r'RegisterBind\("(bind_\w+)", "(F\d+)"', self.code)}


def menu_names(text):
    text = re.sub(r"`[^`]*`|\]\([^)]*\)", " ", text)
    word = r"[A-Z0-9][A-Z0-9'/&-]*"
    names = re.findall(r"(?<![\w.-])%s(?: (?:%s|\+|/(?= [A-Z])))*(?![\w-])" % (word, word), re.sub(r"[ \t\r\n]+", " ", re.sub(r"\r?\n\s*\r?\n|\|", " . ", text)))
    return sorted({n for n in names if re.search("[A-Z]{2}", n)} - WORDS)


def table(text, first):
    """The rows of the table whose heading starts with `first`."""
    m = re.search(r"(?m)^\| %s \|.*\n\|[-| ]+\|\n((?:\|.*\n)+)" % re.escape(first), text)
    return dict([c.strip() for c in row.strip().strip("|").split("|", 1)] for row in m[1].splitlines()) if m else {}


def keys_told(text):
    """'W A S D (press: F)' -> one set of keys for each of the row's settings."""
    press = re.search(r"\(press: ([^)]*)\)", text)
    main = re.sub(r"\([^)]*\)", "", text).split(", or")[0].strip()
    name = lambda k: KEYS.get(k.strip().lower(), k.strip())
    if main == "Arrow keys":
        sets = [["Up"], ["Down"], ["Left"], ["Right"]]
    elif re.fullmatch(r"\w( \w)+", main):
        sets = [[k] for k in main.split()]
    else:
        sets = [[name(k) for k in part.split(" or ")] for part in main.split(" / ")]
    return sets + ([[name(k) for k in press[1].split(" or ")]] if press else [])


def wrong(text, port, shown):
    """Everything PLAYING.md's text has that the game has not: a list for each kind."""
    out = {"menus": [n for n in menu_names(text) if n not in shown and n not in port.texts
                     and not all(p in shown or p in port.texts for p in n.split(" / "))], "settings": [], "keys": [], "mouse": [], "files": []}
    for name, value in re.findall(r"\b(%s_[a-z0-9_]+)\b(?!\.)(?: = (\w+))?" % PORT, text):
        kind, default = port.settings.get(name, ("", ""))
        if not kind:
            out["settings"].append("%s: no such setting" % name)
        elif value and (kind != "BOOL" or value not in ("true", "false") or value == default):
            out["settings"].append("%s = %s: it is a %s, %s without it" % (name, value, kind, default))
    rows = table(text, "Action" if AC4 else "Controller input")
    told = set()
    for row, keys in rows.items():
        settings, sets = ROWS.get(row, []), keys_told(keys)
        told |= set(settings)
        if not settings or [sorted(s) for s in sets] != [sorted(port.keys.get(s, [])) for s in settings]:
            out["keys"].append("%s: %s; the game has %s" % (row, keys, {s: port.keys.get(s) for s in settings}))
    out["keys"] += ["%s is in no row" % k for k in sorted(set(port.keys) - told - UNTOLD)]
    for bind, said in (("bind_quit", r"(F\d+) quits"), ("bind_fullscreen", r"(F\d+) switches between fullscreen and a window")):
        if (re.search(said, text) or ["", "nothing"])[1] != port.window.get(bind):
            out["keys"].append("%s is %s" % (bind, port.window.get(bind)))
    rows = table(text, "Mouse")
    for row, (button, does) in MOUSE.items():
        has = {"Back": "B", "Start": "START"}.get(port.mouse.get(button), port.mouse.get(button))
        if has != does or not re.search(r"(^|\()%s\b" % does, rows.get(row, "")):
            out["mouse"].append("%s: '%s'; the game has %s" % (row, rows.get(row), has))
    here = os.path.dirname(DOC)
    for link in re.findall(r"\]\(([^)#]+)[^)]*\)", text):
        if "://" not in link and not os.path.exists(os.path.join(here, link)):
            out["files"].append("link to " + link)
    for quoted in re.findall(r"`([^`]+)`", text):
        name = re.sub(r"^python ", "", " ".join(quoted.split())).split(" <")[0].split(" B13E")[0].replace("\\", "/")
        if "=" in name or name in port.settings:
            continue
        saved = re.search(r"Saved Games/(Armored Core[^/]*)", name)
        if saved:   # (the player's folder: either game's. The port asks Windows for Saved Games and adds the name)
            good = saved[1].upper() in port.texts
        elif "/out/build/" in name:
            good = '"name": "%s"' % name.split("/")[-1] in read(PORT, "CMakePresets.json")
        elif "/" in name or name.endswith(".bat"):
            good = os.path.exists(os.path.join(ROOT, name))
        elif name.endswith(".exe"):
            good = re.search(r"add_executable\(%s\b" % name[:-4], read(PORT, "CMakeLists.txt")) is not None
        elif name.endswith(".toml"):
            good = name == port.app + ".toml"
        elif re.fullmatch("[0-9A-F]{16}", name):
            good = name in port.players
        else:   # (a folder the port itself makes, or a setting of the SDK's, which the example of a settings file has)
            good = name.upper() in port.texts or AC4 and re.search(r"(?m)^#? ?%s = " % re.escape(name), read("ac4", "ac4.example.toml")) is not None
        if not good:
            out["files"].append(quoted)
    return out


class Playing(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text, cls.port = read(DOC), Port()
        with open(TEXTS, "rb") as f:
            cls.shown = {plain(t) for t in game_texts(f.read())}
        cls.wrong = wrong(cls.text, cls.port, cls.shown)

    def test_menu_names(self):
        self.assertGreater(len(menu_names(self.text)), 20)
        self.assertEqual(self.wrong["menus"], [], "in PLAYING.md, but in no text of the game or the port")

    def test_settings(self):
        self.assertRegex(self.text, PORT + r"_\w+ = ")
        self.assertEqual(self.wrong["settings"], [])

    def test_keys(self):
        self.assertEqual(self.wrong["keys"], [])

    def test_mouse_buttons(self):
        self.assertEqual(self.wrong["mouse"], [])

    def test_files_and_links(self):
        self.assertEqual(self.wrong["files"], [])

    def test_a_mistake_is_found(self):
        """The same text with a mistake of each kind put in: each one has to come out."""
        text = self.text.replace("SERVER LIST", "SERVERS LISTED").replace("F10 quits", "F9 quits").replace("| Middle button | Y |", "| Middle button | X |")
        text = re.sub(PORT + r"_online_directory", PORT + "_online_folder", text).replace("(README.md)", "(READING.md)").replace("(../README.md", "(../READING.md")
        text = re.sub(r"\| Q / E \|", "| E / Q |", text)
        bad = wrong(text, self.port, self.shown)
        self.assertEqual(bad["menus"], ["SERVERS LISTED"])
        self.assertEqual(len(bad["keys"]), 2, bad["keys"])
        self.assertEqual([len(bad[k]) > 0 for k in ("settings", "mouse", "files")], [True] * 3, bad)


if __name__ == "__main__":
    unittest.main()
