//==============================================================================
//
//  LocalCoop.hpp
//
//  EXPERIMENTAL - two local players in the campaign (split-screen co-op).
//
//  This is compiled in only when A51_LOCAL_COOP is defined (CMake option
//  A51_LOCAL_COOP).  Even then it does nothing unless the environment variable
//  A51_LOCAL_COOP is set to 2 before the game starts.  With the option off,
//  every function here is a constant and the game builds and behaves exactly
//  like the unpatched source.
//
//  Stage 1 scope: two players in the same campaign world, one pad each, the
//  engine's own horizontal split-screen.  Enemy targeting, triggers, cinematics
//  and checkpoints are NOT generalised yet.  See games/area-51-2005/NOTES.md in
//  the coop-anything hub for what is known and unknown.
//
//==============================================================================

#ifndef LOCAL_COOP_HPP
#define LOCAL_COOP_HPP

#include "x_files.hpp"

#ifdef A51_LOCAL_COOP

#include <stdio.h>
#include <stdarg.h>

const s32 LOCAL_COOP_MAX_PLAYERS = 4;     // 4-player line: 2, 3 or 4 local players

//------------------------------------------------------------------------------
//  Number of local campaign players asked for: 1 (default), or 2 to 4 in co-op.
//  Start value from the environment variable A51_LOCAL_COOP (2, 3 or 4; used by the tests).
//------------------------------------------------------------------------------

inline s32& LocalCoop_PlayerCountRef( void )
{
    static s32 s_Count = 0;

    if( s_Count == 0 )
    {
        const char* pValue = x_getenv( "A51_LOCAL_COOP" );
        s_Count = ( pValue && (pValue[0] >= '2') && (pValue[0] <= '0' + LOCAL_COOP_MAX_PLAYERS) && (pValue[1] == 0) )
                  ? (s32)(pValue[0] - '0') : 1;
    }

    return s_Count;
}

inline s32 LocalCoop_PlayerCount( void )
{
    return LocalCoop_PlayerCountRef();
}

//  The main menu chooses: "Single Player" sets 1, "Splitscreen Co-op" 2 to 4
//  (the environment variable is only the start value, used by the tests).
inline void LocalCoop_ApplyInputSettings( void );     // below: keyboard/mouse and input map

inline void LocalCoop_SetPlayerCount( s32 Count )
{
    LocalCoop_PlayerCountRef() = ( (Count >= 2) && (Count <= LOCAL_COOP_MAX_PLAYERS) ) ? Count : 1;
    LocalCoop_ApplyInputSettings();
}

//------------------------------------------------------------------------------
//  Co-op settings.
//    Controllers: swapped or not.  Changed in the pause menu ("Co-op"), kept
//    in the file a51_coop.cfg next to the game.  The environment variable
//    A51_COOP_SWAP_PADS=0/1 (tests) overrides the file at start-up.
//    Bodies: each player's multiplayer avatar skin (0..11: 0-3 hazmat, 4-7
//    special forces, 8-11 technician; the 12-15 grey aliens are not offered) comes from that player's
//    profile (saved with it).  A51_COOP_SKIN_P1/P2 (tests) override it.
//------------------------------------------------------------------------------

#define LOCAL_COOP_CONFIG_FILE "a51_coop.cfg"

//  The splitscreen co-op saves: two profiles of their own, never shared with
//  single player (profile names are at most 15 characters).  Player 1's holds
//  the co-op campaign progress and player 1's settings; player 2's holds
//  player 2's settings and body.
#define LOCAL_COOP_PROFILE_P1  "Splitscreen P1"
#define LOCAL_COOP_PROFILE_P2  "Splitscreen P2"
#define LOCAL_COOP_PROFILE_P3  "Splitscreen P3"
#define LOCAL_COOP_PROFILE_P4  "Splitscreen P4"

//  The co-op profile of local player Slot (0 = player 1).
inline const char* LocalCoop_ProfileName( s32 Slot )
{
    static const char* const s_Names[4] = { LOCAL_COOP_PROFILE_P1, LOCAL_COOP_PROFILE_P2,
                                            LOCAL_COOP_PROFILE_P3, LOCAL_COOP_PROFILE_P4 };
    return s_Names[ (Slot < 0) ? 0 : ((Slot > 3) ? 3 : Slot) ];
}

