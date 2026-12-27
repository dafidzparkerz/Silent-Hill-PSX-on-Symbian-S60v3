/* Silent Hill on S60 3rd Edition: launcher (play, picture, keys), screen, sound, and the thread the game runs in.
   The game's thread has a lower priority than the user interface: when a picture is ready the interface copies it to the screen at once, and the game waits for that. */
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <aknutils.h>
#include <coecntrl.h>
#include <coemain.h>
#include <fbs.h>
#include <bitstd.h>
#include <bitdev.h>
#include <w32std.h>
#include <e32keys.h>
#include <e32std.h>
#include <hal.h>
#include <f32file.h>
#include <mdaaudiooutputstream.h>
#include <mda/common/audio.h>
#include <remconinterfaceselector.h>
#include <remconcoreapitarget.h>
#include <remconcoreapitargetobserver.h>
#include "plat_api.h"
extern "C" { extern volatile int g_popup, g_touch, g_stateKey; extern int g_optCheat; int hle_sprintf(char *o, const char *f, ...); const char *hle_program(int k); void hle_stack(unsigned *low, unsigned *top, unsigned *first, unsigned *end); extern int s_ditherOn, g_optW, g_optH; int hle_unpause; int hle_goto(int *g) { return 0; } void mem_test(unsigned *buf, unsigned (*us)(void), unsigned *out); }
#define rt_fmt hle_sprintf
typedef unsigned u32; typedef unsigned short u16;
#ifdef E6                                                    /* E6: the build for the Nokia E6 (Symbian^3, 640 x 480, touch, no soft keys) */
#define VERSION "1.0 E6"
#include "e6gl.h"
#else
#define VERSION "1.0"
#endif

const TUid KUidSh = { 0xE0A7B00F };
static volatile TInt gKeys, gPause, gQuit, gDone, gHud, gFps, gMs, gUs[6], gVol = 80, gVolErr = 1, gVolCmds, gBeat, gStage, gUiStage, gSndDone; static RThread gGame, gSnd, gUiT; static TInt gSndOn;
static char gMsg[260]; static TRequestStatus *volatile gWait; static TThreadId gUiId, gSndId; static RSemaphore gShown; static RFastLock gLock; static RMutex gFileLock;
static volatile TUint8 gCount[32]; static struct { const u16 *px; TInt w, h, st; } gPic;

/* ================================================================ keys ================================================================ */
enum { KKeys = 15, KOldKeys = 14, KMagic = 0x31304853 };
struct SAction { const char *iName; TInt iBit, iKey, iAlt, iAlt2; };                                 /* iAlt: a second and third key, valid until the user changes the action */
static const SAction KAct[KKeys] = {
    { "Turn left", PAD_LEFT, EStdKeyLeftArrow, 0, 0 }, { "Turn right", PAD_RIGHT, EStdKeyRightArrow, 0, 0 }, { "Forward", PAD_UP, EStdKeyUpArrow, 0, 0 }, { "Backward", PAD_DOWN, EStdKeyDownArrow, 0, 0 },
    { "Action / OK (X)", PAD_X, 'S', EStdKeyDevice3, '5' }, { "Run / Back (Square)", PAD_SQR, 'A', 'D', '0' }, { "Light (Circle)", PAD_CIR, 'E', '7', 0 }, { "Map (Triangle)", PAD_TRI, 'Q', '9', 0 },
    { "Ready weapon (R2)", PAD_R2, 'R', '3', 0 }, { "Look ahead (L2)", PAD_L2, 'W', '1', 0 }, { "Step left (L1)", PAD_L1, 'Z', '4', 0 }, { "Step right (R1)", PAD_R1, 'X', '6', 0 },
#ifdef E6
    { "Pause (Start)", PAD_START, 'P', EStdKeyDevice0, EStdKeyEnter }, { "Items (Select)", PAD_SELECT, 'T', EStdKeySpace, 0 }, { "Save / Load State", PAD_STATE, 'F', EStdKeyHash, 0 } };
#else
    { "Pause (Start)", PAD_START, EStdKeyDevice0, 'P', EStdKeyEnter }, { "Items (Select)", PAD_SELECT, EStdKeyDevice1, 'T', EStdKeyNkpAsterisk }, { "Save / Load State", PAD_STATE, EStdKeySpace, EStdKeyHash, 'F' } };
#endif
#ifdef E6
struct SCfg { TInt iMagic, iHud, iKey[KKeys], iSound, iVol, iPlain, iDirect, iSize, iCheat[8]; };                        /* iDirect 10 not tried, 11 the graphics chip being tried, 12 good, 13 not good */
#else
struct SCfg { TInt iMagic, iHud, iKey[KKeys], iSound, iVol, iPlain, iSize, iCheat[8]; };                                 /* new fields at the end: an older file is read as far as it goes */
#endif
static SCfg gCfg;
enum { KCheats = 5 }; static const char *const KCheat[KCheats] = { "Unlimited health", "Unlimited ammo", "Never out of breath", "All weapons", "All maps" };        /* bits 1, 2, 4, 8, 16 of g_optCheat, see CHEATS in tools/patches.py */
static TInt CheatsOn() { TInt n = 0; for (TInt i = 0; i < KCheats; i++) n += gCfg.iCheat[i] != 0; return n; }
/* the size the 3D part of a picture is drawn in; texts and menus are always drawn in full size */
enum { KSizes = 4 }; static const struct { const char *iN; TInt iW, iH; } KSize[KSizes] = { { "320x240", 320, 240 }, { "256x192", 256, 192 }, { "192x144", 192, 144 }, { "160x120", 160, 120 } };          /* 288 x 216 saved nothing: the stretching ate it */
enum { KArtW = 320, KArtH = 240 };
#ifdef E6
_LIT(KHintKeys, "OK: change     Backspace: back");
#else
_LIT(KHintKeys, "OK: change     Right soft key: back");
#endif
static void DefaultKeys() { for (TInt i = 0; i < KKeys; i++) gCfg.iKey[i] = KAct[i].iKey; }
static void KeyName(TInt k, TDes &o)
{
    static const struct { TInt iK; const char *iN; } n[] = { { 0, "-" }, { EStdKeyUpArrow, "Up" }, { EStdKeyDownArrow, "Down" }, { EStdKeyLeftArrow, "Left" }, { EStdKeyRightArrow, "Right" }, { EStdKeyDevice3, "OK" }, { EStdKeyDevice0, "Left soft" }, { EStdKeyDevice1, "Right soft" },
        { EStdKeyYes, "Call" }, { EStdKeyBackspace, "C / Del" }, { EStdKeyEnter, "Enter" }, { EStdKeySpace, "Space" }, { EStdKeyHash, "#" }, { EStdKeyNkpAsterisk, "*" }, { EStdKeyLeftShift, "Shift" }, { EStdKeyRightShift, "R. shift" }, { EStdKeyLeftFunc, "Fn" }, { EStdKeyRightFunc, "R. fn" },
        { EStdKeyLeftCtrl, "Ctrl" }, { EStdKeyRightCtrl, "R. ctrl" }, { EStdKeyLeftAlt, "Alt" }, { EStdKeyTab, "Tab" }, { EStdKeyComma, "," }, { EStdKeyFullStop, "." }, { EStdKeyIncVolume, "Vol +" }, { EStdKeyDecVolume, "Vol -" }, { EStdKeyApplication0, "Menu" } };
    for (TUint i = 0; i < sizeof n / sizeof *n; i++) if (n[i].iK == k) { o.Copy(TPtrC8((const TUint8 *)n[i].iN)); return; }
    if ((k >= '0' && k <= '9') || (k >= 'A' && k <= 'Z')) { o.Zero(); o.Append(k); } else o.Format(_L("Key %d"), k);
}

