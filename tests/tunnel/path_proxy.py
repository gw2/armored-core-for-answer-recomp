"""Somebody on the way between a player and the matchmaking server: changes, or sends again, the match's datagrams that the server
passes on (PASS, ac4_relay.py), as anybody on the player's network or provider could. The match is sealed (tunnel_core.h), so the
games must refuse all of it and play on; their logs count what they refused.

Usage: python -I path_proxy.py <port to listen on, or address:port (127.0.0.1 if none)> <server name> [server port, 443] [damage | replay] [chance, 0.1] [seed]

The player's copy sends its UDP for the server here instead (the test setting AC_TEST_SERVER_VIA=127.0.0.1:<port>, read by
tunnel.cpp; HTTPS still goes to the server itself). Run the match through the server only (ac4_online_direct / acfa_online_direct
false), or the players reach each other directly and nothing passes here. Prints what it did every five seconds.
"""
import random, select, socket, sys, time

MAGIC, PASS, HEADER = b"ACN2", 6, 5 + 16      # ac4_relay.py: the letters, the type, the key; then the sealed datagram of the match


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    here = sys.argv[1].rsplit(":", 1)
    listen = (here[0], int(here[1])) if len(here) == 2 else ("127.0.0.1", int(here[0]))
    server = (socket.gethostbyname(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 443)
    mode = sys.argv[4] if len(sys.argv) > 4 else "damage"
    chance = float(sys.argv[5]) if len(sys.argv) > 5 else 0.1
    r = random.Random(int(sys.argv[6]) if len(sys.argv) > 6 else None)
    near = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    near.bind(listen)
    far = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    far.bind(("0.0.0.0", 0))
    player, told, count = None, time.time(), {"passed": 0, "changed": 0, "again": 0}
    recorded = {"up": [], "down": []}
    while True:
        for s in select.select([near, far], [], [], 1.0)[0]:
            try:
                d, at = s.recvfrom(4096)
            except ConnectionResetError:
                continue
            up = s is near
            if up:
                player = at
            elif at != server or not player:
                continue
            send = (lambda x: far.sendto(x, server)) if up else (lambda x: near.sendto(x, player))
            if len(d) > HEADER + 5 and d[:4] == MAGIC and d[4] == PASS:
                count["passed"] += 1
                way = "up" if up else "down"
                if mode == "replay":
                    if recorded[way] and r.random() < chance:
                        send(r.choice(recorded[way]))
                        count["again"] += 1
                    recorded[way] = (recorded[way] + [d])[-500:]
                elif r.random() < chance:
                    b = bytearray(d)
                    for _ in range(r.choice((1, 1, 2, 4))):
                        i = r.randrange(HEADER + 5, len(b))      # (the match's own datagram, past its letters and type)
                        b[i] ^= 1 << r.randrange(8)
                    d = bytes(b)
                    count["changed"] += 1
            send(d)
        if time.time() - told > 5:
            told = time.time()
            print("%s %d passed on, %d changed, %d sent again" % (time.strftime("%H:%M:%S"), count["passed"], count["changed"], count["again"]), flush=True)


main()
