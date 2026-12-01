/*
 * pc286.mjs - run the kernel on PCjs's IBM PC AT (5170), headless, under
 * Node, with the machine's first serial port on stdin and stdout.
 *
 * usage: node pc286.mjs --floppy IMAGE --hda DISK [--fdb IMAGE]
 *                       [--debug FILE] [--screen FILE] [--speed N] [-v]
 *
 * On a terminal, Ctrl-A x leaves (Ctrl-A Ctrl-A types a Ctrl-A).  DISK and
 * the --fdb floppy keep what the system writes to them: it is put in the
 * files when the run ends, not as it is written, so a run that is killed
 * outright loses it.  The boot floppy is not written.
 *
 * PCjs is not part of this tree: --pcjs DIR or $PCJS says where it is
 * checked out, by default beside this tree (docs/PCJS.md).  --debug keeps
 * what the kernel writes to port 0xe9, and a write to port 0xf4 ends the
 * run with QEMU's isa-debug-exit status, 2*code+1, so that
 * ../run286/session.py drives this as it drives QEMU.  --screen writes the
 * VGA text screen to FILE when the run ends, and on SIGUSR1.
 */
import fs from "node:fs";
import path from "node:path";
import {fileURLToPath, pathToFileURL} from "node:url";
import {parseArgs} from "node:util";
import {machineConfig} from "./machine.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const {values: opt} = parseArgs({options: {
    floppy: {type: "string"},
    hda: {type: "string"},
    fdb: {type: "string"},
    debug: {type: "string"},
    screen: {type: "string"},
    speed: {type: "string", default: "64"},
    pcjs: {type: "string"},
    verbose: {type: "boolean", short: "v", default: false},
}});
if (!opt.floppy || !opt.hda) {
    process.stderr.write("usage: pc286.mjs --floppy IMAGE --hda DISK\n");
    process.exit(2);
}
const root = path.resolve(opt.pcjs || process.env.PCJS ||
    path.join(here, "../../../pcjs"));
if (!fs.existsSync(path.join(root, "machines/machines.json"))) {
    process.stderr.write(`pc286: no PCjs at ${root} (docs/PCJS.md)\n`);
    process.exit(2);
}
const load = (p) => import(pathToFileURL(path.join(root, p)).href);

/* stdout is the machine's console; whatever PCjs says goes to stderr */
const say = (...a) => { if (opt.verbose) console.error(...a); };
console.log = console.info = console.warn = say;
/* Node 25's getter warns when PCjs looks for localStorage */
Object.defineProperty(globalThis, "localStorage",
    {value: undefined, configurable: true, writable: true});

const {default: FileLib} = await load("tools/modules/filelib.js");
FileLib.setRootDir(root, path.join(root, "tools/pc"), true);

/* The disk images are handed to PCjs, rather than named to it: it takes
 * some host paths, /private/tmp among them, for its own server's. */
const arrayBuffer = (file) => new Uint8Array(fs.readFileSync(file)).buffer;
const images = {"/pc286/floppy.img": arrayBuffer(opt.floppy),
    "/pc286/hd.img": arrayBuffer(opt.hda)};
if (opt.fdb) images["/pc286/fdb.img"] = arrayBuffer(opt.fdb);

const machines = JSON.parse(fs.readFileSync(
    path.join(root, "machines/machines.json"), "utf8"));
let embed, Component, Web;
for (const file of machines.pcx86.modules) {
    const name = path.basename(file, ".js");
    const module = await load(file);
    if (name == "embed") embed = module.embedPCx86;
    if (name == "weblib") Web = module.default;
    if (name == "defines" && module.globals) {
        module.globals.browser = false;     /* fake elements for the page */
        module.globals.window.resources = {parms: "{}", ...images};
    }
    if (name == "component") {
        Component = module.default;
        Component.printf = say;
    }
    if (module.default && module.default.prototype) {
        module.default.prototype.print = (s) => say(String(s).trimEnd());
    }
}

const config = machineConfig({
    floppy: "/pc286/floppy.img",
    fdb: opt.fdb && "/pc286/fdb.img",
    hda: "/pc286/hd.img",
    speed: +opt.speed,
});
embed(config.machine.id, null, null, JSON.stringify(config));
Web.doPageInit();

