//==============================================================================
//
//  CoopMonitorPage.cpp
//
//  The Monitors page of Co-op Settings (see CoopMonitorPage.hpp).
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopMonitorPage.hpp"

#ifdef A51_LOCAL_COOP

#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_button.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "e_Audio.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

namespace
{
    // the same colours as the players' inputs on the players and controllers page
    const xcolor s_PlayerColors[COOP_MON_PLAYERS] = { xcolor( 70, 160, 255, 255 ), xcolor( 255, 90, 80, 255 ),
                                                      xcolor( 90, 220, 110, 255 ), xcolor( 240, 200, 60, 255 ) };
    const s32 PREVIEW_T = 40;           // dialog-relative box of the monitors preview
    const s32 PREVIEW_B = 166;
    const s32 PREVIEW_L = 12;
    const s32 PREVIEW_R = 12;           // from the right edge
    const s32 ICON_W    = 26;
    const s32 ICON_H    = 16;
}

//==============================================================================

coop_monitor_page::coop_monitor_page( void )
{
    for( s32 Row = 0; Row < ROWS; Row++ )
        m_pRow[Row] = NULL;
    m_bShow    = FALSE;
    m_Selected = 0;
    m_Players  = 2;
    m_Dialog.Set( 0, 0, 280, 352 );
    m_Drag = m_DragX = m_DragY = 0;
    for( s32 p = 0; p < COOP_MON_PLAYERS; p++ )
    {
        m_Flash[p]    = 0.0f;
        m_Shoulder[p] = 0;
    }
    x_memset( &m_Edit, 0, sizeof( m_Edit ) );
}

void coop_monitor_page::Init( ui_button* const pRows[ROWS] )
{
    for( s32 Row = 0; Row < ROWS; Row++ )
        m_pRow[Row] = pRows[Row];
    Show( FALSE );
}

void coop_monitor_page::Show( xbool bShow )
{
    m_bShow = bShow;
    m_Drag  = 0;
    if( bShow )
    {
        // the monitors as they are now, with the saved choices
        CoopMonitors_Load();
        m_Edit    = CoopMonitors_Setup();
        m_Players = LocalCoop_IsActive() ? LocalCoop_PlayerCount() : LocalCoop_ChosenPlayerCount();
        m_Players = x_clamp( m_Players, 1, COOP_MON_PLAYERS );
        m_Selected = 0;
        for( s32 i = 0; i < m_Edit.nMonitors; i++ )
            if( m_Edit.Monitors[i].bPrimary )
                m_Selected = i;
        // monitors that are not enabled: one in use (the count row turns more on)
        if( !m_Edit.bEnabled && (m_Edit.nMonitors > 0) )
        {
            for( s32 i = 0; i < m_Edit.nMonitors; i++ )
                if( m_Edit.Monitors[i].Layout == COOP_MON_OFF )
                    m_Edit.Monitors[i].Layout = COOP_MON_FULL;
            SetUsedCount( 1 );
        }
    }
    const xbool bSeveral = (m_Edit.nMonitors >= 2);
    for( s32 Row = 0; Row < ROWS; Row++ )
    {
        if( !m_pRow[Row] )
            continue;
        const xbool bUsable = bShow && (bSeveral || (Row == ROW_DONE));
        m_pRow[Row]->SetFlag( ui_win::WF_VISIBLE,  bShow );
        m_pRow[Row]->SetFlag( ui_win::WF_DISABLED, !bUsable );
    }
    if( bShow )
        UpdateLabels();
#ifdef A51_LOCAL_COOP_QA
    if( bShow )
        qa_bot_Log( "monitor page: monitors=%d used=%d players=%d", (int)m_Edit.nMonitors,
                    (int)CoopMonitors_UsedCount( m_Edit ), (int)m_Players );
#endif
}

s32 coop_monitor_page::FocusedRow( void ) const
{
    if( !m_bShow )
        return -1;
    for( s32 Row = 0; Row < ROWS; Row++ )
        if( m_pRow[Row] && m_pRow[Row]->IsFocused() )
            return Row;
    return -1;
}

//==============================================================================