inline s32& LocalCoop_SwapState( void )
{
    static s32 s_Swap = -1;
    return s_Swap;
}

inline xbool LocalCoop_SwapPads( void )
{
    s32& Swap = LocalCoop_SwapState();

    if( Swap == -1 )
    {
        Swap = 0;

        FILE* pFile = fopen( LOCAL_COOP_CONFIG_FILE, "r" );
        if( pFile )
        {
            char Line[64];
            while( fgets( Line, sizeof(Line), pFile ) )
            {
                if( x_strncmp( Line, "swap_pads=1", 11 ) == 0 )
                    Swap = 1;
            }
            fclose( pFile );
        }

        const char* pValue = x_getenv( "A51_COOP_SWAP_PADS" );
        if( pValue && ((pValue[0] == '0') || (pValue[0] == '1')) && (pValue[1] == 0) )
            Swap = pValue[0] - '0';
    }

    return (Swap == 1);
}

inline void LocalCoop_SetSwapPads( xbool bSwap )
{
    LocalCoop_SwapState() = bSwap ? 1 : 0;

    // Keep the file's other settings (downed/revive tuning).
    char Keep[1024];
    s32  nKeep = 0;
    Keep[0] = 0;
    FILE* pIn = fopen( LOCAL_COOP_CONFIG_FILE, "r" );
    if( pIn )
    {
        char Line[128];
        while( fgets( Line, sizeof(Line), pIn ) )
        {
            if( x_strncmp( Line, "swap_pads=", 10 ) == 0 )
                continue;
            s32 Len = x_strlen( Line );
            if( nKeep + Len < (s32)sizeof(Keep) - 1 )
            {
                x_strcpy( Keep + nKeep, Line );
                nKeep += Len;
            }
        }
        fclose( pIn );
    }

    FILE* pFile = fopen( LOCAL_COOP_CONFIG_FILE, "w" );
    if( pFile )
    {
        fprintf( pFile, "swap_pads=%d\n", bSwap ? 1 : 0 );
        if( nKeep > 0 )
            fputs( Keep, pFile );
        fclose( pFile );
    }
}

//------------------------------------------------------------------------------
//  Input map: which input device drives which local player.  -1 = automatic:
//  player N on device N, with the 2-player swap (swap_pads) for players 1 and 2.
//  Set by the players and inputs screen (any device to any player).
//------------------------------------------------------------------------------

inline s32* LocalCoop_InputMap( void )
{
    static s32 s_Map[LOCAL_COOP_MAX_PLAYERS] = { -1, -1, -1, -1 };
    return s_Map;
}

inline s32 LocalCoop_DeviceForSlot( s32 Slot )
{
    if( (Slot < 0) || (Slot >= LOCAL_COOP_MAX_PLAYERS) )
        return 0;
    const s32 Mapped = LocalCoop_InputMap()[Slot];
    if( Mapped >= 0 )
        return Mapped;
    if( (Slot < 2) && (LocalCoop_PlayerCountRef() == 2) && LocalCoop_SwapPads() )
        return 1 - Slot;
    return Slot;
}

//  A number from a51_coop.cfg ("key=value" lines), or Default.  The environment
//  variable pEnv (tests) wins over the file.
inline f32 LocalCoop_ConfigF32( const char* pKey, const char* pEnv, f32 Default )
{
    f32 Value = Default;
    FILE* pFile = fopen( LOCAL_COOP_CONFIG_FILE, "r" );
    if( pFile )
    {
        char Line[128];
        const s32 KeyLen = x_strlen( pKey );
        while( fgets( Line, sizeof(Line), pFile ) )
        {
            if( (x_strncmp( Line, pKey, KeyLen ) == 0) && (Line[KeyLen] == '=') )
                Value = (f32)x_atof( Line + KeyLen + 1 );
        }
        fclose( pFile );
    }
    const char* pValue = pEnv ? x_getenv( pEnv ) : NULL;
    if( pValue && pValue[0] )
        Value = (f32)x_atof( pValue );
    return Value;
}

