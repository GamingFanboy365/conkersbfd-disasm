/* Controller script and memory writes of a test run, the same for the emulator plugins and the host (see README.md) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned first, last, pad; unsigned short buttons; signed char x, y; } Key;
static Key *keys;
static unsigned key_count, pads_present = 1;

static __attribute__((unused)) void load_keys(const char *file)
{
    static const struct { const char *name; unsigned short bit; } names[] = { {"A",0x8000},{"B",0x4000},{"Z",0x2000},{"START",0x1000},{"UP",0x800},{"DOWN",0x400},
        {"LEFT",0x200},{"RIGHT",0x100},{"L",0x20},{"R",0x10},{"CU",8},{"CD",4},{"CL",2},{"CR",1} };
    char line[200], b[100];
    FILE *f = fopen(file, "r");
    if (!f) { perror(file); exit(2); }
    while (fgets(line, sizeof line, f)) {
        unsigned a, z, pad = 0; int x = 0, y = 0;
        if (line[0] == '#' || sscanf(line, "%u %u %99s %d %d %u", &a, &z, b, &x, &y, &pad) < 3 || pad > 3) continue;
        keys = realloc(keys, (key_count + 1) * sizeof *keys);
        Key *k = &keys[key_count++];
        *k = (Key){ a, z, pad, 0, (signed char)x, (signed char)y };
        pads_present |= 1u << pad;
        for (char *s = strtok(b, "+"); s; s = strtok(NULL, "+"))
            for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(s, names[i].name)) k->buttons |= names[i].bit;
    }
    fclose(f);
}

static __attribute__((unused)) void script_pad(unsigned now, unsigned pad, unsigned short *buttons, signed char *x, signed char *y)
{
    *buttons = 0; *x = *y = 0;
    for (unsigned i = 0; i < key_count; i++) {
        const Key *k = &keys[i];
        if (now < k->first || now > k->last || k->pad != pad) continue;
        *buttons |= k->buttons;
        if (k->x | k->y) { *x = k->x; *y = k->y; }
    }
}

/* is the number in a list such as "60,200,400"? */
static __attribute__((unused)) int in_list(const char *s, unsigned n)
{
    for (; s && *s; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL) if (strtoul(s, NULL, 0) == n) return 1;
    return 0;
}

/* POKE names a file with lines "<game frame> <address> <bytes in hex>", written when the frame's graphics task starts */
static __attribute__((unused)) void script_poke(unsigned now, void (*write8)(unsigned address, unsigned value))
{
    static FILE *f;
    static int asked;
    if (!asked) { asked = 1; if (getenv("POKE") && !(f = fopen(getenv("POKE"), "r"))) { perror(getenv("POKE")); exit(2); } }
    if (!f) return;
    unsigned at, address, v; char hex[200];
    rewind(f);
    while (fscanf(f, "%u %x %199s", &at, &address, hex) == 3)
        for (unsigned i = 0; at == now && hex[2 * i] && sscanf(hex + 2 * i, "%2x", &v) == 1; i++) write8(address + i, v);
}
