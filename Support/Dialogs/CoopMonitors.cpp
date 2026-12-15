//==============================================================================
//
//  CoopMonitors.cpp
//
//  Local co-op split-screen over several monitors (see CoopMonitors.hpp).
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopMonitors.hpp"

#ifdef A51_LOCAL_COOP

#include <stdio.h>
#include "e_Engine.hpp"
#include "UI/ui_renderer.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

namespace
{
    const char* const s_File = "a51_coop_monitors.cfg";

    coop_monitor_setup  s_Setup;
    xbool               s_bLoaded     = FALSE;
    s32                 s_Generation  = 1;      // bumped by every Save

    // the span in use (desktop pixels) and the setup it was made for
    xbool               s_bActive     = FALSE;
    xbool               s_bSpanned    = FALSE;  // the window really spans (FALSE: test, scaled)
    s32                 s_AppliedGen  = 0;
    s32                 s_SpanX = 0, s_SpanY = 0, s_SpanW = 0, s_SpanH = 0;
    s32                 s_MatchedHz   = 0;
    u32                 s_RefreshKey  = 0;      // the monitors and choice the rates were set for

    struct saved_monitor { s32 X, Y, W, H, Layout; };
    struct saved_player  { s32 X, Y, Slot; xbool bSet; };

    void SortMonitors( coop_monitor_setup& S )
    {
        // left to right, then top to bottom (simple insertion sort, at most 8)
        for( s32 i = 1; i < S.nMonitors; i++ )
        {
            coop_monitor M = S.Monitors[i];
            s32 j = i - 1;
            while( (j >= 0) && ((S.Monitors[j].X > M.X) || ((S.Monitors[j].X == M.X) && (S.Monitors[j].Y > M.Y))) )
            {
                S.Monitors[j + 1] = S.Monitors[j];
                j--;
            }
            S.Monitors[j + 1] = M;
        }
    }

    s32 FindMonitor( const coop_monitor_setup& S, s32 X, s32 Y )
    {
        for( s32 i = 0; i < S.nMonitors; i++ )
            if( (S.Monitors[i].X == X) && (S.Monitors[i].Y == Y) )
                return i;
        return -1;
    }

    //  The monitors on the desktop.  TEST ONLY: A51_QA_MONITORS="x,y,w,h;x,y,w,h;..." instead.
    s32 FindDesktopMonitors( coop_monitor* pOut, s32 Max )
    {
#ifdef A51_LOCAL_COOP_QA
        const char* pFake = x_getenv( "A51_QA_MONITORS" );
        if( pFake && pFake[0] )
        {
            s32 n = 0;
            const char* p = pFake;
            while( *p && (n < Max) )
            {
                int X, Y, W, H;
                if( sscanf( p, "%d,%d,%d,%d", &X, &Y, &W, &H ) != 4 )
                    break;
                coop_monitor& M = pOut[n];
                x_memset( &M, 0, sizeof( M ) );
                M.X = X; M.Y = Y; M.W = W; M.H = H;
                M.RefreshHz = 60;
                M.bPrimary  = (n == 0);
                x_strcpy( M.Name, "Test monitor" );
                n++;
                while( *p && (*p != ';') ) p++;
                if( *p == ';' ) p++;
            }
            return n;
        }
#endif
        eng_monitor Found[COOP_MON_MAX];
        const s32   n = eng_GetMonitors( Found, MIN( Max, COOP_MON_MAX ) );
        for( s32 i = 0; i < n; i++ )
        {
            coop_monitor& M = pOut[i];
            x_memset( &M, 0, sizeof( M ) );
            M.X         = Found[i].X;
            M.Y         = Found[i].Y;
            M.W         = Found[i].W;
            M.H         = Found[i].H;
            M.RefreshHz = Found[i].RefreshHz;
            M.bPrimary  = Found[i].bPrimary;
            x_memcpy( M.Name, Found[i].Name, sizeof( M.Name ) );
            M.Name[sizeof( M.Name ) - 1] = 0;
        }
        return n;
    }

    xbool IsTestSpan( void )
    {
#ifdef A51_LOCAL_COOP_QA
        // TEST ONLY: with made-up monitors the window is not moved; the desktop is scaled into it.
        const char* pFake = x_getenv( "A51_QA_MONITORS" );
        return pFake && pFake[0];
#else
        return FALSE;
#endif
    }

