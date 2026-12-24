# patches.py: every change to the decompiled source. The copy in ../decomp stays untouched, the changed one goes to build/gsrc
import re
SKIP={
'main/memcpy'}
# the fogged world: one packet for the two polygons the console needs (fog, then the texture added), drawn in one go by gpu.c (fogQuad). Polygons with holes (bit 15) stay as they are
FOGDEF='''extern int s_fogFast;
static inline u32* hle_fogPacket(u32* p, s_GteScratchData* sd, s_Primitive* prim, int lit)
{
    int i; u32 s = 0, f = 0;
    for (i = 0; i < 4; i++)
    {
        int r = sd->field_252[((u8*)&prim->faceIdxs)[i]], a = Q12(1.0f) - r * 16 - sd->field_380.s_0.field_4, k, g;
        if (a < 0) a = 0;
        k = lit ? sd->field_2B8[((u8*)&prim->field_10)[i]] * (256 - r) >> 8 : a >> 5;
        g = (Q12(1.0f) - a) >> 4;
        k = k < 1 ? 1 : k > 254 ? 254 : k;
        g = g < 1 ? 1 : g > 254 ? 254 : g;
        s |= k << (i * 8);
        f |= g << (i * 8);
        p[5 + i * 2] = *(u32*)&sd->screenXy_0[((u8*)&prim->faceIdxs)[i]];
    }
    p[1]  = 0xC0000000 | (*(u32*)&sd->field_380.s_0.field_8 & 0xFFFFFF);
    p[2]  = *(u32*)&sd->field_380.s_0.field_C & 0xFFFFFF;
    p[3]  = s;
    p[4]  = f;
    p[6]  = *(u32*)&prim->u0;
    p[8]  = *(u32*)&prim->u1 & 0xFFFFFF;
    p[10] = *(u16*)&prim->u2;
    p[12] = *(u16*)&prim->u3;
    setlen(p, 12);
    return p + 13;
}

'''
FOGUSE='''if (s_fogFast && !(prim->bits1.flags & (1 << 15)))
%(i)s{
%(i)s    u32* end = hle_fogPacket((u32*)poly3, scratchData, prim, %(l)d);
%(i)s    addPrim(&tag[(scratchData->field_380.s_0.field_18 >> otShift) >> 2], poly3);
%(i)s    poly3 = (POLY_GT4*)end;
%(i)s    %(q)s = (POLY_G4*)(poly3 + 1);
%(i)s    continue;
%(i)s}
%(i)s'''
# cheats (launcher, bits of g_optCheat): 1 health, 2 ammunition, 4 breath, 8 all weapons, 16 all maps. In the first alley Harry has to be beaten, or the story stands still; weapons come once there is the handgun of the cafe
CHEATS='''extern int g_optCheat;
static void hle_cheats(void)
{
    static const u8 GIVE[14][2] = { { InvItemId_KitchenKnife, 1 }, { InvItemId_SteelPipe, 1 }, { InvItemId_RockDrill, 1 }, { InvItemId_Hammer, 1 }, { InvItemId_Chainsaw, 1 }, { InvItemId_Katana, 1 }, { InvItemId_Axe, 1 },
        { InvItemId_HuntingRifle, 6 }, { InvItemId_Shotgun, 6 }, { InvItemId_HyperBlaster, 1 }, { InvItemId_HandgunBullets, 90 }, { InvItemId_RifleShells, 60 }, { InvItemId_ShotgunShells, 60 }, { InvItemId_GasolineTank, 1 } };
    int i, k, gun, own = 0;
    if (!g_optCheat || g_SysWork.sysState != SysState_Gameplay || (g_SysWork.sysFlags & SysFlag_DemoActive)) return;
    if ((g_optCheat & 1) && g_SavegamePtr->mapIdx != MapIdx_MAP0_S00 && PLAYER_CHARA().health > Q12(0.0f)) PLAYER_CHARA().health = Q12(100.0f);
    if (g_optCheat & 4) PLAYER_PROPS().exhaustionTimer = Q12(0.0f);
    if (g_optCheat & 16) g_SavegamePtr->paperMapFlags[0] |= 0x00FFFFFE;
    gun = g_SavegamePtr->equippedWeapon;
    if ((g_optCheat & 2) && gun >= InvItemId_Handgun && gun <= InvItemId_Shotgun && (u32)PLAYER_COMBAT().weaponInventoryIdx < INV_ITEM_COUNT_MAX && g_SavegamePtr->items[PLAYER_COMBAT().weaponInventoryIdx].id == gun)
        PLAYER_COMBAT().currentWeaponAmmo = g_SavegamePtr->items[PLAYER_COMBAT().weaponInventoryIdx].count = gun == InvItemId_Handgun ? 15 : 6;
    if ((g_optCheat & 8) && !(g_TickCount & 15))
    {
        for (i = 0; i < INV_ITEM_COUNT_MAX; i++) if (g_SavegamePtr->items[i].id == InvItemId_Handgun) own = 1;
        for (k = 0; own && k < 14 && g_SavegamePtr->invSlotCount < INV_ITEM_COUNT_MAX; k++)
        {
            for (i = 0; i < INV_ITEM_COUNT_MAX && g_SavegamePtr->items[i].id != GIVE[k][0]; i++);
            if (i < INV_ITEM_COUNT_MAX) continue;
            for (i = 0; i < INV_ITEM_COUNT_MAX && g_SavegamePtr->items[i].id != (u8)InvItemId_Empty; i++);
            if (i == INV_ITEM_COUNT_MAX) break;
            g_SavegamePtr->items[i].id = GIVE[k][0]; g_SavegamePtr->items[i].count = GIVE[k][1]; g_SavegamePtr->invSlotCount = func_8004F190(g_SavegamePtr);
        }
    }
}

'''
P={
# a weapon that is already there (cheat): only its ammunition
'src/bodyprog/items/item_screens_3.c':[('    g_SavegamePtr->items[g_SavegamePtr->invSlotCount].id    = itemId;','    if (itemId >= InvItemId_KitchenKnife && itemId <= InvItemId_HyperBlaster) { int i_; for (i_ = 0; i_ < INV_ITEM_COUNT_MAX; i_++) if (g_SavegamePtr->items[i_].id == itemId) { if (itemId < InvItemId_Handgun || itemId > InvItemId_Shotgun) return; itemId += InvItemId_HandgunBullets - InvItemId_Handgun; break; } }\n    g_SavegamePtr->items[g_SavegamePtr->invSlotCount].id    = itemId;')],
# a smaller 3D picture (gpu.c, lowBegin): the first list of the game itself, when the world is in it and no full-screen image; texts are in the second list and stay sharp
'src/bodyprog/sys/game_main.c':[('    while (true)\n    {\n        g_TickCount++;','    while (true)\n    {\n        { extern void popup_poll(int, int, int); popup_poll(g_GameWork.gameState, g_SavegamePtr->mapIdx, g_SavegamePtr->paperMapIdx); }      /* save states */\n        g_TickCount++;'),('        GsDrawOt(&g_OrderingTable0[g_ActiveBufferIdx]);\n        GsDrawOt(&g_OrderingTable2[g_ActiveBufferIdx]);','        { extern void gpu_low(int); gpu_low(g_GameWork.gameState == GameState_InGame); GsDrawOt(&g_OrderingTable0[g_ActiveBufferIdx]); gpu_low(-1); }\n        GsDrawOt(&g_OrderingTable2[g_ActiveBufferIdx]);')],
'src/bodyprog/screen/background.c':[('    ot          = (GsOT*)&g_OtTags1[g_ActiveBufferIdx][ORDERING_TABLE_SIZE - 1];','    { extern int g_lowFlat; g_lowFlat = 1; }\n    ot          = (GsOT*)&g_OtTags1[g_ActiveBufferIdx][ORDERING_TABLE_SIZE - 1];'),('    poly = (POLY_FT4*)GsOUT_PACKET_P;\n\n    for (i = 0; i < 3; i++)','    { extern int g_lowFlat; g_lowFlat = 1; }\n    poly = (POLY_FT4*)GsOUT_PACKET_P;\n\n    for (i = 0; i < 3; i++)',2)],
# numbers that do not fit in 32 bits: the console's compiler wrapped them, ours leaves anything (the monster of the cafe was gone after CONTINUE); pc/fcast.py finds them
'src/maps/map0_s01/map0_s01_events.c':[('Q12(1048566.0f)', 'Q12(-10.0f)')],
'src/maps/map1_s02/map1_s02_anim_info.c':[('Q12(1048564.0f)', 'Q12(-12.0f)'),('Q12(1048568.0f)', 'Q12(-8.0f)')],
# a trace that could not be set up: the original reads its length through an unset pointer (harmless on the console, a crash here)
'src/bodyprog/collision/ray.c':[('    s_RayQuery* query;\n','    s_RayQuery* query = g_RayQueryCache;\n',2),('    s_RayQuery*      query;\n','    s_RayQuery*      query = g_RayQueryCache;\n',2)],
# the light on the snow: &sp10 + 32 bytes is sp30 on the console; elsewhere it read whatever lay there and could go round for ever (froze in the dark alley)
'src/maps/common/particles/particle.c':[('dVecPtr[i + 8]','sp30[i]',4),('        dVecPtr = (DVECTOR*)&sp10;\n','        int n_ = 0;\n'),('        while ((ptr[ptr[j].field_5].field_0.vx','        while (n_++ < 9 && (ptr[ptr[j].field_5].field_0.vx'),('        while ((ptr[j].field_0.vx - ptr[ptr[j].field_4]','        while (n_++ < 9 && (ptr[j].field_0.vx - ptr[ptr[j].field_4]'),('        ptr[i].field_7 = j;\n','        ptr[i].field_7 = j; n_ = 0;\n')],
'src/bodyprog/gfx/bodyprog_80056D8C.c':[('void Gfx_MeshDraw(',FOGDEF+'void Gfx_MeshDraw('),('    temp_v1 = 0x79C << (otShift','    { extern int g_lowWorld; g_lowWorld = 1; }\n    temp_v1 = 0x79C << (otShift'),
  ('*(s32*)&poly3->x0 = temp_a2_2;',FOGUSE%dict(i=' '*20,l=1,q='poly1')+'*(s32*)&poly3->x0 = temp_a2_2;'),
  ('*(s32*)&poly3->x0 = temp_a2_6;',FOGUSE%dict(i=' '*16,l=0,q='poly2')+'*(s32*)&poly3->x0 = temp_a2_6;')],
'src/bodyprog/chara/anim.c':[('activeBoneFlags & (1 << boneIdx)','activeBoneFlags & (1 << (boneIdx & 31))')],            # characters with more than 32 bones: the console's shifts go round, the ARM's do not
'src/bodyprog/gfx/texture_utils.c':[('    char filenameCpy[12];','    char filenameCpy[16];')],            # 8 letters, ".TIM" and the 0
# relied on how the console's compiler lays out the stack: &sp18[n * 16] + 32 is &sp38[n]
'src/maps/common/characters/split_head.c':[('(s_sharedFunc_800D4594_1_s05*)(&sp18[i * 16] + 32)','&sp38[i]',2),('(s_sharedFunc_800D4594_1_s05*)(&sp18[k * 16] + 32)','&sp38[k]',2),('bonesPos0[unkIdx + 4].vy','bonesPos1[unkIdx].vy')],
# items without a model (nothing is drawn on the console: address 0 says 0 polygons), and a character of which no animation is loaded (address 6 holds 90)
'src/bodyprog/items/camera.c':[('    MATRIX mat;\n\n    mat.t[0] = itemCoord->coord.t[0];','    MATRIX mat;\n\n    if ((unsigned)itemRot < 4096) return;\n    mat.t[0] = itemCoord->coord.t[0];'),('    s32    j;\n\n    Vw_CoordToWorldAndViewMatrices(obj->coord2','    s32    j;\n\n    if (obj->coord2 == NULL) return;\n    Vw_CoordToWorldAndViewMatrices(obj->coord2')],
'src/bodyprog/game_boot/chara_anim.c':[('boneCount        = g_CharaModelAnimsData[animDataIdx - 1].activeAnmHdr->boneCount;','boneCount        = g_CharaModelAnimsData[animDataIdx - 1].activeAnmHdr ? g_CharaModelAnimsData[animDataIdx - 1].activeAnmHdr->boneCount : 90;')],
# the result of the ray is larger than sp10 and ran on into sp20 (sp20.vx = its field `character`)
'src/bodyprog/collision/los.c':[('    VECTOR3 sp10;\n    VECTOR3 sp20;\n','    s_RayTrace sp10;\n'),('sp20.vx != Q12(0.0f)','sp10.character != NULL')],
'src/bodyprog/view/vw_calc.c':[('"mfc2    $v0, $19;"\n        "nop;"\n        "sra     $v0, $v0, 2;" ::: "$12", "$13", "$14");','"mfc2    %0, $19;"\n        "nop;"\n        "sra     %0, %0, 2;" : "=r"(ret) :: "$12", "$13", "$14");\n    return ret;')],   # it left its result in a register
'src/bodyprog/text/text_draw.c':[('(val / ATLAS_COLUMN_COUNT) >> 32','val / ATLAS_COLUMN_COUNT')],
'src/maps/common/characters/groaner.c':[('    sharedData_800EEE14_2_s00[groaner->model.controlState](groaner);','    if (groaner->model.controlState) sharedData_800EEE14_2_s00[groaner->model.controlState](groaner);')],   # one that is not awake has no function (address 0)
'src/bodyprog/game_boot/load_screen.c':[('static void Math_MatrixTransform(','void Math_MatrixTransform(')],   # the maps call it too
# tests (and nothing else): hle_goto() can ask for another map or for things to carry
'src/bodyprog/events/game_sys_states.c':[('void GameState_InGame_Update(void) // 0x80038BD4\n{\n    s_SubCharacter* player;\n',CHEATS+'void GameState_InGame_Update(void) // 0x80038BD4\n{\n    s_SubCharacter* player;\n\n    hle_cheats();\n'),('    Demo_DemoRandSeedBackup();\n\n    switch (g_GameWork.gameStateSteps[0])','    { extern int hle_unpause; if (hle_unpause && g_SysWork.sysState == SysState_GamePaused) SysWork_StateSetNext(SysState_Gameplay); }\n    { extern int hle_goto(int *); int g_[4], k_ = hle_goto(g_); if (k_ == 2) { if (g_[0] < 0) PLAYER_CHARA().health = Q12(100.0f); else Inventory_AddSpecialItem(g_[0], g_[1]); } if (k_ == 4) Savegame_EventFlagSet(g_[0]); if (k_ == 3 && g_SysWork.sysState == SysState_Gameplay) SysWork_StateSetNext(g_[0]); if (k_ == 1 && g_SysWork.sysState == SysState_Gameplay) { *(int *)&g_MapPoint = g_[1]; ((int *)&g_MapPoint)[1] = g_[2]; g_MapPoint.positionZ = g_[3]; g_SysWork.sfxPairIdx = 0; g_SysWork.loadingScreenIdx = 0; g_SysWork.areaTransitionFlags = 0; g_SysWork.processFlags = ProcessFlag_OverlayTransition; g_SavegamePtr->mapIdx = g_[0]; GameBoot_MapLoad(g_[0]); g_SysWork.sysFlags |= SysFlag_SetCameraRail; g_SysWork.bgmStatusFlags |= BgmStatusFlag_Pause; Game_StateSetNext(GameState_MainLoadScreen); Screen_BackgroundMotionBlur(SyncMode_Immediate); return; } }\n    Demo_DemoRandSeedBackup();\n\n    switch (g_GameWork.gameStateSteps[0])')],
'src/bodyprog/items/utils.c':[('Q12((290.0f * 60.0f) * 60.0f)','4276224000u'),('Q12((130.0f * 60.0f) * 60.0f)','1916928000u')],   # too big for a signed number: clang takes the whole function away
'src/main/main.c':[('Fs_DecryptOverlay(g_OvlBodyprog, FS_BUFFER_0, Fs_GetFileSize(FILE_1ST_BODYPROG_BIN));',''),('Fs_DecryptOverlay(g_OvlDynamic, FS_BUFFER_1, Fs_GetFileSize(FILE_1ST_B_KONAMI_BIN));','')],   # that code is in here
'include/bodyprog/screen/data.h':[('struct _VC_ROAD_DATA;\n','#include "bodyprog/view/structs.h"\n')],
# every map has its own header; the engine looks at the one of the loaded map
'include/bodyprog/bodyprog.h':[('extern const s_MapOverlayHdr g_MapOverlayHdr;','#ifdef OVL_MAP\nextern s_MapOverlayHdr g_MapOverlayHdr;\n#else\nextern s_MapOverlayHdr *g_mapHdr;\n#define g_MapOverlayHdr (*g_mapHdr)\n#endif')],
'include/decomp/common.h':[('#define PAD_RODATA()','extern void *memcpy(void *, const void *, unsigned);\n#define PAD_RODATA()')],
'include/psyq/memory.h':[('extern void *memcpy (/*  unsigned char *, unsigned char *, int  */); ','extern void *memcpy(void *, const void *, unsigned);\n')],
'include/bodyprog/world/effects.h':[('void func_8003FE04(const s_WorldEnvPreset* preset0,','void func_8003FE04(s_WorldEnvPreset* preset0,')],
'src/bodyprog/events/title.c':[('s8* s0 = 0x801E2432;','s8* s0 = (s8*)RAM(0x1E2432);'),('        func_8003B560();','        ;')],
'src/bodyprog/world/effects.c':[('g_WorldGfxWork.mapInfo->waterZones);','g_WorldGfxWork.mapInfo ? g_WorldGfxWork.mapInfo->waterZones : NULL);'),('void func_8003FE04(const s_WorldEnvPreset* preset0,','void func_8003FE04(s_WorldEnvPreset* preset0,')],
'src/bodyprog/player/player_control.c':[('        if (player->health < Q12(0.0f))\n        {\n            player->health = NO_VALUE;','        { extern int g_optCheat; if ((g_optCheat & 1) && g_SavegamePtr->mapIdx != MapIdx_MAP0_S00) player->health = Q12(100.0f); }\n        if (player->health < Q12(0.0f))\n        {\n            player->health = NO_VALUE;'),('#define MOVE_DIST_MAX            Q12(1000000.0f)', '#define MOVE_DIST_MAX            ((s32)0xF4240000)'),('if ((*models) != NULL)','if (0)'),('const s_AnimInfo* const D_800297B8 =','const s_AnimInfo* D_800297B8 ='),
  # what the function inside Player_UpperBodyMainUpdate shares with it
  ('    s32        enemyAttackedIdx;\n    s16        sp20;','    s16        sp20;'),('    static s32 D_800C44D0;\n    static s32 D_800C44D4;\n',''),
  ('bool Player_UpperBodyMainUpdate(s_SubCharacter* player, s_PlayerExtra* extra) // 0x80075504','static s32 enemyAttackedIdx; static s32 D_800C44D0; static s32 D_800C44D4; static s_SubCharacter* up_player; static s_PlayerExtra* up_extra;\n\nbool Player_UpperBodyMainUpdate(s_SubCharacter* player, s_PlayerExtra* extra) // 0x80075504'),
  ('if (Player_CombatAnimUpdate())','if (up_player = player, up_extra = extra, Player_CombatAnimUpdate())')],
'src/bodyprog/events/npc_main.c':[('    /** @brief Close NPC info for radio interference. */\n    typedef struct _CloseNpcInfo\n    {\n        /* 0x0 */ s8      bitIdx;\n                  // 3 bytes of padding.\n        /* 0x4 */ s32     distanceToNpc; /** Squared integer. */\n        /* 0x8 */ VECTOR3 position;      /** Q19.12 */\n    } s_CloseNpcInfo;\n\n',''),('    s_CloseNpcInfo  closestNpcInfos[3];\n    u32             idxBits;\n',''),('void Game_NpcUpdate(void)','typedef struct { s8 bitIdx; s32 distanceToNpc; VECTOR3 position; } s_CloseNpcInfo;\nstatic s_CloseNpcInfo closestNpcInfos[3]; static u32 idxBits;\n\nvoid Game_NpcUpdate(void)')],
}
def addr(t):                                        # fixed places in the console's memory become places in ours
    t=re.sub(r'\(((?:[us]_?(?:8|16|32|long)|char|void|\w+_t|s_\w+|GsOT_TAG|PACKET)\s*\*)\)\s*0x80([01][0-9A-Fa-f]{5})\b',r'(\1)RAM(0x\2)',t)
    t=re.sub(r'const s_MapOverlayHdr\s+g_MapOverlayHdr\s*=','s_MapOverlayHdr g_MapOverlayHdr =',t)
    t=re.sub(r'(?m)^((?:extern )?)const ((?:S?VECTOR3?|RECT|s_FsImageDesc|s_800CB69C)\s+\w+\s*[=;])',r'\1\2',t)
    return t.replace('((void*)0x1F800000)','((void*)g_scratch)')
