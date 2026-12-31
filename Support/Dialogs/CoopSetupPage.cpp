//==============================================================================
//
//  CoopSetupPage.cpp
//
//  The players and controllers page (owner 2026-11-26, in game 2026-11-27).
//    How many players (2 to 4), whether keyboard and mouse are paired as an input of
//    their own, and which input plays which part of the screen.  Inputs are icons;
//    drag one with the mouse onto a part of the screen, or press left/right on a
//    controller to move its own icon.  Any button on an input makes its icon flash
//    (keyboard and mouse: a left click anywhere).  Saved to a51_coop.cfg (players,
//    kbm_separate, input_p1..p4).  Keyboard and mouse that are not on any player
//    are not separate: they control the player of PAD 1, as in the 2-player mod.
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopSetupPage.hpp"

#ifdef A51_LOCAL_COOP

#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_button.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "StateMgr/StateMgr.hpp"
#include "e_Audio.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

namespace
{
    const xcolor s_InputColors[5] = { xcolor( 90, 90, 90, 255 ),  xcolor( 230, 230, 230, 255 ),
                                      xcolor( 70, 160, 255, 255 ), xcolor( 255, 90, 80, 255 ),
                                      xcolor( 90, 220, 110, 255 ) };
    const s32 PREVIEW_T = 72;           // dialog-relative box of the screen preview
    const s32 PREVIEW_B = 186;
    const s32 PREVIEW_L = 20;
    const s32 PREVIEW_R = 220;
    const s32 ICON_W    = 44;
    const s32 ICON_H    = 22;
    const char* const s_Keys[4] = { "input_p1", "input_p2", "input_p3", "input_p4" };
}

//==============================================================================

coop_setup_page::coop_setup_page( void )
{
    for( s32 Row = 0; Row < ROWS; Row++ )
        m_pRow[Row] = NULL;
    m_bShow = m_bFromSettings = m_bInGame = FALSE;
    m_Players = 2;
    m_MaxPlayers = LOCAL_COOP_MAX_PLAYERS;
    m_bKbm = FALSE;
    for( s32 i = 0; i < 4; i++ )
        m_Assign[i] = 0;
    for( s32 i = 0; i < MAX_INPUTS; i++ )
    {
        m_Flash[i] = 0.0f;
        m_StickDir[i] = 0;
    }
    m_Dialog.Set( 0, 0, 240, 320 );
    m_Drag = m_DragX = m_DragY = 0;
    m_Message = 0.0f;
}

