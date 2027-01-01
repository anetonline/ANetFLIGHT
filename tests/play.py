#!/usr/bin/env python3
"""Calls the door over a socket, the way a BBS does, and plays it.

    tests/play.py anetflight                 plain ANSI, HD in every cell size,
                                             a screen mode without HD, hang-ups
    tests/play.py --land build-test/anetflight   the autopilot flies First Hop
                                             (needs a build with ANF_TESTING)

HD is tested by answering the way SyncTERM 2.0 does.  If djxl (libjxl) is
installed, the pictures are decoded and looked at too.  Anything before the
program is run as a prefix: tests/play.py arch -x86_64 ./anetflight"""
import atexit, base64, os, re, select, shutil, socket, subprocess, sys, tempfile, time

APC, ST = b"\x1b_SyncTERM:", b"\x1b\\"
REV, VER = (b"1;333", b"RGTERM v1.17 (Linux)") if os.environ.get("PLAY_AS") == "rgterm" else (b"1;332", b"SyncTERM 1.10a") if os.environ.get("PLAY_AS") == "1.10" else (b"2;0", b"SyncTERM 2.0")      # who answers


class Call:
    def __init__(self, cmd, hd=None, env=None):
        self.dir = tempfile.mkdtemp(prefix="anf-play-")
        self.cwd = self.dir
        if hd:                                        # and from a long path: OpenDoors has room for 59 characters
            self.cwd = os.path.join(self.dir, "a-folder-with-a-long-name-" * 3)
            os.mkdir(self.cwd)
        self.hd, self.raw, self.new, self.held, self.files, self.pictures = hd, b"", b"", b"", set(), []
        lis = socket.create_server(("127.0.0.1", 0))
        self.s = socket.create_connection(lis.getsockname())
        door, _ = lis.accept()
        lis.close()
        with open(os.path.join(self.cwd, "door32.sys"), "w") as f:
            f.write("2\n%d\n38400\nTEST\n1\nTester\nTester\n100\n120\n1\n1\n" % door.fileno())
        self.p = subprocess.Popen(cmd + ["-D", "door32.sys"], cwd=self.cwd, pass_fds=(door.fileno(),),
                                  env=dict(os.environ, **(env or {})))
        door.close()

    def answer(self, d):
        """what SyncTERM 2.0 (or, without hd, a plain ANSI terminal) replies"""
        self.held += d
        out = b""
        while True:
            m = re.search(rb"\x1b\[([<>=?]?)([0-9;]*)([a-zA-Z])|\x1b_(.*?)\x1b\\", self.held, re.S)
            a = self.held.find(b"\x1b_")
            if a >= 0 and (not m or a < m.start()):
                self.held = self.held[a:]             # an APC still arriving
                break
            if not m:
                self.held = self.held[-40:]
                break
            pre, arg, end, apc = m.groups()
            self.held = self.held[m.end():]
            if end == b"n" and arg == b"6":
                out += b"\x1b[1;1R"
            elif not self.hd:
                continue
            elif end == b"c" and pre == b"":
                out += b"\x1b[=67;84;101;114;109;%sc" % REV
            elif end == b"c" and pre == b"<":
                out += b"\x1b[<0;1;2;3;4;6;7c"
            elif end == b"n" and pre == b"=" and arg == b"3":
                out += b"\x1b[=3;%d;%dn" % (self.hd[1], self.hd[0])
            elif end == b"t" and arg == b"16":
                if VER != b"SyncTERM 1.10a":               # it has no answer to this one
                    out += b"\x1b[6;%d;%dt" % (self.hd[1], self.hd[0])
            elif apc and apc.startswith(b"SyncTERM:"):
                part = apc.split(b";")
                if apc == b"SyncTERM:VER":
                    out += APC + b"VER;" + VER + ST
                elif apc == b"SyncTERM:Q;JXL":
                    out += b"\x1b[=1;1-n"
                elif part[0] == b"SyncTERM:C" and part[1] == b"L":
                    have = [n for n in self.files if n == part[2]]
                    out += APC + b"C;L\n" + b"".join(n + b"\tx\n" for n in have) + ST
                elif part[0] == b"SyncTERM:C" and part[1] == b"S":
                    self.files.add(part[2])
                elif part[0] == b"SyncTERM:C" and part[1] == b"DrawJXLBlob":
                    self.pictures.append(base64.b64decode(part[-1], validate=True))
        if out:
            self.s.sendall(out)

    def until(self, want, secs, what):
        """read until want (a regex on the text, or a function) is there"""
        end = time.time() + secs
        while time.time() < end:
            if select.select([self.s], [], [], 0.1)[0]:
                try:
                    d = self.s.recv(65536)
                except OSError:
                    d = b""
                if not d:
                    self.fail("%s: the door hung up" % what)
                self.raw += d
                self.new += d
                self.answer(d)
            if want() if callable(want) else re.search(want, self.text()):
                print("  ok:", what, flush=True)
                return
        self.fail("%s: not within %d seconds" % (what, secs))

    def text(self):
        t = re.sub(rb"\x1b_.*?\x1b\\", b"", self.new, flags=re.S)
        return re.sub(r"\s+", " ", re.sub(rb"\x1b\[[0-9;?=<>]*[A-Za-z]", b" ", t).decode("cp437"))

    def key(self, k):
        self.new = b""
        self.s.sendall(k)

    def fail(self, why):
        print("FAILED:", why, "| program:", self.p.poll(), "\n last text:", self.text()[-1500:], flush=True)
        self.p.kill()
        sys.exit(1)

    def hang_up(self):
        self.s.close()
        try:
            rc = self.p.wait(20)
        except subprocess.TimeoutExpired:
            self.fail("still running 20 seconds after the caller hung up")
        if rc < 0:
            self.fail("killed by signal %d after the caller hung up" % -rc)
        print("  ok: ends after a hang-up, exit code", rc, flush=True)
        shutil.rmtree(self.dir, ignore_errors=True)

    def take_off(self):
        self.until("issions", 30, "title and menu")
        self.key(b"M")
        self.until("First", 10, "mission list")
        self.key(b"\r")
        time.sleep(0.5)
        self.key(b"\r")