//  Write one "key=value" line to a51_coop.cfg, keeping every other line (Co-op Settings menu).
inline void LocalCoop_SetConfigValue( const char* pKey, s32 Value )
{
    char Keep[2048];
    s32  nKeep = 0;
    Keep[0] = 0;
    const s32 KeyLen = x_strlen( pKey );
    FILE* pIn = fopen( LOCAL_COOP_CONFIG_FILE, "r" );
    if( pIn )
    {
        char Line[128];
        while( fgets( Line, sizeof(Line), pIn ) )
        {
            if( (x_strncmp( Line, pKey, KeyLen ) == 0) && (Line[KeyLen] == '=') )
                continue;
            s32 Len = x_strlen( Line );
            if( (Len > 0) && (Line[Len - 1] != '\n') && (Len < (s32)sizeof(Line) - 1) )
            {
                Line[Len++] = '\n';       // the last line had no line end
                Line[Len]   = 0;
            }
            if( nKeep + Len < (s32)sizeof(Keep) - 1 )
            {
                x_strcpy( Keep + nKeep, Line );
                nKeep += Len;
            }
        }
        fclose( pIn );
    }

    FILE* pFile = fopen( LOCAL_COOP_CONFIG_FILE, "w" );
    if( pFile )
    {
        if( nKeep > 0 )
            fputs( Keep, pFile );
        fprintf( pFile, "%s=%d\n", pKey, (int)Value );
        fclose( pFile );
    }
}

//  Difficulty of Splitscreen Co-op = how long enemies and bosses last against the players.
//  Easy 100% (as in single player), Normal 150% (the default), Hard 200%.
enum { LOCAL_COOP_DIFFICULTY_COUNT = 3 };
inline s32 LocalCoop_DifficultyPercent( s32 Level )
{
    static const s32 s_Pct[LOCAL_COOP_DIFFICULTY_COUNT] = { 100, 150, 200 };
    return s_Pct[ (Level < 0) ? 0 : ((Level >= LOCAL_COOP_DIFFICULTY_COUNT) ? LOCAL_COOP_DIFFICULTY_COUNT - 1 : Level) ];
}
inline const char* LocalCoop_DifficultyName( s32 Level )
{
    static const char* const s_Name[LOCAL_COOP_DIFFICULTY_COUNT] = { "Easy", "Normal", "Hard" };
    return ((Level >= 0) && (Level < LOCAL_COOP_DIFFICULTY_COUNT)) ? s_Name[Level] : "Custom";
}
//  The level whose percentage this is, or -1 for a value set by hand in the file.
inline s32 LocalCoop_DifficultyOf( f32 EnemyHealthPct )
{
    for( s32 i = 0; i < LOCAL_COOP_DIFFICULTY_COUNT; i++ )
        if( x_abs( EnemyHealthPct - (f32)LocalCoop_DifficultyPercent( i ) ) < 0.5f )
            return i;
    return -1;
}

//  Downed / revive rules (owner's brief): 25 s to bleed out, 4 s to revive,
//  back up with 35% health.  downed=0 in a51_coop.cfg turns it off (shared fate).
struct local_coop_revive_rules
{
    xbool   bEnabled;
    f32     BleedoutSec;
    f32     ReviveSec;
    f32     ReviveHealthPct;
    f32     ReviveRange;        // cm
    f32     MutantDamagePct;    // damage a mutated player takes, percent (owner: 50)
    f32     EnemyHealthPct;     // enemies' and bosses' effective health against players, percent (owner: 150)

    // Realistic Co-op (owner 2026-12-04): the Campaign Difficulty after Hard.  Stored as
    // realistic_coop=1 next to the profile's Medium; see LocalCoop_IsRealistic.
    xbool   bRealistic;
    f32     RealisticExtraPct;      // extra enemies per spawn for each player beyond the first, percent (100)
    f32     RealisticMaxExtras;     // extra enemies alive at once for each player beyond the first (8)
    f32     BossHealthPerPlayerPct; // boss health: 100 + this for each player, percent (50)
    f32     BossDamagePct;          // damage a boss does to the players, percent (150)
};

//  Set when a setting changed in the menu: the rules are read again from the file.
inline xbool& LocalCoop_RulesRead( void )
{
    static xbool s_bRead = FALSE;
    return s_bRead;
}

inline void LocalCoop_ReloadRules( void )
{
    LocalCoop_RulesRead() = FALSE;
}