void coop_monitor_page::UpdateLabels( void )
{
    for( s32 Row = 0; Row < ROWS; Row++ )
    {
        if( !m_pRow[Row] )
            continue;
        char Text[64];
        const s32 Used = CoopMonitors_UsedCount( m_Edit );
        switch( Row )
        {
            case ROW_COUNT:
                if( m_Edit.nMonitors < 2 )
                    x_strcpy( Text, "Only one monitor found" );
                else if( Used < 2 )
                    x_strcpy( Text, "Monitors used: 1 (off)" );
                else
                    x_sprintf( Text, "Monitors used: %d", (int)Used );
                break;
            case ROW_SELECT:
                x_sprintf( Text, "Edit: Monitor %d", (int)(m_Selected + 1) );
                break;
            case ROW_LAYOUT:
                x_sprintf( Text, "Layout: %s", (m_Selected < m_Edit.nMonitors)
                           ? CoopMonitors_LayoutName( m_Edit.Monitors[m_Selected].Layout ) : "-" );
                break;
            case ROW_REFRESH:
                x_strcpy( Text, m_Edit.bMatchRefresh ? "Refresh rates: Match" : "Refresh rates: Leave" );
                break;
            case ROW_AUTO:
                x_strcpy( Text, "Place players in order" );
                break;
            default:
                x_strcpy( Text, "Done" );
                break;
        }
        m_pRow[Row]->SetLabel( xwstring( (const char*)Text ) );
    }
}

//  Count monitors in use: more are turned on left to right (full screen), fewer turn off the
//  rightmost ones.  At least one stays on (1 = multi-monitor off).
void coop_monitor_page::SetUsedCount( s32 Count )
{
    Count = x_clamp( Count, 1, m_Edit.nMonitors );
    while( CoopMonitors_UsedCount( m_Edit ) < Count )
    {
        for( s32 i = 0; i < m_Edit.nMonitors; i++ )
            if( m_Edit.Monitors[i].Layout == COOP_MON_OFF ) { m_Edit.Monitors[i].Layout = COOP_MON_FULL; break; }
    }
    while( CoopMonitors_UsedCount( m_Edit ) > Count )
    {
        for( s32 i = m_Edit.nMonitors - 1; i >= 0; i-- )
            if( m_Edit.Monitors[i].Layout != COOP_MON_OFF ) { m_Edit.Monitors[i].Layout = COOP_MON_OFF; break; }
    }
    m_Edit.bEnabled = (CoopMonitors_UsedCount( m_Edit ) >= 2);
}

coop_monitor_page::result coop_monitor_page::Change( s32 Row, s32 Direction )
{
    const s32 n = m_Edit.nMonitors;
    switch( Row )
    {
        case ROW_COUNT:
        {
            if( n < 2 )
                return RESULT_NONE;
            s32 Used = CoopMonitors_UsedCount( m_Edit ) + Direction;
            if( Used > n ) Used = 1;
            if( Used < 1 ) Used = n;
            SetUsedCount( Used );
            break;
        }
        case ROW_SELECT:
            if( n < 2 )
                return RESULT_NONE;
            m_Selected = (m_Selected + Direction + n) % n;
            break;
        case ROW_LAYOUT:
        {
            if( (n < 2) || (m_Selected >= n) )
                return RESULT_NONE;
            coop_monitor& M = m_Edit.Monitors[m_Selected];
            s32 Layout = M.Layout;
            for( s32 Tries = 0; Tries < COOP_MON_LAYOUTS; Tries++ )
            {
                Layout = (Layout + Direction + COOP_MON_LAYOUTS) % COOP_MON_LAYOUTS;
                // the last monitor in use cannot be turned off
                if( (Layout == COOP_MON_OFF) && (M.Layout != COOP_MON_OFF) && (CoopMonitors_UsedCount( m_Edit ) <= 1) )
                    continue;
                break;
            }
            M.Layout = Layout;
            m_Edit.bEnabled = (CoopMonitors_UsedCount( m_Edit ) >= 2);
            break;
        }
        case ROW_REFRESH:
            m_Edit.bMatchRefresh = !m_Edit.bMatchRefresh;
            break;
        case ROW_AUTO:
            for( s32 p = 0; p < COOP_MON_PLAYERS; p++ )
            {
                m_Edit.PlayerMonitor[p] = -1;
                m_Edit.PlayerSlot[p]    = -1;
            }
            break;
        case ROW_DONE:
        {
            m_Edit.bEnabled = (CoopMonitors_UsedCount( m_Edit ) >= 2);
            CoopMonitors_Setup() = m_Edit;
            CoopMonitors_Save();            // the game loop applies it (CoopMonitors_Update)
            return RESULT_DONE;
        }
        default:
            return RESULT_NONE;
    }
    UpdateLabels();
    return RESULT_CHANGED;
}

