#!/usr/bin/env python3
"""Run probe under QEMU q35; waits for serial PROBE marker, scrapes VGA."""
import socket, subprocess, time, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ISO = os.path.join(HERE, "probe.iso"); HD = os.path.join(HERE, "hd.raw")
MON = os.path.join(HERE, "mon.sock"); SER = os.path.join(HERE, "serial.log")
for f in (HD, MON, SER):
    try: os.remove(f)
    except FileNotFoundError: pass
img = bytearray(16*1024*1024); img[0:8]=b'BSDPROBE'; img[8]=0x42; img[510]=0x55; img[511]=0xAA
open(HD,'wb').write(img)

cmd = ["qemu-system-x86_64","-machine","q35","-m","512M","-boot","d","-cdrom",ISO,
       "-device","ahci,id=sata0","-drive","if=none,id=drv,format=raw,file="+HD,
       "-device","ide-hd,drive=drv,bus=sata0.0","-display","none",
       "-serial","file:"+SER,"-monitor",f"unix:{MON},server,nowait"]
p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
deadline = time.time()+15; passed=False
while time.time()<deadline:
    if os.path.exists(SER):
        s=open(SER).read()
        if "PROBE PASS" in s: passed=True; break
        if "PROBE FAIL" in s: break
    if p.poll() is not None: break
    time.sleep(0.2)

print("=== SERIAL ===")
print(open(SER).read() if os.path.exists(SER) else "(none)")
if p.poll() is None:
    s=socket.socket(socket.AF_UNIX); s.connect(MON); s.settimeout(3)
    time.sleep(0.3)
    try: s.recv(65536)
    except Exception: pass
    s.sendall(b"xp /4000bx 0xb8000\n"); time.sleep(1.0)
    data=b""
    try:
        while True:
            c=s.recv(65536)
            if not c: break
            data+=c
            if b"(qemu)" in c: break
    except socket.timeout: pass
    bs=[]
    for line in data.decode(errors='replace').splitlines():
        m=re.search(r':((?:\s+0x[0-9a-f]{2})+)',line)
        if m: bs += [int(x,16) for x in m.group(1).split()]
    print("=== VGA TEXT (80x25 scrape) ===")
    for r in range(25):
        row="".join(chr(bs[(r*80+c)*2]) if (r*80+c)*2<len(bs) and 32<=bs[(r*80+c)*2]<127 else ' ' for c in range(80))
        if row.strip(): print(row.rstrip())
    s.sendall(b"quit\n")
else:
    print("QEMU exited, VGA scrape skipped; serial gate:", "PASS" if passed else "FAIL/missing")
p.wait(timeout=5) if p.poll() is None else None
sys.exit(0 if passed else 1)