/* ================================================================ what the engine asks the system for ================================================================ */
static RFs gFs, gFsSnd; static RFile gLog; static TBool gLogOn; static TBuf8<4096> gLogBuf; static char gDir[40]; 
static void LogOut() { if (gLogOn && gLogBuf.Length()) { gLog.Write(gLogBuf); gLog.Flush(); gLogBuf.Zero(); } }
static void LogPart(const char *s) { TPtrC8 p((const TUint8 *)s); if (gLogBuf.Length() + p.Length() + 2 > gLogBuf.MaxLength()) LogOut(); if (p.Length() < 1000) gLogBuf.Append(p); }
static void LogLine(const char *s) { LogPart(s); LogPart("\r\n"); }
/* the game talks a lot: its lines stay in the buffer, only a change of program or an error is written at once (a write holds the picture up) */
extern "C" void plat_log(const char *s) { LogPart(s); if (s[0] == 'p' && s[1] == 'r' && s[2] == 'o') LogOut(); }
static void Wake() { TRequestStatus *s = gWait; if (!s) return; gWait = 0; RThread t; if (t.Open(gUiId) == KErrNone) { t.RequestComplete(s, KErrNone); t.Close(); } }
static void SetMsg(const char *s) { TInt i; for (i = 0; s[i] && i < (TInt)sizeof gMsg - 2; i++) gMsg[i] = s[i]; gMsg[i] = 0; }
static void Fail(const char *s) { LogLine(s); LogOut(); SetMsg(s); Wake(); }
static TInt Name(const char *s, TDes &o) { for (o.Zero(); *s; s++) { if (*s == '/' && o.Length() && o[o.Length() - 1] == '\\') continue; if (o.Length() >= o.MaxLength()) return KErrBadName; o.Append(*s == '/' ? '\\' : *s); } return KErrNone; }
enum { KFiles = 24 }; static RFile gFile[KFiles]; static TUint8 gUsed[KFiles];
extern "C" int p_open(const char *path, int mode)
{
    TFileName n; TInt i, r; if (Name(path, n)) return -1; gFileLock.Wait(); for (i = 0; i < KFiles && gUsed[i]; i++) {} if (i < KFiles) gUsed[i] = 1; gFileLock.Signal(); if (i == KFiles) return -1;
    RFs &fs = RThread().Id() == gSndId ? gFsSnd : gFs;                                                 /* a file belongs to the thread that opened it */
    if (mode == 1) r = gFile[i].Replace(fs, n, EFileWrite); else r = gFile[i].Open(fs, n, mode ? EFileWrite : EFileRead | EFileShareReadersOnly); if (r) { gUsed[i] = 0; return -1; } return i;
}
extern "C" int p_read(int h, int pos, void *d, int n) { TPtr8 p((TUint8 *)d, n); return gFile[h].Read(pos, p, n) ? -1 : p.Length(); }
/* one read in the background: the file server works while the game goes on */
extern "C" unsigned s_dskUs, s_dskMax, s_dskN;                          /* disc.h: unpacking of the .cdz */
static TRequestStatus gRaStat; static TPtr8 gRaPtr(0, 0); static TBool gRaOn; static volatile u32 gReadUs, gSndUs;
extern "C" int p_read_wait(void) { if (!gRaOn) return -1; u32 t = User::FastCounter(); gRaOn = EFalse; User::WaitForRequest(gRaStat); gReadUs += User::FastCounter() - t; return gRaStat.Int() ? -1 : gRaPtr.Length(); }
extern "C" int p_read_ready(void) { return !gRaOn || gRaStat != KRequestPending; }
extern "C" void p_read_start(int h, int pos, void *d, int n) { if (gRaOn) p_read_wait(); gRaPtr.Set((TUint8 *)d, 0, n); gRaOn = ETrue; gRaStat = KRequestPending; gFile[h].Read(pos, gRaPtr, n, gRaStat); }
extern "C" int p_write(int h, int pos, const void *d, int n) { return gFile[h].Write(pos, TPtrC8((const TUint8 *)d, n), n) ? -1 : n; }
extern "C" int p_size(int h) { TInt n = 0; gFile[h].Size(n); return n; }
extern "C" void p_close(int h) { if (gRaOn) p_read_wait(); gFile[h].Close(); gUsed[h] = 0; }
extern "C" void plat_date(char *o, int cap) { TTime n; n.HomeTime(); TDateTime d = n.DateTime(); char b[40]; rt_fmt(b, "%02d.%02d.%d %02d:%02d", d.Day() + 1, (TInt)d.Month() + 1, d.Year(), d.Hour(), d.Minute()); TInt i; for (i = 0; b[i] && i < cap - 1; i++) o[i] = b[i]; o[i] = 0; }
extern "C" int p_remove(const char *path) { TFileName n; return Name(path, n) || gFs.Delete(n) ? -1 : 0; }
extern "C" int p_rename(const char *a, const char *b) { TFileName n, m; if (Name(a, n) || Name(b, m)) return -1; return gFs.Replace(n, m) ? -1 : 0; }
extern "C" int p_mkdir(const char *path) { TFileName n; if (Name(path, n) || n.Length() > 250) return -1; if (n.Length() && n[n.Length() - 1] != '\\') n.Append('\\'); return gFs.MkDirAll(n) ? -1 : 0; }
extern "C" int p_stat(const char *path, int *size) { TFileName n; TEntry e; if (Name(path, n) || gFs.Entry(n, e)) return 0; if (size) *size = e.iSize; return e.IsDir() ? 2 : 1; }
extern "C" void p_exit(int code)                            /* only the game's thread comes here */
{
    char b[160]; if (code && !gMsg[0]) { rt_fmt(b, "The game stopped (%d). Details are in log.txt.", code); Fail(b); } LogOut(); gDone = 1; Wake(); for (;;) User::After(1000000);
}
static TUint64 Ticks() { static TUint32 last; static TUint64 sum; TUint32 now = User::FastCounter(); sum += now - last; last = now; return sum; }
static TInt Freq() { static TInt f; if (!f && (HAL::Get(HALData::EFastCounterFrequency, f) || f <= 0)) f = 1000; return f; }
static TUint64 Real() { return Ticks() * 1000000 / (TUint)Freq(); }                                    /* game's thread only */
static TUint64 gAway;                                       /* time spent in the background: does not exist for the game */
extern "C" unsigned long long plat_us(void) { return Real() - gAway; }
static u32 p_usui() { return (u32)((TUint64)User::FastCounter() * 1000000 / (TUint)Freq()); }
static u32 gIdle; static volatile u32 gPart[3];                     /* the screen's time: our conversion, copy, update */
extern "C" void plat_snd_wait(void) { User::AfterHighRes(1000); }
extern "C" void plat_sleep_us(unsigned us) { TUint64 a = Real(); gStage = 4; User::AfterHighRes(us > 50000 ? 50000 : us); gStage = 1; gIdle += (u32)(Real() - a); }
extern "C" unsigned plat_buttons(void) { return gKeys; }
extern "C" const volatile unsigned char *plat_key_counts(void) { return gCount; }
extern "C" int plat_quit(void) { return gQuit; }
extern "C" void snd_lock(void) { gLock.Wait(); }
extern "C" void snd_unlock(void) { gLock.Signal(); }
/* ---- where the time goes on the phone: a thread looks 300 times a second where the game's thread is, and the counts go to prof.bin (tools/prof.py reads it).
   gStage: 1 game, 2 waiting for the screen, 4 sleeping */
enum { KProfN = 0x330000 >> 4 }; static TUint16 *gProf; static u32 gProfCnt[8]; static RThread gProfT; static volatile TInt gProfRun;
static u32 ProfBase() { return ((u32)&gt_run & ~0xfff) - 0x34000; }
struct SRegs { TUint32 r[18]; };
static TInt Prof(TAny *)
{
    SRegs g; TPckg<SRegs> p(g); u32 seed = 1, base = ProfBase();
    while (gProfRun == 1) {
        seed = seed * 1103515245 + 12345; User::AfterHighRes(2000 + (seed >> 16) % 2700); if (gPause || !gProf) continue;
        TInt st = gStage; gProfCnt[0]++; if (st == 2) { gProfCnt[1]++; continue; } if (st == 4) { gProfCnt[2]++; continue; }
        Mem::FillZ(&g, sizeof g); gGame.Context(p); u32 a = (g.r[15] - base) >> 4, b = (g.r[14] - base) >> 4; if (a < KProfN) { if (gProf[a] < 65535) gProf[a]++; } else { gProfCnt[3]++; if (b < KProfN) { gProfCnt[4]++; if (gProf[KProfN + b] < 65535) gProf[KProfN + b]++; } }
    }
    gProfRun = 3; return 0;
}
static void ProfSave()                      /* the game's thread, at the end */
{
    if (!gProf || !gProfCnt[0]) return; char b[80]; TBuf<60> n; RFile f; rt_fmt(b, "%s/prof.bin", gDir); Name(b, n); if (f.Replace(gFs, n, EFileWrite)) return; u32 h[4]; h[0] = (u32)&gt_run; h[1] = ProfBase(); h[2] = KProfN; h[3] = 320;
    f.Write(TPtrC8((TUint8 *)h, sizeof h)); f.Write(TPtrC8((TUint8 *)gProfCnt, sizeof gProfCnt)); f.Write(TPtrC8((TUint8 *)gProf, KProfN * 4)); f.Close();
}
/* the processor's speed at this moment: us for a loop of 200000 instructions */
static u32 Speed() { u32 t = p_usui(), n = 100000; __asm__ volatile("1: subs %0, %0, #1\n bne 1b\n" : "+r"(n) : : "cc"); return p_usui() - t; }
static TInt CpuMs(RThread &t) { TTimeIntervalMicroSeconds u; TInt e = t.GetCpuTime(u); return e ? e : (TInt)(u.Int64() / 1000); }
extern "C" void plat_present(const unsigned short *px, int w, int h, int st)
{
    static TInt pics, lines, told; static const char *prog; static u32 t0, wait, worst, last, slow; char b[240]; TUint64 a; gStage = 2; gBeat++;
    if (gPause) { LogLine("away"); LogOut(); a = Real(); while (gPause && !gQuit) User::After(50000); gAway += Real() - a; pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = 0; last = 0; LogLine("back"); } if (gQuit) return;
    gPic.px = px; gPic.w = w; gPic.h = h; gPic.st = st; a = Real(); Wake(); while (gShown.Wait(300000) == KErrTimedOut && !gQuit) Wake(); u32 now = (u32)plat_us(); wait += (u32)(Real() - a);
    if (last && now - last > worst) worst = now - last; last = now; u32 shown = (u32)(Real() - a); if (shown > slow) slow = shown;
    if (hle_program(1) != prog) { prog = hle_program(1); lines = 0; pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = slow = 0; gPart[0] = gPart[1] = gPart[2] = gReadUs = gSndUs = 0; }
    if (++pics == 64) {                                        /* writing to the card holds the picture up for 0.1 s: a line about every 20 s or for a hitch, written out when a level is loaded, on a pause, at the end and when 4 KB are full */
        u32 e = now - t0; if (!e) e = 1; gFps = (64000000u + e / 2) / e; gMs = e > gIdle ? (e - gIdle) / 64000 : 0;
#ifdef E6
        if (gUs[4] && !told) { told = 1; rt_fmt(b, "screen: mode %d; way %d (2 graphics chip, 3 window server, 1 bitmap); chip: step %d, error %d, %d us; window server %d us", gUs[0], gUs[4], gUs[1], gUs[5], gUs[3], gUs[2]); LogLine(b); }
#else
        if (gUs[4] && !told) { told = 1; rt_fmt(b, "screen: mode %d; way %d; %d %d us", gUs[0], gUs[4], gUs[1], gUs[3]); LogLine(b); }
#endif
        if (lines++ % 8 == 0 || worst > 250000) { TInt m = 0; HAL::Get(HALData::EMemoryRAMFree, m); rt_fmt(b, "%s %s: %d fps, busy %d ms, worst %d ms, screen %d us (%d %d %d), worst %d, free %d K, volume %d", hle_program(0), hle_program(1), gFps, gMs, worst / 1000, wait / 64, gPart[0] / 64, gPart[1] / 64, gPart[2] / 64, slow, m >> 10, gVol); LogLine(b);
            { TInt q = Freq() / 1000; RThread me; rt_fmt(b, "  speed %d us, sound %d ms, card %d ms, cpu ms: game %d sound %d screen %d", Speed(), gSndUs / q, gReadUs / q, CpuMs(me), CpuMs(gSnd), CpuMs(gUiT)); LogLine(b); }
            if (s_dskN) { rt_fmt(b, "  disc: %d blocks unpacked, %d ms, longest %d us", s_dskN, s_dskUs / 1000, s_dskMax); LogLine(b); s_dskN = s_dskUs = s_dskMax = 0; } }
        gReadUs = gSndUs = 0;
        pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = slow = 0; gPart[0] = gPart[1] = gPart[2] = 0;
    }
    gStage = 1;
}

