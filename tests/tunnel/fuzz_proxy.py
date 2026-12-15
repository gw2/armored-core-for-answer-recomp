"""Stands between a player and the host of an ONLINE match and damages the game's data on the way, as a player in the room with a
changed copy of the game could. The connection's own headers are left whole, so what is tried is the game's network code. The game
puts a checksum on everything it sends, and throws away what does not match it: a changed copy would send a right one, so it is
corrected after the damage (now and then it is not).

Since the match is sealed (tunnel_core.h, match_crypto.h), what this damages on the way is refused by the games, whole: so this now
shows in the real game that a changed datagram does nothing (the games log how many they refused). What a changed copy of the game could
send, sealed with its keys, is tried by the copies themselves (fuzz loops' -Inside, ac4_net_fuzz.cpp / acfa_net_fuzz.cpp).

Usage: python -I fuzz_proxy.py <port the player searches at> <the host's port> [chance, e.g. 0.02] [seed] [player | host | answers | both]
                                [damage | replay]
  replay: instead of damaging, sends an earlier datagram of the same side again (as somebody on the way who recorded the match could).

Two copies on one PC (127.0.0.1): the host on 5003, this on 5100, the player searching at 127.0.0.1 port 5100. The last word damages
only what that side sends; "answers" is the host's answers to Armored Core 4's searches, which then claim two billion properties. It prints what it did every five seconds, and writes to the current folder:
  fuzz_damaged.txt   every damaged datagram, before and after, with the time, for comparing with the games' logs
  fuzz_seen.txt      one line for each kind of datagram the game sent (port, size, first bytes)
A number in fuzz_chance.txt there replaces the chance while it runs: 0 to get two copies into a lobby or a match undisturbed, then more.
"""
import collections, random, select, socket, sys, time, zlib

DATA, HEADER = 6, 5 + 16 + 13            # tunnel_core.h
MARK = b"\xf5\x01\0\1"                  # what the game's datagrams start with, then the CRC-32 of everything after it
MOST = 1200
NUMBERS = [b"\xff\xff\xff\xff", b"\x7f\xff\xff\xff", b"\x80\0\0\0", b"\0\0\0\0", b"\0\0\xff\xff", b"\xff\xff", b"\x7f\xff", b"\x80\0",
           b"\0\0", b"\xff", b"\x80", b"\x7f", b"\0", b"\x01"]


def start(game):
    """Where what the checksum is of starts. Some ports have the length (2 bytes) in front, and searches have no checksum (0)."""
    return 10 if game[2:6] == MARK else 8 if game[:4] == MARK else 0


def damage(r, game, earlier):
    """One datagram of the game, changed. earlier: others it sent to the same port."""
    at = start(game)
    body = bytearray(game[at:])
    if len(game) < at or r.random() < 0.03:
        return r.choice((b"", game[:r.randrange(len(game) + 1)], r.randbytes(r.randint(1, 64))))
    first = 0 if at == 0 or len(body) <= 8 or r.random() < 0.25 else 8    # mostly what comes after the connection's numbers
    if len(body) > first + 2 and r.random() < 0.1:              # the first length in it
        body[first:first + 2] = r.choice((b"\0\0", b"\0\1", b"\0\4", b"\xff\xff", b"\x7f\xff", r.randbytes(2)))
    for _ in range(r.choice((1, 1, 1, 2, 4))):
        if len(body) <= first:
            body += r.randbytes(8)
        i = r.randrange(first, len(body))
        kind = r.randrange(8)
        if kind <= 1:                     # a bit
            body[i] ^= 1 << r.randrange(8)
        elif kind <= 3:                   # a number that is too large, negative or nothing
            n = r.choice(NUMBERS)
            body[i:i + len(n)] = n
        elif kind == 4:                   # cut short
            del body[i:]
        elif kind == 5:                   # longer than it says
            body += r.randbytes(r.randint(1, 400))
        elif kind == 6:                   # noise from somewhere on
            body[i:] = r.randbytes(len(body) - i)
        elif earlier:                     # the rest of another one
            other = r.choice(earlier)[at:]
            body[i:] = other[min(i, len(other)):]
    body = bytes(body[:MOST - at])
    head = game[:at]
    if at and r.random() < 0.95:
        head = game[:at - 4] + zlib.crc32(body).to_bytes(4, "big")
        if at == 10:
            head = (len(head) - 2 + len(body)).to_bytes(2, "big") + head[2:]
    return head + body