//==============================================================================

//  Puts Player on a monitor's part.  A player who was there takes the mover's old part.
void coop_monitor_page::PutPlayer( s32 Player, s32 Monitor, s32 Slot )
{
    if( (Player < 0) || (Player >= m_Players) )
        return;
    s32 Mon[COOP_MON_PLAYERS], Sl[COOP_MON_PLAYERS];
    CoopMonitors_Place( m_Edit, m_Players, Mon, Sl );
    for( s32 p = 0; p < m_Players; p++ )
    {
        // keep where everyone is now, so the swap below moves only two players
        m_Edit.PlayerMonitor[p] = Mon[p];
        m_Edit.PlayerSlot[p]    = Sl[p];
    }
    for( s32 p = 0; p < m_Players; p++ )
    {
        if( (p != Player) && (Mon[p] == Monitor) && (Sl[p] == Slot) )
        {
            m_Edit.PlayerMonitor[p] = Mon[Player];
            m_Edit.PlayerSlot[p]    = Sl[Player];
        }
    }
    m_Edit.PlayerMonitor[Player] = Monitor;
    m_Edit.PlayerSlot[Player]    = Slot;
    m_Flash[Player] = 0.4f;
}

//  LB / RB: Player to the previous / next part (monitors left to right).
void coop_monitor_page::MovePlayer( s32 Player, s32 Direction )
{
    s32 AllMon[COOP_MON_MAX * COOP_MON_MAX_SLOTS], AllSlot[COOP_MON_MAX * COOP_MON_MAX_SLOTS];
    s32 nAll = 0;
    for( s32 m = 0; m < m_Edit.nMonitors; m++ )
    {
        const s32 nSlots = CoopMonitors_LayoutSlots( m_Edit.Monitors[m].Layout );
        for( s32 k = 0; k < nSlots; k++ )
        {
            AllMon[nAll]  = m;
            AllSlot[nAll] = k;
            nAll++;
        }
    }
    if( nAll == 0 )
        return;
    s32 Mon[COOP_MON_PLAYERS], Sl[COOP_MON_PLAYERS];
    CoopMonitors_Place( m_Edit, m_Players, Mon, Sl );
    s32 At = -1;
    for( s32 i = 0; i < nAll; i++ )
        if( (AllMon[i] == Mon[Player]) && (AllSlot[i] == Sl[Player]) )
            At = i;
    const s32 To = (At < 0) ? 0 : ((At + Direction + nAll) % nAll);
    PutPlayer( Player, AllMon[To], AllSlot[To] );
    g_AudioMgr.Play( "Cusor_Norm" );
}

void coop_monitor_page::Update( f32 DeltaTime )
{
    if( !m_bShow )
        return;
    const input_snapshot& Snap = g_Input.GetFrameSnapshot();
    for( s32 p = 0; p < COOP_MON_PLAYERS; p++ )
    {
        if( m_Flash[p] > 0.0f )
            m_Flash[p] -= DeltaTime;
        if( p >= m_Players )
            continue;
        // the player's own controller (keyboard and mouse players drag with the mouse)
        const s32 Device = LocalCoop_DeviceForSlot( p );
        s32 Dir = 0;
        if( !((Device == 0) && LocalCoop_KbmSeparate()) && (Device >= 0) && (Device < 4) &&
            g_Input.IsDevicePresent( INPUT_DEVICE_GAMEPAD, Device ) )
        {
            if( Snap.IsPressed( INPUT_XBOX_BTN_WHITE, Device ) ) Dir = -1;     // LB
            if( Snap.IsPressed( INPUT_XBOX_BTN_BLACK, Device ) ) Dir =  1;     // RB
        }
        if( (Dir != 0) && (Dir != m_Shoulder[p]) && (m_Edit.nMonitors >= 2) )
            MovePlayer( p, Dir );
        m_Shoulder[p] = Dir;
    }
}