def look(jxl, name, cell):
    if not jxl.startswith(b"\xff\x0a") and b"JXL " not in jxl[:12]:
        sys.exit("FAILED: %s is not a JPEG XL picture" % name)
    if not shutil.which("djxl"):
        print("  (no djxl here: picture not decoded)")
        return
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/p.jxl", "wb") as f:
            f.write(jxl)
        subprocess.run(["djxl", d + "/p.jxl", d + "/p.ppm"], check=True, capture_output=True)
        with open(d + "/p.ppm", "rb") as f:
            magic, size, _, rgb = f.read().split(b"\n", 3)
    w, h = map(int, size.split())
    px = lambda x, y: tuple(rgb[(y * w + x) * 3:][:3])
    sky, ground, colors = px(w // 2, h // 8), px(w // 80, h * 12 // 25), len({px(x, y) for x in range(0, w, 5) for y in range(0, h, 5)})
    print("  picture %dx%d, %d bytes, sky %s, ground %s, %d colors" % (w, h, len(jxl), sky, ground, colors), flush=True)
    full = (80 * cell[0], 17 * cell[1])
    if (w, h) not in (full, (full[0] // 2, full[1] // 2)) or colors < 200 or sky[2] < 120 or sky[2] <= sky[0] or ground[1] <= ground[2]:
        sys.exit("FAILED: that is not the view from the runway")


args = sys.argv[1:]
land = args[:1] == ["--land"]
cmd = args[1:] if land else args
if not cmd:
    sys.exit(__doc__)
home = tempfile.mkdtemp(prefix="anf-home-")              # the door keeps its pilots beside the program
atexit.register(shutil.rmtree, home, ignore_errors=True)
cmd[-1] = shutil.copy2(cmd[-1], home)
print(subprocess.run(cmd + ["--version"], check=True, capture_output=True, text=True).stdout.strip(), flush=True)

if land:
    print("autopilot, First Hop")
    c = Call(cmd, env={"ANF_AUTOPILOT": "1", "ANF_FAST": "1"})
    c.take_off()
    c.until(r"Score \d+", 240, "landed and graded")
    score = int(re.search(r"Score (\d+)", c.text()).group(1))
    print("  score", score)
    if score < 700:
        c.fail("a poor landing: the flight model or the autopilot is off")
    c.hang_up()
else:
    print("plain ANSI")
    c = Call(cmd)
    c.take_off()
    c.until("Cleared for takeoff", 30, "on the runway")
    c.key(b"A" * 12)                                  # full power: the view starts to move
    c.until(lambda: len(c.new) > 30000, 60, "rolling")
    if b"\x1b_" in c.raw:
        c.fail("sent SyncTERM codes to a plain terminal")
    c.hang_up()
    for cell in () if VER == b"SyncTERM 1.10a" else ((8, 16), (9, 16), (8, 14), (8, 8)):      # there HD is only for who picks it
        print("HD, %dx%d characters" % cell)
        c = Call(cmd, hd=cell)
        c.take_off()
        n = len(c.pictures)
        c.until(lambda: len(c.pictures) >= n + 40, 60, "40 pictures of the view")
        look(c.pictures[-1], "the view", cell)
        if b"LoadPBM" not in c.raw or re.search(rb"SyncTERM:P;Paste(?:(?!MBUF)[^\x1b])*\x1b", c.raw):
            c.fail("a sprite pasted without the mask: SyncTERM ignores a JXL's alpha")
        c.hang_up()
    print("the same player on two nodes")
    def kept():
        d = os.path.join(home, "data", "pilots")
        return {f: open(os.path.join(d, f)).read() for f in os.listdir(d) if f.endswith(".txt")}
    a = Call(cmd)
    a.until("issions", 30, "the first call")
    b = Call(cmd)
    b.until("issions", 30, "the second call")
    b.key(b"O")
    b.until("Your terminal", 10, "changes an option")
    b.key(b"s")
    time.sleep(1)
    b.key(b"q")
    b.until("issions", 10, "and keeps it")
    now = kept()
    a.key(b"O")
    a.until("You came in again", 10, "the first one is told")
    a.hang_up()
    if kept() != now:
        sys.exit("FAILED: the old session wrote over the new one")
    print("  ok: the old session wrote nothing")
    b.hang_up()
    print("a screen mode without HD")
    c = Call(cmd, hd=(16, 16))
    c.until("issions", 30, "title and menu")
    c.key(b"C")
    c.until("For HD set SyncTERM's Screen Mode", 10, "C says why there is no HD")
    c.key(b"O")
    c.until("For HD set SyncTERM's Screen Mode", 10, "and so does Options")
    if c.pictures:
        c.fail("sent HD pictures anyway")
    c.hang_up()
print("all passed")