void coop_setup_page::Init( ui_button* pKbm, ui_button* pPlayers, ui_button* pDone, ui_button* pBack )
{
    m_pRow[ROW_KBM]     = pKbm;
    m_pRow[ROW_PLAYERS] = pPlayers;
    m_pRow[ROW_DONE]    = pDone;
    m_pRow[ROW_BACK]    = pBack;
    for( s32 Row = 0; Row < ROWS; Row++ )
    {
        if( m_pRow[Row] )
        {
            m_pRow[Row]->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            m_pRow[Row]->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
    }
    m_bShow = FALSE;
    Load();
}

void coop_setup_page::Show( xbool bShow, xbool bFromSettings, xbool bInGame )
{
    m_bShow         = bShow;
    m_bFromSettings = bFromSettings;
    m_bInGame       = bInGame;
    m_Drag          = 0;
    m_Message       = 0.0f;
    if( bShow )
        Load();
    for( s32 Row = 0; Row < ROWS; Row++ )
    {
        if( !m_pRow[Row] )
            continue;
        // in game the player count is fixed: the row shows it but cannot be selected
        const xbool bUsable = bShow && !(bInGame && (Row == ROW_PLAYERS));
        m_pRow[Row]->SetFlag( ui_win::WF_VISIBLE,  bShow );
        m_pRow[Row]->SetFlag( ui_win::WF_DISABLED, !bUsable );
    }
    UpdateLabels();
#ifdef A51_LOCAL_COOP_QA
    if( bShow )
    {
        qa_bot_Log( "setup page: players=%d kbm=%d inputs %d %d %d %d ingame=%d", (int)m_Players, (int)m_bKbm,
                    (int)m_Assign[0], (int)m_Assign[1], (int)m_Assign[2], (int)m_Assign[3], (int)bInGame );
    }
#endif
}

s32 coop_setup_page::FocusedRow( void ) const
{
    if( !m_bShow )
        return -1;
    for( s32 Row = 0; Row < ROWS; Row++ )
        if( m_pRow[Row] && m_pRow[Row]->IsFocused() )
            return Row;
    return -1;
}

//==============================================================================

//  The game device of an input with the layout in use right now.
s32 coop_setup_page::DeviceOf( s32 Input ) const
{
    if( Input == 1 )
        return 0;                                       // keyboard and mouse
    return (Input - 2) + input_GetPadDeviceOffset();    // gamepad p
}

xbool coop_setup_page::InputPresent( s32 Input ) const
{
    if( Input == 1 )
        return m_bKbm;
    if( (Input < 2) || (Input >= MAX_INPUTS + 1) )
        return FALSE;
    const s32 Device = DeviceOf( Input );
    return (Device >= 0) && (Device < 4) && g_Input.IsDevicePresent( INPUT_DEVICE_GAMEPAD, Device );
}

xbool coop_setup_page::KbmPlays( void ) const
{
    if( !m_bKbm )
        return FALSE;
    for( s32 i = 0; i < m_Players; i++ )
        if( m_Assign[i] == 1 )
            return TRUE;
    return FALSE;
}

//  From a51_coop.cfg (or automatic: inputs in order).
void coop_setup_page::Load( void )
{
    m_Players = m_bInGame ? LocalCoop_PlayerCount() : LocalCoop_ChosenPlayerCount();
    if( (m_Players < 2) || (m_Players > 4) )
        m_Players = 2;
    m_Players = MIN( m_Players, m_MaxPlayers );
    m_bKbm = LocalCoop_KbmSeparate();
    xbool bAnyMapped = FALSE;
    for( s32 i = 0; i < 4; i++ )
    {
        m_Assign[i] = 0;
        const s32 Device = (s32)x_floor( LocalCoop_ConfigF32( s_Keys[i], NULL, -1.0f ) + 0.5f );
        if( (Device < 0) || (Device > 3) || (i >= m_Players) )
            continue;
        bAnyMapped = TRUE;
        if( m_bKbm )
            m_Assign[i] = (Device == 0) ? 1 : (2 + Device - 1);
        else
            m_Assign[i] = 2 + Device;
    }
    // the 2-player swap (older settings) shows as pad 2 on player 1
    if( !bAnyMapped && !m_bKbm && (m_Players == 2) && LocalCoop_SwapPads() )
    {
        m_Assign[0] = 3;
        m_Assign[1] = 2;
    }
    // automatic for the players with none: keyboard/mouse first (if paired), then the gamepads
    for( s32 i = 0; i < m_Players; i++ )
    {
        if( m_Assign[i] != 0 )
            continue;
        for( s32 In = (m_bKbm ? 1 : 2); In < MAX_INPUTS + 1; In++ )
        {
            xbool bUsed = FALSE;
            for( s32 k = 0; k < 4; k++ )
                bUsed |= (m_Assign[k] == In);
            if( !bUsed )
            {
                m_Assign[i] = In;
                break;
            }
        }
    }
}

void coop_setup_page::Save( void )
{
    // Keyboard and mouse left off every player are unpaired: they control PAD 1's player.
    const xbool bSeparate = KbmPlays();
    if( !m_bInGame )
        LocalCoop_SetConfigValue( "players", m_Players );
    LocalCoop_SetConfigValue( "kbm_separate", bSeparate ? 1 : 0 );
    for( s32 i = 0; i < 4; i++ )
    {
        s32 Device = -1;
        const s32 In = m_Assign[i];
        if( (i < m_Players) && (In != 0) && !((In == 1) && !bSeparate) )
            Device = (In == 1) ? 0 : ((In - 2) + (bSeparate ? 1 : 0));
        LocalCoop_SetConfigValue( s_Keys[i], Device );
    }
    if( LocalCoop_SwapPads() )
        LocalCoop_SetSwapPads( FALSE );             // the input map replaces the 2-player swap
    LocalCoop_ReloadRules();
    if( m_bInGame )
    {
        // the running game: the keyboard/mouse layout and every player's input, at once
        LocalCoop_ApplyInputSettings();
        g_StateMgr.CoopApplyInputMap();
    }
    else
    {
        LocalCoop_SetPlayerCount( m_Players );      // applies the layout and the input map
        LocalCoop_SetPlayerCount( 1 );              // the menus stay single until a game starts
    }
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "setup saved: players=%d kbm=%d separate=%d assign=%d,%d,%d,%d ingame=%d", (int)m_Players, (int)m_bKbm,
                (int)bSeparate, (int)m_Assign[0], (int)m_Assign[1], (int)m_Assign[2], (int)m_Assign[3], (int)m_bInGame );
#endif
}