    //  A desktop rectangle in window pixels.
    irect ToWindow( const irect& R, s32 XRes, s32 YRes )
    {
        if( (s_SpanW <= 0) || (s_SpanH <= 0) )
            return R;
        const f32 SX = (f32)XRes / (f32)s_SpanW;
        const f32 SY = (f32)YRes / (f32)s_SpanH;
        irect Out;
        Out.l = (s32)x_floor( (f32)(R.l - s_SpanX) * SX + 0.5f );
        Out.t = (s32)x_floor( (f32)(R.t - s_SpanY) * SY + 0.5f );
        Out.r = (s32)x_floor( (f32)(R.r - s_SpanX) * SX + 0.5f );
        Out.b = (s32)x_floor( (f32)(R.b - s_SpanY) * SY + 0.5f );
        Out.l = x_clamp( Out.l, 0, XRes );  Out.r = x_clamp( Out.r, 0, XRes );
        Out.t = x_clamp( Out.t, 0, YRes );  Out.b = x_clamp( Out.b, 0, YRes );
        return Out;
    }

    irect MonitorRect( const coop_monitor& M )
    {
        return irect( M.X, M.Y, M.X + M.W, M.Y + M.H );
    }

    //  Where the players of the span in use are (filled by Update).
    s32 s_PlaceMonitor[COOP_MON_PLAYERS][COOP_MON_PLAYERS + 1];
    s32 s_PlaceSlot   [COOP_MON_PLAYERS][COOP_MON_PLAYERS + 1];
    xbool s_PlaceOk   [COOP_MON_PLAYERS + 1];

    void ComputePlaces( void )
    {
        for( s32 n = 1; n <= COOP_MON_PLAYERS; n++ )
        {
            s32 Mon[COOP_MON_PLAYERS], Slot[COOP_MON_PLAYERS];
            s_PlaceOk[n] = CoopMonitors_Place( s_Setup, n, Mon, Slot );
            for( s32 p = 0; p < n; p++ )
            {
                s_PlaceMonitor[p][n] = Mon[p];
                s_PlaceSlot[p][n]    = Slot[p];
            }
        }
    }

    //  Player 1's monitor when the setup places the players, else the first monitor in use.
    s32 MainMonitor( void )
    {
        for( s32 n = COOP_MON_PLAYERS; n >= 1; n-- )
            if( s_PlaceOk[n] )
                return s_PlaceMonitor[0][n];
        for( s32 i = 0; i < s_Setup.nMonitors; i++ )
            if( s_Setup.Monitors[i].Layout != COOP_MON_OFF )
                return i;
        return 0;
    }
}

//==============================================================================
//  SETUP
//==============================================================================

coop_monitor_setup& CoopMonitors_Setup( void )
{
    if( !s_bLoaded )
        CoopMonitors_Load();
    return s_Setup;
}

const char* CoopMonitors_LayoutName( s32 Layout )
{
    switch( Layout )
    {
        case COOP_MON_FULL:  return "Full screen";
        case COOP_MON_SIDE:  return "2 side by side";
        case COOP_MON_STACK: return "2 stacked";
        case COOP_MON_THREE: return "3 (1 top, 2 below)";
        case COOP_MON_QUAD:  return "4 (quarters)";
        default:             return "Not used";
    }
}

s32 CoopMonitors_LayoutSlots( s32 Layout )
{
    switch( Layout )
    {
        case COOP_MON_FULL:  return 1;
        case COOP_MON_SIDE:
        case COOP_MON_STACK: return 2;
        case COOP_MON_THREE: return 3;
        case COOP_MON_QUAD:  return 4;
        default:             return 0;
    }
}

