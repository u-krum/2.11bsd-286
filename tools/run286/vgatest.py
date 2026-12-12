"""Boot the 286 kernel in QEMU as it is for use, its console the VGA screen
and the keyboard, type on that keyboard, and read the screen out of the
adapter's memory.

usage: vgatest.py --image KERNEL --hda DISK [--shot PNG] [--8086]

--shot saves a picture of the screen, taken after vi has drawn it.  The
exit status is 0 if everything expected came, 1 otherwise.  The screen is
printed as it was when a wait failed, and at the points the test notes.
The serial port is left out, so nothing can come by it.
"""
import argparse
import json
import os
import re
import select
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run286  # noqa: E402
import session  # noqa: E402

ROWS, COLS = 25, 80

# QEMU's names of the keys that type what is not a letter or a digit
PLAIN = {" ": "spc", "\n": "ret", "\t": "tab", "-": "minus", "=": "equal",
         "[": "bracket_left", "]": "bracket_right", ";": "semicolon",
         "'": "apostrophe", "`": "grave_accent", "\\": "backslash",
         ",": "comma", ".": "dot", "/": "slash", "\033": "esc"}
SHIFTED = dict(zip('!@#$%^&*()_+{}:"~|<>?', "1234567890-=[];'`\\,./"))


class Failed(Exception):
    pass


class Machine:
    def __init__(self, cmd, work):
        self.dump = os.path.join(work, "screen.bin")
        self.p = subprocess.Popen(cmd + ["-qmp", "stdio"],
                                  stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE,
                                  stderr=subprocess.DEVNULL)
        self.buf = b""
        self.reply()                    # the greeting
        self.command("qmp_capabilities")

    def reply(self):
        """The next message from QEMU that is not an event."""
        end = time.time() + 20
        while True:
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                msg = json.loads(line)
                if "event" not in msg:
                    return msg
            r, _, _ = select.select([self.p.stdout], [], [],
                                    max(0, end - time.time()))
            data = os.read(self.p.stdout.fileno(), 65536) if r else b""
            if not data:
                raise Failed("QEMU is not answering")
            self.buf += data

    def command(self, name, **args):
        msg = {"execute": name}
        if args:
            msg["arguments"] = args
        self.p.stdin.write(json.dumps(msg).encode() + b"\n")
        self.p.stdin.flush()
        r = self.reply()
        if "error" in r:
            raise Failed("%s: %s" % (name, r["error"]))
        return r["return"]

    def monitor(self, line):
        return self.command("human-monitor-command",
                            **{"command-line": line})

    def cells(self):
        """The screen: a list of lines of (character, attribute)."""
        self.command("pmemsave", val=0xb8000, size=ROWS * COLS * 2,
                     filename=self.dump)
        with open(self.dump, "rb") as f:
            data = f.read()
        return [[(data[i], data[i + 1]) for i in
                 range(r * COLS * 2, (r + 1) * COLS * 2, 2)]
                for r in range(ROWS)]

    def screen(self):
        """Its text, without the blanks that end lines and the screen."""
        return "\n".join(bytes(c for c, a in line).decode("cp437").rstrip()
                         for line in self.cells()).rstrip()

    def cursor(self):
        """Where the adapter's cursor is: (line, column)."""
        pos = 0
        for reg in (0x0e, 0x0f):
            self.monitor("o/b 0x3d4 %d" % reg)
            m = re.search(r"= (0x[0-9a-f]+)", self.monitor("i/b 0x3d5"))
            pos = pos * 256 + int(m.group(1), 16)
        return divmod(pos, COLS)

    def wait(self, rx, seconds=30):
        end = time.time() + seconds
        while True:
            text = self.screen()
            if re.search(rx, text):
                return text
            if time.time() > end:
                raise Failed("waited for /%s/ on the screen:\n%s" %
                             (rx, framed(text)))
            time.sleep(0.2)

    def key(self, name):
        self.monitor("sendkey %s 10" % name)
        time.sleep(0.03)

    def type(self, text):
        for c in text:
            if c in PLAIN:
                self.key(PLAIN[c])
            elif c in SHIFTED:
                self.key("shift-" + PLAIN.get(SHIFTED[c], SHIFTED[c]))
            elif c.isupper():
                self.key("shift-" + c.lower())
            else:
                self.key(c)

    def run(self, command, rx):
        """Type a command on a clear screen and wait for what it shows,
        and the prompt after it.  /tmp/cl is what clears the screen."""
        self.type("cat /tmp/cl\n")
        self.wait(r"\A#$")
        self.type(command + "\n")
        return self.wait(r"(?:%s)[\s\S]*(?<=\n)#$" % rx)


def framed(text):
    return "\n".join(["+" + "-" * COLS + "+"] +
                     ["|%-80s|" % l for l in text.split("\n")] +
                     ["+" + "-" * COLS + "+"])


def check(what, ok, m):
    if not ok:
        raise Failed("%s:\n%s" % (what, framed(m.screen())))
    print("ok: " + what)