void coop_setup_page::UpdateLabels( void )
{
    if( !m_pRow[ROW_KBM] || !m_pRow[ROW_PLAYERS] || !m_pRow[ROW_DONE] || !m_pRow[ROW_BACK] )
        return;
    m_pRow[ROW_KBM]->SetLabel( xwstring( m_bKbm ? "Unpair KB+M" : "Pair KB+M" ) );
    m_pRow[ROW_PLAYERS]->SetLabel( xwstring( (const char*)xfs( "Players: %d", (int)m_Players ) ) );
    m_pRow[ROW_DONE]->SetLabel( xwstring( (m_bFromSettings || m_bInGame) ? "Done" : "Start" ) );
    m_pRow[ROW_BACK]->SetLabel( xwstring( "Back" ) );
}

//==============================================================================

void coop_setup_page::SetKbm( xbool bOn )
{
    m_bKbm = bOn;
    for( s32 i = 0; i < 4; i++ )
        if( m_Assign[i] == 1 )
            m_Assign[i] = 0;
    if( m_bKbm )
    {
        // paired: onto the first player without an input, else it waits in the row above
        for( s32 i = 0; i < m_Players; i++ )
            if( m_Assign[i] == 0 ) { m_Assign[i] = 1; break; }
        m_Flash[0] = 0.6f;
    }
    else
    {
        // unpaired: a player left without an input gets a free controller
        for( s32 i = 0; i < m_Players; i++ )
        {
            if( m_Assign[i] != 0 )
                continue;
            for( s32 In = 2; In < MAX_INPUTS + 1; In++ )
            {
                xbool bUsed = FALSE;
                for( s32 k = 0; k < m_Players; k++ )
                    bUsed |= (m_Assign[k] == In);
                if( !bUsed && InputPresent( In ) )
                {
                    m_Assign[i] = In;
                    break;
                }
            }
        }
    }
}

coop_setup_page::result coop_setup_page::Accept( s32 Row )
{
    switch( Row )
    {
        case ROW_KBM:
            SetKbm( !m_bKbm );
            break;
        case ROW_PLAYERS:
            if( m_bInGame )
                break;
            m_Players = (m_Players >= m_MaxPlayers) ? 2 : (m_Players + 1);
            for( s32 i = m_Players; i < 4; i++ )
                m_Assign[i] = 0;
            break;
        case ROW_DONE:
        {
            xbool bAll = TRUE;
            for( s32 i = 0; i < m_Players; i++ )
                if( (m_Assign[i] == 0) || !InputPresent( m_Assign[i] ) )
                    bAll = FALSE;
            if( !bAll )
            {
                m_Message = 3.0f;
                break;
            }
            Save();
            return RESULT_DONE;
        }
        default:
            return RESULT_BACK;
    }
    UpdateLabels();
    return RESULT_NONE;
}

//  Puts Input on Player's part (-1: off every part).  The input that was there goes to where
//  Input came from, so no two players ever share an input.
void coop_setup_page::Assign( s32 Input, s32 Player )
{
    s32 From = -1;
    for( s32 i = 0; i < 4; i++ )
        if( m_Assign[i] == Input )
            From = i;
    if( Player == From )
        return;
    const s32 There = (Player >= 0) ? m_Assign[Player] : 0;
    if( From >= 0 )
        m_Assign[From] = There;
    if( Player >= 0 )
        m_Assign[Player] = Input;
}