irect CoopMonitors_SlotRect( const irect& R, s32 Layout, s32 Slot )
{
    const s32 MX = (R.l + R.r) / 2;
    const s32 MY = (R.t + R.b) / 2;
    switch( Layout )
    {
        case COOP_MON_SIDE:  return (Slot == 0) ? irect( R.l, R.t, MX, R.b ) : irect( MX, R.t, R.r, R.b );
        case COOP_MON_STACK: return (Slot == 0) ? irect( R.l, R.t, R.r, MY ) : irect( R.l, MY, R.r, R.b );
        case COOP_MON_THREE: return (Slot == 0) ? irect( R.l, R.t, R.r, MY ) :
                                    (Slot == 1) ? irect( R.l, MY, MX, R.b ) : irect( MX, MY, R.r, R.b );
        case COOP_MON_QUAD:  return irect( (Slot & 1) ? MX : R.l, (Slot < 2) ? R.t : MY,
                                           (Slot & 1) ? R.r : MX, (Slot < 2) ? MY : R.b );
        default:             return R;
    }
}

s32 CoopMonitors_UsedCount( const coop_monitor_setup& Setup )
{
    s32 n = 0;
    for( s32 i = 0; i < Setup.nMonitors; i++ )
        if( Setup.Monitors[i].Layout != COOP_MON_OFF )
            n++;
    return n;
}

s32 CoopMonitors_SlotCount( const coop_monitor_setup& Setup )
{
    s32 n = 0;
    for( s32 i = 0; i < Setup.nMonitors; i++ )
        n += CoopMonitors_LayoutSlots( Setup.Monitors[i].Layout );
    return n;
}

xbool CoopMonitors_Place( const coop_monitor_setup& Setup, s32 nPlayers, s32* pMonitor, s32* pSlot )
{
    xbool Taken[COOP_MON_MAX][COOP_MON_MAX_SLOTS];
    x_memset( Taken, 0, sizeof( Taken ) );
    nPlayers = MIN( nPlayers, COOP_MON_PLAYERS );

    // the parts chosen for the players, when they are there and free
    for( s32 p = 0; p < nPlayers; p++ )
    {
        pMonitor[p] = -1;
        pSlot[p]    = -1;
        const s32 m = Setup.PlayerMonitor[p];
        const s32 k = Setup.PlayerSlot[p];
        if( (m < 0) || (m >= Setup.nMonitors) || (k < 0) ||
            (k >= CoopMonitors_LayoutSlots( Setup.Monitors[m].Layout )) || Taken[m][k] )
            continue;
        Taken[m][k] = TRUE;
        pMonitor[p] = m;
        pSlot[p]    = k;
    }

    // the others: the next free part, monitors left to right
    xbool bAll = TRUE;
    for( s32 p = 0; p < nPlayers; p++ )
    {
        if( pMonitor[p] >= 0 )
            continue;
        for( s32 m = 0; (m < Setup.nMonitors) && (pMonitor[p] < 0); m++ )
        {
            const s32 nSlots = CoopMonitors_LayoutSlots( Setup.Monitors[m].Layout );
            for( s32 k = 0; k < nSlots; k++ )
            {
                if( Taken[m][k] )
                    continue;
                Taken[m][k] = TRUE;
                pMonitor[p] = m;
                pSlot[p]    = k;
                break;
            }
        }
        if( pMonitor[p] < 0 )
            bAll = FALSE;
    }
    return bAll;
}

//==============================================================================