//==============================================================================

//  A monitor in the preview: the whole desktop scaled to fit, at the real places and sizes.
irect coop_monitor_page::MonitorBox( s32 Monitor ) const
{
    const s32 AL = m_Dialog.l + PREVIEW_L, AR = m_Dialog.r - PREVIEW_R;
    const s32 AT = m_Dialog.t + PREVIEW_T, AB = m_Dialog.t + PREVIEW_B;
    if( (m_Edit.nMonitors <= 0) || (Monitor < 0) || (Monitor >= m_Edit.nMonitors) )
        return irect( AL, AT, AR, AB );

    s32 L = m_Edit.Monitors[0].X, T = m_Edit.Monitors[0].Y;
    s32 R = L + m_Edit.Monitors[0].W, B = T + m_Edit.Monitors[0].H;
    for( s32 i = 1; i < m_Edit.nMonitors; i++ )
    {
        const coop_monitor& M = m_Edit.Monitors[i];
        L = MIN( L, M.X );       T = MIN( T, M.Y );
        R = MAX( R, M.X + M.W ); B = MAX( B, M.Y + M.H );
    }
    const f32 Scale = MIN( (f32)(AR - AL) / (f32)MAX( 1, R - L ), (f32)(AB - AT) / (f32)MAX( 1, B - T ) );
    const f32 OX = (f32)AL + ((f32)(AR - AL) - (f32)(R - L) * Scale) * 0.5f;
    const f32 OY = (f32)AT + ((f32)(AB - AT) - (f32)(B - T) * Scale) * 0.5f;
    const coop_monitor& M = m_Edit.Monitors[Monitor];
    // a 2-pixel gap between monitors, as in the Windows display settings
    return irect( (s32)(OX + (f32)(M.X - L) * Scale) + 1, (s32)(OY + (f32)(M.Y - T) * Scale) + 1,
                  (s32)(OX + (f32)(M.X + M.W - L) * Scale) - 1, (s32)(OY + (f32)(M.Y + M.H - T) * Scale) - 1 );
}

irect coop_monitor_page::SlotBox( s32 Monitor, s32 Slot ) const
{
    return CoopMonitors_SlotRect( MonitorBox( Monitor ), m_Edit.Monitors[Monitor].Layout, Slot );
}

irect coop_monitor_page::PlayerBox( s32 Player ) const
{
    s32 Mon[COOP_MON_PLAYERS], Sl[COOP_MON_PLAYERS];
    CoopMonitors_Place( m_Edit, m_Players, Mon, Sl );
    s32 CX, CY;
    if( Mon[Player] >= 0 )
    {
        const irect S = SlotBox( Mon[Player], Sl[Player] );
        CX = (S.l + S.r) / 2;
        CY = (S.t + S.b) / 2;
    }
    else
    {
        // no part for this player: in a row under the preview
        CX = m_Dialog.l + PREVIEW_L + ICON_W / 2 + Player * (ICON_W + 4);
        CY = m_Dialog.t + PREVIEW_B - ICON_H / 2;
    }
    return irect( CX - ICON_W / 2, CY - ICON_H / 2, CX + ICON_W / 2, CY + ICON_H / 2 );
}

