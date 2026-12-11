#!/usr/bin/env python3
"""mktzif.py - generate the few TZif zone files the amd64 rootfs
carries, in the ancient format lib/libc/gen/ctime.c's tzload()
reads: 32 reserved bytes, then BE32 timecnt/typecnt/charcnt,
then BE32 transition epochs, type bytes, ttinfo records
(BE32 gmtoff, isdst byte, abbr index byte) and abbreviation
strings. Rules are modern (post-2007 US, EU last-Sunday) POSIX
Mm.w.d forms; transitions span 1970..2038 like ctime.c's parser.

Usage: mktzif.py <output-dir>
"""
import os
import struct
import sys

MLEN = [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31]
EPOCH_WDAY = 4  # 1970-01-01 was a Thursday (Sunday = 0)


def leap(y):
    return y % 4 == 0 and (y % 100 != 0 or y % 400 == 0)


def days_since(y, m, d):
    days = sum(366 if leap(yy) else 365 for yy in range(1970, y))
    for mm in range(1, m):
        days += MLEN[mm - 1] + (1 if mm == 2 and leap(y) else 0)
    return days + (d - 1)


def rule_epoch(rule, year, gmtoff_before):
    """rule: (month, week, dow, secs_of_day) with dow 0=Sunday."""
    month, week, dow, secs = rule
    first = days_since(year, month, 1)
    dow1 = (first + EPOCH_WDAY) % 7
    dom = 1 + ((dow - dow1) % 7) + (week - 1) * 7
    monlen = MLEN[month - 1] + (1 if month == 2 and leap(year) else 0)
    if dom > monlen:
        dom -= 7
    return days_since(year, month, dom) * 86400 + secs - gmtoff_before


# name: (std_gmtoff, std_abbr, dst_gmtoff, dst_abbr, start_rule, end_rule)
US = ((3, 2, 0, 2 * 3600), (11, 1, 0, 2 * 3600))
# EU rules are defined at 01:00 UTC; encode them as wall-clock
# seconds in the before-transition offset (secs - gmtoff_before
# must equal 3600): CET/CEST start 02:00 CET, end 03:00 CEST;
# London start 01:00 GMT, end 02:00 BST.
EU_CET = ((3, 5, 0, 2 * 3600), (10, 5, 0, 3 * 3600))
EU_LON = ((3, 5, 0, 1 * 3600), (10, 5, 0, 2 * 3600))
ZONES = {
    "UTC": (0, "UTC", None, None, None, None),
    "GMT": (0, "GMT", None, None, None, None),
    "EST": (-5 * 3600, "EST", None, None, None, None),
    "MST": (-7 * 3600, "MST", None, None, None, None),
    "PST": (-8 * 3600, "PST", None, None, None, None),
    "EST5EDT": (-5 * 3600, "EST", -4 * 3600, "EDT", US[0], US[1]),
    "America/New_York": (-5 * 3600, "EST", -4 * 3600, "EDT", US[0], US[1]),
    "CST6CDT": (-6 * 3600, "CST", -5 * 3600, "CDT", US[0], US[1]),
    "MST7MDT": (-7 * 3600, "MST", -6 * 3600, "MDT", US[0], US[1]),
    "PST8PDT": (-8 * 3600, "PST", -7 * 3600, "PDT", US[0], US[1]),
    "America/Los_Angeles": (-8 * 3600, "PST", -7 * 3600, "PDT", US[0], US[1]),
    "CET": (3600, "CET", 2 * 3600, "CEST", EU_CET[0], EU_CET[1]),
    "Europe/Paris": (3600, "CET", 2 * 3600, "CEST", EU_CET[0], EU_CET[1]),
    "Europe/London": (0, "GMT", 3600, "BST", EU_LON[0], EU_LON[1]),
    "Asia/Tokyo": (9 * 3600, "JST", None, None, None, None),
}


def render(zone):
    gmtoff, abbr, dgmtoff, dabbr, start, end = zone
    types = [(gmtoff, 0, abbr)]
    if dgmtoff is not None:
        types.append((dgmtoff, 1, dabbr))
    trans = []
    if dgmtoff is not None:
        for y in range(1970, 2039):
            trans.append((rule_epoch(start, y, gmtoff), 1))
            trans.append((rule_epoch(end, y, dgmtoff), 0))
        trans.sort()
        # TZif v1 epochs are signed 32-bit; drop what does not fit
        # (late-2038 transitions), as tzcode's v1 files do.
        trans = [x for x in trans if -2**31 <= x[0] < 2**31]
    chars = b""
    abbrind = []
    for _, _, a in types:
        abbrind.append(len(chars))
        chars += a.encode() + b"\0"
    out = bytearray(32)
    out += struct.pack(">III", len(trans), len(types), len(chars))
    for t, _ in trans:
        out += struct.pack(">i", t)
    for _, ty in trans:
        out += struct.pack("B", ty)
    for (g, isdst, _), ind in zip(types, abbrind):
        out += struct.pack(">iBB", g, isdst, ind)
    out += chars
    return bytes(out)


def main():
    outdir = sys.argv[1]
    for name, zone in ZONES.items():
        dest = os.path.join(outdir, name)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as f:
            f.write(render(zone))
    print("mktzif: wrote %d zones to %s" % (len(ZONES), outdir))


if __name__ == "__main__":
    main()