void CoopMonitors_Load( void )
{
    coop_monitor_setup& S = s_Setup;
    x_memset( &S, 0, sizeof( S ) );
    S.bMatchRefresh = TRUE;
    for( s32 p = 0; p < COOP_MON_PLAYERS; p++ )
    {
        S.PlayerMonitor[p] = -1;
        S.PlayerSlot[p]    = -1;
    }

    S.nMonitors = FindDesktopMonitors( S.Monitors, COOP_MON_MAX );
    SortMonitors( S );

    saved_monitor Saved[16];
    s32           nSaved = 0;
    saved_player  Players[COOP_MON_PLAYERS];
    x_memset( Players, 0, sizeof( Players ) );

    FILE* pFile = fopen( s_File, "r" );
    if( pFile )
    {
        char Line[160];
        while( fgets( Line, sizeof( Line ), pFile ) )
        {
            int A, B, C, D, E;
            if( x_strncmp( Line, "enabled=", 8 ) == 0 )
                S.bEnabled = (Line[8] == '1');
            else if( x_strncmp( Line, "match_refresh=", 14 ) == 0 )
                S.bMatchRefresh = (Line[14] == '1');
            else if( (x_strncmp( Line, "monitor=", 8 ) == 0) && (nSaved < 16) &&
                     (sscanf( Line + 8, "%d,%d,%d,%d,%d", &A, &B, &C, &D, &E ) == 5) )
            {
                Saved[nSaved].X = A; Saved[nSaved].Y = B; Saved[nSaved].W = C; Saved[nSaved].H = D;
                Saved[nSaved].Layout = E;
                nSaved++;
            }
            else if( (x_strncmp( Line, "player=", 7 ) == 0) &&
                     (sscanf( Line + 7, "%d,%d,%d,%d", &A, &B, &C, &D ) == 4) && (A >= 1) && (A <= COOP_MON_PLAYERS) )
            {
                Players[A - 1].X    = B;
                Players[A - 1].Y    = C;
                Players[A - 1].Slot = D;
                Players[A - 1].bSet = TRUE;
            }
        }
        fclose( pFile );
    }

    // the saved layouts of the monitors that are still there (same place and size)
    xbool bAnySaved = FALSE;
    for( s32 i = 0; i < S.nMonitors; i++ )
    {
        coop_monitor& M = S.Monitors[i];
        M.Layout = COOP_MON_OFF;
        for( s32 k = 0; k < nSaved; k++ )
        {
            if( (Saved[k].X == M.X) && (Saved[k].Y == M.Y) && (Saved[k].W == M.W) && (Saved[k].H == M.H) &&
                (Saved[k].Layout > COOP_MON_OFF) && (Saved[k].Layout < COOP_MON_LAYOUTS) )
            {
                M.Layout  = Saved[k].Layout;
                bAnySaved = TRUE;
            }
        }
    }
    // nothing saved (or the monitors changed): every monitor full screen, but not enabled
    if( !bAnySaved )
    {
        for( s32 i = 0; i < S.nMonitors; i++ )
            S.Monitors[i].Layout = COOP_MON_FULL;
        if( nSaved > 0 )
            S.bEnabled = FALSE;
    }

    for( s32 p = 0; p < COOP_MON_PLAYERS; p++ )
    {
        if( !Players[p].bSet )
            continue;
        const s32 m = FindMonitor( S, Players[p].X, Players[p].Y );
        if( m < 0 )
            continue;
        S.PlayerMonitor[p] = m;
        S.PlayerSlot[p]    = Players[p].Slot;
    }

    s_bLoaded = TRUE;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "monitors: found=%d enabled=%d used=%d slots=%d match_refresh=%d",
                (int)S.nMonitors, (int)S.bEnabled, (int)CoopMonitors_UsedCount( S ),
                (int)CoopMonitors_SlotCount( S ), (int)S.bMatchRefresh );
#endif
}

void CoopMonitors_Save( void )
{
    const coop_monitor_setup& S = s_Setup;
    FILE* pFile = fopen( s_File, "w" );
    if( pFile )
    {
        fprintf( pFile, "enabled=%d\n", S.bEnabled ? 1 : 0 );
        fprintf( pFile, "match_refresh=%d\n", S.bMatchRefresh ? 1 : 0 );
        for( s32 i = 0; i < S.nMonitors; i++ )
        {
            const coop_monitor& M = S.Monitors[i];
            fprintf( pFile, "monitor=%d,%d,%d,%d,%d\n", (int)M.X, (int)M.Y, (int)M.W, (int)M.H, (int)M.Layout );
        }
        for( s32 p = 0; p < COOP_MON_PLAYERS; p++ )
        {
            const s32 m = S.PlayerMonitor[p];
            if( (m < 0) || (m >= S.nMonitors) )
                continue;
            fprintf( pFile, "player=%d,%d,%d,%d\n", (int)(p + 1), (int)S.Monitors[m].X, (int)S.Monitors[m].Y,
                     (int)S.PlayerSlot[p] );
        }
        fclose( pFile );
    }
    s_Generation++;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "monitors saved: enabled=%d used=%d slots=%d match_refresh=%d places=%d:%d %d:%d %d:%d %d:%d",
                (int)S.bEnabled, (int)CoopMonitors_UsedCount( S ), (int)CoopMonitors_SlotCount( S ),
                (int)S.bMatchRefresh, (int)S.PlayerMonitor[0], (int)S.PlayerSlot[0], (int)S.PlayerMonitor[1],
                (int)S.PlayerSlot[1], (int)S.PlayerMonitor[2], (int)S.PlayerSlot[2], (int)S.PlayerMonitor[3],
                (int)S.PlayerSlot[3] );