void coop_monitor_page::Render( void )
{
    if( !m_bShow )
        return;
    const s32 iFont = g_UiMgr->FindFont( "small" );

    for( s32 m = 0; m < m_Edit.nMonitors; m++ )
    {
        const coop_monitor& M = m_Edit.Monitors[m];
        const irect Box = MonitorBox( m );
        const xbool bUsed = (M.Layout != COOP_MON_OFF);
        const xcolor Fill = bUsed ? xcolor( 20, 45, 30, 220 ) : xcolor( 35, 35, 35, 220 );
        g_UiMgr->RenderGouraudRect( Box, Fill, Fill, Fill, Fill, FALSE );

        // the parts of its layout
        const s32 nSlots = CoopMonitors_LayoutSlots( M.Layout );
        for( s32 k = 0; k < nSlots; k++ )
            g_UiMgr->RenderRect( SlotBox( m, k ), xcolor( 120, 150, 120, 255 ), TRUE );

        const xbool bSel = (m == m_Selected) && (m_Edit.nMonitors >= 2);
        g_UiMgr->RenderRect( Box, bSel ? xcolor( 255, 220, 0, 255 ) : xcolor( 220, 220, 220, 255 ), TRUE );
        if( bSel )
            g_UiMgr->RenderRect( irect( Box.l + 1, Box.t + 1, Box.r - 1, Box.b - 1 ), xcolor( 255, 220, 0, 255 ), TRUE );
        g_UiMgr->RenderText( iFont, irect( Box.l + 3, Box.t + 1, Box.r, Box.t + 14 ), ui_font::h_left | ui_font::v_top,
                             bUsed ? xcolor( 230, 230, 230, 255 ) : xcolor( 140, 140, 140, 255 ),
                             (const char*)xfs( "%d", (int)(m + 1) ) );
    }

    // the players
    for( s32 p = 0; p < m_Players; p++ )
    {
        irect Box = PlayerBox( p );
        if( m_Drag == p + 1 )
            Box = irect( m_DragX - ICON_W / 2, m_DragY - ICON_H / 2, m_DragX + ICON_W / 2, m_DragY + ICON_H / 2 );
        const xbool  bFlash = (m_Flash[p] > 0.0f);
        const xcolor Col    = bFlash ? XCOLOR_WHITE : s_PlayerColors[p];
        g_UiMgr->RenderGouraudRect( Box, Col, Col, Col, Col, FALSE );
        g_UiMgr->RenderRect( Box, XCOLOR_BLACK, TRUE );
        g_UiMgr->RenderText( iFont, Box, ui_font::h_center | ui_font::v_center, XCOLOR_BLACK,
                             (const char*)xfs( "P%d", (int)(p + 1) ) );
    }

    RenderHelp();
}

//  The help, in a column to the right of the menu (as on the players and controllers page).
void coop_monitor_page::RenderHelp( void )
{
    const s32   iFont = g_UiMgr->FindFont( "small" );
    ui_font*    pFont = g_UiMgr->GetFont( iFont );
    const s32   Line  = pFont ? MAX( 12, pFont->GetLineHeight() + 2 ) : 14;

    irect Screen;
    g_UiMgr->GetScreenSize( Screen );
    s32 L = m_Dialog.r + 16;
    s32 R = Screen.r - 12;
    if( (R - L) < 200 )
    {
        L = m_Dialog.r + 4;
        R = MAX( R, L + 200 );
    }
    s32 y = m_Dialog.t + 8;

    const xcolor Title( 255, 230, 140, 255 );
    const xcolor Body ( 200, 235, 200, 255 );
    const xcolor Warn ( 255, 120, 100, 255 );

    char Info[3][64];
    struct line { const char* pText; xcolor Color; };
    line Lines[24];
    s32  n = 0;
    Lines[n].pText = "MONITORS";                                 Lines[n++].Color = Title;
    if( m_Edit.nMonitors < 2 )
    {
        Lines[n].pText = "Only one monitor was found, so";      Lines[n++].Color = Body;
        Lines[n].pText = "the split screen stays on it.";       Lines[n++].Color = Body;
        Lines[n].pText = "Connect more monitors and open";      Lines[n++].Color = Body;
        Lines[n].pText = "this page again.";                    Lines[n++].Color = Body;
    }
    else
    {
        Lines[n].pText = "Choose how many monitors to use";     Lines[n++].Color = Body;
        Lines[n].pText = "and a layout for each one.";          Lines[n++].Color = Body;
        Lines[n].pText = "Players: drag a P icon with the";     Lines[n++].Color = Body;
        Lines[n].pText = "mouse, or press LB / RB on your";     Lines[n++].Color = Body;
        Lines[n].pText = "own controller to move.";             Lines[n++].Color = Body;
        Lines[n].pText = "Menus and cutscenes show on";         Lines[n++].Color = Body;
        Lines[n].pText = "Player 1's monitor.";                 Lines[n++].Color = Body;
        Lines[n].pText = "";                                    Lines[n++].Color = Body;

        const coop_monitor& M = m_Edit.Monitors[ MIN( m_Selected, m_Edit.nMonitors - 1 ) ];
        x_sprintf( Info[0], "MONITOR %d%s", (int)(m_Selected + 1), M.bPrimary ? " (main)" : "" );
        Lines[n].pText = Info[0];                               Lines[n++].Color = Title;
        x_sprintf( Info[1], "%d x %d, %d Hz", (int)M.W, (int)M.H, (int)M.RefreshHz );
        Lines[n].pText = Info[1];                               Lines[n++].Color = Body;
        x_strncpy( Info[2], M.Name, sizeof( Info[2] ) - 1 );
        Info[2][sizeof( Info[2] ) - 1] = 0;
        Lines[n].pText = Info[2];                               Lines[n++].Color = Body;
        Lines[n].pText = "";                                    Lines[n++].Color = Body;

        Lines[n].pText = "REFRESH RATES";                       Lines[n++].Color = Title;
        if( m_Edit.bMatchRefresh )
        {
            Lines[n].pText = "Match: while playing, the used";  Lines[n++].Color = Body;
            Lines[n].pText = "monitors run at the highest";     Lines[n++].Color = Body;
            Lines[n].pText = "rate they all have. Windows";     Lines[n++].Color = Body;
            Lines[n].pText = "puts them back afterwards.";      Lines[n++].Color = Body;
        }
        else
        {
            Lines[n].pText = "Leave: each monitor keeps its";   Lines[n++].Color = Body;
            Lines[n].pText = "own refresh rate.";               Lines[n++].Color = Body;
        }

        const s32 Used = CoopMonitors_UsedCount( m_Edit );
        if( Used < 2 )
        {
            Lines[n].pText = "";                                Lines[n++].Color = Body;
            Lines[n].pText = "One monitor: the normal split";   Lines[n++].Color = Warn;
            Lines[n].pText = "screen (multi-monitor off).";     Lines[n++].Color = Warn;
        }
        else if( CoopMonitors_SlotCount( m_Edit ) < m_Players )
        {
            Lines[n].pText = "";                                Lines[n++].Color = Body;
            Lines[n].pText = "Fewer parts than players: pick";  Lines[n++].Color = Warn;
            Lines[n].pText = "a layout with more parts.";       Lines[n++].Color = Warn;
        }
    }

    for( s32 i = 0; (i < n) && (i < 24); i++, y += Line )
    {
        if( !Lines[i].pText[0] )
            continue;
        g_UiMgr->RenderText( iFont, irect( L, y, R, y + Line + 4 ), ui_font::h_left | ui_font::v_top,
                             Lines[i].Color, Lines[i].pText );
    }
}