/* ================================================================ the game's thread ================================================================ */
static TUint8 *gTop, *gLow;
static void Info(const char *s, HALData::TAttribute a) { TInt v = -1; char b[60]; HAL::Get(a, v); rt_fmt(b, "%s %d", s, (int)v); LogLine(b); }
static TBool gGt; static char gDisc[KMaxFileName + 8];
/* any name will do: the largest .cdz (the packed disc), else the first file above 500 MB in Data\silenthill (the .bin) */
static void FindL(const TDesC &n)
{
    CDir *d = 0; User::LeaveIfError(gFs.GetDir(n, KEntryAttNormal, ESortByName, d)); TInt best = -1, size = 0, i;
    for (i = 0; i < d->Count(); i++) { const TEntry &e = (*d)[i]; if (e.iName.Length() > 4 && !e.iName.Right(4).CompareF(_L(".cdz")) && e.iSize > size) { best = i; size = e.iSize; } }
    for (i = 0; best < 0 && i < d->Count(); i++) if ((TUint)(*d)[i].iSize >= 500000000u) best = i;
    if (best >= 0) { const TEntry &e = (*d)[best]; TInt k = 0, j; for (j = 0; gDir[j]; j++) gDisc[k++] = gDir[j]; gDisc[k++] = '/'; for (j = 0; j < e.iName.Length(); j++) gDisc[k++] = (char)e.iName[j]; gDisc[k] = 0; gGt = ETrue; }
    delete d;
}
static TBool FindData()
{
    static const char d[] = "efcg"; char b[60]; TFileName n; for (TInt i = 0; d[i] && !gGt; i++) { rt_fmt(gDir, "%c:/data/silenthill", d[i]); rt_fmt(b, "%s/", gDir); Name(b, n); TRAP_IGNORE(FindL(n)); } return gGt;
}
static void Run()
{
    char b[260]; TBuf<60> n; if (gFs.Connect()) return; if (!FindData()) { Fail("The disc image was not found. Make the folder Data\\silenthill on the memory card and copy SilentHill.cdz (or the .bin file of your own disc) into it."); return; }
    rt_fmt(b, "%s/log.txt", gDir); Name(b, n); gLogOn = gLog.Replace(gFs, n, EFileWrite | EFileShareAny) == KErrNone; unsigned lo, hi, first, end; hle_stack(&lo, &hi, &first, &end); gLow = (TUint8 *)lo; gTop = (TUint8 *)hi;
    LogLine("Silent Hill S60v3 " VERSION); Info("machine", HALData::EMachineUid); Info("cpu kHz", HALData::ECPUSpeed); Info("free memory", HALData::EMemoryRAMFree);
    rt_fmt(b, "sound %d, clock %d Hz, stack %x..%x, variables %x..%x, gt_run at %x", gCfg.iSound, Freq(), lo, hi, first, end, (u32)&gt_run); LogLine(b); LogPart("disc "); LogLine(gDisc); s_ditherOn = !gCfg.iPlain; LogLine(s_ditherOn ? "dithering on" : "dithering off"); g_optW = KSize[gCfg.iSize].iW; g_optH = KSize[gCfg.iSize].iH; g_optCheat = 0; for (TInt k = 0; k < KCheats; k++) if (gCfg.iCheat[k]) g_optCheat |= 1 << k; rt_fmt(b, "3D size %d x %d, cheats %x", g_optW, g_optH, g_optCheat); LogLine(b);
    { u32 *m = (u32 *)User::Alloc(0x40020), t[6]; if (m) { mem_test((u32 *)(((u32)m + 31) & ~31), p_usui, t); User::Free(m); rt_fmt(b, "memory, us for 256 KB: halves %d, words %d, eights %d, halves after pld %d, read %d; picture %d", t[0], t[1], t[2], t[3], t[4], t[5]); LogLine(b); } } LogOut();
    if (first >> 24 != (end - 1) >> 24) { Fail("The program was loaded at an address where the game cannot run. Please send log.txt."); return; }
    { RFile f; rt_fmt(b, "%s/prof.on", gDir); Name(b, n); if (f.Open(gFs, n, EFileRead | EFileShareAny) == KErrNone) { f.Close(); gProf = (TUint16 *)User::AllocZ(KProfN * 4); LogLine("profiler on"); } }     /* only when a file prof.on lies in Data\silenthill */
    gProfRun = 1; if (!gProf || gProfT.Create(_L("shprof"), Prof, 0x2000, NULL, NULL)) gProfRun = 0; else { gProfT.SetPriority(EPriorityRealTime); gProfT.Resume(); }
    Ticks(); gStage = 1; TInt e = gt_run(gDisc, gDir, 0); if (gProfRun == 1) { gProfRun = 2; for (TInt i = 0; i < 20 && gProfRun != 3; i++) User::After(5000); gProfT.Close(); } ProfSave(); rt_fmt(b, e == 3 ? "This file is not a disc image with 2352 byte sectors. Use the .bin of a .bin/.cue pair." : e == 4 ? "This disc is another version. The game needs the American disc, SLUS-00707, version 1.1." : e == 5 ? "SilentHill.cdz is damaged or was not copied completely. Please copy it to the memory card again." : "The game ended (%d).", e); if (e) Fail(b); else LogLine(b); LogOut();
}
static TInt Game(TAny *) { CTrapCleanup *c = CTrapCleanup::New(); Run(); if (gLogOn) gLog.Close(); gFs.Close(); delete c; gDone = 1; Wake(); return 0; }