def apply(q,t,used):
    if not q.startswith('include/psyq'):t=addr(t)
    if q=='src/bodyprog/player/player_control.c':   # Q12 squares; the assembler takes the registers of its arguments for granted
        a=t.index('    __asm__ volatile(\n        "mult %0, %0\\n"\n        "mflo $4');b=t.index('    return v0 + y + z;',a)
        t=t[:a]+'    v0 = (s32)(((s64)x * x) >> 12); y = (s32)(((s64)y * y) >> 12); z = (s32)(((s64)z * z) >> 12);\n\n'+t[b:]
    for i,(a,b,*m) in enumerate(P.get(q,[])):              # (old, new[, number of places])
        if t.count(a)!=(m or [1])[0]:raise SystemExit('%s: change %d fits %d times'%(q,i,t.count(a)))
        t=t.replace(a,b)
    if q in P:used.add(q)
    if q=='src/bodyprog/player/player_control.c':
        a=t.index('    bool Player_CombatAnimUpdate(void)');b=brace(t,t.index('{',a));t=t[:a]+re.sub(r'(?<![.>])\b(player|extra)\b',r'up_\1',t[a:b])+t[b:]
    if q.endswith('.c') or q.startswith('include/maps/common/shared'):t=lift(t)
    if q.endswith('.c') and q[:12]!='src/maps/com':t=forward(t)
    return t
