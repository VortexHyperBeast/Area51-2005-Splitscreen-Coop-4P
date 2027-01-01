//==============================================================================
//  CoopSkip.cpp - see CoopSkip.hpp
//==============================================================================

#include "Entropy.hpp"
#include "CoopSkip.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include "Entropy/e_Audio.hpp"
#include "InputMgr/GamePad.hpp"
#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "Objects/Cinema.hpp"
#include "Objects/Player/Player.hpp"
#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_renderer.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#define SKIP_LOG( ... ) qa_bot_Log( __VA_ARGS__ )
#else
#define SKIP_LOG( ... ) ((void)0)
#endif

namespace
{
    const f64 IGNORE_FIRST = 0.3;               // a button still in use when the scene begins
    const f64 FRAME_BUDGET = 0.080;             // seconds of extra steps per frame
    const f64 GIVE_UP      = 75.0;              // real seconds; the scene then goes on as usual
    const f64 TAIL         = 2.0;               // client: to end its own scene after the host's

    xbool   s_bScene     = FALSE;
    f64     s_SceneFrom  = 0.0;
    u32     s_Votes      = 0;                   // net slots (who decides: the host, or splitscreen)
    s32     s_nVotes     = 0;
    s32     s_nNeeded    = 0;
    xbool   s_bMyVotes   = FALSE;               // client: everybody here has pressed
    xbool   s_bSkipping  = FALSE;
    xbool   s_bGaveUp    = FALSE;
    f64     s_SkipFrom   = 0.0;
    f64     s_HostOver   = 0.0;                 // client: when the host was through, or 0
    xbool   s_bInStep    = FALSE;
    f64     s_StepFrom   = 0.0;
    s32     s_nSteps     = 0;
    s32     s_Told       = -1;                  // host: what the others know
    char    s_Prompt[64] = { 0 };

#ifdef A51_LOCAL_COOP_QA
    xbool   s_bWasSkipped = FALSE;
    f64     s_StateAt     = 0.0;                // test: when to log what the scene left behind
    s32     s_nScenes     = 0;
#endif
}

//==============================================================================

static player* Mine( s32 i )
{
    const s32 Slot = g_NetworkMgr.GetLocalPlayerSlot( i );
    object*   p    = IN_RANGE( 0, Slot, 31 ) ? (object*)NetObjMgr.GetObjFromSlot( Slot ) : NULL;
    return ( p && (p->GetType() == object::TYPE_PLAYER) ) ? (player*)p : NULL;
}

static xbool AnyInScene( void )
{
    for( s32 i = 0; i < g_NetworkMgr.GetLocalPlayerCount(); i++ )
    {
        player* p = Mine( i );
        if( p && !p->IsDead() && p->IsCinemaRunning() )
            return TRUE;
    }
    return FALSE;
}

static xbool AnyCinemaObject( void )
{
    for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_AUDIO_DRIVEN_CINEMA ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
    {
        cinema_object* p = (cinema_object*)g_ObjMgr.GetObjectBySlot( ID );
        if( p && p->IsCinemaActive() )
            return TRUE;
    }
    return FALSE;
}

//  How many are needed and how many of them have voted.  Who is dead, down, gone or still loading
//  holds nobody up.
static void Count( void )
{
    s32 Slots[32];
    const s32 n = coop_world::IsHost() ? coop_world::SkipVoters( Slots ) : 0;
    s_nVotes = s_nNeeded = 0;
    if( coop_world::IsHost() )
    {
        for( s32 i = 0; i < n; i++ )
        {
            s_nNeeded++;
            s_nVotes += (s_Votes >> Slots[i]) & 1;
        }
        return;
    }
    for( s32 i = 0; i < g_NetworkMgr.GetLocalPlayerCount(); i++ )
    {
        player* p = Mine( i );
        if( !p || p->IsDead() || p->CoopIsDowned() )
            continue;
        s_nNeeded++;
        s_nVotes += (s_Votes >> g_NetworkMgr.GetLocalPlayerSlot( i )) & 1;
    }
}

