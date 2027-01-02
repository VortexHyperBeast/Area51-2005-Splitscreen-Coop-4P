//==============================================================================
//  CoopMovie.cpp - see CoopMovie.hpp
//==============================================================================

#include "Entropy.hpp"
#include "CoopMovie.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include <stdlib.h>
#include <chrono>
#include "e_Input.hpp"
#include "NetworkMgr/Game/CoopLobby.hpp"
#include "NetworkMgr/Game/CoopLog.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_renderer.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#define MOVIE_LOG( ... ) do { qa_bot_Log( __VA_ARGS__ ); if( s_Id ) coop_log::Line( __VA_ARGS__ ); } while( 0 )
#else
#define MOVIE_LOG( ... ) do { if( s_Id ) coop_log::Line( __VA_ARGS__ ); } while( 0 )
#endif

namespace
{
    const f64 SHOW_FIRST = 7.0;                 // seconds the line stays when nobody has pressed

    struct movie { const char* pName; s32 Map; };
    const movie s_Movies[] = { { "CinemaIntro", 1000 }, { "CinemaInfection", 1060 }, { "CinemaEdgar", 1115 }, { "CinemaOutro", -1 } };
    enum { MOVIES = sizeof(s_Movies) / sizeof(s_Movies[0]) };

    xbool   s_bTogether = FALSE;
    s32     s_Id        = 0;                    // the one that plays, or 0
    f64     s_From      = 0.0;
    u32     s_Pressed   = 0;                    // players of this PC
    f64     s_LineUntil = 0.0;
    xbool   s_bAll      = FALSE;
    char    s_Line[64]  = { 0 };
}

//==============================================================================

s32 coop_movie::IdOfFile( const char* pFile )
{
    for( s32 i = 0; pFile && (i < MOVIES); i++ )
        if( x_strncmp( pFile, s_Movies[i].pName, x_strlen( s_Movies[i].pName ) ) == 0 )
            return i + 1;
    return 0;
}

const char* coop_movie::NameOfId( s32 Id )
{
    return IN_RANGE( 1, Id, MOVIES ) ? s_Movies[Id - 1].pName : NULL;
}

s32 coop_movie::MapOfId( s32 Id )
{
    return IN_RANGE( 1, Id, MOVIES ) ? s_Movies[Id - 1].Map : -1;
}

//==============================================================================

void coop_movie::Together( xbool bTogether )
{
    s_bTogether = bTogether;
}

void coop_movie::Begin( const char* pFile )
{
    s_Id      = (s_bTogether && (LocalCoop_IsActive() || OnlineCoop_IsActive())) ? IdOfFile( pFile ) : 0;
    s_From    = x_GetTimeSec();
    s_Pressed = 0;
    s_bAll    = FALSE;
    s_Line[0] = 0;
    s_LineUntil = s_From + SHOW_FIRST;
    if( s_Id )
    {
        coop_lobby::MovieBegin( s_Id, LocalCoop_PlayerCount() );
        MOVIE_LOG( "movie vote: begins, movie %d, %d players here unix=%lld", (int)s_Id, (int)LocalCoop_PlayerCount(),
                   (long long)std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::system_clock::now().time_since_epoch() ).count() );
    }
}

xbool coop_movie::IsOn( void )
{
    return s_Id != 0;
}

void coop_movie::End( void )
{
    if( !s_Id )
        return;
    MOVIE_LOG( "movie vote: over after %.1f s, skipped=%d", x_GetTimeSec() - s_From, (int)s_bAll );
    coop_lobby::MovieEnd( s_bAll );
    s_Id = 0;
}

//==============================================================================

static xbool PadPressed( const input_snapshot& Snapshot, s32 Device )
{
    return IN_RANGE( 0, Device, INPUT_MAX_DEVICES - 1 ) && Snapshot.IsPresent( INPUT_XBOX_BTN_A, Device ) &&
           (Snapshot.WasPressed( INPUT_XBOX_BTN_A, Device ) || Snapshot.WasPressed( INPUT_XBOX_BTN_B, Device ) || Snapshot.WasPressed( INPUT_XBOX_BTN_START, Device ));
}

