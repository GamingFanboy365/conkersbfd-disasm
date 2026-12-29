/* First stage of the packed DOL. Sits at the usual start address 0x80003100 with the deflate-compressed program behind it,
 * so that simple loaders can start it; unpacks the program to 0x80400000 and up, checks it and jumps to it.
 * Needs nothing from the loader but RAM at 0x80000000 and a running CPU. */
#include "../bars.h"
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct { u32 entry, crc, parts, packed_len; struct { u32 address, length; } part[1]; } Head;
extern const Head payload;                  /* put behind this program by tools/packdol.py */

/* The words after the branch are the place where loaders put a command line (magic, pointer, length...); it is handed on. */
__asm__(".section .start,\"ax\"\n.globl _start\n_start:\n"
        "b 1f\n.long 0x5f617267\n.globl arguments\narguments: .long 0,0,0,0,0,0\n1:\n"
        "mfmsr 3\nrlwinm 3,3,0,17,15\nmtmsr 3\nisync\n"
        "lis 1,stack_top@ha\naddi 1,1,stack_top@l\nli 0,0\nstwu 0,-16(1)\nbl unpack\n");
extern volatile u32 arguments[6];

static const u8 *in, *in_end;
static u8 *out;
static u32 bitbuf, bitcnt, left, part;
static u32 crc, crc_tab[256];
typedef struct { u16 count[16], symbol[288]; } Codes;
static Codes lit, dist;
/* the last 32 KB of output: parts are separate in memory, matches may reach back across them */
static u8 window[0x8000];
static u32 wpos;
static u8 command[1024] __attribute__((aligned(32)));

static void fail(void)
{
    bars(16);                               /* a bar far below the others: the file was damaged on its way here */
    for (;;) ;
}

static void put(u8 c)
{
    while (!left) {
        if (part >= payload.parts) fail();
        out = (u8 *)payload.part[part].address; left = payload.part[part].length; part++;
    }
    *out++ = c; left--;
    window[wpos++ & 0x7FFF] = c;
    crc = crc >> 8 ^ crc_tab[(crc ^ c) & 0xFF];
}

static u32 get(u32 n)
{
    while (bitcnt < n) { bitbuf |= (in < in_end ? *in : 0) << bitcnt; in++; bitcnt += 8; if (in > in_end + 8) fail(); }
    u32 v = bitbuf & ((1u << n) - 1);
    bitbuf >>= n; bitcnt -= n;
    return v;
}

static void build(Codes *c, const u8 *len, u32 n)
{
    u16 at[16];
    for (u32 i = 0; i < 16; i++) c->count[i] = 0;
    for (u32 i = 0; i < n; i++) c->count[len[i]]++;
    c->count[0] = 0;
    at[1] = 0;
    for (u32 i = 1; i < 15; i++) at[i + 1] = at[i] + c->count[i];
    for (u32 i = 0; i < n; i++) if (len[i]) c->symbol[at[len[i]]++] = i;
}

static u32 decode(const Codes *c)
{
    int code = 0, first = 0, index = 0;
    for (u32 i = 1; i < 16; i++) {
        code |= get(1);
        int k = c->count[i];
        if (code - k < first) return c->symbol[index + (code - first)];
        index += k; first = (first + k) << 1; code <<= 1;
    }
    fail();
    return 0;
}

static void block(void)
{
    static const u16 lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const u8 lext[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    for (;;) {
        u32 s = decode(&lit);
        if (s < 256) { put(s); continue; }
        if (s == 256) return;
        s -= 257;
        if (s > 28) fail();
        u32 n = lbase[s] + get(lext[s]), d = decode(&dist);
        if (d > 3) { u32 e = d / 2 - 1; d = ((2 + (d & 1)) << e) + get(e); }
        for (d++; n--;) put(window[(wpos - d) & 0x7FFF]);
    }
}

__attribute__((noreturn, used)) void unpack(void)
{
    static const u8 order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    extern u8 bss_start[], bss_end[];
    /* caches on, if the loader left them off */
    u32 hid0;
    __asm__ volatile("mfspr %0,1008" : "=r"(hid0));
    if (!(hid0 & 0x8000)) __asm__ volatile("isync; mtspr 1008,%0; mtspr 1008,%1; isync" ::"r"(hid0 | 0x8800), "r"(hid0 | 0x8000));
    if (!(hid0 & 0x4000)) __asm__ volatile("sync; mtspr 1008,%0; mtspr 1008,%1; sync" ::"r"(hid0 | 0xC400), "r"(hid0 | 0xC000));
    bars(1);
    for (volatile u8 *p = bss_start; p < bss_end; p++) *p = 0;
    for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1; crc_tab[i] = c; }
    /* the command line may lie where the program goes */
    if (arguments[0] == 0x5f617267 && arguments[2] <= sizeof command) {
        for (u32 i = 0; i < arguments[2]; i++) command[i] = ((const u8 *)arguments[1])[i];
        for (u32 i = 0; i < sizeof command; i += 32) __asm__ volatile("dcbf 0,%0" ::"r"(command + i));
        arguments[1] = (u32)command;
    } else arguments[0] = 0;
    crc = ~0u;
    in = (const u8 *)&payload.part[payload.parts];
    in_end = in + payload.packed_len;
    u32 last;
    do {
        last = get(1);
        u32 type = get(2);
        if (type == 0) {
            get(bitcnt & 7);
            u32 n = get(16); get(16);
            while (n--) put(get(8));
        } else if (type == 1) {
            u8 l[288];
            for (u32 i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            build(&lit, l, 288);
            for (u32 i = 0; i < 30; i++) l[i] = 5;
            build(&dist, l, 30);
            block();
        } else {
            u8 l[320];
            u32 nl = get(5) + 257, nd = get(5) + 1, nc = get(4) + 4, i;
            for (i = 0; i < 19; i++) l[order[i]] = i < nc ? get(3) : 0;
            build(&lit, l, 19);
            for (i = 0; i < nl + nd;) {
                u32 s = decode(&lit), v = 0, r;
                if (s < 16) { l[i++] = s; continue; }
                if (s == 16) { v = i ? l[i - 1] : 0; r = 3 + get(2); }
                else r = s == 17 ? 3 + get(3) : 11 + get(7);
                while (r-- && i < 320) l[i++] = v;
            }
            build(&lit, l, nl);
            build(&dist, l + nl, nd);
            block();
        }
    } while (!last);
    if (~crc != payload.crc) fail();
    for (u32 i = 0; i < 6; i++) ((volatile u32 *)payload.entry)[2 + i] = arguments[i];
    for (u32 i = 0; i < payload.parts; i++)
        for (u32 a = payload.part[i].address & ~31u; a < payload.part[i].address + payload.part[i].length; a += 32)
            __asm__ volatile("dcbf 0,%0; sync; icbi 0,%0" ::"r"(a));
    __asm__ volatile("sync; isync");
    bars(2);
    ((void (*)(void))payload.entry)();
    for (;;) ;
}