/* ================================================================ sound ================================================================ */
class CSound : public CBase, public MMdaAudioOutputStreamCallback
{
public:
    ~CSound() { Off(); delete iStream; }
    void On() { iWant = ETrue; iLast = 0; OpenStream(); }
    void Off() { iWant = EFalse; if (iStream && iState) iStream->Stop(); iState = 0; }
    void Poll()                                             /* ten times a second */
    {
        if (!iWant) return; if (gCfg.iSound && !iState && ++iTry > 20) { iTry = 0; OpenStream(); } if (iVol != gVol) { iVol = gVol; if (iStream && iState == 2) iStream->SetVolume(iStream->MaxVolume() * Max(iVol, 80) / 100); }
        if (iState != 2) {                                  /* no sound from the phone: the game's speech and music go on silently, the game waits for their ends */
            u32 t = p_usui(); if (!iLast) iLast = t; TInt n = 0; while (t - iLast >= 23220 && n++ < 10) { snd_render(iBuf[0], KLen); iLast += 23220; } if (n > 9) iLast = t;
        } else iLast = 0;
    }
    TInt iErr, iMono;
private:
    void OpenStream()
    {
        if (iState || !gCfg.iSound) return; delete iStream; iStream = 0; TRAPD(e, iStream = CMdaAudioOutputStream::NewL(*this, EMdaPriorityNormal, EMdaPriorityPreferenceTime)); if (e) { iErr = e; return; }
        iSet.Query(); iSet.iSampleRate = TMdaAudioDataSettings::ESampleRate22050Hz; iSet.iChannels = TMdaAudioDataSettings::EChannelsStereo; iSet.iFlags = TMdaAudioDataSettings::ENoNetworkRouting; iState = 1; iStream->Open(&iSet);
    }
    void MaoscOpenComplete(TInt e)
    {
        if (e || !iWant) { iErr = e; iState = 0; return; } iMono = 0;
        TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsStereo)); if (e) { iErr = e; iMono = 1; TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsMono)); }
        iVol = gVol; iStream->SetVolume(iStream->MaxVolume() * Max(iVol, 80) / 100); iState = 2; for (TInt i = 0; i < KBufs; i++) Feed(i);
    }
    void MaoscBufferCopied(TInt e, const TDesC8 &d) { if (e || iState != 2) return; for (TInt i = 0; i < KBufs; i++) if (d.Ptr() == (const TUint8 *)iBuf[i]) Feed(i); }
    void MaoscPlayComplete(TInt e) { iErr = e; iState = 0; iTry = 15; }
    void Feed(TInt i)
    {
        TInt16 *b = iBuf[i]; if (gPause) Mem::FillZ(b, sizeof iBuf[i]); else { u32 t0 = User::FastCounter(); snd_render(b, KLen); gSndUs += User::FastCounter() - t0; TInt v = gVol; if (v < 80) { v = v * v * 256 / 6400; for (TInt k = 0; k < KLen * 2; k++) b[k] = (TInt16)(b[k] * v >> 8); } }          /* below 80 the samples themselves get quieter, whatever the phone does with its own volume */
        if (iMono) for (TInt k = 0; k < KLen; k++) b[k] = (TInt16)((b[k * 2] + b[k * 2 + 1]) >> 1);
        iDes[i].Set((const TUint8 *)b, iMono ? KLen * 2 : KLen * 4); TRAP_IGNORE(iStream->WriteL(iDes[i]));
    }
    enum { KBufs = 5, KLen = 512 };
    CMdaAudioOutputStream *iStream; TMdaAudioDataSettings iSet; TInt16 iBuf[KBufs][KLen * 2]; TPtrC8 iDes[KBufs]; TInt iState, iTry, iVol; u32 iLast; TBool iWant;
};

/* The sound has a thread of its own. The same thread watches the game's: every 100 ms it notes where that is and copies the top of its stack,
   so that a crash or a standstill can be written down with its place (map the addresses with silenthill.map, "gt_run at" gives the shift). */
class CBeat : public CActive
{
public:
    CBeat() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); iT.CreateLocal(); iSound.On(); Next(); } ~CBeat() { Cancel(); iT.Close(); }
private:
    struct TArmRegs { TUint32 iR[18]; };
    void Next() { iT.After(iStatus, 100000); SetActive(); } void DoCancel() { iT.Cancel(); }
    void RunL()
    {
        if (gQuit || gDone) { iSound.Off(); CActiveScheduler::Stop(); return; }
        if (gGame.ExitType() != EExitPending) {             /* the game's thread is dead: say so instead of showing a frozen picture */
            Report("DIED"); TBuf8<30> c; c.Copy(gGame.ExitCategory()); c.ZeroTerminate(); char b[190]; rt_fmt(b, "The game stopped because of an error (%s %d). Please send log.txt and crash.txt from the folder Data\\silenthill. Press a key to leave.", (const char *)c.Ptr(), (int)gGame.ExitReason()); SetMsg(b); gDone = 1; Wake(); iSound.Off(); CActiveScheduler::Stop(); return;
        }
        Sample(); if (iPaused != gPause) { iPaused = gPause; if (iPaused) iSound.Off(); else iSound.On(); } iSound.Poll();
        if (gBeat != iLast || gPause || !gBeat) { iLast = gBeat; iStill = 0; } else if (++iStill == 100) Report("STANDS STILL"); Next();
    }
    void Sample()                                           /* the thread is alive here, so its stack can be read */
    {
        TArmRegs r; TPckg<TArmRegs> p(r); Mem::FillZ(&r, sizeof r); gGame.Context(p); if (!r.iR[15]) return; u32 *e = iSeen[iSeenN++ & 7]; e[0] = r.iR[15]; e[1] = r.iR[14]; e[2] = r.iR[13];
        TUint8 *s = (TUint8 *)r.iR[13]; if (!gTop || ((u32)s & 3) || s < gLow || s >= gTop) return; iStkN = Min((gTop - s) / 4, (TInt)KWords); Mem::Copy(iStk, s, iStkN * 4);
    }
    void Put(RFile &f, const char *s) { f.Write(TPtrC8((const TUint8 *)s)); }
    void Report(const char *why)
    {
        RFile f; TBuf<60> n; char b[240]; TArmRegs r; TPckg<TArmRegs> p(r); TInt i, k; rt_fmt(b, "%s/crash.txt", gDir); Name(b, n); if (f.Replace(gFsSnd, n, EFileWrite)) return;
        Mem::FillZ(&r, sizeof r); gGame.Context(p); { TBuf8<40> c; c.Copy(gGame.ExitCategory()); c.ZeroTerminate(); rt_fmt(b, "SH " VERSION " %s: picture %d, %s %s, game stage %d, screen stage %d, waiting %d; exit type %d, %s %d; sound error %d, mono %d\r\n", why, gBeat, hle_program(0), hle_program(1), gStage, gUiStage, gWait ? 1 : 0, (int)gGame.ExitType(), (const char *)c.Ptr(), (int)gGame.ExitReason(), iSound.iErr, iSound.iMono); Put(f, b); }
        rt_fmt(b, "gt_run at %x\r\n", (u32)&gt_run); Put(f, b); for (i = 0; i < 17; i++) { rt_fmt(b, " %s%d %x", i == 13 ? "sp r" : i == 14 ? "lr r" : i == 15 ? "pc r" : "r", i, (u32)r.iR[i]); Put(f, b); }
        Put(f, "\r\nseen (pc lr sp), oldest first:"); for (i = 0; i < 8; i++) { u32 *e = iSeen[(iSeenN + i) & 7]; rt_fmt(b, "\r\n %x %x %x", e[0], e[1], e[2]); Put(f, b); }
        u32 code = (u32)&gt_run; Put(f, "\r\nstack at the last look, addresses of code:\r\n"); for (i = k = 0; i < iStkN && k < 80; i++) if (iStk[i] - (code - 0x34000) < 0x330000) { rt_fmt(b, " [%d] %x", i, iStk[i]); Put(f, b); k++; }
        Put(f, "\r\nlog not yet written:\r\n"); if (gLogBuf.Length()) f.Write(gLogBuf); f.Flush(); f.Close();
    }
    enum { KWords = 512 }; RTimer iT; CSound iSound; TInt iLast, iStill, iPaused, iSeenN, iStkN; u32 iSeen[8][3], iStk[KWords];
};
static TInt SoundThread(TAny *)
{
    gSndId = RThread().Id(); gFsSnd.Connect(); CTrapCleanup *c = CTrapCleanup::New(); CActiveScheduler *a = new CActiveScheduler; CActiveScheduler::Install(a); CBeat *b = 0; TRAPD(e, b = new (ELeave) CBeat); if (!e) { CActiveScheduler::Start(); delete b; } delete a; delete c; gFsSnd.Close(); gSndDone = 1; return 0;
}
static void StopSound() { if (!gSndOn) return; for (TInt i = 0; i < 60 && !gSndDone; i++) User::After(20000); if (!gSndDone) gSnd.Kill(0); gSnd.Close(); gSndOn = 0; }

