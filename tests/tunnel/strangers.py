"""Sends a running ONLINE host what a stranger on the internet could, as fast as it can, to see in the real game that nothing comes of
it (test_core.cpp checks the rules one by one).

Usage: python -I strangers.py <host> <port> <AFT3 or ACT3> <a joined player's address, as the host's log names it> [seconds]

Meanwhile the host and the player should stay in their lobby or match, and the host's memory should stay the same.
"""
import os, random, socket, struct, sys, time


def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    target = (sys.argv[1], int(sys.argv[2]))
    letters = sys.argv[3].encode()
    player = socket.inet_aton(sys.argv[4])
    everybody = b"\xff" * 4
    socks = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(16)]
    sent, back = 0, 0
    for s in socks:
        s.setblocking(False)
    end = time.time() + (float(sys.argv[5]) if len(sys.argv) > 5 else 20)
    while time.time() < end:
        for s in socks:
            nonce, secret, me = os.urandom(8), os.urandom(16), struct.pack(">I", 0x64400000 | random.getrandbits(22))
            for d in (b"\x01" + nonce + bytes(51),                                                     # HELLO, and nothing after it
                      b"\x03" + nonce + os.urandom(16) + me,                                           # JOIN with a made-up cookie
                      b"\x06" + secret + b"\0" + player + everybody + struct.pack(">HH", 5003, 5003) + b"x" * 12,   # a search as the player
                      b"\x06" + secret + b"\0" + me + player + struct.pack(">HH", 6001, 6001) + os.urandom(1200),   # something for the player
                      b"\x07" + secret + player + b"\x05" + "THIEF".encode("utf-16-be"),               # another name for the player
                      b"\x0a" + secret,                                                                # a goodbye
                      os.urandom(random.randrange(1400))):
                s.sendto(letters + d, target)
                # and what would come from the matchmaking server or a player through it (relay_core.h), without its keys
                s.sendto(b"ACN1" + bytes([random.randrange(1, 10)]) + os.urandom(random.choice((16, 21, 22, 71, 200))), target)
                sent += 1
            try:
                while True:
                    back += len(s.recvfrom(2048)[0]) > 0
            except (BlockingIOError, ConnectionResetError):
                pass
    print("sent %d datagrams, got %d back (at most one for each HELLO: %d)" % (sent * 2, back, sent // 7))


main()
