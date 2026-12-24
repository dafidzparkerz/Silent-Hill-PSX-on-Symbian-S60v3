/* Test program: shpc <disc.bin> <script> <out dir>. Script lines: "<blank> <KEY[+KEY]> [length]", "<blank> shot", "<blank> end". Time is counted, not measured, so every run is the same. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <setjmp.h>
#include <signal.h>
#include <sys/stat.h>
#include <signal.h>
#include "plat_api.h"
extern int g_optW, g_optH;
static unsigned long long t_us = 1000000; static const char *out; static FILE *logf_, *sndf; static int nshot, ended; static unsigned short last[320 * 240]; static int npres; static double sndn; int g_shotEvery;
static struct { int at, len, kind; unsigned b; } ev[4000]; static int nev;
extern unsigned hle_polls;
static void sound(void) { static short b[4096 * 2]; long long want = (long long)((t_us - 1000000) * 22050 / 1000000); int n = (int)(want - (long long)sndn) & ~31; while (n > 0) { int k = n > 4096 ? 4096 : n; snd_render(b, k); if (sndf) fwrite(b, 4, k, sndf); sndn += k; n -= k; } }
static int rend; static void adv(unsigned u) { t_us += u; if (t_us - 1000000 > (unsigned long long)(sndn * 1000000 / 22050) + 5000 && !rend) { rend = 1; sound(); rend = 0; } }
unsigned long long plat_us(void) { adv(3); return t_us; }
void plat_sleep_us(unsigned u) { adv(u); }
static int blank(void) { return (int)((t_us - 1000000) / 16718); }
static void ppm(const char *n) { char p[300]; FILE *f; int i; snprintf(p, 300, "%s/%s.ppm", out, n); f = fopen(p, "wb"); fprintf(f, "P6 320 240 255\n"); for (i = 0; i < 320 * 240; i++) { int c = last[i]; fputc((c & 31) * 255 / 31, f); fputc((c >> 5 & 31) * 255 / 31, f); fputc((c >> 10 & 31) * 255 / 31, f); } fclose(f); }
void plat_present(const unsigned short *px, int w, int h, int st) { int y, t = (240 - h) / 2; memset(last, 0, sizeof last); for (y = 0; y < h; y++) memcpy(last + (y + t) * 320, px + y * st, w * 2); npres++; { static int late = -1; if (late < 0) late = getenv("LATE") ? atoi(getenv("LATE")) : 0; if (late && blank() > 2100) adv(late); } }
unsigned plat_buttons(void) { int i, v = blank(); unsigned b = 0; for (i = 0; i < nev; i++) if (ev[i].kind == 0 && v >= ev[i].at && v < ev[i].at + ev[i].len) b |= ev[i].b; return b; }
const volatile unsigned char *plat_key_counts(void) { return 0; }
void plat_log(const char *s) { fprintf(logf_, "[%d] %s", blank(), s); fflush(logf_); fprintf(stdout, "[%d] %s", blank(), s); }
/* a function wrote past the end of its variables (stack guard) */
void __stack_chk_fail(void) { unsigned *fp = __builtin_frame_address(0); printf("[%d] SMASH %08x %08x frame %x next %x\n", blank(), fp[1], ((unsigned *)fp[0])[1], (unsigned)fp, fp[0]); fflush(stdout); __builtin_trap(); }
/* the checking build (-fsanitize, see pc/ub.sh): every place that does something C does not define is noted once */
static void ub(const char *k, unsigned a, unsigned *fp) { static unsigned seen[4096]; static int n; int i; for (i = 0; i < n; i++) if (seen[i] == a) return; if (n < 4096) seen[n++] = a; printf("[%d] UB %s %08x from %08x\n", blank(), k, a, fp[1]); }
#define UB(k) void __ubsan_handle_##k##_minimal(void) { ub(#k, (unsigned)__builtin_return_address(0), *(unsigned **)__builtin_frame_address(0)); }
UB(type_mismatch) UB(out_of_bounds) UB(shift_out_of_bounds) UB(divrem_overflow) UB(builtin_unreachable) UB(missing_return)
int hle_unpause; extern int s_skipDraw;
/* FAST=1: only the pictures just before a shot are drawn */
int plat_quit(void) { int i, v = blank(); char n[32]; static int fast = -1; { static int wa = -1; if (wa < 0) wa = getenv("WATCHAT") ? atoi(getenv("WATCHAT")) : 0; if (wa && v >= wa) wa = 0, raise(SIGUSR2); } if (fast < 0) fast = getenv("FAST") != 0, hle_unpause = getenv("UNPAUSE") != 0; if (fast) { s_skipDraw = 1; for (i = 0; i < nev; i++) if (ev[i].kind == 1 && v >= ev[i].at - 8 && v <= ev[i].at) s_skipDraw = 0; } for (i = 0; i < nev; i++) if (ev[i].kind && v >= ev[i].at) { if (ev[i].kind == 1) { snprintf(n, 32, "s%05d", ev[i].at); ppm(n); ev[i].kind = 3; } else if (ev[i].kind == 2) ended = 1; } return ended; }
void snd_lock(void) {} void snd_unlock(void) {}
int p_open(const char *p, int m) { return open(p, m == 0 ? O_RDONLY : m == 1 ? O_RDWR | O_CREAT | O_TRUNC : O_RDWR, 0644); }
int p_read(int h, int pos, void *b, int n) { return pread(h, b, n, pos); } int p_write(int h, int pos, const void *b, int n) { return pwrite(h, b, n, pos); }
static int s_rr; void p_read_start(int h, int pos, void *b, int n) { s_rr = p_read(h, pos, b, n); } int p_read_wait(void) { return s_rr; } int p_read_ready(void) { return 1; }
int p_size(int h) { struct stat s; fstat(h, &s); return s.st_size; } void p_close(int h) { close(h); } void p_exit(int c) { exit(c); }
int hle_setjmp(void **); 
#include <time.h>
int p_stat(const char *p, int *z) { struct stat s; if (stat(p, &s)) return 0; *z = s.st_size; return S_ISDIR(s.st_mode) ? 2 : 1; } int p_mkdir(const char *p) { return mkdir(p, 0755); } int p_remove(const char *p) { return remove(p); } int p_rename(const char *a, const char *b) { return rename(a, b); }
void plat_date(char *o, int cap) { time_t t = time(0); strftime(o, cap, "%d.%m.%Y %H:%M", localtime(&t)); }
/* SUMS="1 30 300": after that many rounds of the main loop since the save state window was closed, a sum for each part of the state */
unsigned state_sums(unsigned *); void t_round(int n) { char *s = getenv("SUMS"); while (s && *s) { if (strtol(s, &s, 10) == n) { unsigned o[10]; int i; char p[40]; printf("SUM %d: %08x =", n, state_sums(o)); for (i = 0; i < 10; i++) printf(" %08x", o[i]); printf("\n"); if (getenv("PICS")) { snprintf(p, 40, "r%04d", n); ppm(p); } if (getenv("RAM")) { extern char st_d0[], st_d1[], st_b0[], st_r1[], g_ram[], g_ramEnd[]; FILE *f; snprintf(p, 40, "%s/ram%d", out, n); f = fopen(p, "wb"); fwrite(g_ram, 1, g_ramEnd - g_ram, f); fwrite(st_d0, 1, st_d1 - st_d0, f); fwrite(st_b0, 1, st_r1 - st_b0, f); fclose(f); } } } }
static const char *kn[17] = { "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT", "L2", "R2", "L1", "R1", "TRI", "CIR", "X", "SQR", "STATE" };
extern int gpu_dump(unsigned short *);
/* address 0 can be read on the console: noted once per place, and the test goes on with zeros in its stead (the phone would stop there: every place has to be mended) */
static unsigned char s_zero[0x20000]; static int nullread(siginfo_t *si, ucontext_t *c) { static const int R[8] = { REG_EAX, REG_ECX, REG_EDX, REG_EBX, REG_ESP, REG_EBP, REG_ESI, REG_EDI }; static unsigned seen[200]; static int n; unsigned ip = c->uc_mcontext.gregs[REG_EIP], a = (unsigned)si->si_addr; const unsigned char *p = (const unsigned char *)ip; int i, m, b;
	if (a >= 0x10000 || ip < 0x10000) return 0; while (*p == 0x66 || *p == 0xf2 || *p == 0xf3) p++; if (*p == 0x0f) p++; p++; m = *p; if (m >> 6 == 3) return 0; b = m & 7; if (b == 4) { int x = p[1] >> 3 & 7; b = p[1] & 7; if ((unsigned)c->uc_mcontext.gregs[R[b]] >= 0x10000 && x != 4 || b == 5 && !(m >> 6)) b = x; } else if (b == 5 && !(m >> 6)) return 0; if (b == 4) return 0;
	for (i = 0; i < n; i++) if (seen[i] == ip) break; if (i == n && n < 200) { unsigned *fp = (unsigned *)c->uc_mcontext.gregs[REG_EBP]; seen[n++] = ip; printf("[%d] NULL %08x %08x address %x\n", blank(), ip, fp && (unsigned)fp > 0x10000 ? fp[1] : 0, a); }
	c->uc_mcontext.gregs[R[b]] = (unsigned)s_zero + 0x8000 + (int)c->uc_mcontext.gregs[R[b]]; return 1; }
