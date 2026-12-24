#!/usr/bin/env python3
"""Drives the real program through a pseudo terminal, and the hooks through
real interactive shells."""

import fcntl, os, pty, re, select, shutil, signal, struct, subprocess, sys, tempfile, termios, time

CK = os.path.abspath(sys.argv[1])
SLOW = float(os.environ.get("CKITTY_TEST_SLOW", "1"))   # raise on a busy machine
TMP = tempfile.mkdtemp()
STATE = os.path.join(TMP, "cat")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("CKITTY") and k != "NO_COLOR"}
ENV |= {"CKITTY_STATE": STATE, "TERM": "xterm-256color", "COLORTERM": "truecolor", "LC_ALL": "en_US.UTF-8", "HOME": TMP,
        "PATH": os.path.dirname(CK) + ":" + os.environ["PATH"]}


class Term:
    def __init__(self, argv, rows=24, cols=80, env=None):
        self.raw, self.grid, self.y, self.x, self.colors, self.asked = b"", {}, 0, 0, set(), b""
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(argv[0], argv, env or ENV)
        self.size(rows, cols)

    def size(self, rows, cols):
        self.rows, self.cols = rows, cols
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))

    def send(self, text):
        os.write(self.fd, text.encode())

    def read(self, seconds):
        end = time.time() + seconds
        while time.time() < end:
            if not select.select([self.fd], [], [], 0.05)[0]:
                continue
            try:
                data = os.read(self.fd, 1 << 16)
            except OSError:
                return
            if not data:
                return
            self.raw += data
            self.answer(data)
        self.draw()

    def answer(self, data):
        """Terminals say what they are when asked. fish takes no input until this one has, or 10 seconds pass."""
        *asks, rest = re.split(rb"\x1b\[0?c", self.asked + data)
        self.asked = rest[-3:]
        for _ in asks:
            os.write(self.fd, b"\x1b[?62;22c")

    def draw(self):
        cut = max(self.raw.rfind(b"\x1b[?2026l"), 0)
        text = self.raw[:cut].decode("utf-8", "replace")
        self.raw = self.raw[cut:]
        for seq, char in re.findall(r"(\x1b\[[0-?]*[@-~])|([^\x1b])", text):
            if char:
                assert self.x < 400, "ran off the line"
                self.grid[self.y, self.x] = char
                self.x += 1
            elif seq.endswith("H"):
                self.y, self.x = (int(v) - 1 for v in seq[2:-1].split(";"))
            elif seq == "\x1b[2J":
                self.grid = {}
            elif seq.startswith("\x1b[38"):
                self.colors.add(seq)

    def until(self, want, seconds=20):
        end = time.time() + seconds * SLOW
        while time.time() < end:
            self.read(0.3)
            if want(self):
                return
        raise AssertionError(f"timed out; last line: {self.line(self.rows - 1)!r}")

    def line(self, y):
        return "".join(self.grid.get((y, x), " ") for x in range(self.cols)).rstrip()

    def cat(self):
        """Columns and rows holding block glyphs, away from the words."""
        at = [(y, x) for (y, x), c in self.grid.items() if "\u2580" <= c <= "\u259f" and y < self.rows - 1]
        return at

    def close(self):
        done, end = 0, time.time() + 10 * SLOW
        while not done and time.time() < end:
            done, status = os.waitpid(self.pid, os.WNOHANG)
            if not done and select.select([self.fd], [], [], 0.05)[0] and not self.drain():
                time.sleep(0.05)     # the screen is gone, the process nearly
        assert done, "did not leave"
        return os.waitstatus_to_exitcode(status)

    def drain(self):
        try:
            data = os.read(self.fd, 1 << 16)
        except OSError:
            data = b""
        self.raw += data
        return data


def run(*args, **env):
    return subprocess.run([CK, *args], env=ENV | env, capture_output=True, text=True)


def state(key):
    with open(STATE) as f:
        return [l.split()[1:] for l in f if l.startswith(key + " ")]


def commands():
    return int(state("ok")[0][0]) + int(state("failed")[0][0])