/* ================================================================ screen and launcher ================================================================ */
class CView : public CCoeControl, public MRemConCoreApiTargetObserver, public MDirectScreenAccess
{
    class CReady : public CActive {                         /* the game has a picture (or has ended) */
    public: CReady(CView &v) : CActive(EPriorityHigh), iV(v) { CActiveScheduler::Add(this); } ~CReady() { Cancel(); } void Arm() { iStatus = KRequestPending; SetActive(); gWait = &iStatus; }
        void RunL() { iV.ReadyL(); } void DoCancel() { TRequestStatus *s = &iStatus; if (gWait) { gWait = 0; User::RequestComplete(s, KErrCancel); } } CView &iV; };
    enum TPage { EMain, EKeys, ECheats, EGame };
public:
    void ConstructL()
    {
        CreateWindowL(); SetExtentToWholeScreen(); TSize s = iCoeEnv->ScreenDevice()->SizeInPixels(); iBig = Min(s.iWidth, s.iHeight) >= 480;  iSize = iBig ? TSize(640, 480) : TSize(320, 240);
        iBmp = new (ELeave) CFbsBitmap; User::LeaveIfError(iBmp->Create(iSize, EColor64K)); iDev = CFbsBitmapDevice::NewL(iBmp); User::LeaveIfError(iDev->CreateContext(iGc)); TDisplayMode m = iCoeEnv->ScreenDevice()->DisplayMode(); gUs[0] = m; if (m == EColor16MU || m == EColor16MA || m == EColor16M) { iBmp32 = new (ELeave) CFbsBitmap; if (iBmp32->Create(iSize, EColor16MU)) { delete iBmp32; iBmp32 = 0; } } 
        LoadCfg(); LoadArt(); Paint(); ActivateL();
        TRAPD(ve, VolumeKeysL()); gVolErr = ve;
    }
    ~CView()
    {
        if (iDirty) SaveNow(); gQuit = 1; gPause = 0; if (iOn) { for (TInt i = 0; i < 150 && !gDone; i++) { gShown.Signal(); User::After(20000); } StopSound(); if (!gDone) gGame.Kill(0); gGame.Close(); }
        delete iRep; delete iRem;
#ifdef E6
        Leave6(); delete iSmall;
#endif
        delete iReady; if (iDsa) { iDsa->Cancel(); delete iDsa; } delete iGc; delete iDev; delete iBmp; delete iBmp32; delete iArt[0]; delete iArt[1];
    }
    void Front(TBool f) { Let(0x1ffff); iRaw = 0; iFront = f; if (!f && iRep) iRep->Cancel(); if (iPage != EGame) return; gPause = !f || iAsk;
        if (iDsa) { iDsa->Cancel(); iDsaOn = EFalse; if (f) Restart(RDirectScreenAccess::ETerminateRegion); }                  /* nothing touches the screen behind another program; the visible part is asked for again */
        if (f) DrawNow(); else if (iDirty) SaveNow(); }
    static TInt PopupKey(TInt c)                          /* in the save state window arrows, OK and back work whatever the keys are set to */
    {
        switch (c) { case EStdKeyLeftArrow: return PAD_LEFT; case EStdKeyRightArrow: return PAD_RIGHT; case EStdKeyUpArrow: return PAD_UP; case EStdKeyDownArrow: return PAD_DOWN;
            case EStdKeyDevice3: case EStdKeyEnter: case EStdKeyDevice0: return PAD_X; case EStdKeyBackspace: case EStdKeyDevice1: return PAD_TRI; } return 0;
    }
    static void Press(TInt b) { b &= ~gKeys; if (b & PAD_STATE) g_stateKey = 1; gKeys |= b; for (TInt i = 0; i < 16; i++) if (b >> i & 1) gCount[i]++; }                                /* the counters tell the game of presses shorter than one of its pictures */
    static void Let(TInt b) { b &= gKeys; gKeys &= ~b; for (TInt i = 0; i < 16; i++) if (b >> i & 1) gCount[16 + i]++; }
    TKeyResponse OfferKeyEventL(const TKeyEvent &k, TEventCode t)
    {
        TInt c = k.iScanCode; if (c == EStdKeyNo) return EKeyWasNotConsumed;
        if (iPage == EGame) {
            if (!iFront && t == EEventKeyDown) Front(ETrue);        /* keys come to the program in front only: the message about it was lost */
            if (gMsg[0]) { if (t == EEventKeyDown) ExitL(); return EKeyWasConsumed; }
            if (iAsk) { if (t != EEventKeyDown) return EKeyWasConsumed; if (c == EStdKeyDevice3 || c == EStdKeyEnter) { ExitL(); return EKeyWasConsumed; } iAsk = EFalse; Let(0xffff); gPause = 0; return EKeyWasConsumed; }
            const TInt raw = PopupKey(c);
            if (g_popup) {
                TInt m = raw; for (TInt j = 0; !m && j < KKeys; j++) if (gCfg.iKey[j] == c || (gCfg.iKey[j] == KAct[j].iKey && (KAct[j].iAlt == c || KAct[j].iAlt2 == c))) m |= KAct[j].iBit;
                if (t == EEventKeyDown) { Press(m); iRaw |= raw; } else if (t == EEventKeyUp) { Let(m); iRaw &= ~raw; } return EKeyWasConsumed;
            }
            if (t == EEventKeyUp && (iRaw & raw)) { Let(raw); iRaw &= ~raw; }          /* pressed in the window, let go after it was closed */
            TInt b = 0, i; for (i = 0; i < KKeys; i++) if (gCfg.iKey[i] == c) b |= KAct[i].iBit;
            if (!b) for (i = 0; i < KKeys; i++) if (gCfg.iKey[i] == KAct[i].iKey && (KAct[i].iAlt == c || KAct[i].iAlt2 == c)) b |= KAct[i].iBit;
            if (t == EEventKeyDown) { Press(b); if (!b && c == EStdKeyBackspace) {       /* the way out of the game */
#ifdef E6
                u32 now = p_usui(); if (iAskT && now - iAskT < 2000000) { ExitL(); return EKeyWasConsumed; } iAskT = now | 1; return EKeyWasConsumed;     /* twice within two seconds: the chip's picture would cover a question */
#else
                iAsk = ETrue; gPause = 1; Let(0xffff); Say("Leave the game? What was not saved is lost.   OK: leave     Any other key: play on"); DrawNow(); return EKeyWasConsumed;
#endif
                } if (!b && c == EStdKeyIncVolume) { Volume(1); SaveCfg(); } if (!b && c == EStdKeyDecVolume) { Volume(-1); SaveCfg(); } if (!b && (c == EStdKeyYes || c == 'H')) { gHud = !gHud; gCfg.iHud = gHud; SaveCfg(); } }
            else if (t == EEventKeyUp) Let(b); return EKeyWasConsumed;
        }
        if (t != EEventKeyDown) return EKeyWasConsumed;
        TBool ok = c == EStdKeyDevice3 || c == EStdKeyEnter || c == EStdKeyDevice0, back = c == EStdKeyDevice1 || c == EStdKeyBackspace; TInt rows = iPage == EMain ? 8 : iPage == ECheats ? KCheats + 2 : KKeys + 2, d = c == EStdKeyLeftArrow ? -1 : ok || c == EStdKeyRightArrow ? 1 : 0;
        if (iGrab) {                                        /* the next key pressed belongs to this action; an action that had it gets the old one */
            TInt old = gCfg.iKey[iSel]; for (TInt i = 0; i < KKeys; i++) if (gCfg.iKey[i] == c) gCfg.iKey[i] = old; gCfg.iKey[iSel] = c; iGrab = EFalse; SaveCfg();
        } else if (c == EStdKeyUpArrow) iSel = (iSel + rows - 1) % rows; else if (c == EStdKeyDownArrow) iSel = (iSel + 1) % rows;
        else if (d && iPage == EMain && iSel >= 1 && iSel <= 4) { if (iSel == 1) gCfg.iSize = (gCfg.iSize + d + KSizes) % KSizes; else if (iSel == 2) gCfg.iPlain = !gCfg.iPlain; else if (iSel == 3) { if (ok && gVol == 100) gVol = -10; Volume(d); } else { gHud = !gHud; gCfg.iHud = gHud; } SaveCfg(); }
        else if (d && iPage == ECheats && iSel < KCheats) { gCfg.iCheat[iSel] ^= 1; SaveCfg(); }
        else if (back) { if (iPage == EMain) { ExitL(); return EKeyWasConsumed; } iSel = iPage == ECheats ? 6 : 5; iPage = EMain; }
        else if (ok) {
            if (iPage == EMain) { if (iSel == 0) { PlayL(); return EKeyWasConsumed; } if (iSel == 7) { ExitL(); return EKeyWasConsumed; } iPage = iSel == 6 ? ECheats : EKeys; iSel = iTop = 0; }
            else if (iPage == ECheats) { if (iSel == KCheats) { Mem::FillZ(gCfg.iCheat, sizeof gCfg.iCheat); SaveCfg(); } else { iPage = EMain; iSel = 6; } }
            else if (iSel < KKeys) iGrab = ETrue; else if (iSel == KKeys) { DefaultKeys(); SaveCfg(); } else { iPage = EMain; iSel = 5; }
        }
        Paint(); DrawNow(); return EKeyWasConsumed;
    }
#ifdef E6
    /* Three ways to the screen, the first that needs at most 25 ms for a picture stays: 1 the graphics chip, 2 the window server enlarges a small bitmap, 0 a bitmap of 640 x 480 (36 ms on the E6) */
    template <class T> void Over(T *d, TInt p, TInt w, TInt h)                                                     /* volume and FPS in the small picture */
    {
        TBool b = iBig; TSize s = iSize; iBig = EFalse; iSize = TSize(w, h); Bar(d, p, (T)0x47e8, (T)0x4208); if (gHud) { Digits(d, p, 2, gFps, (T)0x07e0); Digits(d, p, 20, gMs, (T)0x07e0); } iBig = b; iSize = s;
    }
    void SetWay(TInt w)
    {
        iTried = 0; iTime = 0; if (w != 1) { delete iGl; iGl = 0; }
        if (w == 1 && !iGl) {
            gCfg.iDirect = 11; SaveNow(); gUiStage = 12; iGl = new CGl; TInt e = iGl ? iGl->Open() : 1; gUs[1] = e; gUs[5] = iGl ? iGl->iErr : KErrNoMemory; if (e) { delete iGl; iGl = 0; gCfg.iDirect = 13; SaveNow(); w = 2; }
        }
        iWay = w; if (!w && !iDsa) { TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this)); if (!e) Restart(RDirectScreenAccess::ETerminateRegion); iPics = 60; }
    }
    void Leave6() { delete iGl; iGl = 0; if (gCfg.iDirect == 11) { gCfg.iDirect = 10; SaveNow(); } }          /* left before the test was over: no verdict */
    void Settle(TInt w) { if (w != iWay) SetWay(w); iFixed = ETrue; gUs[4] = iWay == 1 ? 2 : iWay == 2 ? 3 : 1; gCfg.iDirect = iWay == 1 ? 12 : 13; SaveNow(); }
    TBool Small()                                           /* false: way 0 has to show the picture */
    {
        TInt w = gPic.w, h = gPic.h; if (iWay < 0) { if (gCfg.iDirect == 13) { SetWay(2); } else SetWay(1); } if (!iWay || w > CGl::KTexW || h > CGl::KTexH) return EFalse; u32 t = p_usui();
        if (iWay == 1) {
            gUiStage = 13; gt_show(iGl->iPix, w * 2, 16, w, h, gPic.px, w, h, gPic.st); Over(iGl->iPix, w, w, h); gShown.Signal(); u32 t1 = p_usui(); gUiStage = 14; iGl->Upload(w, h); u32 t2 = p_usui(); gUiStage = 15;
            if (!iGl->Show(w, h)) { gUs[1] = iGl->iStep; gUs[5] = iGl->iErr; delete iGl; iGl = 0; if (iLost++) Settle(2); else SetWay(1); return ETrue; } gPart[0] += t1 - t; gPart[1] += t2 - t1; gPart[2] += p_usui() - t2;          /* the chip was taken away: once more from the start, then without it */
        } else {
            if (!iSmall || iSmall->SizeInPixels() != TSize(w, h)) { delete iSmall; iSmall = new CFbsBitmap; if (!iSmall || iSmall->Create(TSize(w, h), EColor64K)) { delete iSmall; iSmall = 0; Settle(0); return EFalse; } }
            gUiStage = 16; iSmall->LockHeap(); TUint16 *d = (TUint16 *)iSmall->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(w, EColor64K); gt_show(d, p, 16, w, h, gPic.px, w, h, gPic.st); Over(d, p / 2, w, h); iSmall->UnlockHeap(); gShown.Signal(); u32 t1 = p_usui();
            gUiStage = 17; DrawNow(); iCoeEnv->WsSession().Flush(); iCoeEnv->ScreenDevice()->DisplayMode();          /* a question to the window server: the answer comes after the drawing */
            gPart[0] += t1 - t; gPart[1] += p_usui() - t1;
        }
        if (!iFixed && ++iTried > 6) {
            iTime += p_usui() - t; if (iTried == 46) {
                TInt us = iTime / 40; gUs[iWay == 1 ? 3 : 2] = us; if (us <= 25000) Settle(iWay); else if (iWay == 1) SetWay(2); else if (gUs[3] && gUs[3] <= us && gUs[3] < 36000) Settle(1); else Settle(us < 36000 ? 2 : 0);
            }
        }
        return ETrue;
    }