#endif
}

//==============================================================================
//  THE WINDOW
//==============================================================================

static void CoopMonitors_Stop( void )
{
    if( !s_bActive )
        return;
    if( s_bSpanned )
        eng_SetWindowSpan( FALSE, 0, 0, 0, 0 );
    eng_RestoreMonitorRefresh();
    g_UIRenderer.SetFocusRect( irect( 0, 0, 0, 0 ) );
    s_bActive    = FALSE;
    s_bSpanned   = FALSE;
    s_MatchedHz  = 0;
    s_RefreshKey = 0;
    s_AppliedGen = 0;
    LocalCoop_MultiMonitorRef() = FALSE;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "monitors: span off" );
#endif
}

void CoopMonitors_Update( void )
{
    const coop_monitor_setup& S = CoopMonitors_Setup();
    const xbool bWanted = LocalCoop_IsActive() && S.bEnabled && (CoopMonitors_UsedCount( S ) >= 2);

    if( !bWanted )
    {
        CoopMonitors_Stop();
        return;
    }

    if( !s_bActive || (s_AppliedGen != s_Generation) )
    {
        // the monitors in use and the rectangle around them
        eng_monitor Used[COOP_MON_MAX];
        s32         nUsed = 0;
        s32 L = 0, T = 0, R = 0, B = 0;
        for( s32 i = 0; i < S.nMonitors; i++ )
        {
            const coop_monitor& M = S.Monitors[i];
            if( M.Layout == COOP_MON_OFF )
                continue;
            if( nUsed == 0 ) { L = M.X; T = M.Y; R = M.X + M.W; B = M.Y + M.H; }
            L = MIN( L, M.X );       T = MIN( T, M.Y );
            R = MAX( R, M.X + M.W ); B = MAX( B, M.Y + M.H );
            x_memset( &Used[nUsed], 0, sizeof( eng_monitor ) );
            Used[nUsed].X = M.X; Used[nUsed].Y = M.Y; Used[nUsed].W = M.W; Used[nUsed].H = M.H;
            nUsed++;
        }

        const xbool bTest = IsTestSpan();
        if( !bTest )
        {
            // first the refresh rates (only when the monitors or the choice changed: a mode
            // change blanks the monitors for a moment), then the window
            u32 Key = S.bMatchRefresh ? 1u : 2u;
            for( s32 i = 0; i < nUsed; i++ )
                Key = Key * 131u + (u32)(Used[i].X * 7 + Used[i].Y * 13 + Used[i].W * 17 + Used[i].H * 19);
            if( !s_bActive || (Key != s_RefreshKey) )
            {
                s_RefreshKey = Key;
                s_MatchedHz  = 0;
                if( S.bMatchRefresh )
                {
                    s32 Hz = 0;
                    eng_MatchMonitorRefresh( Used, nUsed, Hz );
                    s_MatchedHz = Hz;
                }
                else
                {
                    eng_RestoreMonitorRefresh();
                }
            }
            if( !s_bActive || (L != s_SpanX) || (T != s_SpanY) || ((R - L) != s_SpanW) || ((B - T) != s_SpanH) )
                eng_SetWindowSpan( TRUE, L, T, R - L, B - T );
        }

        s_SpanX = L; s_SpanY = T; s_SpanW = R - L; s_SpanH = B - T;
        s_bActive    = TRUE;
        s_bSpanned   = !bTest;
        s_AppliedGen = s_Generation;
        ComputePlaces();
        LocalCoop_MultiMonitorRef() = TRUE;
#ifdef A51_LOCAL_COOP_QA
        qa_bot_Log( "monitors: span on %d,%d %dx%d used=%d test=%d refresh=%d", (int)L, (int)T, (int)(R - L),
                    (int)(B - T), (int)nUsed, (int)bTest, (int)s_MatchedHz );
#endif
    }

    // the menus on player 1's monitor
    s32 XRes = 0, YRes = 0;
    eng_GetRes( XRes, YRes );
    irect Main;
    if( CoopMonitors_MainRect( XRes, YRes, Main ) )
        g_UIRenderer.SetFocusRect( Main );
}