//==============================================================================

xbool coop_monitor_page::PointerDown( s32 x, s32 y )
{
    if( !m_bShow || (m_Edit.nMonitors < 2) )
        return FALSE;
    for( s32 p = 0; p < m_Players; p++ )
    {
        if( PlayerBox( p ).PointInRect( x, y ) )
        {
            m_Drag  = p + 1;
            m_DragX = x;
            m_DragY = y;
            return TRUE;
        }
    }
    // a click on a monitor edits it
    for( s32 m = 0; m < m_Edit.nMonitors; m++ )
    {
        if( MonitorBox( m ).PointInRect( x, y ) )
        {
            m_Selected = m;
            UpdateLabels();
            g_AudioMgr.Play( "Cusor_Norm" );
            return TRUE;
        }
    }
    return FALSE;
}

xbool coop_monitor_page::PointerMove( s32 x, s32 y )
{
    if( m_Drag == 0 )
        return FALSE;
    m_DragX = x;
    m_DragY = y;
    return TRUE;
}

xbool coop_monitor_page::PointerUp( s32 x, s32 y )
{
    if( m_Drag == 0 )
        return FALSE;
    const s32 Player = m_Drag - 1;
    m_Drag = 0;
    for( s32 m = 0; m < m_Edit.nMonitors; m++ )
    {
        const s32 nSlots = CoopMonitors_LayoutSlots( m_Edit.Monitors[m].Layout );
        for( s32 k = 0; k < nSlots; k++ )
        {
            if( SlotBox( m, k ).PointInRect( x, y ) )
            {
                PutPlayer( Player, m, k );
                g_AudioMgr.Play( "Select_Norm" );
                return TRUE;
            }
        }
    }
    return TRUE;
}

#endif // A51_LOCAL_COOP
