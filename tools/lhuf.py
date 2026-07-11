"""XG2 'LHUF' decompressor = LZHUF (Okumura adaptive-Huffman + LZSS).

Identified from func_8005B224 in boot_code.bin via the tell-tale constants
T=627 (0x273), N-F=4036 (0xFC4), MAX_FREQ=0x8000. This is a faithful port of
the public-domain LZHUF.C decoder; parameters confirmed against the MIPS.
"""

N = 4096
F = 60
THRESHOLD = 2
N_CHAR = 256 - THRESHOLD + F      # 314
T = N_CHAR * 2 - 1                # 627
R = T - 1                         # 626
MAX_FREQ = 0x8000

p_len = [
    3,4,4,4,5,5,5,5, 5,5,5,5,6,6,6,6,
    6,6,6,6,6,6,6,6, 7,7,7,7,7,7,7,7,
    7,7,7,7,7,7,7,7, 8,8,8,8,8,8,8,8,
    8,8,8,8,8,8,8,8, 8,8,8,8,8,8,8,8,
]
p_code = [
    0x00,0x20,0x30,0x40,0x50,0x58,0x60,0x68,
    0x70,0x78,0x80,0x88,0x90,0x94,0x98,0x9C,
    0xA0,0xA4,0xA8,0xAC,0xB0,0xB4,0xB8,0xBC,
    0xC0,0xC2,0xC4,0xC6,0xC8,0xCA,0xCC,0xCE,
    0xD0,0xD2,0xD4,0xD6,0xD8,0xDA,0xDC,0xDE,
    0xE0,0xE2,0xE4,0xE6,0xE8,0xEA,0xEC,0xEE,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,
    0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF,
]

# Position tables extracted verbatim from the game binary (boot_code.bin).
# (My recalled p_len/p_code were slightly off for high entries, so we use the
# real ones; p_len/p_code above are kept for reference only.)
from lhuf_tables import d_code, d_len


class LZHUF:
    def __init__(self, comp, fill=0x20):
        self.comp = comp
        self.pos = 0
        self.buf = 0
        self.nbits = 0
        self.freq = [0] * (T + 1)
        self.son = [0] * T
        self.prnt = [0] * (T + N_CHAR)
        self.text = bytearray(N)
        self.fill = fill

    # --- bit reader (MSB first) ---
    def get_bit(self):
        if self.nbits == 0:
            self.buf = self.comp[self.pos] if self.pos < len(self.comp) else 0
            self.pos += 1
            self.nbits = 8
        self.nbits -= 1
        return (self.buf >> self.nbits) & 1

    def get_byte(self):
        v = 0
        for _ in range(8):
            v = (v << 1) | self.get_bit()
        return v

    # --- adaptive Huffman ---
    def start_huff(self):
        f, s, p = self.freq, self.son, self.prnt
        for i in range(N_CHAR):
            f[i] = 1
            s[i] = i + T
            p[i + T] = i
        i = 0
        j = N_CHAR
        while j <= R:
            f[j] = f[i] + f[i + 1]
            s[j] = i
            p[i] = p[i + 1] = j
            i += 2
            j += 1
        f[T] = 0xFFFF
        p[R] = 0

    def reconst(self):
        f, s, p = self.freq, self.son, self.prnt
        j = 0
        for i in range(T):
            if s[i] >= T:
                f[j] = (f[i] + 1) >> 1
                s[j] = s[i]
                j += 1
        i = 0
        j = N_CHAR
        while j < T:
            k = i + 1
            ff = f[i] + f[k]
            f[j] = ff
            k = j - 1
            while ff < f[k]:
                k -= 1
            k += 1
            # shift freq[k..j-1] up by one into [k+1..j]
            for m in range(j, k, -1):
                f[m] = f[m - 1]
            f[k] = ff
            for m in range(j, k, -1):
                s[m] = s[m - 1]
            s[k] = i
            i += 2
            j += 1
        for i in range(T):
            k = s[i]
            if k >= T:
                p[k] = i
            else:
                p[k] = p[k + 1] = i

    def update(self, c):
        f, s, p = self.freq, self.son, self.prnt
        if f[R] == MAX_FREQ:
            self.reconst()
        c = p[c + T]
        while True:
            f[c] += 1
            k = f[c]
            l = c + 1
            if k > f[l]:
                while k > f[l + 1]:
                    l += 1
                f[c] = f[l]
                f[l] = k
                i = s[c]
                p[i] = l
                if i < T:
                    p[i + 1] = l
                jj = s[l]
                s[l] = i
                p[jj] = c
                if jj < T:
                    p[jj + 1] = c
                s[c] = jj
                c = l
            c = p[c]
            if c == 0:
                break

    def decode_char(self):
        c = self.son[R]
        while c < T:
            c += self.get_bit()
            c = self.son[c]
        c -= T
        self.update(c)
        return c

    def decode_position(self):
        i = self.get_byte()
        c = d_code[i] << 6
        j = d_len[i] - 2
        while j > 0:
            i = ((i << 1) + self.get_bit()) & 0xFFFF
            j -= 1
        return c | (i & 0x3F)

    def decode(self, textsize):
        self.start_huff()
        for i in range(N - F):
            self.text[i] = self.fill
        r = N - F
        out = bytearray()
        while len(out) < textsize:
            c = self.decode_char()
            if c < 256:
                out.append(c)
                self.text[r] = c
                r = (r + 1) & (N - 1)
            else:
                pos = (r - self.decode_position() - 1) & (N - 1)
                j = c - 255 + THRESHOLD
                for k in range(j):
                    cc = self.text[(pos + k) & (N - 1)]
                    out.append(cc)
                    self.text[r] = cc
                    r = (r + 1) & (N - 1)
                    if len(out) >= textsize:
                        break
        return bytes(out)


def decompress(comp, textsize, fill=0x20):
    return LZHUF(comp, fill).decode(textsize)