xbool CoopMonitors_IsActive( void )
{
    return s_bActive;
}

s32 CoopMonitors_MatchedHz( void )
{
    return s_MatchedHz;
}

xbool CoopMonitors_MainRect( s32 XRes, s32 YRes, irect& Rect )
{
    if( !s_bActive || (s_Setup.nMonitors <= 0) )
        return FALSE;
    Rect = ToWindow( MonitorRect( s_Setup.Monitors[ MainMonitor() ] ), XRes, YRes );
    return (Rect.GetWidth() > 0) && (Rect.GetHeight() > 0);
}

xbool CoopMonitors_ViewRect( s32 Player, s32 nPlayers, s32 XRes, s32 YRes, irect& Rect, irect* pMonitor )
{
    if( !s_bActive || (Player < 0) || (nPlayers < 1) || (nPlayers > COOP_MON_PLAYERS) || (Player >= nPlayers) )
        return FALSE;

    if( (nPlayers == 1) || !s_PlaceOk[nPlayers] )
    {
        // one view (a cutscene): player 1's monitor.  Too few parts: the normal split screen
        // on player 1's monitor (the setup page warns about it).
        irect Main;
        if( !CoopMonitors_MainRect( XRes, YRes, Main ) )
            return FALSE;
        if( pMonitor )
            *pMonitor = Main;
        if( nPlayers == 1 )
        {
            Rect = Main;
            return TRUE;
        }
        const s32 Layout = (nPlayers == 2) ? COOP_MON_STACK : (nPlayers == 3) ? COOP_MON_THREE : COOP_MON_QUAD;
        Rect = CoopMonitors_SlotRect( Main, Layout, Player );
        return TRUE;
    }

    const coop_monitor& M = s_Setup.Monitors[ s_PlaceMonitor[Player][nPlayers] ];
    const irect Desk = CoopMonitors_SlotRect( MonitorRect( M ), M.Layout, s_PlaceSlot[Player][nPlayers] );
    Rect = ToWindow( Desk, XRes, YRes );
    if( pMonitor )
        *pMonitor = ToWindow( MonitorRect( M ), XRes, YRes );
    return (Rect.GetWidth() > 0) && (Rect.GetHeight() > 0);
}

s32 CoopMonitors_UnusedRects( s32 nViews, s32 XRes, s32 YRes, irect* pRects, s32 Max )
{
    if( !s_bActive || (nViews < 1) || (nViews > COOP_MON_PLAYERS) )
        return 0;

    s32 n = 0;
    const xbool bSplit = (nViews > 1) && s_PlaceOk[nViews];
    const s32   Main   = MainMonitor();
    for( s32 m = 0; (m < s_Setup.nMonitors) && (n < Max); m++ )
    {
        const coop_monitor& M = s_Setup.Monitors[m];
        const irect Whole = ToWindow( MonitorRect( M ), XRes, YRes );
        if( (Whole.GetWidth() <= 0) || (Whole.GetHeight() <= 0) )
            continue;                                   // outside the window

        if( !bSplit )
        {
            if( m != Main )
                pRects[n++] = Whole;                    // one view or the fallback: on player 1's monitor
            continue;
        }

        const s32 nSlots = CoopMonitors_LayoutSlots( M.Layout );
        if( nSlots == 0 )
        {
            pRects[n++] = Whole;
            continue;
        }
        for( s32 k = 0; (k < nSlots) && (n < Max); k++ )
        {
            xbool bUsed = FALSE;
            for( s32 p = 0; p < nViews; p++ )
                bUsed |= (s_PlaceMonitor[p][nViews] == m) && (s_PlaceSlot[p][nViews] == k);
            if( !bUsed )
                pRects[n++] = ToWindow( CoopMonitors_SlotRect( MonitorRect( M ), M.Layout, k ), XRes, YRes );
        }
    }
    return n;
}

#endif // A51_LOCAL_COOP