//  Left/right on an input: its icon to the next/previous part (or off).
void coop_setup_page::MoveInput( s32 Input, s32 Direction )
{
    s32 From = -1;
    for( s32 i = 0; i < m_Players; i++ )
        if( m_Assign[i] == Input )
            From = i;
    // the positions are: off (-1), part 0 .. part n-1
    s32 Pos = From + Direction;
    if( Pos >= m_Players ) Pos = -1;
    if( Pos < -1 )         Pos = m_Players - 1;
    Assign( Input, Pos );
    g_AudioMgr.Play( "Cusor_Norm" );
}

void coop_setup_page::Update( f32 DeltaTime )
{
    if( !m_bShow )
        return;
    if( m_Message > 0.0f )
        m_Message -= DeltaTime;

    const input_snapshot& Snap = g_Input.GetFrameSnapshot();
    for( s32 In = 1; In < MAX_INPUTS + 1; In++ )
    {
        const s32 k = In - 1;
        if( m_Flash[k] > 0.0f )
            m_Flash[k] -= DeltaTime;
        if( !InputPresent( In ) )
        {
            m_StickDir[k] = 0;
            continue;
        }
        xbool bAny = FALSE;
        s32   Dir  = 0;
        if( In == 1 )
        {
            // keyboard and mouse: a mouse button (anywhere on the screen) or one of the usual keys
            static const input_gadget s_KbmKeys[] = { INPUT_MOUSE_BTN_L, INPUT_MOUSE_BTN_R, INPUT_KBD_W, INPUT_KBD_A,
                                                      INPUT_KBD_S, INPUT_KBD_D, INPUT_KBD_SPACE, INPUT_KBD_RETURN,
                                                      INPUT_KBD_E, INPUT_KBD_LSHIFT };
            for( s32 g = 0; g < (s32)(sizeof(s_KbmKeys) / sizeof(s_KbmKeys[0])); g++ )
            {
                bAny |= Snap.IsPressed( s_KbmKeys[g], 0 );
                bAny |= Snap.WasPressed( s_KbmKeys[g], 0 );
            }
        }
        else
        {
            const s32 Device = DeviceOf( In );
            for( s32 g = INPUT_XBOX_BTN_START; g <= INPUT_XBOX_BTN_R_STICK; g++ )
                bAny |= Snap.IsPressed( (input_gadget)g, Device );
            for( s32 g = INPUT_XBOX_BTN_WHITE; g <= INPUT_XBOX_BTN_Y; g++ )
                bAny |= Snap.IsPressed( (input_gadget)g, Device );
            bAny |= (Snap.GetValue( INPUT_XBOX_L_TRIGGER, Device ) > 0.3f) || (Snap.GetValue( INPUT_XBOX_R_TRIGGER, Device ) > 0.3f);
            const f32 X = Snap.GetValue( INPUT_XBOX_STICK_LEFT_X, Device );
            bAny |= (x_abs( X ) > 0.5f) || (x_abs( Snap.GetValue( INPUT_XBOX_STICK_LEFT_Y, Device ) ) > 0.5f);
            if( Snap.IsPressed( INPUT_XBOX_BTN_LEFT, Device )  || (X < -0.6f) ) Dir = -1;
            if( Snap.IsPressed( INPUT_XBOX_BTN_RIGHT, Device ) || (X >  0.6f) ) Dir =  1;
        }
        if( bAny )
            m_Flash[k] = 0.4f;
        if( (Dir != 0) && (Dir != m_StickDir[k]) )
            MoveInput( In, Dir );
        m_StickDir[k] = Dir;
    }
    // an input that is gone leaves its part
    for( s32 i = 0; i < 4; i++ )
        if( (m_Assign[i] != 0) && (!InputPresent( m_Assign[i] ) || (i >= m_Players)) )
            m_Assign[i] = 0;
}

//==============================================================================

