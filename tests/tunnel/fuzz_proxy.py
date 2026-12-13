"""Stands between a player and the host of an ONLINE match and damages the game's data on the way, as a player in the room with a
changed copy of the game could. The connection's own headers are left whole, so what is tried is the game's network code.

Usage: python -I fuzz_proxy.py <port the player searches at> <the host's port> [chance, e.g. 0.02] [start after n datagrams] [seed]

Two copies on one PC (127.0.0.1): the host on 5003, this on 5100, the player searching at 127.0.0.1 port 5100. It prints what it did
every five seconds; the last damaged datagrams before one of the copies goes quiet are in fuzz_last.txt, in the current folder.
"""
import collections, random, select, socket, sys, time

DATA, HEADER = 6, 5 + 16 + 13            # tunnel_core.h


def damage(r, d):
    body = bytearray(d[HEADER:])
    kind = r.randrange(6)
    if kind == 0:                         # a bit or two
        for _ in range(r.randint(1, 2)):
            body[r.randrange(len(body))] ^= 1 << r.randrange(8)
    elif kind == 1:                       # a number that is too large, or negative
        i = r.randrange(len(body))
        body[i:i + 4] = r.choice((b"\xff\xff\xff\xff", b"\x7f\xff\xff\xff", b"\x80\0\0\0", b"\0\0\0\0", b"\0\0\xff\xff"))
    elif kind == 2:                       # cut short
        del body[r.randrange(len(body)):]
    elif kind == 3:                       # longer than it says
        body += r.randbytes(r.randint(1, 400))
    elif kind == 4:                       # noise from somewhere on
        i = r.randrange(len(body))
        body[i:] = r.randbytes(len(body) - i)
    else:                                 # a piece twice
        i = r.randrange(len(body))
        body[i:i] = body[i:i + 16]
    return d[:HEADER] + bytes(body[:1200])


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    listen, host = int(sys.argv[1]), int(sys.argv[2])
    chance = float(sys.argv[3]) if len(sys.argv) > 3 else 0.02
    after = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    r = random.Random(int(sys.argv[5]) if len(sys.argv) > 5 else None)
    outside = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    outside.bind(("127.0.0.1", listen))
    inside = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    inside.bind(("127.0.0.1", 0))
    player, seen, count, last, told = None, {"player": 0.0, "host": 0.0}, collections.Counter(), collections.deque(maxlen=40), time.time()
    while True:
        for s in select.select([outside, inside], [], [], 1.0)[0]:
            try:
                d, at = s.recvfrom(4096)
            except ConnectionResetError:      # (Windows: nobody at the other end)
                continue
            side = "player" if s is outside else "host"
            if s is outside:
                player = at
            seen[side] = time.time()
            if len(d) > HEADER and d[4] == DATA:
                count["game"] += 1
                if count["game"] > after and r.random() < chance:
                    last.append("%.2f from the %s, port %d: %s -> " % (time.time(), side, int.from_bytes(d[HEADER - 2:HEADER], "big"), d[HEADER:].hex()))
                    d = damage(r, d)
                    last[-1] += d[HEADER:].hex()
                    count["damaged"] += 1
            if s is outside:
                inside.sendto(d, ("127.0.0.1", host))
            elif player:
                outside.sendto(d, player)
        if time.time() - told > 5:
            told = time.time()
            quiet = [k for k, t in seen.items() if t and told - t > 6]
            print("%d of %d damaged%s" % (count["damaged"], count["game"], ", quiet: " + ", ".join(quiet) if quiet else ""), flush=True)
            if not quiet:
                with open("fuzz_last.txt", "w") as f:
                    f.write("\n".join(last))


main()