static void Start( void )
{
    s_bSkipping = TRUE;
    s_SkipFrom  = x_GetTimeSec();
    s_HostOver  = 0.0;
    s_nSteps    = 0;
#ifdef A51_LOCAL_COOP_QA
    s_bWasSkipped = TRUE;
#endif
    SKIP_LOG( "cutscene: skipping, %d of %d", (int)s_nVotes, (int)s_nNeeded );
    LocalCoop_Probe( "cutscene: skipping, %d of %d", (int)s_nVotes, (int)s_nNeeded );
}

static void Stop( const char* pWhy )
{
    if( !s_bSkipping )
        return;
    s_bSkipping = FALSE;
    s_bInStep   = FALSE;
    g_AudioMgr.SetMasterVolume( 1.0f );
    SKIP_LOG( "cutscene: skip ends (%s) after %.1f s, %d steps", pWhy, x_GetTimeSec() - s_SkipFrom, (int)s_nSteps );
    LocalCoop_Probe( "cutscene: skip ends (%s) after %.1f s, %d steps", pWhy, x_GetTimeSec() - s_SkipFrom, (int)s_nSteps );
}

static void Tell( void )
{
    if( !coop_world::IsHost() )
        return;
    const s32 State = s_bScene ? (s_nVotes | (s_nNeeded << 8) | ((s_bSkipping ? 1 : 0) << 16)) : 0;
    if( State == s_Told )
        return;
    s_Told = State;
    coop_world::TellSkip( s_bScene ? s_nVotes : 0, s_bScene ? s_nNeeded : 0, s_bScene && s_bSkipping );
}

//==============================================================================