#endif
    void ReadyL()
    {
        gUiStage = 1;
        if (gDone && !gMsg[0]) {                            /* the game was ended from its own menu. Leaving the application from inside an active object is what used to crash: close what is open and end the process */
            StopSound(); if (iDirty) SaveNow();
#ifdef E6
            Leave6();
#endif
            if (iDsa) iDsa->Cancel(); iCoeEnv->WsSession().Flush(); RProcess().Kill(KErrNone); return;
        }
        iReady->Arm();
#ifdef E6
        if (gMsg[0]) Leave6();
#endif
        if (gMsg[0]) { Message(); DrawNow(); return; }
#ifdef E6
        if (!gPause && Small()) gUiStage = 7; else
#endif
        if (!gPause) {
            /* Two kinds of bitmap for the window server to copy: 16 bit, or the display's own 32 bit pixels. Both are timed for a while on this phone, then the faster one stays. (The display's own memory is never touched: that froze phones when the Home key was pressed) */
            u32 t = p_usui(); RRegion *g = iDsaOn ? iDsa->DrawingRegion() : 0; TRect r(Place(), iSize); TBool whole = g && g->Count() == 1 && (*g)[0].Contains(r.iTl) && (*g)[0].Contains(r.iBr - TPoint(1, 1)), wide = whole && iBmp32 && (iPics < 60 ? iPics / 10 % 2 : gUs[4] == 3);
            if (wide) { gUiStage = 10; iBmp32->LockHeap(); Picture((u32 *)iBmp32->DataAddress(), CFbsBitmap::ScanLineLength(iSize.iWidth, EColor16MU), 32, (u32)0xff40ff40, (u32)0xff404040, (u32)0xff00ff00); iBmp32->UnlockHeap(); }
            else { gUiStage = 5; iBmp->LockHeap(); Picture((TUint16 *)iBmp->DataAddress(), CFbsBitmap::ScanLineLength(iSize.iWidth, EColor64K), 16, (TUint16)0x47e8, (TUint16)0x4208, (TUint16)0x07e0); iBmp->UnlockHeap(); }
            gShown.Signal(); gUiStage = 6; u32 t1 = p_usui(), t2 = t1; if (whole) { iDsa->Gc()->BitBlt(r.iTl, wide ? iBmp32 : iBmp); t2 = p_usui(); iDsa->ScreenDevice()->Update(); } else DrawNow(); u32 t3 = p_usui(); gPart[0] += t1 - t; gPart[1] += t2 - t1; gPart[2] += t3 - t2;
            if (whole && iPics < 60) { if (iPics % 10 > 1) iSum[iPics / 10 % 2] += p_usui() - t; if (++iPics == 60) { gUs[1] = iSum[0] / 24; gUs[3] = iSum[1] / 24; gUs[4] = iBmp32 && iSum[1] < iSum[0] ? 3 : 1; } }
            gUiStage = 7;
        } else { gShown.Signal(); gUiStage = 8; return; }
        if ((++iCount & 63) == 0) User::ResetInactivityTime(); gUiStage = 9;
    }
#ifdef E6
    void HandlePointerEventL(const TPointerEvent &e)        /* launcher: a touched line is chosen and pressed; the left half of a value goes down, the right half up */
    {
        if (e.iType != TPointerEvent::EButton1Down) return; if (iPage == EGame) { if (gMsg[0]) ExitL(); else if (g_popup) { TPoint q = e.iPosition - Place(); TInt s = iBig ? 2 : 1; if (q.iX >= 0 && q.iY >= 0 && q.iX < 320 * s && q.iY < 240 * s) g_touch = q.iY / s * 320 + q.iX / s; } return; } if (iGrab) { iGrab = EFalse; Paint(); DrawNow(); return; }
        TPoint p = e.iPosition - Place(); TInt z = iBig ? 2 : 1, x = p.iX / z, y = p.iY / z, i = -1; TKeyEvent k; Mem::FillZ(&k, sizeof k); k.iScanCode = EStdKeyDevice3;
        if (iPage == EMain) { if (x >= 152 && y >= 68 && y < 68 + 8 * 19) i = (y - 68) / 19; if (i == 1 || i == 3) k.iScanCode = x < 275 ? EStdKeyLeftArrow : EStdKeyRightArrow; }
        else { const TInt rows = (iPage == ECheats ? (TInt)KCheats : (TInt)KKeys) + 2; if (y >= 212) { iSel = Min(iTop + 11, rows - 1); Paint(); DrawNow(); return; } if (y < 38) { iSel = Max(iTop - 4, 0); Paint(); DrawNow(); return; } i = iTop + (y - 41) / 21; if (i >= rows || i > iTop + 7) i = -1; }
        if (i >= 0) { iSel = i; OfferKeyEventL(k, EEventKeyDown); }
    }