const part = (type) => {
    const c = Component.getComponentByType(type);
    if (!c) {
        process.stderr.write(`pc286: the machine has no ${type}\n`);
        process.exit(2);
    }
    return c;
};
const cpu = part("CPU"), bus = part("Bus"), serial = part("SerialPort");
const hdc = part("HDC"), fdc = part("FDC");

/* the VGA's text screen, from video memory */
function screenText() {
    let text = "";
    for (let row = 0; row < 25; row++) {
        let line = "";
        for (let col = 0; col < 80; col++) {
            const c = bus.getByteDirect(0xb8000 + (row * 80 + col) * 2);
            line += c >= 0x20 && c < 0x7f ? String.fromCharCode(c) : " ";
        }
        text += line.trimEnd() + "\n";
    }
    return text;
}
const saveScreen = () => {
    if (opt.screen) fs.writeFileSync(opt.screen, screenText());
};
process.on("SIGUSR1", saveScreen);

/* Put in a drive's file the sectors that are no longer as it has them. */
function saveDisk(file, disk) {
    const [cylinders, heads, sectors, size] = disk.info();
    const fd = fs.openSync(file, "r+");
    const was = Buffer.alloc(size), is = Buffer.alloc(size);
    let at = 0;
    for (let c = 0; c < cylinders; c++) {
        for (let h = 0; h < heads; h++) {
            for (let s = 1; s <= sectors; s++, at += size) {
                const sector = disk.seek(c, h, s);
                for (let i = 0; i < size; i++) is[i] = disk.read(sector, i, true);
                fs.readSync(fd, was, 0, size, at);
                if (!is.equals(was)) fs.writeSync(fd, is, 0, size, at);
            }
        }
    }
    fs.closeSync(fd);
}

let done = false;
function finish(status) {
    if (done) return;
    done = true;
    cpu.stopCPU();
    saveScreen();
    saveDisk(opt.hda, hdc.aDrives[0].disk);
    if (opt.fdb) saveDisk(opt.fdb, fdc.aDrives[1].disk);
    if (process.stdin.isTTY) process.stdin.setRawMode(false);
    /* let the console's last bytes out first */
    process.stdout.write("", () => process.exit(status));
}

const debug = opt.debug ? fs.openSync(opt.debug, "w") : -1;
bus.addPortOutputNotify(0xe9, 0xe9, (port, b) => {
    if (debug >= 0) fs.writeSync(debug, Buffer.from([b & 0xff]));
});
bus.addPortOutputNotify(0xf4, 0xf4, (port, b) => {
    finish(((b << 1) | 1) & 0xff);
});

if (!serial.exports.bind.call(serial, process, (b) => {
    process.stdout.write(Buffer.from([b]));
    return true;
})) {
    process.stderr.write("pc286: the serial port is taken\n");
    process.exit(2);
}
let escaped = false;            /* a Ctrl-A has been typed */
if (process.stdin.isTTY) {
    process.stdin.setRawMode(true);
    process.stderr.write("pc286: Ctrl-A x leaves PCjs\n");
}
process.stdin.on("data", (data) => {
    let bytes = Array.from(data);
    if (process.stdin.isTTY) {
        bytes = bytes.filter((b) => {
            if (escaped) {
                escaped = false;
                if (b == 0x78) finish(0);           /* x */
                return b == 0x01;
            }
            escaped = b == 0x01;
            return !escaped;
        });
    }
    if (bytes.length && !done) serial.exports.receiveData.call(serial, bytes);
});
process.stdout.on("error", () => process.exit(1));
process.on("SIGTERM", () => finish(124));
process.on("SIGINT", () => finish(124));
process.on("SIGHUP", () => finish(124));

/* a processor that stops by itself has hit something PCjs refuses */
let stopped = 0;
setInterval(() => {
    stopped = cpu.isRunning() ? 0 : stopped + 1;
    if (stopped >= 10) {
        process.stderr.write("pc286: the processor stopped\n");
        finish(125);
    }
}, 500);