#ifdef A51_LOCAL_COOP_QA
//  Test builds: what the scene left behind, to compare a watched one with a skipped one.
static void LogState( void )
{
    for( s32 i = 0; i < g_NetworkMgr.GetLocalPlayerCount(); i++ )
        if( player* p = Mine( i ) )
            qa_bot_Log( "cutscene state: scene %d skipped=%d player %d pos=%d,%d,%d zone=%d hp=%d weapon=%d cinema=%d", (int)s_nScenes, (int)s_bWasSkipped, (int)i,
                        (int)p->GetPosition().GetX(), (int)p->GetPosition().GetY(), (int)p->GetPosition().GetZ(), (int)p->GetZone1(), (int)p->GetHealth(),
                        (int)p->GetCurrentWeapon2(), (int)p->IsCinemaRunning() );
    char Line[1024];
    s32  n = 0;
    for( s32 Type = 0; (Type < object::TYPE_END_OF_LIST) && (n < 980); Type++ )
    {
        s32 nAll = 0, nActive = 0;
        for( slot_id ID = g_ObjMgr.GetFirst( (object::type)Type ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        {
            object* p = g_ObjMgr.GetObjectBySlot( ID );
            nAll++;
            nActive += (p && p->IsActive()) ? 1 : 0;
        }
        if( nAll )
            n += x_sprintf( Line + n, "%d:%d/%d ", (int)Type, (int)nActive, (int)nAll );
    }
    Line[n] = 0;
    qa_bot_Log( "cutscene objects: scene %d skipped=%d %s", (int)s_nScenes, (int)s_bWasSkipped, Line );
}
#endif

//==============================================================================

void coop_skip::Update( const input_snapshot& Snapshot, xbool bInLevel )
{
    const xbool bClient = coop_world::IsClient();
    const f64   Now     = x_GetTimeSec();
    if( !(LocalCoop_IsActive() || OnlineCoop_IsActive()) )
    {
        Stop( "left" );
        s_bScene = FALSE;
        s_Told   = -1;
        return;
    }

    const xbool bMine  = AnyInScene();
    const xbool bScene = bMine && (!bClient || coop_world::HostInCinema() || s_bSkipping);
    if( bScene && !s_bScene )
    {
        s_SceneFrom = Now;
        s_bGaveUp   = FALSE;
        s_bMyVotes  = FALSE;
        if( !bClient )
        {
            s_Votes  = 0;
            s_nVotes = 0;
        }
        SKIP_LOG( "cutscene: begins" );
#ifdef A51_LOCAL_COOP_QA
        s_nScenes++;
        s_bWasSkipped = FALSE;
        s_StateAt     = 0.0;
#endif
    }
    else if( !bScene && s_bScene )
    {
        SKIP_LOG( "cutscene: over after %.1f s", Now - s_SceneFrom );
        if( !bClient )
            Stop( "over" );
        s_Votes = 0;
#ifdef A51_LOCAL_COOP_QA
        s_StateAt = Now + 3.0;
#endif
    }
    s_bScene = bScene;

#ifdef A51_LOCAL_COOP_QA
    if( (s_StateAt > 0.0) && (Now >= s_StateAt) )
    {
        s_StateAt = 0.0;
        LogState();
    }
#endif

    // who presses
    s_Prompt[0] = 0;
    if( s_bScene && !s_bSkipping && !s_bGaveUp )
    {
        xbool bPad = FALSE, bKeys = FALSE, bAll = TRUE;
        for( s32 i = 0; i < g_NetworkMgr.GetLocalPlayerCount(); i++ )
        {
            const s32 Slot   = g_NetworkMgr.GetLocalPlayerSlot( i );
            const s32 Device = g_GameInput.GetPlayerDevice( i );
            if( !IN_RANGE( 0, Slot, 31 ) )
                continue;
            if( !((s_Votes >> Slot) & 1) )
            {
                xbool bPress = FALSE;
                if( Device == 0 )
                {
                    bKeys  |= TRUE;
                    bPress |= Snapshot.WasPressed( INPUT_KBD_SPACE );
                }
                if( IN_RANGE( 0, Device, INPUT_MAX_DEVICES - 1 ) && Snapshot.IsPresent( INPUT_XBOX_BTN_A, Device ) )
                {
                    bPad   |= TRUE;
                    bPress |= Snapshot.WasPressed( INPUT_XBOX_BTN_A, Device );
                }
                bPress = bPress && bInLevel && (Now - s_SceneFrom > IGNORE_FIRST);
#ifdef A51_LOCAL_COOP_QA
                // test: A51_QA_SKIP=<ms after the scene's start>, each player a second later
                static const char* pAuto = x_getenv( "A51_QA_SKIP" );
                if( pAuto && (x_atoi( pAuto ) < 0) )
                    bPress = FALSE;                 // the test presses buttons and watches
                if( pAuto && (x_atoi( pAuto ) > 0) && (Now - s_SceneFrom > x_atoi( pAuto ) * 0.001 + i + (bClient ? 1.0 : 0.0)) )
                    bPress = TRUE;
#endif
                if( bPress )
                {
                    s_Votes |= 1u << Slot;
                    SKIP_LOG( "cutscene: player %d wants to skip", (int)Slot );
                    if( bClient )
                        coop_world::TellSkipVote( Slot );
                }
            }
            player* p = Mine( i );
            bAll = bAll && (((s_Votes >> Slot) & 1) || !p || p->IsDead() || p->CoopIsDowned());
        }
        s_bMyVotes = bAll;

        if( !bClient )
        {
            Count();
            if( (s_nNeeded > 0) && (s_nVotes >= s_nNeeded) )
                Start();
        }
        const char* pKey = (bPad && bKeys) ? "A or Space" : bPad ? "A" : "Space";
        if( s_nVotes > 0 )
        {
            if( s_bMyVotes )
                x_sprintf( s_Prompt, "Skip: %d of %d", (int)s_nVotes, (int)s_nNeeded );
            else
                x_sprintf( s_Prompt, "Skip: %d of %d  (press %s)", (int)s_nVotes, (int)s_nNeeded, pKey );
        }
        else
            x_sprintf( s_Prompt, s_bMyVotes ? "Skip: waiting for the others" : "Skip: press %s", pKey );
    }

    if( s_bSkipping )
    {
        g_AudioMgr.SetMasterVolume( 0.0f );
        if( Now - s_SkipFrom > GIVE_UP )
        {
            s_bGaveUp = TRUE;
            Stop( "took too long" );
        }
        else if( bClient && (s_HostOver > 0.0) && !bMine && (!AnyCinemaObject() || (Now - s_HostOver > TAIL)) )
            Stop( "over" );
        else if( bClient && (s_HostOver > 0.0) && (Now - s_HostOver > 12.0) )
            Stop( "the host is through" );
    }
    Tell();
}

//==============================================================================

xbool coop_skip::IsSkipping( void )
{
    return s_bSkipping;
}

xbool coop_skip::InStep( void )
{
    return s_bInStep;
}

xbool coop_skip::NextStep( void )
{
    const f64 Now = x_GetTimeSec();
    if( !s_bSkipping )
        s_bInStep = FALSE;
    else if( coop_world::IsClient() && !AnyCinemaObject() )
        s_bInStep = FALSE;                      // nothing of his own to wind forward
    else if( !coop_world::IsClient() && !AnyInScene() )
        s_bInStep = FALSE;                      // over: not one step into the game itself
    else if( !s_bInStep )
    {
        s_bInStep  = TRUE;
        s_StepFrom = Now;
    }
    else if( Now - s_StepFrom > FRAME_BUDGET )
        s_bInStep = FALSE;
    s_nSteps += s_bInStep ? 1 : 0;
    return s_bInStep;
}

//  A player on another PC wants to skip.  FALSE: there is no scene here.
xbool coop_skip::Voted( s32 Slot )
{
    if( s_bScene && IN_RANGE( 0, Slot, 31 ) )
        s_Votes |= 1u << Slot;
    return s_bScene;
}

void coop_skip::FromHost( s32 nVotes, s32 nNeeded, xbool bGo )
{
    s_nVotes  = nVotes;
    s_nNeeded = nNeeded;
    if( bGo && !s_bSkipping && AnyInScene() )
        Start();
    else if( !bGo && s_bSkipping && (s_HostOver == 0.0) )
        s_HostOver = x_GetTimeSec();
}

//==============================================================================

void coop_skip::Cover( const irect& Viewport )
{
    if( s_bSkipping )
        g_UIRenderer.DrawRect( Viewport, xcolor( 0, 0, 0, 255 ) );
}

static void Line( const char* pText, s32 Right, s32 Bottom )
{
    ui_font* pFont = g_UiMgr->GetFont( g_UiMgr->FindFont( "small" ) );
    if( !pFont )
        return;
    irect Size;
    Size.Clear();
    pFont->TextSize( Size, pText );
    const irect Box( Right - Size.GetWidth() - 12, Bottom - Size.GetHeight() - 5, Right, Bottom );
    g_UIRenderer.DrawRect( Box, xcolor( 0, 0, 0, 150 ) );
    pFont->RenderText( irect( Box.l + 6, Box.t + 2, Box.r, Box.b + 2 ), ui_font::h_left | ui_font::v_top, xcolor( 255, 230, 140, 255 ), pText );
}

void coop_skip::Render( const rect& Area )
{
    const char* pText = s_bSkipping ? "Skipping..." : (s_bScene ? s_Prompt : "");
    if( !*pText )
        return;
    Line( pText, (s32)Area.Max.X, (s32)Area.Max.Y );
#ifdef A51_LOCAL_COOP_QA
    static char s_Last[64] = { 0 };
    if( x_strcmp( s_Last, pText ) != 0 )
    {
        x_strncpy( s_Last, pText, 63 );
        qa_bot_Log( "cutscene line: %s", pText );
    }
#endif
}

void coop_skip::RenderHold( void )
{
    const xbool bHold = coop_world::HoldStart();
    if( !bHold && !s_bSkipping )
        return;
    s32 W = 0, H = 0;
    eng_GetRes( W, H );
    const irect Screen( 0, 0, W, H );
    g_UIRenderer.PushScreenSpace( Screen );
    Cover( Screen );
    Line( bHold ? "Waiting for the other players..." : "Skipping...", W - W / 24, H - H / 16 );
    g_UIRenderer.PopScreenSpace();
}

#endif