#endif
private:
    template <class T> void Picture(T *d, TInt p, TInt bits, T on, T off, T c)
    {
        TInt z = iBig ? 2 : 1, w = p / sizeof(T); gt_show(d, p, bits, iSize.iWidth, iSize.iHeight, gPic.px, gPic.w, gPic.h, gPic.st); Bar(d, w, on, off); if (gHud) { Digits(d, w, 2 * z, gFps, c); Digits(d, w, 20 * z, gMs, c); }
    }
    TPoint Place() const { TSize s = Rect().Size(); return TPoint((s.iWidth - iSize.iWidth) / 2, (s.iHeight - iSize.iHeight) / 2); }
    /* The volume keys of the E72 and most other phones are no keys for a program: they come from the remote control server. A short press is a click, a long one press and release */
    void VolumeKeysL() { iFront = ETrue; iRep = CPeriodic::NewL(CActive::EPriorityStandard); iRem = CRemConInterfaceSelector::NewL(); CRemConCoreApiTarget::NewL(*iRem, *this); iRem->OpenTargetL(); }
    void MrccatoCommand(TRemConCoreApiOperationId o, TRemConCoreApiButtonAction a)
    {
        TInt d = o == ERemConCoreApiVolumeUp ? 1 : o == ERemConCoreApiVolumeDown ? -1 : 0; if (!d) return; gVolCmds++; TBool held = iRep->IsActive(); iRep->Cancel(); if (!iFront) return;
        if (a == ERemConCoreApiButtonPress) { iDir = d; iReps = 0; Volume(d); iRep->Start(400000, 150000, TCallBack(Again, this)); return; }
        if (a == ERemConCoreApiButtonClick && !held) Volume(d); SaveCfg();
    }
    static TInt Again(TAny *p) { CView *v = (CView *)p; v->Volume(v->iDir); if (++v->iReps >= 10) { v->iRep->Cancel(); v->SaveCfg(); } return 1; }
    /* no sound at all at 0 when the game starts; the stream is opened later when it is turned up */
    void Volume(TInt d) { gVol = Max(0, Min(100, gVol + d * 10)); gCfg.iVol = gVol; if (iPage != EGame || gVol) gCfg.iSound = gVol > 0; iVolT = p_usui(); iVolOn = ETrue; if (iPage != EGame) { Paint(); DrawNow(); } }
    template <class T> void Bar(T *d, TInt w, T on, T off)                                                           /* ten steps at the top for a moment after the volume was changed */
    {
        if (!iVolOn) return; if (p_usui() - iVolT > 1500000) { iVolOn = EFalse; return; }
        TInt z = iBig ? 2 : 1, x0 = iSize.iWidth / 2 - 51 * z; for (TInt y = 0; y < 12 * z; y++) for (TInt x = 0; x < 102 * z; x++) { TInt i = x / z - 1, k = i / 10; d[(y + 4 * z) * w + x0 + x] = i >= 0 && i < 100 && i % 10 > 0 && i % 10 < 9 && y >= 2 * z && y < 10 * z ? k < gVol / 10 ? on : off : (T)(sizeof(T) == 4 ? 0xff000000u : 0); }
    }
    void ExitL() { gQuit = 1; static_cast<CAknAppUi *>(iCoeEnv->AppUi())->ProcessCommandL(EEikCmdExit); }
    void Draw(const TRect &) const
    {
        CWindowGc &gc = SystemGc();
#ifdef E6
        if (iPage == EGame && iWay == 2 && iSmall && !gMsg[0]) { gc.DrawBitmap(Rect(), iSmall); return; }
#endif
        TRect r(Place(), iSize); if (r != Rect()) { gc.SetBrushColor(KRgbBlack); gc.SetBrushStyle(CGraphicsContext::ESolidBrush); gc.Clear(); } gc.BitBlt(r.iTl, iBmp);
    }
    template <class T> void Digits(T *d, TInt w, TInt x, TInt v, T c)                                                 /* small green number: pictures per second, milliseconds per step */
    {
        static const TUint16 f[10] = { 0x7b6f, 0x2492, 0x73e7, 0x79e7, 0x49ed, 0x79cf, 0x7bcf, 0x4927, 0x7bef, 0x79ef }; TInt z = iBig ? 2 : 1; if (v > 999) v = 999; if (v < 0) v = 0;
        TInt k[3] = { v / 100, v / 10 % 10, v % 10 }; for (TInt y = 0; y < 7 * z; y++) for (TInt i = 0; i < 14 * z; i++) d[(y + 2 * z) * w + x + i] = 0;
        for (TInt j = v > 99 ? 0 : 1; j < 3; j++) for (TInt y = 0; y < 5 * z; y++) for (TInt i = 0; i < 3 * z; i++) if (f[k[j]] >> (y / z * 3 + i / z) & 1) d[(y + 3 * z) * w + x + (1 + j * 4) * z + i] = c;
    }
    void CfgName(TDes &n) { n.Copy(_L("C:\\Data\\silenthill.cfg")); }
    void LoadCfg()
    {
        TBuf<40> n; CfgName(n); RFile f; Mem::FillZ(&gCfg, sizeof gCfg); DefaultKeys(); gCfg.iMagic = KMagic; gCfg.iSound = 1; gCfg.iVol = 80;
        if (f.Open(iCoeEnv->FsSession(), n, EFileRead) == KErrNone) {
            SCfg c = gCfg; TPckg<SCfg> p(c); if (!f.Read(p) && c.iMagic == KMagic) {
                const TInt old = (TInt)sizeof c - 4 - (TInt)sizeof c.iCheat, len = p.Length(); if (len == sizeof c) gCfg = c;
                else if (len == old || len == old - 4 || len == old - 8) {           /* written before there were cheats and the key for save states */
                    const TInt *o = (const TInt *)&c; TInt *g = (TInt *)&gCfg; const TInt head = 2 + KOldKeys; TInt i; for (i = 0; i < head; i++) g[i] = o[i]; for (i = head; i < len / 4; i++) g[i + 1] = o[i];
                    for (i = 0; i < KOldKeys; i++) if (gCfg.iKey[i] == gCfg.iKey[KKeys - 1]) gCfg.iKey[KKeys - 1] = EStdKeyHash; }
                if ((TUint)gCfg.iSize >= KSizes) gCfg.iSize = 0; }
            f.Close(); }
#ifdef E6
        if (gCfg.iDirect == 11) gCfg.iDirect = 13; else if (gCfg.iDirect != 12 && gCfg.iDirect != 13) gCfg.iDirect = 10; iWay = -1;        /* 11: the last game did not live to tell */
#endif
        gHud = gCfg.iHud; if (gCfg.iVol < 0 || gCfg.iVol > 100) gCfg.iVol = 80; if (!gCfg.iSound) gCfg.iVol = 0; gVol = gCfg.iVol; gCfg.iSound = gVol > 0;
    }
    void SaveCfg() { if (iPage == EGame) iDirty = ETrue; else SaveNow(); }
    void SaveNow() { iDirty = EFalse; TBuf<40> n; CfgName(n); RFile f; if (f.Replace(iCoeEnv->FsSession(), n, EFileWrite) == KErrNone) { f.Write(TPckgC<SCfg>(gCfg)); f.Close(); } }
    void PlayL()
    {
        iPage = EGame; Paint(); DrawNow(); iCoeEnv->WsSession().Flush();
#ifndef E6
        TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this)); if (!e) Restart(RDirectScreenAccess::ETerminateRegion);