def wanted(chance):
    try:
        with open("fuzz_chance.txt") as f:
            return float(f.read())
    except (OSError, ValueError):
        return chance


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    listen, host = int(sys.argv[1]), int(sys.argv[2])
    chance = wanted(float(sys.argv[3]) if len(sys.argv) > 3 else 0.02)
    r = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else None)
    only = sys.argv[5] if len(sys.argv) > 5 and sys.argv[5] not in ("", "both") else None
    replay = len(sys.argv) > 6 and sys.argv[6] == "replay"
    recorded = collections.defaultdict(lambda: collections.deque(maxlen=500))
    outside = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    outside.bind(("127.0.0.1", listen))
    inside = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    inside.bind(("127.0.0.1", 0))
    player, told = None, time.time()
    heard = {"player": 0.0, "host": 0.0}
    count = collections.Counter()
    earlier = collections.defaultdict(lambda: collections.deque(maxlen=200))
    kinds = set()
    log, seen = open("fuzz_damaged.txt", "w", buffering=1), open("fuzz_seen.txt", "w", buffering=1)
    while True:
        for s in select.select([outside, inside], [], [], 1.0)[0]:
            try:
                d, at = s.recvfrom(4096)
            except ConnectionResetError:      # (Windows: nobody at the other end)
                continue
            side = "player" if s is outside else "host"
            if s is outside:
                player = at
            heard[side] = time.time()
            if len(d) >= HEADER and d[4] == DATA:
                game, port = d[HEADER:], int.from_bytes(d[HEADER - 2:HEADER], "big")
                count["game"] += 1
                kind = (side, port, len(game), game[start(game):start(game) + 2])
                if kind not in kinds:
                    kinds.add(kind)
                    seen.write("%s port %d, %d bytes: %s\n" % (side, port, len(game), game[:96].hex(" ", 4)))
                answer = only == "answers" and side == "host" and start(game) == 0 and len(game) > 0x58
                if replay:
                    if only in (None, side) and recorded[side] and r.random() < chance:
                        again = r.choice(recorded[side])
                        (inside.sendto(again, ("127.0.0.1", host)) if s is outside else outside.sendto(again, player) if player else None)
                        count["damaged"] += 1
                    recorded[side].append(d)
                elif (answer or only in (None, side)) and r.random() < chance:
                    changed = game[:0x54] + b"\x7f\xff\xff\xff" + game[0x58:] if answer else damage(r, game, earlier[side, port])
                    log.write("%s %s port %d: %s -> %s\n" % (time.strftime("%H:%M:%S") + ".%03d" % (time.time() % 1 * 1000), side, port, game.hex(), changed.hex()))
                    d = d[:HEADER] + changed
                    count["damaged"] += 1
                if len(game) > 16:
                    earlier[side, port].append(game)
            if s is outside:
                inside.sendto(d, ("127.0.0.1", host))
            elif player:
                outside.sendto(d, player)
        if time.time() - told > 5:
            told = time.time()
            chance = wanted(chance)
            quiet = [k for k, t in heard.items() if t and told - t > 6]
            print("%s %d of %d damaged (chance %g)%s" % (time.strftime("%H:%M:%S"), count["damaged"], count["game"], chance,
                                                        ", quiet: " + ", ".join(quiet) if quiet else ""), flush=True)


main()