inline const local_coop_revive_rules& LocalCoop_ReviveRules( void )
{
    static local_coop_revive_rules s_Rules;
    xbool& s_bRead = LocalCoop_RulesRead();
    if( !s_bRead )
    {
        s_bRead = TRUE;
        s_Rules.bEnabled        = LocalCoop_ConfigF32( "downed",               "A51_COOP_DOWNED",          1.0f  ) != 0.0f;
        s_Rules.BleedoutSec     = LocalCoop_ConfigF32( "bleedout_seconds",     "A51_COOP_BLEEDOUT",        25.0f );
        s_Rules.ReviveSec       = LocalCoop_ConfigF32( "revive_seconds",       "A51_COOP_REVIVE_TIME",     4.0f  );
        s_Rules.ReviveHealthPct = LocalCoop_ConfigF32( "revive_health_percent","A51_COOP_REVIVE_HEALTH",   35.0f );
        s_Rules.ReviveRange     = LocalCoop_ConfigF32( "revive_range_cm",      "A51_COOP_REVIVE_RANGE",    200.0f );
        s_Rules.MutantDamagePct = LocalCoop_ConfigF32( "mutant_damage_percent","A51_COOP_MUTANT_DAMAGE",   50.0f );
        s_Rules.EnemyHealthPct  = LocalCoop_ConfigF32( "enemy_health_percent", "A51_COOP_ENEMY_HEALTH",    150.0f );
        s_Rules.bRealistic             = LocalCoop_ConfigF32( "realistic_coop",              "A51_COOP_REALISTIC",           0.0f   ) != 0.0f;
        s_Rules.RealisticExtraPct      = LocalCoop_ConfigF32( "realistic_extra_percent",     "A51_COOP_REALISTIC_EXTRA",     100.0f );
        s_Rules.RealisticMaxExtras     = LocalCoop_ConfigF32( "realistic_max_extra_alive",   "A51_COOP_REALISTIC_MAX",       8.0f   );
        s_Rules.BossHealthPerPlayerPct = LocalCoop_ConfigF32( "realistic_boss_health_percent","A51_COOP_REALISTIC_BOSS_HP",  50.0f  );
        s_Rules.BossDamagePct          = LocalCoop_ConfigF32( "realistic_boss_damage_percent","A51_COOP_REALISTIC_BOSS_DMG", 150.0f );
        s_Rules.RealisticExtraPct      = x_max( 0.0f, x_min( 300.0f, s_Rules.RealisticExtraPct ) );
        s_Rules.RealisticMaxExtras     = x_max( 0.0f, x_min( 20.0f,  s_Rules.RealisticMaxExtras ) );
        s_Rules.BossHealthPerPlayerPct = x_max( 0.0f, x_min( 500.0f, s_Rules.BossHealthPerPlayerPct ) );
        s_Rules.BossDamagePct          = x_max( 25.0f, x_min( 500.0f, s_Rules.BossDamagePct ) );
        if( s_Rules.EnemyHealthPct < 25.0f )   s_Rules.EnemyHealthPct = 25.0f;
        if( s_Rules.EnemyHealthPct > 1000.0f ) s_Rules.EnemyHealthPct = 1000.0f;
        if( s_Rules.MutantDamagePct < 0.0f )   s_Rules.MutantDamagePct = 0.0f;
        if( s_Rules.MutantDamagePct > 100.0f ) s_Rules.MutantDamagePct = 100.0f;
        if( s_Rules.BleedoutSec < 1.0f )   s_Rules.BleedoutSec = 1.0f;
        if( s_Rules.ReviveSec < 0.1f )     s_Rules.ReviveSec = 0.1f;
        if( s_Rules.ReviveHealthPct < 1.0f )   s_Rules.ReviveHealthPct = 1.0f;
        if( s_Rules.ReviveHealthPct > 100.0f ) s_Rules.ReviveHealthPct = 100.0f;
    }
    return s_Rules;
}

//  Enemy and boss health against the players for a number of players (owner, 2026-11-26): the
//  difficulty's value (2 players: Easy 100, Normal 150, Hard 200) plus 25 for each player
//  beyond 2.  3 players: 125 / 175 / 225, 4 players: 150 / 200 / 250.
inline f32 LocalCoop_EnemyHealthPctForPlayers( s32 nPlayers )
{
    const s32 Extra = (nPlayers > 2) ? (nPlayers - 2) : 0;
    return LocalCoop_ReviveRules().EnemyHealthPct + 25.0f * (f32)Extra;
}