def session_(m, shot):
    text = m.wait(r"\n# *$", 60)
    print(framed(text))
    check("the kernel's messages are on the screen",
          re.search(r"2\.11BSD for the (80286|8086)", text) and
          "KB conventional" in text, m)
    row, col = m.cursor()
    check("the cursor is after the prompt",
          col == 2 and text.split("\n")[row] == "#", m)

    # the sequences that clear the screen, in a file: ESC typed as it is
    m.type("echo -n '\033[H\033[2J' > /tmp/cl\n")
    m.run("echo The Quick Brown Fox 0123456789", "\nThe Quick Brown Fox "
          "0123456789\n")
    check("letters, digits and shift", True, m)
    m.run("echo '~!@#$%^&*()_+{}|:\"<>?`-=[]\\;,./'",
          "\n" + re.escape('~!@#$%^&*()_+{}|:"<>?`-=[]\\;,./') + "\n")
    check("punctuation", True, m)

    # backspace sends the erase character, DEL
    m.type("echo abx")
    m.key("backspace")
    m.type("c\n")
    m.wait(r"\nabc\n")
    check("backspace erases", True, m)

    m.type("echo ")
    m.key("caps_lock")
    m.type("lock")
    m.key("caps_lock")
    m.type("\n")
    m.wait(r"\nLOCK\n")
    check("caps lock", True, m)

    m.type("sleep 100\n")
    time.sleep(1)
    m.key("ctrl-c")
    m.run("echo alive", "\nalive\n")
    check("control-C interrupts", True, m)

    text = m.run("ls /bin /etc", r"\netc|/etc:|ttys")
    check("long output scrolls",
          text.split("\n")[-1] == "#" and "cat /tmp/cl" not in text, m)

    # a report asked for: the answer comes back as input, and the tty
    # echoes it
    m.type("echo '")
    m.key("esc")
    m.type("[c'; sleep 2\n")
    m.wait(r"\[\?1;2c")
    check("the terminal answers a report", True, m)
    m.key("ctrl-u")
    m.type("\n")

    # the bell: the speaker is gated on by ^G, and off again soon after
    m.type("echo '")
    m.key("ctrl-v")
    m.key("ctrl-g")
    m.type("'; sleep 2\n")
    time.sleep(1)
    m.wait(r"\n#$")
    port = re.search(r"= (0x[0-9a-f]+)", m.monitor("i/b 0x61"))
    check("the bell stops", int(port.group(1), 16) & 3 == 0, m)

    # vi: the whole screen, the cursor keys and the editing keys
    m.type("cat /tmp/cl; cd /tmp; (echo one; echo two; echo three) > f; "
           "TERM=vt100; export TERM; vi f\n")
    text = m.wait(r"\Aone\ntwo\nthree\n~\n[\s\S]*\"f\" 3 lines")
    lines = text.split("\n")
    check("vi has all 25 lines",
          lines[3:24] == ["~"] * 21 and lines[24].startswith('"f"'), m)
    m.key("down")
    m.key("right")
    time.sleep(0.5)
    check("the arrows move vi's cursor", m.cursor() == (1, 1), m)
    m.type("iX")
    m.key("esc")
    m.wait(r"\Aone\ntXwo\n")
    m.key("up")
    m.type("Anew")
    m.key("esc")
    m.wait(r"\Aonenew\ntXwo\n")
    m.type("Gofour")
    m.key("esc")
    m.wait(r"\Aonenew\ntXwo\nthree\nfour\n~")
    check("vi edits", True, m)
    m.type(":1")                        # the status line, in reverse
    if shot:
        m.command("screendump", filename=os.path.abspath(shot), format="png")
    m.type("\n")
    m.type(":wq\n")
    m.wait(r"\n# *$")
    text = m.run("cat f", "\nonenew\ntXwo\nthree\nfour\n")
    check("vi's file", True, m)

    # ESC [ 7 m: reverse video, by way of echo
    m.type("cat cl; echo '")
    m.key("esc")
    m.type("[7mrev")
    m.key("esc")
    m.type("[mnot'\n")
    m.wait(r"\Arevnot\n")
    line = m.cells()[0]
    check("attributes reach the adapter",
          [a for c, a in line[:6]] == [0x70] * 3 + [0x07] * 3, m)

    # multi-user: getty, login and the shell, as the system runs
    m.key("ctrl-d")
    m.wait(r"login: *$", 90)
    m.type("root\n")
    m.wait(r"\n# *$", 30)
    check("a login on the screen", True, m)
    m.type("halt\n")
    end = time.time() + 30
    while m.p.poll() is None and time.time() < end:
        time.sleep(0.2)
    if m.p.poll() != 1:
        raise Failed("halt: QEMU's status is %s" % m.p.poll())
    print("ok: halt")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True)
    ap.add_argument("--hda", required=True)
    ap.add_argument("--shot", help="a picture of the screen, as PNG")
    ap.add_argument("--8086", dest="cpu8086", action="store_true",
                    help="the 8086 kernel: its real-mode loader in 1MB")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory(prefix="vgatest.") as work:
        image = run286.build_image(os.path.abspath(a.image), work,
                                   cpu8086=a.cpu8086)
        cmd = session.qemu_cmd(image, a.hda, None,
                               os.path.join(work, "debug"), screen="none",
                               cpu8086=a.cpu8086)
        m = Machine(cmd, work)
        try:
            session_(m, a.shot)
        except Failed as e:
            print("FAILED: %s" % e)
            return 1
        finally:
            if m.p.poll() is None:
                m.p.kill()
            m.p.wait()
    return 0


if __name__ == "__main__":
    sys.exit(main())
