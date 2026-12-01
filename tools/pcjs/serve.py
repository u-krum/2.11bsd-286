#!/usr/bin/env python3
"""serve.py - serve the kernel on PCjs to a browser on this machine.

usage: serve.py --image KERNEL --hda DISK [--pcjs DIR] [--port PORT]
       serve.py --image KERNEL --hda DISK [--pcjs DIR] --export SITE

The page, at http://127.0.0.1:PORT/, is a PC AT (index.html) booting
KERNEL from a floppy made of it, with its console on the VGA screen and
DISK its hard disk.  PCjs is not part of this tree: --pcjs or $PCJS says
where it is checked out.  The browser works on copies of the disks: DISK is
not written.

--export serves nothing: it writes the page and every file it asks for to
the directory SITE, for any web server to serve.
"""
import argparse
import functools
import http.server
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "run286"))
import run286  # noqa: E402

# what the page asks of PCjs's directory (index.html names them), and
# PCjs's license, which goes where its files go
PCJSFILES = (
    "machines/pcx86/xsl/components.css",
    "machines/pcx86/releases/2.30/pcx86.js",
    "machines/pcx86/ibm/5170/rom/bios/1985-11-15/ATBIOS-REV3.json5",
    "machines/pcx86/ibm/video/vga/1986-10-27/IBM-VGA.json5",
    "LICENSE.txt",
)


class Handler(http.server.SimpleHTTPRequestHandler):
    """PCjs's directory, and over it the files that are ours."""
    ours = {}

    def translate_path(self, path):
        name = path.split("?", 1)[0].split("#", 1)[0]
        if name in self.ours:
            return self.ours[name]
        return super().translate_path(path)

    def end_headers(self):
        # the kernel and the disks change under the same names
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, form, *args):
        pass


Handler.extensions_map = dict(
    http.server.SimpleHTTPRequestHandler.extensions_map,
    **{".js": "text/javascript", ".json5": "application/json"})


def export(root, ours, site):
    """The page's own files and PCjs's, under the directory site."""
    files = {name: os.path.join(root, name) for name in PCJSFILES}
    for name, source in ours.items():
        files[name.lstrip("/") or "index.html"] = source
    for name, source in files.items():
        to = os.path.join(site, name)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        shutil.copyfile(source, to)
    print("serve: %d files written to %s" % (len(files), site))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", required=True)
    ap.add_argument("--hda", required=True)
    ap.add_argument("--pcjs", default=os.environ.get("PCJS") or
                    os.path.join(HERE, "..", "..", "..", "pcjs"))
    ap.add_argument("--port", type=int, default=8286)
    ap.add_argument("--export", metavar="SITE",
                    help="write the files to this directory instead")
    a = ap.parse_args()
    root = os.path.abspath(a.pcjs)
    if not os.path.exists(os.path.join(root, "machines", "machines.json")):
        sys.exit("serve: no PCjs at %s (docs/PCJS.md)" % root)
    with tempfile.TemporaryDirectory(prefix="pcjs.") as work:
        boot = run286.build_image(os.path.abspath(a.image), work)
        Handler.ours = {
            "/": os.path.join(HERE, "index.html"),
            "/pc286/boot.img": boot,
            "/pc286/hd.img": os.path.abspath(a.hda),
        }
        if a.export:
            export(root, Handler.ours, a.export)
            return
        server = http.server.ThreadingHTTPServer(
            ("127.0.0.1", a.port),
            functools.partial(Handler, directory=root))
        print("serve: http://127.0.0.1:%d/ (control-C stops)" % a.port,
              flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