//  Part of the screen preview for Player (absolute UI coordinates).
irect coop_setup_page::PartRect( s32 Player ) const
{
    const s32 L = m_Dialog.l + PREVIEW_L, R = m_Dialog.l + PREVIEW_R;
    const s32 T = m_Dialog.t + PREVIEW_T, B = m_Dialog.t + PREVIEW_B;
    const s32 MX = (L + R) / 2, MY = (T + B) / 2;
    switch( m_Players )
    {
        case 3:  return (Player == 0) ? irect( L, T, R, MY ) : (Player == 1) ? irect( L, MY, MX, B ) : irect( MX, MY, R, B );
        case 4:  return irect( (Player & 1) ? MX : L, (Player < 2) ? T : MY, (Player & 1) ? R : MX, (Player < 2) ? MY : B );
        default: return (Player == 0) ? irect( L, T, R, MY ) : irect( L, MY, R, B );
    }
}

//  Where an input's icon is drawn: in its player's part, or in the row of free inputs.
irect coop_setup_page::IconRect( s32 Input ) const
{
    for( s32 i = 0; i < m_Players; i++ )
    {
        if( m_Assign[i] == Input )
        {
            const irect P = PartRect( i );
            const s32 CX = (P.l + P.r) / 2, CY = (P.t + P.b) / 2 + 8;
            return irect( CX - ICON_W / 2, CY - ICON_H / 2, CX + ICON_W / 2, CY + ICON_H / 2 );
        }
    }
    // free inputs: in a row above the preview
    s32 n = 0;
    for( s32 In = 1; In < Input; In++ )
    {
        xbool bAssigned = FALSE;
        for( s32 i = 0; i < m_Players; i++ )
            bAssigned |= (m_Assign[i] == In);
        if( InputPresent( In ) && !bAssigned )
            n++;
    }
    const s32 X = m_Dialog.l + 12 + n * (ICON_W + 6);
    const s32 Y = m_Dialog.t + 42;
    return irect( X, Y, X + ICON_W, Y + ICON_H );
}

void coop_setup_page::Render( void )
{
    if( !m_bShow )
        return;
    const s32 iFont = g_UiMgr->FindFont( "small" );

    // the screen preview, one part per player
    for( s32 i = 0; i < m_Players; i++ )
    {
        const irect P = PartRect( i );
        const xbool bEmpty = (m_Assign[i] == 0);
        const xcolor Fill = bEmpty ? xcolor( 60, 20, 20, 200 ) : xcolor( 20, 40, 30, 200 );
        g_UiMgr->RenderGouraudRect( irect( P.l + 1, P.t + 1, P.r - 1, P.b - 1 ), Fill, Fill, Fill, Fill, FALSE );
        g_UiMgr->RenderRect( P, xcolor( 200, 200, 200, 255 ), TRUE );
        g_UiMgr->RenderText( iFont, irect( P.l, P.t + 3, P.r, P.t + 20 ), ui_font::h_center | ui_font::v_top,
                             xcolor( 230, 230, 230, 255 ), (const char*)xfs( "PLAYER %d", (int)(i + 1) ) );
    }

    // the inputs
    for( s32 In = 1; In < MAX_INPUTS + 1; In++ )
    {
        if( !InputPresent( In ) )
            continue;
        irect Box = IconRect( In );
        if( m_Drag == In )
            Box = irect( m_DragX - ICON_W / 2, m_DragY - ICON_H / 2, m_DragX + ICON_W / 2, m_DragY + ICON_H / 2 );
        const xbool bFlash = (m_Flash[In - 1] > 0.0f);
        const xcolor Col = bFlash ? XCOLOR_WHITE : s_InputColors[In - 1];
        g_UiMgr->RenderGouraudRect( Box, Col, Col, Col, Col, FALSE );
        g_UiMgr->RenderRect( Box, bFlash ? xcolor( 255, 220, 0, 255 ) : XCOLOR_BLACK, TRUE );
        g_UiMgr->RenderText( iFont, Box, ui_font::h_center | ui_font::v_center, XCOLOR_BLACK,
                             (In == 1) ? "KB+M" : (const char*)xfs( "PAD %d", (int)(In - 1) ) );
    }

    RenderHelp();
}

