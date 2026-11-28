#!/usr/bin/env python3
"""Write the games' indexed data files as the 286 reads them.

usage: gamedata.py fortunes SCENE OBSCENE OUT
       gamedata.py cards CARDS.INP OUT

2.11BSD's build makes these by running a program it has just compiled,
which the host cannot: fortunes.dat with games/fortune/strfile.c, and
monop's cards.pck with games/monop/initdeck.c.  Both hold longs, which the
286 keeps low word first and the PDP-11 high word first, so the
distribution's copies do not serve either.  This writes what those two
programs write when compiled for the 286: 16-bit ints, 32-bit longs.

One difference: the distribution runs strfile -r, which shuffles the
table of strings.  It is left in order here, so that a build repeats;
fortune picks entries at random in either case.
"""
import struct
import sys


def lines(data, most=255):
    """What fgets(line, 256) returns, one after another."""
    i = 0
    while i < len(data):
        n = data.find(b'\n', i, i + most)
        n = n + 1 if n >= 0 else min(i + most, len(data))
        yield data[i:n]
        i = n


def fortunes(text):
    delims = (b'%%', b'%-')
    count = sum(1 for s in lines(text) if s[:2] in delims) + 2
    head = 20           # sizeof (STRFILE)
    at = head + 4 * count
    out = bytearray()
    seek = [at]
    longest, shortest = 0, 0xffff
    marks = []

    def end():
        nonlocal longest, shortest
        out.append(0)
        seek.append(at + len(out))
        n = seek[-1] - seek[-2] - 1
        longest = max(longest, n)
        shortest = min(shortest, n)

    for s in lines(text):
        if s[:2] in delims:
            end()
            if s[1:2] == b'-' and len(marks) < 3:
                marks.append(len(seek) - 1)
        else:
            out += s
    end()
    # strfile writes count entries; any past the last string's end is not
    # set there, and is zero here
    seek = (seek + [0] * count)[:count]
    marks += [0] * (3 - len(marks))
    table = struct.pack('<3H3lH', count - 1, longest, shortest, *marks, 0)
    return table + struct.pack('<%dl' % count, *seek) + bytes(out)


def cards(text):
    """initdeck: two decks of cards, community chest and then chance."""
    pos = 0

    def get():
        nonlocal pos
        c = text[pos:pos + 1]
        pos += 1
        return c

    # count()
    number = [0, 0]
    deck, newline = 0, True
    while True:
        c = get()
        if not c:
            break
        if newline and c == b'%':
            newline = False
            number[deck] += 1
            if get() == b'-':
                deck = 1
        else:
            newline = c == b'\n'
    number[deck] += 1

    # putem()
    base = 2 * 8 + 4 * sum(number)      # two DECKs, then the offsets
    body = bytearray()
    offsets = [[base], []]
    pos = 0
    deck = 0

    def head():
        n = 0
        while True:
            c = get()
            if c in (b'', b'\n'):
                break
            n = n * 10 + (c[0] - ord('0'))
        body.extend(struct.pack('<h', n))

    body.extend(get())
    body.extend(get())
    head()
    newline = False
    while True:
        c = get()
        if not c:
            break
        if newline and c == b'%':
            body.append(0)
            newline = False
            if get() == b'-':
                deck = 1
            while get() not in (b'\n', b''):
                pass
            offsets[deck].append(base + len(body))
            c = get()
            if not c:
                break
            body.extend(c)
            body.extend(get())
            head()
        else:
            body.extend(c)
            newline = c == b'\n'
    body.append(0)

    have = [len(offsets[0]), len(offsets[1])]
    if have != number:
        sys.exit('gamedata: counted %s cards, read %s' % (number, have))
    # DECK: num_cards, last_card, gojf_used, and a pointer that the
    # reader replaces
    out = b''.join(struct.pack('<hhBxH', n, 0, 0, 0) for n in have)
    for table in offsets:
        out += struct.pack('<%dl' % len(table), *table)
    return out + bytes(body)


def main():
    args = sys.argv[1:]
    if len(args) == 4 and args[0] == 'fortunes':
        # as its Makefile joins them
        text = open(args[1], 'rb').read() + b'%-\n' + \
            open(args[2], 'rb').read()
        data = fortunes(text)
    elif len(args) == 3 and args[0] == 'cards':
        data = cards(open(args[1], 'rb').read())
    else:
        sys.exit(__doc__)
    with open(args[-1], 'wb') as f:
        f.write(data)


if __name__ == '__main__':
    main()
