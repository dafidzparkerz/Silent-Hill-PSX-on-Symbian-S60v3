/* The console's memory as ours */
#ifndef SPAD_H
#define SPAD_H
extern unsigned char g_ram[]; extern unsigned g_scratch[256]; extern unsigned short g_spureg[256];
#define RAM(o) (g_ram + (o))
void hle_log(const char *f, ...); void hle_poll(void); void hle_wait(void);
#endif
