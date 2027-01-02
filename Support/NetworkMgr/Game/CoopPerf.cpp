//==============================================================================
//
//  CoopPerf.cpp    (see CoopPerf.hpp)
//
//==============================================================================

#include "Entropy.hpp"
#include "NetworkMgr/Game/CoopPerf.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include <cstdio>
#include <string>
#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"
#include "Objects/object.hpp"
#include "Obj_mgr/obj_mgr.hpp"
#include "Characters/Character.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

extern s32 g_CoopLatePipelines;             // GraphicsPipelineCache.cpp: drawn for the first time, made on the spot

static const char* s_PartName[coop_perf::PARTS] =
{
    "other", "wait", "input", "net", "services", "sound", "physics", "objects", "players", "partners", "characters", "surfaces", "collision",
    "scripts", "coop", "create", "load", "effects", "view1", "view2", "view3", "view4", "submit", "hud", "menu", "present"
};

static const s32    FILE_LIMIT = 2 * 1024 * 1024;

static std::string  s_Text;                 // not written yet
static s32          s_nFrames   = 0;
static f32          s_Sum       = 0.0f;
static f32          s_Worst     = 0.0f;
static s32          s_WorstPart = 0;
static const char*  s_pWorstKind  = NULL;   // the longest frame's slowest kind of object
static f32          s_WorstKindMs = 0.0f;
static f32          s_WorstStepMs = 0.0f;       // the longest event or script action of this second
static char         s_WorstStep[40] = {};
static s32          s_WorstStepID = 0;
static s32          s_nCreated = 0, s_nEnemies = 0, s_nLoaded = 0;     // at this second's start
static f32          s_Usual     = 0.0f;     // ms a frame takes here when all is well
static s32          s_nMenu     = 0;
static s32          s_nViews    = 0;
static f32          s_SinceLine = 0.0f;
static f32          s_SinceFile = 0.0f;
static xbool        s_bWasMenu  = FALSE;
static xbool        s_bWasSlow  = FALSE;
static s32          s_nLate     = 0;
static xtick        s_Last      = 0;
static xtick        s_Before[coop_perf::PARTS];     // at the last frame
static xtick        s_Start [coop_perf::PARTS];     // at this second's start
static u32          s_StartCount[coop_perf::PARTS];

//------------------------------------------------------------------------------

void coop_perf::Flush( void )
{
    s_SinceFile = 0.0f;
    g_Clock.Since = 0;                      // loading isn't counted
    s_Last        = 0;
    if( s_Text.empty() )
        return;
    FILE* pFile = fopen( "a51_frames.log", "a" );
    if( pFile )
    {
        fseek( pFile, 0, SEEK_END );
        if( ftell( pFile ) > FILE_LIMIT )
        {
            fclose( pFile );
            pFile = fopen( "a51_frames.log", "w" );
        }
    }
    if( pFile )
    {
        fwrite( s_Text.c_str(), 1, s_Text.size(), pFile );
        fclose( pFile );
    }
    s_Text.clear();
}

//------------------------------------------------------------------------------

static void StartSecond( void )
{
    for( s32 i = 0; i < coop_perf::PARTS; i++ )
    {
        s_Start[i]      = coop_perf::g_Clock.Time[i];
        s_StartCount[i] = coop_perf::g_Clock.Count[i];
    }
    s_nFrames = s_nMenu = 0;
    s_Sum     = s_Worst = 0.0f;
    s_nLate   = g_CoopLatePipelines;
    s_nCreated = coop_perf::g_Notes.nCreated;
    s_nEnemies = coop_perf::g_Notes.nEnemies;
    s_nLoaded  = coop_perf::g_Notes.nLoaded;
    s_pWorstKind  = NULL;
    s_WorstKindMs = 0.0f;
    s_WorstStepMs = 0.0f;
    coop_perf::g_Notes.LoadMs  = 0.0f;
    coop_perf::g_Notes.Load[0] = 0;
}

