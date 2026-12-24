/* inflate.c - small raw-deflate (RFC 1951) decoder with streamed output. */
#include "inflate.h"

#include <string.h>

typedef struct {
    uint16_t count[16];
    uint16_t symbol[288];
} huff_t;

static uint8_t window[INFLATE_WINDOW];
static huff_t h_lit, h_dist;

static struct {
    const uint8_t *in;
    size_t len, pos;
    uint32_t bits;
    unsigned nbits;
    uint32_t out;     /* total bytes produced */
    bool err;
    inflate_sink_t sink;
} s;

static unsigned get_bits(unsigned n)
{
    while (s.nbits < n) {
        if (s.pos >= s.len) {
            s.err = true;
            return 0;
        }
        s.bits |= (uint32_t) s.in[s.pos++] << s.nbits;
        s.nbits += 8;
    }
    unsigned v = s.bits & ((1u << n) - 1u);
    s.bits >>= n;
    s.nbits -= n;
    return v;
}

static inline void put(uint8_t b)
{
    window[s.out % INFLATE_WINDOW] = b;
    s.out++;
    if (s.out % INFLATE_CHUNK == 0) {
        s.sink(&window[(s.out - INFLATE_CHUNK) % INFLATE_WINDOW], INFLATE_CHUNK);
    }
}

/* false if the code lengths are over-subscribed */
static bool build(huff_t *h, const uint8_t *lens, unsigned n)
{
    uint16_t offs[16];
    memset(h->count, 0, sizeof(h->count));
    for (unsigned i = 0; i < n; i++) {
        h->count[lens[i]]++;
    }
    h->count[0] = 0;
    int left = 1;
    for (unsigned i = 1; i < 16; i++) {
        left = (left << 1) - h->count[i];
        if (left < 0) {
            return false;
        }
    }
    offs[1] = 0;
    for (unsigned i = 1; i < 15; i++) {
        offs[i + 1] = (uint16_t) (offs[i] + h->count[i]);
    }
    for (unsigned i = 0; i < n; i++) {
        if (lens[i]) {
            h->symbol[offs[lens[i]]++] = (uint16_t) i;
        }
    }
    return true;
}

static int decode(const huff_t *h)
{
    int code = 0, first = 0, index = 0;
    for (unsigned len = 1; len < 16; len++) {
        code |= (int) get_bits(1);
        if (s.err) {
            return -1;
        }
        int count = h->count[len];
        if (code - count < first) {
            return h->symbol[index + (code - first)];
        }
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    s.err = true;
    return -1;
}

static void codes(void)
{
    static const uint16_t lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const uint8_t lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                      3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const uint16_t dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
                                        513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const uint8_t dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7,
                                      8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    while (!s.err) {
        int sym = decode(&h_lit);
        if (sym < 0 || sym == 256) {
            return;
        }
        if (sym < 256) {
            put((uint8_t) sym);
            continue;
        }
        sym -= 257;
        if (sym >= 29) {
            s.err = true;
            return;
        }
        unsigned len = lbase[sym] + get_bits(lext[sym]);
        int d = decode(&h_dist);
        if (d < 0 || d >= 30) {
            s.err = true;
            return;
        }
        uint32_t dist = dbase[d] + get_bits(dext[d]);
        if (s.err || dist > s.out) {
            s.err = true;
            return;
        }
        while (len--) {
            put(window[(s.out - dist) % INFLATE_WINDOW]);
        }
    }
}

static void stored(void)
{
    s.bits = 0;
    s.nbits = 0;
    if (s.len - s.pos < 4) {
        s.err = true;
        return;
    }
    unsigned len = s.in[s.pos] | (unsigned) s.in[s.pos + 1] << 8;
    unsigned inv = s.in[s.pos + 2] | (unsigned) s.in[s.pos + 3] << 8;
    s.pos += 4;
    if (len != (~inv & 0xffffu) || s.len - s.pos < len) {
        s.err = true;
        return;
    }
    while (len--) {
        put(s.in[s.pos++]);
    }
}

static void fixed(void)
{
    static uint8_t l[288];
    memset(l, 8, 144);
    memset(l + 144, 9, 112);
    memset(l + 256, 7, 24);
    memset(l + 280, 8, 8);
    build(&h_lit, l, 288);
    memset(l, 5, 30);
    build(&h_dist, l, 30);
    codes();
}

static void dynamic(void)
{
    static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    static uint8_t l[320];
    memset(l, 0, sizeof(l));
    unsigned nlen = get_bits(5) + 257, ndist = get_bits(5) + 1, ncode = get_bits(4) + 4;
    if (s.err || nlen > 286 || ndist > 30) {
        s.err = true;
        return;
    }
    for (unsigned i = 0; i < ncode; i++) {
        l[order[i]] = (uint8_t) get_bits(3);
    }
    if (!build(&h_lit, l, 19)) {
        s.err = true;
        return;
    }
    memset(l, 0, sizeof(l));
    unsigned i = 0;
    while (i < nlen + ndist) {
        int sym = decode(&h_lit);
        if (sym < 0) {
            return;
        }
        if (sym < 16) {
            l[i++] = (uint8_t) sym;
            continue;
        }
        uint8_t prev = 0;
        unsigned rep;
        if (sym == 16) {
            if (i == 0) {
                s.err = true;
                return;
            }
            prev = l[i - 1];
            rep = 3 + get_bits(2);
        } else if (sym == 17) {
            rep = 3 + get_bits(3);
        } else {
            rep = 11 + get_bits(7);
        }
        if (s.err || i + rep > nlen + ndist) {
            s.err = true;
            return;
        }
        while (rep--) {
            l[i++] = prev;
        }
    }
    if (!build(&h_lit, l, nlen) || !build(&h_dist, l + nlen, ndist)) {
        s.err = true;
        return;
    }
    codes();
}

bool inflate_raw(const uint8_t *in, size_t len, inflate_sink_t sink)
{
    memset(&s, 0, sizeof(s));
    s.in = in;
    s.len = len;
    s.sink = sink;
    bool last;
    do {
        last = get_bits(1);
        switch (get_bits(2)) {
        case 0: stored(); break;
        case 1: fixed(); break;
        case 2: dynamic(); break;
        default: s.err = true; break;
        }
    } while (!last && !s.err);
    uint32_t rest = s.out % INFLATE_CHUNK;
    if (rest) {
        sink(&window[(s.out - rest) % INFLATE_WINDOW], rest);
    }
    return !s.err;
}