xbool coop_movie::Update( xbool bPresses )
{
    const input_snapshot& Snapshot = g_Input.GetFrameSnapshot();
    const f64             Now      = x_GetTimeSec();
    const s32             nLocal   = MAX( 1, LocalCoop_PlayerCount() );
    const xbool           bKeys    = Snapshot.WasPressed( INPUT_KBD_SPACE ) || Snapshot.WasPressed( INPUT_KBD_RETURN ) || Snapshot.WasPressed( INPUT_KBD_ESCAPE );

    s32   nHere = 0;
    xbool bPad  = FALSE, bKeyboard = FALSE;     // who has not pressed yet: with what
    for( s32 i = 0; i < nLocal; i++ )
    {
        const s32 Device = (nLocal > 1) ? LocalCoop_DeviceForSlot( i ) : -1;
        xbool     bPress = (Device <= 0) && bKeys;
        for( s32 k = (nLocal > 1) ? Device : 0; k <= ((nLocal > 1) ? Device : INPUT_MAX_DEVICES - 1); k++ )
            bPress |= PadPressed( Snapshot, k );        // one player alone: any controller
        bPress = bPress && bPresses;
#ifdef A51_LOCAL_COOP_QA
        // test: A51_QA_SKIP=<ms after the movie's start>, each player a second later; -1: nobody
        static const char* pAuto = getenv( "A51_QA_SKIP" );
        if( pAuto )
            bPress = (atoi( pAuto ) >= 0) && (Now - s_From > atoi( pAuto ) * 0.001 + i + (coop_lobby::Link() == coop_lobby::LINK_HOST ? 0.0 : 2.0));
#endif
        if( bPress )
        {
            if( !((s_Pressed >> i) & 1) )
                MOVIE_LOG( "movie vote: player %d of this PC pressed", (int)i );
            s_Pressed  |= 1u << i;
            s_LineUntil = Now + SHOW_FIRST;
        }
        if( (s_Pressed >> i) & 1 )
            nHere++;
        else
        {
            bKeyboard |= (Device <= 0);
            for( s32 k = (nLocal > 1) ? Device : 0; k <= ((nLocal > 1) ? Device : INPUT_MAX_DEVICES - 1); k++ )
                bPad |= IN_RANGE( 0, k, INPUT_MAX_DEVICES - 1 ) && Snapshot.IsPresent( INPUT_XBOX_BTN_A, k );
        }
    }

    s32 nVotes = nHere, nNeeded = nLocal;
    s_bAll = coop_lobby::MovieCount( nHere, nVotes, nNeeded );

    const char* pKey = (bPad && bKeyboard) ? "A or Space" : bPad ? "A" : "Space";
    char        Line[64];
    if( nHere >= nLocal )
        x_sprintf( Line, "Skip: %d of %d", (int)nVotes, (int)nNeeded );
    else
        x_sprintf( Line, "Skip: %d of %d  (press %s)", (int)nVotes, (int)nNeeded, pKey );
    if( x_strcmp( Line, s_Line ) != 0 )
    {
        if( s_Line[0] )
            s_LineUntil = MAX( s_LineUntil, Now + SHOW_FIRST );
        x_strcpy( s_Line, Line );
        MOVIE_LOG( "movie line: %s", s_Line );
    }
    return s_bAll;
}

//==============================================================================

static void RenderLine( const char* pText )
{
    ui_font* pFont = g_UiMgr->GetFont( g_UiMgr->FindFont( "small" ) );
    if( !pFont )
        return;
    s32 W = 0, H = 0;
    eng_GetRes( W, H );
    g_UIRenderer.PushScreenSpace( irect( 0, 0, W, H ) );
    irect Size;
    Size.Clear();
    pFont->TextSize( Size, pText );
    const s32   Right = W - W / 24, Bottom = H - H / 16;
    const irect Box( Right - Size.GetWidth() - 12, Bottom - Size.GetHeight() - 5, Right, Bottom );
    g_UIRenderer.DrawRect( Box, xcolor( 0, 0, 0, 150 ) );
    pFont->RenderText( irect( Box.l + 6, Box.t + 2, Box.r, Box.b + 2 ), ui_font::h_left | ui_font::v_top, xcolor( 255, 230, 140, 255 ), pText );
    g_UIRenderer.PopScreenSpace();
}

void coop_movie::Render( void )
{
    if( s_Id && s_Line[0] && (x_GetTimeSec() < s_LineUntil) )
        RenderLine( s_Line );
}

void coop_movie::RenderHold( void )
{
    if( !coop_world::HoldStart() )
        return;
    s32 nReady = 0, nAll = 0;
    coop_world::HoldCount( nReady, nAll );
    char Line[64];
    x_sprintf( Line, "Waiting for players (%d of %d ready)", (int)nReady, (int)nAll );
    RenderLine( Line );
}

#endif