static void WriteLine( const char* pWhy )
{
    char Text[256];
    s32  nAll = 0, nActive = 0, nCorpses = 0;
    for( s32 Type = 0; Type < object::TYPE_END_OF_LIST; Type++ )
    {
        slot_id Slot = g_ObjMgr.GetFirst( (object::type)Type );
        if( Slot == SLOT_NULL )
            continue;
        object*     pFirst = g_ObjMgr.GetObjectBySlot( Slot );
        const xbool bChars = pFirst && (pFirst->GetAttrBits() & object::ATTR_CHARACTER_OBJECT);
        if( !bChars && (Type != object::TYPE_CORPSE) )
            continue;
        for( ; Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            if( !bChars )
                nCorpses++;
            else
            {
                nAll++;
                nActive += ((character*)g_ObjMgr.GetObjectBySlot( Slot ))->IsActive() ? 1 : 0;
            }
        }
    }
    s32 Queue = 0, Silent = 0;
    coop_world::PerfInfo( Queue, Silent );
    const f32 Ms = s_Sum / (f32)MAX( 1, s_nFrames );
    x_sprintf( Text, "%s t=%.0f level=%d %s players=%d views=%d menu=%d fps=%.0f ms=%.1f usual=%.1f worst=%.1f(%s) characters=%d/%d bodies=%d queue=%d silent=%d new=%d",
               pWhy, x_GetTimeSec(), (int)g_ActiveConfig.GetLevelID(),
               !OnlineCoop_IsActive() ? "splitscreen" : (g_NetworkMgr.IsServer() ? "host" : "joined"),
               (int)LocalCoop_PlayerCount(), (int)s_nViews, (int)(s_nMenu > 0), 1000.0f / MAX( Ms, 0.01f ), Ms, s_Usual, s_Worst, s_PartName[s_WorstPart],
               (int)nActive, (int)nAll, (int)nCorpses, (int)Queue, (int)Silent, (int)(g_CoopLatePipelines - s_nLate) );
    std::string Line = Text;
    s32 XRes = 0, YRes = 0;
    eng_GetRes( XRes, YRes );
    x_sprintf( Text, " size=%dx%d", (int)XRes, (int)YRes );
    Line += Text;
    const coop_perf::note_state& N = coop_perf::g_Notes;
    if( s_pWorstKind )
    {
        x_sprintf( Text, " slowest=%s(%.1f)", s_pWorstKind, s_WorstKindMs );
        Line += Text;
    }
    if( s_WorstStepMs > 2.0f )
    {
        x_sprintf( Text, " step=%s %d(%.1f)", s_WorstStep, (int)s_WorstStepID, s_WorstStepMs );
        Line += Text;
    }
    if( N.nCreated != s_nCreated )
    {
        x_sprintf( Text, " created=%d(%d enemies)", (int)(N.nCreated - s_nCreated), (int)(N.nEnemies - s_nEnemies) );
        Line += Text;
    }
    if( N.nLoaded != s_nLoaded )
    {
        x_sprintf( Text, " loaded=%d, longest %s %.1fms", (int)(N.nLoaded - s_nLoaded), N.Load, N.LoadMs );
        Line += Text;
    }
    Line += " |";
    for( s32 i = 0; i < coop_perf::PARTS; i++ )
    {
        const f32 Part = x_TicksToMs( coop_perf::g_Clock.Time[i] - s_Start[i] ) / (f32)MAX( 1, s_nFrames );
        const s32 n    = (s32)(coop_perf::g_Clock.Count[i] - s_StartCount[i]) / MAX( 1, s_nFrames );
        if( Part < 0.05f )
            continue;
        if( i == coop_perf::COLLISION )
            x_sprintf( Text, " %s=%.1f(%d)", s_PartName[i], Part, (int)n );
        else
            x_sprintf( Text, " %s=%.1f", s_PartName[i], Part );
        Line += Text;
    }
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "frames: %s", Line.c_str() );
#endif
    s_Text += Line;
    s_Text += '\n';
    s_SinceLine = 0.0f;
}

//------------------------------------------------------------------------------

void coop_perf::Frame( xbool bMenu, s32 nViews )
{
    if( !LocalCoop_IsActive() && !OnlineCoop_IsActive() )
    {
        g_Clock.Since = 0;
        return;
    }
    const xtick Now = x_GetTime();
    if( (g_Clock.Since == 0) || (s_Last == 0) )
    {
        g_Clock.Since  = Now;
        g_Clock.Now    = OTHER;
        g_Clock.Thread = std::this_thread::get_id();
        s_Last         = Now;
        for( s32 i = 0; i < PARTS; i++ )
            s_Before[i] = g_Clock.Time[i];
        StartSecond();
        return;
    }
    Switch( g_Clock.Now );

    const f32 Ms = x_TicksToMs( Now - s_Last );
    s_Last = Now;
    s_nFrames++;
    s_nMenu  += bMenu ? 1 : 0;
    s_nViews  = nViews;
    s_Sum    += Ms;
    if( Ms > s_Worst )
    {
        s_Worst       = Ms;
        s_pWorstKind  = g_Notes.pKind;
        s_WorstKindMs = x_TicksToMs( g_Notes.KindTime );
        xtick Most = 0;
        for( s32 i = 0; i < PARTS; i++ )
            if( g_Clock.Time[i] - s_Before[i] > Most )
            {
                Most        = g_Clock.Time[i] - s_Before[i];
                s_WorstPart = i;
            }
    }
    for( s32 i = 0; i < PARTS; i++ )
        s_Before[i] = g_Clock.Time[i];
    if( g_Notes.pStep && (x_TicksToMs( g_Notes.StepTime ) > s_WorstStepMs) )
    {
        s_WorstStepMs = x_TicksToMs( g_Notes.StepTime );
        x_strncpy( s_WorstStep, g_Notes.pStep, sizeof( s_WorstStep ) - 1 );
        s_WorstStepID = g_Notes.StepID;
    }
    g_Notes.StepTime = 0;
    g_Notes.pStep    = NULL;
    g_Notes.KindTime = 0;
    g_Notes.pKind    = NULL;
    if( s_Sum < 1000.0f )
        return;

    //  The usual time follows a faster second at once and a slower one only over minutes.
    const f32 Mean = s_Sum / (f32)s_nFrames;
    if( (s_Usual == 0.0f) || (Mean < s_Usual) )
        s_Usual = (s_Usual == 0.0f) ? Mean : (s_Usual + (Mean - s_Usual) * 0.5f);
    else
        s_Usual += (Mean - s_Usual) * 0.005f;
    const xbool bSlow = (Mean > s_Usual * 1.3f) || (s_Worst > 3.0f * s_Usual + 20.0f);
    s_SinceLine += s_Sum * 0.001f;
    s_SinceFile += s_Sum * 0.001f;
    static s32 s_Level = 0;
    const xbool bNewLevel = (s_Level != g_ActiveConfig.GetLevelID());
    s_Level = g_ActiveConfig.GetLevelID();
    if( bSlow )
        WriteLine( "SLOW" );
    else if( bNewLevel )
        WriteLine( "level" );
    else if( bMenu != s_bWasMenu )
        WriteLine( bMenu ? "menu" : "play" );
    else if( s_bWasSlow || (s_SinceLine > 60.0f) )
        WriteLine( "fine" );                // to compare with
    s_bWasSlow = bSlow;
    s_bWasMenu = bMenu;
    StartSecond();
    if( s_SinceFile > 10.0f )
    {
        Flush();
    }
}

#endif // A51_LOCAL_COOP