//------------------------------------------------------------------------------
//  Realistic Co-op (owner 2026-12-04): the Campaign Difficulty after Hard.  It replaces both
//  difficulties: the game's own runs as Medium (players take and deal 100% damage, Medium
//  ammo and drops), enemies have 100% health whatever the player count, bosses get +50%
//  health for each player and deal 50% more damage, and enemies that come from the levels'
//  spawns come with extra copies for each player beyond the first (LocalCoop_RealisticOnSpawn).
//  Stored as realistic_coop=1 in a51_coop.cfg; it counts only while the campaign profile is on
//  Medium, so a save on Easy or Hard keeps its own difficulty.
//------------------------------------------------------------------------------
inline xbool LocalCoop_IsRealistic( void )
{
    extern s32 g_Difficulty;
    return LocalCoop_ReviveRules().bRealistic && ( g_Difficulty == 1 );
}

//  Health against the players, percent, for an enemy (bBoss: a boss) with nPlayers players.
inline f32 LocalCoop_HealthPctFor( xbool bBoss, s32 nPlayers )
{
    if( !LocalCoop_IsRealistic() )
        return LocalCoop_EnemyHealthPctForPlayers( nPlayers );
    if( !bBoss )
        return 100.0f;
    return 100.0f + LocalCoop_ReviveRules().BossHealthPerPlayerPct * (f32)nPlayers;
}

//  Bosses (the Theta / mutant tank fights).  Character.cpp.
xbool LocalCoop_IsBossGuid( guid Guid );

//  A level's spawn (Object Spawner, or a trigger's Create Template) just made Created from
//  template TemplateIdx (g_TemplateStringMgr) at Pos: in Realistic Co-op its copies come out of
//  that spot (enemies placed in the map use their place).  logic_Campaign.cpp.
void LocalCoop_RealisticOnSpawn( guid Created, s32 TemplateIdx, const vector3& Pos, const radian3& Rot, u16 Zone1, u16 Zone2 );

//  How many players Splitscreen Co-op starts with (a51_coop.cfg "players", 2 to 4; set by the
//  players and inputs screen).
inline s32 LocalCoop_ChosenPlayerCount( void )
{
    const s32 n = (s32)( LocalCoop_ConfigF32( "players", "A51_COOP_PLAYERS", 2.0f ) + 0.5f );
    return (n < 2) ? 2 : ((n > LOCAL_COOP_MAX_PLAYERS) ? LOCAL_COOP_MAX_PLAYERS : n);
}

//------------------------------------------------------------------------------
//  Inputs (a51_coop.cfg, set by the players and inputs screen):
//    kbm_separate=1   keyboard and mouse are an input of their own (device 0) and the
//                     controllers are devices 1 to 3; 0: keyboard and mouse share device 0
//                     with the first controller (as in the 2-player mod).
//    input_p1..p4     the device of each player, -1 or missing = automatic (player N on device N).
//  Only in co-op; single player always has the normal layout.
//------------------------------------------------------------------------------

void    input_SetPadDeviceOffset    ( s32 Offset );       // xCore/Entropy/e_Input.hpp
s32     input_GetPadDeviceOffset    ( void );

inline xbool LocalCoop_KbmSeparate( void )
{
    return LocalCoop_ConfigF32( "kbm_separate", "A51_COOP_KBM_SEPARATE", 0.0f ) > 0.5f;
}

inline void LocalCoop_ApplyInputSettings( void )
{
    const xbool bCoop = (LocalCoop_PlayerCountRef() > 1);
    input_SetPadDeviceOffset( (bCoop && LocalCoop_KbmSeparate()) ? 1 : 0 );
    static const char* const s_Keys[LOCAL_COOP_MAX_PLAYERS] = { "input_p1", "input_p2", "input_p3", "input_p4" };
    static const char* const s_Env [LOCAL_COOP_MAX_PLAYERS] = { "A51_COOP_INPUT_P1", "A51_COOP_INPUT_P2", "A51_COOP_INPUT_P3", "A51_COOP_INPUT_P4" };
    for( s32 i = 0; i < LOCAL_COOP_MAX_PLAYERS; i++ )
    {
        s32 Device = bCoop ? (s32)x_floor( LocalCoop_ConfigF32( s_Keys[i], s_Env[i], -1.0f ) + 0.5f ) : -1;
        if( (Device < -1) || (Device > 3) )
            Device = -1;
        LocalCoop_InputMap()[i] = Device;
    }
}

