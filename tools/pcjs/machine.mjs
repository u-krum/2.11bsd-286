/*
 * machine.mjs - the PCjs machine the kernel runs on, as a JSON machine
 * configuration: an IBM PC AT (5170) with its third BIOS, an 80286, 640K
 * and 3456K of extended memory (4MB in all), IBM's VGA, two 1.44MB
 * floppy drives, a 20MB disk (AT drive type 2: 615 cylinders, 4 heads,
 * 17 sectors) on the AT's controller, and COM1.  pc286.mjs runs it under
 * Node.
 */
const ROMS = "/machines/pcx86/ibm";

export function machineConfig({floppy, fdb, hda, speed = 1}) {
    const mount = {A: {name: "boot", path: floppy}};
    if (fdb) mount.B = {name: "second", path: fdb};
    return {
        machine: {id: "pc286", type: "pcx86"},
        computer: {id: "computer", name: "IBM PC AT", busWidth: 24,
            resume: 0},
        ram: [
            {id: "ramLow", addr: 0, size: "0xa0000", test: false},
            {id: "ramExt", addr: "0x100000", size: "0x360000"},
        ],
        rom: [
            {id: "romBIOS", addr: "0xf0000", size: "0x10000",
                alias: "0xff0000",
                file: ROMS + "/5170/rom/bios/1985-11-15/ATBIOS-REV3.json5"},
            {id: "romVGA", addr: "0xc0000", size: "0x6000",
                file: ROMS + "/video/vga/1986-10-27/IBM-VGA.json5",
                notify: "videoVGA[0x378d,0x3f8d,0x4eba]"},
        ],
        video: [{id: "videoVGA", name: "VGA", model: "vga",
            screenWidth: 1280, screenHeight: 960, screenColor: "black"}],
        cpu: {id: "cpu286", model: 80286, cycles: 8000000,
            multiplier: speed, autoStart: true},
        keyboard: {id: "keyboard", model: "US84"},
        fdc: {id: "fdcNEC", autoMount: JSON.stringify(mount)},
        hdc: {id: "hdcAT", type: "AT",
            drives: [{name: "20Mb Hard Disk", type: 2, path: hda}]},
        chipset: {id: "chipset", model: "5170", floppies: [1440, 1440],
            monitor: "vga",
            /* the kernel reads the clock as UTC; PCjs would set it, as
             * the BIOS's own machines were, to local time */
            dateRTC: new Date().toISOString().slice(0, 19)},
        serial: {id: "com1", adapter: 1},
    };
}