def test_live():
    run("--adopt", "31")
    t = Term([CK])
    t.until(lambda t: len(t.cat()) > 60 and t.line(23))
    assert len(t.colors) > 20, "truecolor cat"
    t.send("?"); t.until(lambda t: "lead the moth" in "".join(t.line(y) for y in range(12)))
    t.send("?c"); t.until(lambda t: "trust" in "".join(t.line(y) for y in range(14)))
    t.send("c")
    for rows, cols in ((10, 30), (3, 8), (1, 1), (60, 200), (24, 80)):
        t.size(rows, cols)
        t.grid = {}
        t.read(0.7 * SLOW)
        assert all(y < rows and x < cols for y, x in t.grid), f"drew outside {cols}x{rows}"
    t.send("\x1b[<35;10;10M\x1b[<0;40;20M\x1b[<0;40;20m\x1b[A\x1bOP \x1b[")   # moves, a click, arrows, a torn sequence
    t.read(0.5)
    t.send("Mq")
    assert t.close() == 0
    assert b"\x1b[?1049l" in t.raw and b"\x1b[?25h" in t.raw, "left the screen as it was"


def test_signal_quits():
    for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        t = Term([CK]); t.until(lambda t: len(t.cat()) > 60)
        os.kill(t.pid, sig)
        assert t.close() == 0 and b"\x1b[?1049l" in t.raw, sig


def test_signals_reach_the_pane():
    """A hook writes the file; the open cat changes what it is doing."""
    run("--adopt", "31")
    me = str(os.getpid())
    t = Term([CK], 16, 40); t.until(lambda t: len(t.cat()) > 60)
    for _ in range(2):
        run("--note", "start", me); run("--note", "1", "2", me)
    t.until(lambda t: "failing" in t.line(15))
    ears = []
    t.until(lambda t: ears.append(min(y for y, _ in t.cat())) or max(ears) - min(ears) >= 4, 40)          # it jumps
    run("--note", "wait", me)
    t.until(lambda t: "waiting for you" in t.line(15))
    t.until(lambda t: len(t.cat()) > 180)                                                               # it is close
    run("--note", "start", me)
    t.until(lambda t: "waiting" not in t.line(15) and len(t.cat()) < 180)
    t.send("q"); assert t.close() == 0
    assert state("shell")[0][0] == me, "leaving kept what the hooks wrote"
    # Started from a shell that has the hook, the cat does not report on its own shell.
    t = Term([CK], env=ENV | {"CKITTY_SHELL": me}); t.read(1.5 * SLOW)
    t.send("q"); assert t.close() == 0
    assert not state("shell")


def shell_hook(argv, setup, status="$?"):
    run("--adopt", "31")
    t = Term(argv)
    t.send(setup + "; echo hook''ed\n"); t.until(lambda t: b"hooked" in t.raw)
    base = commands()
    t.send("false\n"); t.until(lambda t: commands() == base + 1)
    t.send("sh -c 'exit 3'\n"); t.until(lambda t: commands() == base + 2)
    row = state("shell")[0]
    assert row[0] == str(t.pid) and row[1] == "0" and row[4] == "2", f"{argv[0]}: {row}"
    sent = time.time()
    t.send("sleep 3\n")
    t.until(lambda t: int(state("shell")[0][1]) > 0)
    t.until(lambda t: state("shell")[0][1] == "0")
    row = state("shell")[0]
    assert 3 <= int(row[3]) <= time.time() - sent + 1 and row[4] == "0", f"{argv[0]}: {row}"
    t.send("\n\n"); t.read(0.6 * SLOW)                          # empty lines are not commands
    assert commands() == base + 3, f"{argv[0]}: {commands()} from {base}"
    t.send(f"echo status={status}\n"); t.until(lambda t: b"status=0" in t.raw)
    t.send("exit\n"); t.close()


def test_hooks():
    ran = []
    if shutil.which("zsh"):
        shell_hook([shutil.which("zsh"), "-f", "-i"], 'eval "$(ckitty --hook zsh)"'); ran.append("zsh")
    bash = shutil.which("bash")
    if bash and subprocess.run([bash, "-c", "(( BASH_VERSINFO[0] * 10 + BASH_VERSINFO[1] >= 44 ))"]).returncode == 0:
        shell_hook([bash, "--norc", "--noprofile", "-i"], 'eval "$(ckitty --hook bash)"'); ran.append("bash")
    if shutil.which("fish"):
        shell_hook([shutil.which("fish"), "--no-config", "-i"], "ckitty --hook fish | source", "$status"); ran.append("fish")
    print("   ", "hooks driven in", ", ".join(ran))
    assert ran


failed = 0
only = sys.argv[2:]
for name, test in list(globals().items()):
    if name.startswith("test_") and (not only or name in only):
        try:
            test()
            print("ok  ", name)
        except AssertionError as e:
            failed += 1
            print("FAIL", name, e)
shutil.rmtree(TMP)
sys.exit(failed != 0)