//  The skin list of the co-op body choice: "HD Hazmat 1-4" (skin ids 12-15, once the unused Grey
//  aliens) first, then the 12 multiplayer bodies (ids 0-11, unchanged so that saved profiles keep theirs).
//  HD Hazmat 5 (Cole's suit of The Last Stand, the Delta team) is skin id 16, listed after HD Hazmat 4.
//  Online: the network code writes a skin as a ranged value 0..SKIN_END_PLAYERS (15) until it is widened to 16
//  (round 6).  Until then the online lobby calls the list functions with bAllowHD5 = FALSE (16 entries, no id 16)
//  and sends every skin through LocalCoop_SkinOnlineSafe.
inline s32 LocalCoop_SkinListAt( s32 Pos, xbool bAllowHD5 = TRUE )
{
    const s32 N = bAllowHD5 ? 17 : 16;
    Pos = ((Pos % N) + N) % N;
    if( Pos < 4 )  return 12 + Pos;
    if( bAllowHD5 )
    {
        if( Pos == 4 ) return 16;
        return Pos - 5;
    }
    return Pos - 4;
}
inline s32 LocalCoop_SkinListPos( s32 Skin, xbool bAllowHD5 = TRUE )
{
    if( (Skin >= 12) && (Skin <= 15) ) return Skin - 12;
    if( Skin == 16 ) return bAllowHD5 ? 4 : 0;
    return ((Skin >= 0) && (Skin < 12)) ? (Skin + (bAllowHD5 ? 5 : 4)) : (bAllowHD5 ? 5 : 4);
}
//  A skin id that may go over the network while the range is 0..15: HD Hazmat 5 (16) becomes HD Hazmat 2 (13, blue).
inline s32 LocalCoop_SkinOnlineSafe( s32 Skin )
{
    return (Skin == 16) ? 13 : Skin;
}

//  Test override of a player's body, -1 if not set.
inline s32 LocalCoop_SkinOverride( s32 LocalIndex )
{
    const char* pValue = x_getenv( (LocalIndex == 0) ? "A51_COOP_SKIN_P1" : "A51_COOP_SKIN_P2" );
    s32 Value = -1;

    if( pValue && (pValue[0] >= '0') && (pValue[0] <= '9') )
    {
        Value = pValue[0] - '0';
        if( (pValue[1] >= '0') && (pValue[1] <= '9') && (pValue[2] == 0) )
            Value = Value * 10 + (pValue[1] - '0');
        else if( pValue[1] != 0 )
            Value = -1;
    }

    return ((Value >= 0) && (Value <= 16)) ? Value : -1;
}

//------------------------------------------------------------------------------
//  Probe output.  The LOG_* macros are compiled out in this source port and
//  x_DebugMsg is compiled out in retail builds, so the probe appends plain
//  lines to a text file in the working directory.  Used to check, from the
//  outside, that both players exist and move independently.
//------------------------------------------------------------------------------

inline void LocalCoop_Probe( const char* pFormat, ... )
{
    FILE* pFile = fopen( "a51_local_coop_probe.log", "a" );

    if( pFile )
    {
        va_list Args;
        va_start( Args, pFormat );
        vfprintf( pFile, pFormat, Args );
        va_end( Args );

        fputc( '\n', pFile );
        fclose( pFile );
    }
}

#else

const s32 LOCAL_COOP_MAX_PLAYERS = 1;

inline s32 LocalCoop_PlayerCount( void ) { return 1; }
inline void LocalCoop_SetPlayerCount( s32 ) {}
inline xbool LocalCoop_SwapPads( void ) { return FALSE; }
inline s32 LocalCoop_DeviceForSlot( s32 Slot ) { return Slot; }
inline s32 LocalCoop_SkinOverride( s32 ) { return -1; }
inline void LocalCoop_SetSwapPads( xbool ) {}

#endif // A51_LOCAL_COOP

inline xbool LocalCoop_IsActive( void ) { return LocalCoop_PlayerCount() > 1; }

//==============================================================================
#endif // LOCAL_COOP_HPP
//==============================================================================