def brace(t,i):                                     # t[i]=='{': the place after its '}'
    d=0
    for m in re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*.*?\*/|[{}]',re.S).finditer(t,i):
        d+={'{':1,'}':-1}.get(m.group(),0)
        if d==0:return m.end()
FUN=re.compile(r'(?m)^(?:(?:static|inline|const|unsigned|struct|void|bool|[a-z]\w*|[A-Z]\w*|q\d+_\d+)[ *]+)+\*?(\w+)\(([^;{}]*)\)[^;{}]*\n\{')
NEST=re.compile(r'(?m)^    ((?:static )?(?:void|bool|s32|u32|q\d+_\d+) \*?\w+\([^;{}=]*\)[^;{}()]*)\n    \{')
def lift(t):                                        # functions inside functions (GCC only) go before the one they are in
    at=0
    while 1:
        m=NEST.search(t,at)
        if not m:return t
        o=[f for f in FUN.finditer(t,0,m.start()) if brace(t,f.end()-1)>m.start()]
        if not o:at=m.end();continue
        o=o[-1].start();e=brace(t,m.end()-1);b=t[m.start():e]
        if not b.lstrip().startswith('static'):b='    static '+b.lstrip()
        t=t[:o]+b+'\n\n'+t[o:m.start()]+t[e:]
def forward(t):                                     # functions used before they are declared: the first use is told about them
    defs=[(m.group(1),m) for m in FUN.finditer(t)];ins={}
    for n,m in defs:
        u=re.search(r'\b%s\b'%n,t)
        if u.start()>=m.start():continue
        l=t.rfind('\n',0,u.start())+1
        if re.match(r'[A-Za-z_][\w ]*[ *]%s\s*\('%n,t[l:]):continue               # declared
        f=[x for x in defs if x[1].start()<u.start()]
        if not f:continue
        ins.setdefault(f[-1][1].start(),[]).append(re.sub(r'\s*//.*','',t[m.start():m.end()-1]).strip()+';\n')
    for k in sorted(ins,reverse=True):t=t[:k]+''.join(ins[k])+'\n'+t[k:]
    return t
def post(u,t):return t
