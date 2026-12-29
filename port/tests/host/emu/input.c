/* mupen64plus input plugin that plays a controller script (INPUT). Time is the number of graphics tasks the game has started. */
#include <mupen64plus/m64p_types.h>
#include <mupen64plus/m64p_plugin.h>
#include <mupen64plus/m64p_common.h>
#include "script.h"
#define API __attribute__((visibility("default")))

API int *frame_counter;     /* set by run.py: "frames" of rsp.c */

API m64p_error PluginStartup(m64p_dynlib_handle h, void *c, void (*d)(void *, int, const char *))
{
    (void)h; (void)c; (void)d;
    if (getenv("INPUT")) load_keys(getenv("INPUT"));
    return 0;
}
API m64p_error PluginShutdown(void) { return 0; }
API m64p_error PluginGetVersion(m64p_plugin_type *t, int *v, int *a, const char **n, int *c)
{
    if (t) *t = M64PLUGIN_INPUT;
    if (v) *v = 0x20000;
    if (a) *a = 0x20100;
    if (n) *n = "script";
    if (c) *c = 0;
    return 0;
}
API void InitiateControllers(CONTROL_INFO i)
{
    for (int k = 0; k < 4; k++) { i.Controls[k].Present = pads_present >> k & 1; i.Controls[k].RawData = 0; i.Controls[k].Plugin = PLUGIN_NONE; }
}
API void GetKeys(int pad, BUTTONS *k)
{
    unsigned short b; signed char x, y;
    script_pad(*frame_counter, pad, &b, &x, &y);
    k->Value = b >> 8 | (b & 0xFFu) << 8 | (unsigned)(unsigned char)x << 16 | (unsigned)(unsigned char)y << 24;
}
API void ControllerCommand(int c, unsigned char *p) { (void)c; (void)p; }
API void ReadController(int c, unsigned char *p) { (void)c; (void)p; }
API int RomOpen(void) { return 1; }
API void RomClosed(void) {}
API void SDL_KeyDown(int a, int b) { (void)a; (void)b; }
API void SDL_KeyUp(int a, int b) { (void)a; (void)b; }