#endif
        gUiId = RThread().Id(); gUiT.Open(gUiId); User::LeaveIfError(gShown.CreateLocal(0)); User::LeaveIfError(gLock.CreateLocal()); User::LeaveIfError(gFileLock.CreateLocal()); iReady = new (ELeave) CReady(*this); iReady->Arm();
        TInt r = gGame.Create(_L("shgame"), Game, 0x10000, NULL, NULL); if (r) { rt_fmt(gMsg, "The game thread could not be created (%d).", (int)r); Message(); DrawNow(); return; } gGame.SetPriority(EPriorityLess); iOn = ETrue; gGame.Resume();
        if (gSnd.Create(_L("shsound"), SoundThread, 0x8000, 0x10000, 0x200000, NULL) == KErrNone) { gSndOn = 1; gSnd.SetPriority(EPriorityMore); gSnd.Resume(); }
    }
    void AbortNow(RDirectScreenAccess::TTerminationReasons) { iDsaOn = EFalse; }
    void Restart(RDirectScreenAccess::TTerminationReasons) { if (!iDsa) return; TRAPD(e, iDsa->StartL()); iDsaOn = e == KErrNone; }
    /* ---- launcher ---- */
    void Text(const TDesC &s, const CFont *f, TRgb c, const TRect &r, CGraphicsContext::TTextAlign a) { iGc->UseFont(f); iGc->SetPenStyle(CGraphicsContext::ESolidPen); iGc->SetPenColor(c); iGc->SetBrushStyle(CGraphicsContext::ENullBrush); iGc->DrawText(s, r, (r.Height() + f->AscentInPixels() - f->DescentInPixels()) / 2, a, 0); iGc->DiscardFont(); }
    void Box(const TRect &r, TRgb c) { iGc->SetPenStyle(CGraphicsContext::ENullPen); iGc->SetBrushStyle(CGraphicsContext::ESolidBrush); iGc->SetBrushColor(c); iGc->DrawRect(r); }
    void Message() { Say(gMsg); }
    void Say(const char *s) { Box(TRect(iSize), KRgbBlack); TPtrC8 m((const TUint8 *)s); TBuf<60> t; TInt y = 60, i = 0; const CFont *f = AknLayoutUtils::FontFromId(EAknLogicalFontPrimarySmallFont); while (i < m.Length()) { TInt n = Min(36, m.Length() - i); if (i + n < m.Length()) { TInt k = n; while (k > 0 && m[i + k] != ' ') k--; if (k) n = k + 1; } t.Copy(m.Mid(i, n)); Text(t, f, KRgbWhite, TRect(10, y, iSize.iWidth - 10, y + 24), CGraphicsContext::ELeft); y += 24; i += n; } }
    void LoadArt()                                          /* the pages' pictures, drawn by tools/art.py */
    {
        for (TInt k = 0; k < 2; k++) {
            iArt[k] = new CFbsBitmap; if (!iArt[k]) continue; if (iArt[k]->Create(TSize(KArtW, KArtH), EColor64K)) { delete iArt[k]; iArt[k] = 0; continue; }
            TBuf<40> n; RFile f; TInt e = KErrNotFound; for (TInt d = 0; e && d < 4; d++) { n.Format(_L("%c:\\data\\silenthill\\ui%d.bin"), "ecfg"[d], k); e = f.Open(iCoeEnv->FsSession(), n, EFileRead | EFileShareReadersOnly); }
            if (!e) { HBufC8 *h = HBufC8::New(KArtW * KArtH * 2); if (h) { TPtr8 q(h->Des()); e = f.Read(q); if (!e && q.Length() == KArtW * KArtH * 2) { iArt[k]->LockHeap(); Mem::Copy(iArt[k]->DataAddress(), q.Ptr(), KArtW * KArtH * 2); iArt[k]->UnlockHeap(); } else e = KErrCorrupt; delete h; } else e = KErrNoMemory; f.Close(); }
            if (e) { delete iArt[k]; iArt[k] = 0; }
        }
    }
    void Back(TInt k) { if (!iArt[k]) { Box(TRect(iSize), TRgb(10, 14, 40)); return; } if (iSize.iWidth != KArtW) iGc->DrawBitmap(TRect(iSize), iArt[k]); else iGc->BitBlt(TPoint(0, 0), iArt[k]); }
    void Glow(const TRect &r)                               /* the chosen line: red light that fades to the right, with a gold edge */
    {
        iBmp->LockHeap(); TUint16 *d = (TUint16 *)iBmp->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(iSize.iWidth, EColor64K) / 2, w = r.Width(), z = iBig ? 2 : 1;
        for (TInt y = r.iTl.iY; y < r.iBr.iY; y++) { TBool up = y * 2 < r.iTl.iY + r.iBr.iY; TInt cr = up ? 5 : 2, cg = up ? 20 : 11, cb = up ? 27 : 19; TUint16 *o = d + y * p + r.iTl.iX;
            for (TInt x = 0; x < w; x++) { TInt a = 30 + (w - x) * 226 / w; if (x < 3 * z) { o[x] = 0xFE60; continue; } TInt c = o[x], R = c >> 11, G = c >> 5 & 63, B = c & 31; R += (cr - R) * a >> 8; G += (cg - G) * a >> 8; B += (cb - B) * a >> 8; o[x] = (TUint16)(R << 11 | G << 5 | B); } }
        iBmp->UnlockHeap();
    }
    void Row(TInt x0, TInt y, TInt x1, const char *l, const TDesC &v, TBool sel, TRgb vc)
    {
        TInt z = iBig ? 2 : 1; TRect r(x0 * z, y * z, x1 * z, (y + 20) * z); if (sel) Glow(r); const CFont *f = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont); TBuf<40> t; t.Copy(TPtrC8((const TUint8 *)l)); TRect q(r.iTl.iX + 9 * z, r.iTl.iY, r.iBr.iX - 8 * z, r.iBr.iY);
        if (sel) Text(t, f, KRgbBlack, TRect(q.iTl + TPoint(z, z), q.Size()), CGraphicsContext::ELeft); Text(t, f, sel ? TRgb(255, 246, 226) : TRgb(214, 214, 224), q, CGraphicsContext::ELeft); if (v.Length()) Text(v, f, sel ? TRgb(255, 226, 150) : vc, q, CGraphicsContext::ERight);
    }
    void Row(TInt x0, TInt y, TInt x1, const char *l, const char *v, TBool sel, TRgb vc = TRgb(255, 200, 70)) { TBuf<30> t; t.Copy(TPtrC8((const TUint8 *)v)); Row(x0, y, x1, l, t, sel, vc); }
    void Paint()
    {
        const CFont *big = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont), *small = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont); TInt w = iSize.iWidth, h = iSize.iHeight, z = iBig ? 2 : 1, i; TBuf<40> n; TRgb lit(255, 226, 120), grey(190, 190, 200);
        if (iPage == EGame || iPage == EMain) {
            Back(0); if (iPage == EGame) { Text(_L("Loading..."), big, lit, TRect(152 * z, 110 * z, 314 * z, 150 * z), CGraphicsContext::ECenter); return; }
            char vol[16], ch[16]; TInt on = CheatsOn(); if (on) rt_fmt(ch, "%d ON", on); else rt_fmt(ch, "OFF"); if (gVol) rt_fmt(vol, "< %d%% >", gVol); else rt_fmt(vol, "< OFF >"); static const char *const l[8] = { "PLAY GAME", "3D Reso", "Dithering", "Volume", "FPS HUD", "Key Settings", "Cheats", "Exit" }; char res[16]; rt_fmt(res, "< %s >", KSize[gCfg.iSize].iN); const char *v[8] = { "", res, gCfg.iPlain ? "OFF" : "ON", vol, gHud ? "ON" : "OFF", ">", ch, "" };
            for (i = 0; i < 8; i++) Row(152, 68 + i * 19, 314, l[i], v[i], i == iSel); Text(_L("v" VERSION "   port by Dafidz ID"), small, TRgb(150, 150, 165), TRect(140 * z, 222 * z, 312 * z, 239 * z), CGraphicsContext::ERight); return;
        }
        const TBool cheat = iPage == ECheats; Back(1); Text(cheat ? _L("Cheats") : _L("Key Settings"), big, lit, TRect(10 * z, 3 * z, w, 30 * z), CGraphicsContext::ELeft);
        const TInt vis = 8, items = cheat ? (TInt)KCheats : (TInt)KKeys, rows = items + 2; if (iSel < iTop) iTop = iSel; if (iSel >= iTop + vis) iTop = iSel - vis + 1;
        for (i = 0; i < vis && iTop + i < rows; i++) {
            TInt k = iTop + i; TBool s = k == iSel; if (cheat && k < items) Row(10, 41 + i * 21, 303, KCheat[k], gCfg.iCheat[k] ? "ON" : "OFF", s); else if (k < items) { if (s && iGrab) n.Copy(_L("press a key...")); else KeyName(gCfg.iKey[k], n); Row(10, 41 + i * 21, 303, KAct[k].iName, n, s, TRgb(255, 200, 70)); } else Row(10, 41 + i * 21, 303, k == items ? cheat ? "All cheats off" : "Restore default keys" : "Back", "", s);
        }
        Box(TRect(307 * z, 42 * z, 309 * z, 208 * z), TRgb(26, 30, 60)); Box(TRect(307 * z, (42 + 166 * iTop / rows) * z, 309 * z, (42 + 166 * Min(iTop + vis, rows) / rows) * z), TRgb(255, 190, 40));
        Text(iGrab ? _L("Press the new key") : TPtrC(KHintKeys), small, iGrab ? lit : grey, TRect(0, 218 * z, w, 238 * z), CGraphicsContext::ECenter); (void)h;
    }
    CFbsBitmap *iBmp, *iBmp32, *iArt[2]; 
#ifdef E6
    CGl *iGl; CFbsBitmap *iSmall; TInt iWay, iTried, iLost; u32 iTime, iAskT; TBool iFixed;
#endif
    CRemConInterfaceSelector *iRem; CPeriodic *iRep; TInt iDir, iReps, iRaw; u32 iVolT; TBool iVolOn, iFront;
    TInt iPics; TUint32 iSum[2]; CFbsBitmapDevice *iDev; CFbsBitGc *iGc; CDirectScreenAccess *iDsa; CReady *iReady;  TSize iSize; TBool iBig, iOn, iDsaOn, iGrab; TPage iPage; TInt iSel, iTop, iCount; TBool iAsk, iDirty;
};

class CUi : public CAknAppUi
{
public:
    void ConstructL() { BaseConstructL(EAknEnableSkin); SetKeyBlockMode(ENoKeyBlock); /* else S60 swallows a key pressed while another is held: gas and steering */ SetOrientationL(EAppUiOrientationLandscape); iView = new (ELeave) CView; iView->ConstructL(); AddToStackL(iView); }
    ~CUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
    void HandleCommandL(TInt c) { if (c == EEikCmdExit || c == EAknSoftkeyExit) Exit(); }
    void HandleForegroundEventL(TBool f) { CAknAppUi::HandleForegroundEventL(f); if (iView) iView->Front(f); }
private: CView *iView;
};
class CDoc : public CAknDocument { public: CDoc(CEikApplication &a) : CAknDocument(a) {} CEikAppUi *CreateAppUiL() { return new (ELeave) CUi; } };
class CApp : public CAknApplication { TUid AppDllUid() const { return KUidSh; } CApaDocument *CreateDocumentL() { return new (ELeave) CDoc(*this); } };
static CApaApplication *NewApp() { return new CApp; }
TInt E32Main() { return EikStart::RunApplication(NewApp); }