//  The help, in a column to the right of the menu (owner: under and above the menu it was
//  sometimes hidden behind it).
void coop_setup_page::RenderHelp( void )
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

    struct line { const char* pText; xcolor Color; };
    line Lines[20];
    s32  n = 0;
    Lines[n].pText = "PLAYERS AND CONTROLLERS";                  Lines[n++].Color = Title;
    Lines[n].pText = "Drag an input onto a player,";            Lines[n++].Color = Body;
    Lines[n].pText = "or press left/right on your";             Lines[n++].Color = Body;
    Lines[n].pText = "controller. Press a button to";           Lines[n++].Color = Body;
    Lines[n].pText = "find yours: its icon flashes.";           Lines[n++].Color = Body;
    Lines[n].pText = "";                                        Lines[n++].Color = Body;
    Lines[n].pText = "KEYBOARD AND MOUSE (KB+M)";                Lines[n++].Color = Title;
    if( !m_bKbm )
    {
        Lines[n].pText = "Now: they control the player";        Lines[n++].Color = Body;
        Lines[n].pText = "of PAD 1.";                           Lines[n++].Color = Body;
        Lines[n].pText = "Press \"Pair KB+M\" (under the";     Lines[n++].Color = Body;
        Lines[n].pText = "players) to give them a player";      Lines[n++].Color = Body;
        Lines[n].pText = "of their own.";                       Lines[n++].Color = Body;
    }
    else
    {
        if( KbmPlays() )
        {
            Lines[n].pText = "Now: paired, KB+M is a player.";  Lines[n++].Color = Body;
        }
        else
        {
            Lines[n].pText = "Now: paired but on no player:";   Lines[n++].Color = Body;
            Lines[n].pText = "they control PAD 1's player.";    Lines[n++].Color = Body;
        }
        Lines[n].pText = "Left-click: the KB+M icon flashes.";  Lines[n++].Color = Body;
        Lines[n].pText = "Press \"Unpair KB+M\" (under the";   Lines[n++].Color = Body;
        Lines[n].pText = "players) to give them back to";       Lines[n++].Color = Body;
        Lines[n].pText = "the player of PAD 1.";                Lines[n++].Color = Body;
    }
    if( m_bInGame )
    {
        Lines[n].pText = "";                                                Lines[n++].Color = Body;
        Lines[n].pText = "Done applies the changes at once.";   Lines[n++].Color = Body;
    }
    if( m_Message > 0.0f )
    {
        Lines[n].pText = "";                                                Lines[n++].Color = Body;
        Lines[n].pText = "Every player needs an input.";                    Lines[n++].Color = Warn;
    }

    for( s32 i = 0; i < n; i++, y += Line )
    {
        if( !Lines[i].pText[0] )
            continue;
        g_UiMgr->RenderText( iFont, irect( L, y, R, y + Line + 4 ), ui_font::h_left | ui_font::v_top,
                             Lines[i].Color, Lines[i].pText );
    }
}

//==============================================================================

xbool coop_setup_page::PointerDown( s32 x, s32 y )
{
    if( !m_bShow )
        return FALSE;
    // a left click anywhere finds the keyboard and mouse (owner: also beside the menu)
    if( m_bKbm )
        m_Flash[0] = 0.4f;
    for( s32 In = 1; In < MAX_INPUTS + 1; In++ )
    {
        if( InputPresent( In ) && IconRect( In ).PointInRect( x, y ) )
        {
            m_Drag  = In;
            m_DragX = x;
            m_DragY = y;
            return TRUE;
        }
    }
    return FALSE;
}

xbool coop_setup_page::PointerMove( s32 x, s32 y )
{
    if( m_Drag == 0 )
        return FALSE;
    m_DragX = x;
    m_DragY = y;
    return TRUE;
}

xbool coop_setup_page::PointerUp( s32 x, s32 y )
{
    if( m_Drag == 0 )
        return FALSE;
    s32 Target = -1;
    for( s32 i = 0; i < m_Players; i++ )
        if( PartRect( i ).PointInRect( x, y ) )
            Target = i;
    Assign( m_Drag, Target );
    m_Drag = 0;
    g_AudioMgr.Play( "Select_Norm" );
    return TRUE;
}

#endif // A51_LOCAL_COOP
