# The expected output of test/exec/random-values.sverd: xoshiro256** and what
# is drawn from it, written again from their descriptions.
import math
import sys

M = (1 << 64) - 1
GOLDEN = 0x9E3779B97F4A7C15


def rotl(x, k):
    return ((x << k) | (x >> (64 - k))) & M


def mix(z):
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & M
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & M
    return z ^ (z >> 31)


class Rng:
    def __init__(self, state):
        self.s = list(state)

    @staticmethod
    def seeded(seed):
        return Rng(mix((seed + (i + 1) * GOLDEN) & M) for i in range(4))

    def step(self):
        s = self.s
        t = (s[1] << 17) & M
        s[2] ^= s[0]
        s[3] ^= s[1]
        s[1] ^= s[2]
        s[0] ^= s[3]
        s[2] ^= t
        s[3] = rotl(s[3], 45)

    def next(self):
        out = (rotl((self.s[1] * 5) & M, 7) * 9) & M
        self.step()
        return out

    def stream(self, k):
        s = self.s
        h = mix(s[0] ^ rotl(s[1], 16) ^ rotl(s[2], 32) ^ rotl(s[3], 48))
        return Rng.seeded(h ^ mix((k + GOLDEN) & M))

    def below(self, n):
        while True:
            x = self.next()
            if x >= (1 << 64) % n:
                return x % n

    def uniform(self):
        return (self.next() >> 11) / 2.0**53

    def shuffle(self, a):
        for i in range(len(a) - 1, 0, -1):
            j = self.below(i + 1)
            a[i], a[j] = a[j], a[i]


def jumped(state):
    """2^128 steps. A step is linear on the 256 bits of the state: it is a
    matrix, here the images of the 256 vectors of a basis, squared 128
    times. Nothing of it comes from the constants of the module."""
    columns = []
    for bit in range(256):
        r = Rng([((1 << bit) >> (64 * i)) & M for i in range(4)])
        r.step()
        columns.append(sum(w << (64 * i) for i, w in enumerate(r.s)))

    def apply(v):
        out, bit = 0, 0
        while v:
            if v & 1:
                out ^= columns[bit]
            v >>= 1
            bit += 1
        return out

    for _ in range(128):
        columns = [apply(c) for c in columns]
    v = apply(sum(w << (64 * i) for i, w in enumerate(state)))
    return [(v >> (64 * i)) & M for i in range(4)]


out = []


def say(what, *values):
    out.append(" ".join([what] + [str(v) for v in values]))


PUBLISHED = [11520, 0, 1509978240, 1215971899390074240, 1216172134540287360,
             607988272756665600, 16172922978634559625, 8476171486693032832,
             10595114339597558777, 2904607092377533576]
r = Rng([1, 2, 3, 4])
assert [r.next() for _ in range(10)] == PUBLISHED
for x in PUBLISHED:
    say("next", x)
assert Rng.seeded(1234567).s == [6457827717110365317, 3203168211198807973,
                                 9817491932198370423, 4593380528125082431]
say("seeded", *Rng.seeded(1234567).s)
say("zero", *Rng.seeded(0).s)
say("same", "true", "true")
j = jumped(Rng.seeded(99).s)
say("jump", *j)
say("jump2", Rng(jumped(j)).next())
for k in (0, 1, 2, 1000000007, -1):
    say("stream", *Rng.seeded(7).stream(k).s)
d = Rng.seeded(42)
for _ in range(5):
    say("uniform", d.next() >> 11)
for n in (1, 2, 10, 1000000007, 6917529027641081857):
    for _ in range(6):
        say("below", d.below(n))
for _ in range(6):
    say("fill", d.next() >> 11)
block = {}
for c in (1, 2):
    for l in (1, 2):
        block[l, c] = d.next() >> 40
for c in range(4):
    for l in range(4):
        say("fill32", block.get((l, c), 0))
p = list(range(12))
d.shuffle(p)
for x in p:
    say("shuffle", x)
row = [10, 11, 12, 13, 14]
d.shuffle(row)
for c in range(5):
    say("row", c)
    say("row", row[c])
close = []
for _ in range(4):
    u, v = 1.0 - d.uniform(), d.uniform()
    close.append(("normal", math.sqrt(-2 * math.log(u)) * math.cos(2 * math.pi * v)))
for _ in range(4):
    close.append(("exponential", -math.log(1.0 - d.uniform())))

got = open(sys.argv[1]).read().splitlines()
assert len(got) == len(out) + len(close) + 1, (len(got), len(out) + len(close) + 1)
for g, w in zip(got, out):
    assert g == w, (g, w)
for g, (name, x) in zip(got[len(out):], close):
    assert g.split()[0] == name and abs(float(g.split()[1]) - x) <= 1e-11 * (1 + abs(x)), (g, name, x)
assert got[-1] == f"end {d.next()}", got[-1]
