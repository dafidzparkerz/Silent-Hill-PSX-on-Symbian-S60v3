/* ref <core.so> <disc.cue> <outdir> <script> : the original game in a libretro PS1 core, for comparing.
   script lines: <frame> b<hex PS1 pad bits> | shot | ram [upto step addr len] | end */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <dlfcn.h>
#include <stdint.h>
typedef unsigned u32; static int fmt, fr, want; static const char *out; static u32 pad;
static void lg(int l, const char *f, ...) { va_list a; if (!getenv("V")) return; va_start(a, f); vprintf(f, a); va_end(a); }
static bool env(unsigned c, void *d) { c &= 0xffff; switch (c) {
	case 9: case 31: *(const char **)d = out; return true; case 10: fmt = *(int *)d; return true;
	case 15: { const char **v = d; if (getenv("V")) printf("var %s\n", v[0]); v[1] = 0; if (strstr(v[0], "_frameskip")) v[1] = "disabled"; if (strstr(v[0], "show_bios_bootlogo")) v[1] = "disabled"; if (strstr(v[0], "_drc")) v[1] = getenv("INTERP") ? "disabled" : "enabled"; return v[1] != 0; }
	case 17: *(bool *)d = false; return true; case 27: *(void **)d = (void *)lg; return true; case 3: *(bool *)d = true; return true; } return false; }
static void video(const void *p, unsigned w, unsigned h, size_t pitch) { char n[300]; FILE *f; unsigned x, y; if (!want || !p) return; want = 0; sprintf(n, "%s/r%05d.ppm", out, fr); f = fopen(n, "wb"); fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (y = 0; y < h; y++) for (x = 0; x < w; x++) { const char *r = (char *)p + y * pitch; u32 v; if (fmt == 1) { v = ((u32 *)r)[x]; fputc(v >> 16, f); fputc(v >> 8, f); fputc(v, f); } else { v = ((uint16_t *)r)[x]; if (fmt == 2) { fputc((v >> 11) << 3, f); fputc((v >> 5 & 63) << 2, f); fputc((v & 31) << 3, f); } else { fputc((v >> 10 & 31) << 3, f); fputc((v >> 5 & 31) << 3, f); fputc((v & 31) << 3, f); } } } fclose(f); }
static void aud(int16_t a, int16_t b) {} static size_t audb(const int16_t *p, size_t n) { static FILE *f; if (getenv("SND")) { if (!f) f = fopen(getenv("SND"), "wb"); fwrite(p, 4, n, f); } return n; } static void poll(void) {}
static int16_t inp(unsigned port, unsigned dev, unsigned idx, unsigned id) { static const u32 m[16] = { 0x4000, 0x8000, 1, 8, 0x10, 0x40, 0x80, 0x20, 0x2000, 0x1000, 0x400, 0x800, 0x100, 0x200, 2, 4 }; if (port || dev != 1) return 0; if (id == 256) { int i, r = 0; for (i = 0; i < 16; i++) if (pad & m[i]) r |= 1 << i; return r; } return id < 16 && (pad & m[id]) != 0; }
int main(int c, char **v) { void *h = dlopen(v[1], RTLD_NOW); struct { const char *path; const void *data; size_t size; const char *meta; } g = { v[2], 0, 0, 0 }; char l[200]; FILE *s, *rf = 0; int next = -1; char cmd[180] = ""; u32 ra = 0, rl = 0; int ru = 0, rs = 0; uint8_t *ram;
	if (!h) { puts(dlerror()); return 1; } out = v[3];
#define S(n) ((void *(*)())dlsym(h, "retro_" n))
	S("set_environment")(env); S("set_video_refresh")(video); S("set_audio_sample")(aud); S("set_audio_sample_batch")(audb); S("set_input_poll")(poll); S("set_input_state")(inp); S("init")(); if (!((bool (*)(void *))dlsym(h, "retro_load_game"))(&g)) { puts("no game"); return 1; }
	S("set_controller_port_device")(0, 1); s = fopen(v[4], "r"); setvbuf(stdout, 0, _IOLBF, 0);
	for (fr = 0;; fr++) { for (;;) { if (next < 0) { if (!fgets(l, sizeof l, s)) goto end; if (sscanf(l, "%d %179[^\n]", &next, cmd) < 2) { next = -1; continue; } } if (next > fr) break; next = -1; if (cmd[0] == 'b') pad = strtoul(cmd + 1, 0, 16); else if (!strncmp(cmd, "shot", 4)) want = 1; else if (!strncmp(cmd, "ram", 3)) { char n[300]; ram = ((uint8_t *(*)(unsigned))dlsym(h, "retro_get_memory_data"))(2); if (sscanf(cmd + 3, "%d %d %x %x", &ru, &rs, &ra, &rl) == 4) { sprintf(n, "%s/track.bin", out); rf = fopen(n, "wb"); } else { FILE *f; sprintf(n, "%s/ram%05d.bin", out, fr); f = fopen(n, "wb"); fwrite(ram, 1, 0x200000, f); fclose(f); } } else if (!strncmp(cmd, "end", 3)) goto end; }
		if (rf && fr <= ru && fr % rs == 0) { fwrite(&fr, 4, 1, rf); fwrite(ram + (ra & 0x1fffff), 1, rl, rf); }
		S("run")(); }
end: if (rf) fclose(rf); printf("ref: %d frames\n", fr); return 0; }
