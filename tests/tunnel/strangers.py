"""Sends a running ONLINE host what a stranger on the internet could, as fast as it can, to see in the real game that nothing comes of
it (test_core.cpp checks the rules one by one).

Usage: python -I strangers.py <host> <port> <AFT4 or ACT4> [a joined player's address (not needed any more)] [seconds]

Meanwhile the host and the player should stay in their lobby or match, and the host's memory should stay the same. Since the match is
sealed (tunnel_core.h), a stranger cannot even write a player's address into a datagram that the host would open: what is tried here is
everything that can be sent without the keys.
"""
import os, random, socket, struct, sys, time


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    target = (sys.argv[1], int(sys.argv[2]))
    letters = sys.argv[3].encode()
    seconds = float(sys.argv[-1]) if len(sys.argv) > 4 and sys.argv[-1].replace(".", "").isdigit() else 20
    socks = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(16)]
    sent, back = 0, 0
    for s in socks:
        s.setblocking(False)
    end = time.time() + seconds
    while time.time() < end:
        for s in socks:
            nonce, session, me = os.urandom(8), os.urandom(16), struct.pack(">I", 0x64400000 | random.getrandbits(22))
            for d in (b"\x01" + nonce + bytes(59),                                                     # HELLO, and nothing after it
                      (b"\x03" + nonce + os.urandom(16) + me + os.urandom(64)).ljust(108, b"\0"),    # JOIN with a made-up cookie
                      b"\x04" + nonce + session + me + os.urandom(80),                                # a WELCOME nobody asked for
                      b"\x06" + session + struct.pack(">Q", random.getrandbits(64)) + os.urandom(random.choice((17, 30, 60, 1230))),  # sealed, without keys
                      b"\x06" + session + struct.pack(">Q", 1) + b"\x0a" + bytes(16),                   # a goodbye with no tag
                      bytes([random.randrange(7, 11)]) + session + os.urandom(20),                      # the old kinds, unsealed
                      os.urandom(random.randrange(1400))):
                s.sendto(letters + d, target)
                # and what would come from the matchmaking server or a player through it (relay_core.h), without its keys
                s.sendto(b"ACN2" + bytes([random.randrange(1, 10)]) + os.urandom(random.choice((16, 21, 22, 71, 200))), target)
                sent += 1
            try:
                while True:
                    back += len(s.recvfrom(2048)[0]) > 0
            except (BlockingIOError, ConnectionResetError):
                pass
    print("sent %d datagrams, got %d back (at most one for each HELLO: %d)" % (sent * 2, back, sent // 7))


main()
