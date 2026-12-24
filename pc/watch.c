/* watch.c: watch <hex address> program args: who writes to these 4 bytes (from the picture WATCHAT on)? prints the last 40 writers when the program dies or ends */
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <signal.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
static struct { unsigned ip, sp, bp, v, ret; } r[65536]; static unsigned n;
int main(int c, char **v) { unsigned a = strtoul(v[1], 0, 16), i, max = getenv("WMAX") ? atoi(getenv("WMAX")) : 40; int st; pid_t p = fork(); if (!p) { ptrace(PTRACE_TRACEME, 0, 0, 0); execv(v[2], v + 2); _exit(1); }
	waitpid(p, &st, 0); ptrace(PTRACE_CONT, p, 0, 0);
	while (waitpid(p, &st, 0) > 0 && WIFSTOPPED(st)) { int s = WSTOPSIG(st);
		if (s == SIGUSR2) { ptrace(PTRACE_POKEUSER, p, offsetof(struct user, u_debugreg[0]), a); ptrace(PTRACE_POKEUSER, p, offsetof(struct user, u_debugreg[7]), 0xd0001); s = 0; }
		else if (s == SIGTRAP) { long d = ptrace(PTRACE_PEEKUSER, p, offsetof(struct user, u_debugreg[6]), 0); if (d & 1) { struct user_regs_struct g; ptrace(PTRACE_GETREGS, p, 0, &g); i = n++ & 65535; r[i].ip = g.eip; r[i].sp = g.esp; r[i].bp = g.ebp; r[i].v = ptrace(PTRACE_PEEKDATA, p, a, 0); r[i].ret = ptrace(PTRACE_PEEKDATA, p, g.ebp + 4, 0); ptrace(PTRACE_POKEUSER, p, offsetof(struct user, u_debugreg[6]), 0); s = 0; } }
		else if (s == SIGILL || s == SIGSEGV || s == SIGABRT) { if (n) { for (i = n > max ? n - max : 0; i < n; i++) printf("W ip %08x from %08x sp %08x bp %08x value %08x\n", r[i & 65535].ip, r[i & 65535].ret, r[i & 65535].sp, r[i & 65535].bp, r[i & 65535].v); fflush(stdout); n = 0; ptrace(PTRACE_POKEUSER, p, offsetof(struct user, u_debugreg[7]), 0); } }
		ptrace(PTRACE_CONT, p, 0, s); }
	for (i = n > max ? n - max : 0; i < n; i++) printf("W ip %08x from %08x sp %08x bp %08x value %08x\n", r[i & 65535].ip, r[i & 65535].ret, r[i & 65535].sp, r[i & 65535].bp, r[i & 65535].v); return 0; }