static void showhits(void); static int trap(ucontext_t *c); static void crash(int sig, siginfo_t *si, void *uc) { if (sig == SIGTRAP && trap(uc)) return; if (sig == SIGSEGV && nullread(si, uc)) return;
	if (sig == SIGFPE) { ucontext_t *x = uc; const unsigned char *p = (const unsigned char *)x->uc_mcontext.gregs[REG_EIP]; if (*p == 0xf7 && (p[1] & 0x30) == 0x30) { int m = p[1], n = 2, a = x->uc_mcontext.gregs[REG_EAX]; static int k; if (m >> 6 != 3) { if ((m & 7) == 4) { n++; if (!(m >> 6) && (p[2] & 7) == 5) n += 4; } if (m >> 6 == 1) n++; else if (m >> 6 == 2 || !(m >> 6) && (m & 7) == 5) n += 4; }
		x->uc_mcontext.gregs[REG_EAX] = !(m & 8) || a >= 0 ? -1 : 1; x->uc_mcontext.gregs[REG_EDX] = a; x->uc_mcontext.gregs[REG_EIP] += n; if (k++ < 20) printf("[%d] division by 0 at %08x\n", blank(), (unsigned)p); return; } }                /* as the console does it */
 unsigned *fp, i; ucontext_t *c = uc; fp = (unsigned *)c->uc_mcontext.gregs[REG_EBP]; printf("STACK"); if ((unsigned)si->si_addr != c->uc_mcontext.gregs[REG_ESP]) for (i = 0; i < 6; i++) printf(" %08x", ((unsigned *)c->uc_mcontext.gregs[REG_ESP])[i]); printf("\n"); if (getenv("AT")) { unsigned *q = (unsigned *)((unsigned *)c->uc_mcontext.gregs[REG_ESP])[atoi(getenv("AT"))]; for (i = 0; i < 80; i++) printf("%08x%s", q[i], i % 8 == 7 ? "\n" : " "); } printf("[%d] CRASH signal %d at %08x address %p\nBT %08x", blank(), sig, (unsigned)c->uc_mcontext.gregs[REG_EIP], si->si_addr, (unsigned)c->uc_mcontext.gregs[REG_EIP]); for (i = 0; i < 16 && fp && (unsigned)fp > 0x1000 && !((unsigned)fp & 3); i++) { printf(" %08x", fp[1]); if (fp[0] <= (unsigned)fp) break; fp = (unsigned *)fp[0]; } printf("\n"); showhits(); fflush(stdout); ppm("crash"); _exit(9); }
/* HIT=file with "address name" lines: counts the calls of those functions from the picture HITAT on, and shows the first arguments of the first call */
static struct { unsigned a, n, v[5]; char s[60]; } hit[3000]; static int nhit, hitat;
#include <sys/mman.h>
static void hits(const char *fn) { FILE *f = fopen(fn, "r"); char l[200]; hitat = getenv("HITAT") ? atoi(getenv("HITAT")) : 0; while (f && nhit < 3000 && fgets(l, 200, f)) { unsigned a; if (sscanf(l, "%x %59s", &a, hit[nhit].s) != 2 || *(unsigned char *)a != 0x55) continue; hit[nhit++].a = a; mprotect((void *)(a & ~4095u), 4096, PROT_READ | PROT_WRITE | PROT_EXEC); *(unsigned char *)a = 0xcc; } }
static int s_lh[256]; static unsigned s_nlh, s_lr[256], s_la[256][3];
static int trap(ucontext_t *c) { unsigned a = c->uc_mcontext.gregs[REG_EIP] - 1, *sp = (unsigned *)c->uc_mcontext.gregs[REG_ESP]; int l = 0, h = nhit - 1, i; while (l < h) { int m = (l + h + 1) / 2; if (hit[m].a <= a) l = m; else h = m - 1; } if (!nhit || hit[l].a != a) return 0; s_lh[s_nlh++ & 255] = l; s_lr[s_nlh - 1 & 255] = sp[0]; s_la[s_nlh - 1 & 255][0] = blank(); s_la[s_nlh - 1 & 255][1] = sp[1]; s_la[s_nlh - 1 & 255][2] = sp[2]; if (blank() >= hitat && !hit[l].n++) for (i = 0; i < 5; i++) hit[l].v[i] = sp[i]; *--sp = c->uc_mcontext.gregs[REG_EBP]; c->uc_mcontext.gregs[REG_ESP] = (unsigned)sp; return 1; }
static void showhits(void) { int i; if (getenv("LAST")) { for (i = 0; i < 256; i++) printf("LAST [%u] %s(%x, %x) from %x\n", s_la[s_nlh + i & 255][0], hit[s_lh[s_nlh + i & 255]].s, s_la[s_nlh + i & 255][1], s_la[s_nlh + i & 255][2], s_lr[s_nlh + i & 255]); return; } for (i = 0; i < nhit; i++) if (hit[i].n) printf("HIT %7u %s from %x (%x %x %x %x)\n", hit[i].n, hit[i].s, hit[i].v[0], hit[i].v[1], hit[i].v[2], hit[i].v[3], hit[i].v[4]); }
/* script: "<blank> go:map:x:word:z" another map, "<blank> give:item:count" (give:-1 health), "<blank> state:n" (8: the save screen), "<blank> flag:n" (something of the story has happened) */
static struct { int at, kind, v[4]; } go[64]; static int ngo;
int hle_goto(int *g) { static int i; static int last = -99; if (i < ngo && blank() >= go[i].at && blank() > last + 3) { last = blank(); memcpy(g, go[i].v, 16); return go[i++].kind; } return 0; }
static void watch(int g, siginfo_t *si, void *uc) { static unsigned long long o; if (o == t_us) { printf("HANG\n"); crash(g, si, uc); } o = t_us; alarm(2); }
int main(int c, char **v) { FILE *f; char l[200]; struct sigaction sa; static char ss[65536]; stack_t st = { ss, 0, sizeof ss }; if (c < 4) return 1; out = v[3]; mkdir(out, 0755); snprintf(l, 200, "%s/log.txt", out); logf_ = fopen(l, "w"); if (getenv("SND")) sndf = fopen(getenv("SND"), "wb");
	sigaltstack(&st, 0); memset(&sa, 0, sizeof sa); sa.sa_sigaction = crash; sa.sa_flags = SA_SIGINFO | SA_ONSTACK; sigaction(SIGSEGV, &sa, 0); sigaction(SIGILL, &sa, 0); sigaction(SIGFPE, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGABRT, &sa, 0); sigaction(SIGTERM, &sa, 0); sigaction(SIGTRAP, &sa, 0); sa.sa_sigaction = watch; sigaction(SIGALRM, &sa, 0); alarm(2);
	f = fopen(v[2], "r"); while (f && fgets(l, 200, f)) { char w[100]; int at, len = 4, n = sscanf(l, "%d %99s %d", &at, w, &len); if (n < 2 || l[0] == '#') continue; if (!strncmp(w, "go:", 3) || !strncmp(w, "give:", 5) || !strncmp(w, "state:", 6) || !strncmp(w, "flag:", 5)) { char *q = strchr(w, ':'); int i; go[ngo].at = at; go[ngo].kind = w[1] == 'o' ? 1 : w[0] == 's' ? 3 : w[0] == 'f' ? 4 : 2; for (i = 0; i < 4 && q; i++, q = strchr(q, ':')) go[ngo].v[i] = strtoul(++q, 0, 10); ngo++; continue; } ev[nev].at = at; ev[nev].len = len;
		if (!strcmp(w, "shot")) { ev[nev].kind = 1; if (n == 3) { int e; for (e = 1; e < 2000 && at + e * len < 100000 && nev < 3990; e++) {} } } else if (!strcmp(w, "shots")) { int k; for (k = 0; k < 60 && nev < 3990; k++) { ev[nev].at = at + k * len; ev[nev++].kind = 1; } continue; } else if (!strcmp(w, "end")) ev[nev].kind = 2; else { char *t = strtok(w, "+"); for (; t; t = strtok(0, "+")) { int i; for (i = 0; i < 17; i++) if (!strcmp(t, kn[i])) ev[nev].b |= 1u << i; } } nev++; }
	{ extern int g_optCheat; if (getenv("CHEAT")) g_optCheat = atoi(getenv("CHEAT")); } { extern int s_fogFast; if (getenv("OLDFOG")) s_fogFast = 0; } { extern int s_ditherOn; if (getenv("PLAIN")) s_ditherOn = 0; }
	if (getenv("LOW")) sscanf(getenv("LOW"), "%dx%d", &g_optW, &g_optH); if (getenv("HIT")) hits(getenv("HIT")); int r = gt_run(v[1], getenv("CARD") ? getenv("CARD") : out, 0); if (getenv("VRAM")) { static unsigned short vr[1024 * 512]; int i; gpu_dump(vr); f = fopen(getenv("VRAM"), "wb"); fprintf(f, "P6 1024 512 255\n"); for (i = 0; i < 1024 * 512; i++) { int k = vr[i]; fputc((k & 31) * 8, f); fputc((k >> 5 & 31) * 8, f); fputc((k >> 10 & 31) * 8, f); } fclose(f); }
	{ extern int g_fogStat[]; { extern int g_lowStat[]; printf("low: %d pictures, %d read themselves, %d pieces copied\n", g_lowStat[0], g_lowStat[1], g_lowStat[2]); } { extern int g_litStat[]; printf("light: %d palettes made, %d levels, %d hues, %d polygons without, %d with, %d of them black; %d pictures\n", g_litStat[0], g_litStat[1], g_litStat[2], g_litStat[3], g_litStat[4], g_litStat[5], g_litStat[6]); } printf("fog: %d palettes made, %d levels, %d flat, %d the old way, %d quads, %d of them saturating\n", g_fogStat[0], g_fogStat[1], g_fogStat[2], g_fogStat[3], g_fogStat[4], g_fogStat[5]); }
	showhits(); { char *d = getenv("DUMP"); while (d && *d) { unsigned a = strtoul(d, &d, 16), n = strtoul(d + 1, &d, 10), i; if (*d) d++; printf("%08x:", a); for (i = 0; i < n; i++) printf(" %d", ((int *)a)[i]); printf("\n"); } } printf("result %d, %d pictures shown, %d blanks\n", r, npres, blank()); return r; }
__asm__(".globl hle_setjmp\nhle_setjmp: mov 4(%esp),%eax\n mov %ebx,(%eax)\n mov %esi,4(%eax)\n mov %edi,8(%eax)\n mov %ebp,12(%eax)\n lea 4(%esp),%ecx\n mov %ecx,16(%eax)\n mov (%esp),%ecx\n mov %ecx,20(%eax)\n xor %eax,%eax\n ret\n"
	".globl hle_longjmp\nhle_longjmp: mov 4(%esp),%edx\n mov 8(%esp),%eax\n mov (%edx),%ebx\n mov 4(%edx),%esi\n mov 8(%edx),%edi\n mov 12(%edx),%ebp\n mov 16(%edx),%esp\n jmp *20(%edx)\n");
