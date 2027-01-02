//==============================================================================
//  CoopLobbyPanel.cpp - see CoopLobbyPanel.hpp
//==============================================================================

#include "Entropy.hpp"
#include "CoopLobbyPanel.hpp"

#ifdef A51_LOCAL_COOP

#include "e_Input.hpp"
#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_renderer.hpp"
#include "UI/ui_dlg_vkeyboard.hpp"
#include "AudioMgr/AudioMgr.hpp"
#include "NetworkMgr/Game/CoopLobby.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "StateMgr/StateMgr.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

static const xcolor s_Title( 255, 230, 140, 255 );
static const xcolor s_Body ( 200, 235, 200, 255 );
static const xcolor s_Dim  ( 140, 175, 140, 255 );
static const s32    PLAYER_ROW = 30;
static const s32    MARGIN     = 6;

//==============================================================================

coop_lobby_panel::coop_lobby_panel( void )
{
    m_bOn = m_bHost = m_bTyping = m_bTypeDone = m_bTypeOk = m_bWriting = m_bSent = m_bEnter = m_bEnterUsed = FALSE;
    m_Say[0]   = 0;
    m_nSay     = 0;
#ifdef A51_LOCAL_COOP_QA
    m_QaNext   = m_QaHold = 0;
#endif
    m_bShow    = TRUE;
    m_UserID   = 0;
    m_Focus    = -1;
    m_Revision = 0;
    m_Line     = 16;
    m_nInfo    = m_nChat = 0;
    m_HomeRows   = 0;
    m_bHomeShown = FALSE;
    for( s32 i = 0; i < 12; i++ )
        m_Portrait[i] = -1;
    m_Dialog.Clear();
    m_Screen.Clear();
    m_ListBox.Clear();
    m_InfoBox.Clear();
    m_ChatBox.Clear();
    m_SayBox.Clear();
    for( s32 i = 0; i < 4; i++ )
        m_PlayerBox[i].Clear();
}

coop_lobby_panel::~coop_lobby_panel( void )
{
    Kill();
}

void coop_lobby_panel::Init( s32 UserID, xbool bHost )
{
    static const char* const s_Files[12] =
    {
        "AVATARS/UI_AVATAR_HAZ_1.XBMP",  "AVATARS/UI_AVATAR_HAZ_2.XBMP",  "AVATARS/UI_AVATAR_HAZ_3.XBMP",  "AVATARS/UI_AVATAR_HAZ_4.XBMP",
        "AVATARS/UI_AVATAR_SPEC_1.XBMP", "AVATARS/UI_AVATAR_SPEC_2.XBMP", "AVATARS/UI_AVATAR_SPEC_3.XBMP", "AVATARS/UI_AVATAR_SPEC_4.XBMP",
        "AVATARS/UI_AVATAR_TECH_1.XBMP",  "AVATARS/UI_AVATAR_TECH_2.XBMP",  "AVATARS/UI_AVATAR_TECH_3.XBMP",  "AVATARS/UI_AVATAR_TECH_4.XBMP",
    };
    Kill();
    m_bOn      = TRUE;
    m_bShow    = TRUE;
    m_bHost    = bHost;
    m_HomeRows   = 0;
    m_bHomeShown = FALSE;
    m_UserID   = UserID;
    m_Focus    = -1;
    m_Revision = 0;
    for( s32 i = 0; i < 12; i++ )
        m_Portrait[i] = g_UiMgr->LoadBitmap( xfs( "lobbyavatar%d", (int)i ), s_Files[i] );
    TakeSkins();
}

void coop_lobby_panel::Kill( void )
{
    if( !m_bOn )
        return;
    m_bOn = FALSE;
    StopWriting();
    for( s32 i = 0; i < 12; i++ )
    {
        if( m_Portrait[i] != -1 )
            g_UiMgr->UnloadBitmap( xfs( "lobbyavatar%d", (int)i ) );
        m_Portrait[i] = -1;
    }
}

void coop_lobby_panel::Show( xbool bShow )
{
    m_bShow = bShow;
    if( !bShow )
    {
        m_Focus = -1;
        m_bHomeShown = FALSE;
        m_Revision   = 0;
        StopWriting();
    }
}

//==============================================================================
//  Skins: each player of this PC has a profile that keeps his.
//==============================================================================

const char* coop_lobby_panel::SkinName( s32 Skin )
{
    static const char* const s_Names[16] = { "Hazmat 1",     "Hazmat 2",     "Hazmat 3",     "Hazmat 4",
                                             "Spec Ops 1",   "Spec Ops 2",   "Spec Ops 3",   "Spec Ops 4",
                                             "Technician 1", "Technician 2", "Technician 3", "Technician 4",
                                             "HD Hazmat 1",  "HD Hazmat 2",  "HD Hazmat 3",  "HD Hazmat 4" };
    return IN_RANGE( 0, Skin, 15 ) ? s_Names[Skin] : s_Names[0];
}

void coop_lobby_panel::TakeSkins( void )
{
    g_StateMgr.CoopPrepareSecondProfile();
    for( s32 i = 0; i < coop_lobby::LocalCount(); i++ )
    {
        s32 Skin = g_StateMgr.GetActiveProfile( g_StateMgr.CoopProfileIndexOfSlot( i ) ).GetAvatarID();
        //  The plain Hazmat bodies stay the default until the HD suits are finished (Vortex 2027-01-02); HD Hazmat 1-4 are chosen by hand.
        if( !IN_RANGE( 0, Skin, 15 ) )
            Skin = i;
        coop_lobby::SetSkin( i, Skin );
    }
}

void coop_lobby_panel::StoreSkin( s32 Local, s32 Skin )
{
    g_StateMgr.GetActiveProfile( g_StateMgr.CoopProfileIndexOfSlot( Local ) ).SetAvatarID( Skin );
    if( Local == 0 )
        g_StateMgr.GetPendingProfile().SetAvatarID( Skin );     // the campaign menu's pages save this copy
    coop_lobby::SetSkin( Local, Skin );
}

//  Has one of the first Before players this skin?
xbool coop_lobby_panel::IsTaken( s32 Skin, s32 Before )
{
    for( s32 i = 0; (i < Before) && (i < coop_lobby::PlayerCount()); i++ )
        if( coop_lobby::Player( i ).Skin == Skin )
            return TRUE;
    return FALSE;
}

void coop_lobby_panel::NextSkin( s32 Local )
{
    s32 Skin = coop_lobby::Skin( Local );
    for( s32 Try = 0; Try < 16; Try++ )
    {
        Skin = LocalCoop_SkinListAt( LocalCoop_SkinListPos( Skin ) + 1 );      // the list order: HD Hazmat 1-4 first, then the 12 bodies
        if( !IsTaken( Skin, 4 ) )
            break;
    }
    StoreSkin( Local, Skin );
    LocalCoop_SetConfigValue( "lobby_skin_picked", 1 );         // from now on his choice is kept
    g_StateMgr.CoopSaveProfilesNow();
}

//==============================================================================
//  Text
//==============================================================================

xstring coop_lobby_panel::Wrap( s32 iFont, const char* pText, s32 Width, s32* pLines )
{
    ui_font* pFont = g_UiMgr->GetFont( iFont );
    xstring  Out;
    char     Row[256];
    s32      n = 0, Space = -1, nLines = 1;         // Space: the last place to break

    for( const char* p = pText; ; p++ )
    {
        const xbool bEnd = (*p == 0) || (*p == '\n');
        if( !bEnd )
        {
            if( *p == ' ' )
                Space = n;
            Row[n++] = *p;
        }
        Row[n] = 0;
        irect Size;
        Size.Clear();
        if( pFont && n )
            pFont->TextSize( Size, Row );
        if( (Size.GetWidth() > Width) && (n > 1) && ((*p != ' ') || bEnd) )
        {
            // the word that no longer fits goes to the next line; one without spaces is cut
            const s32 Cut  = (Space > 0) ? Space : n - 1;
            const s32 From = (Space > 0) ? Space + 1 : n - 1;
            char      Rest[256];
            x_strcpy( Rest, &Row[From] );
            Row[Cut] = 0;
            Out += Row;
            Out += "\n";
            nLines++;
            x_strcpy( Row, Rest );
            n     = x_strlen( Row );
            Space = -1;
        }
        else if( n >= (s32)sizeof(Row) - 1 )
            break;
        if( bEnd )
        {
            Out += Row;
            n = 0; Space = -1; Row[0] = 0;
            if( *p == 0 )
                break;
            Out += "\n";
            nLines++;
        }
    }
    if( pLines )
        *pLines = nLines;
    return Out;
}

void coop_lobby_panel::AddRows( row* pRows, s32& n, s32 Max, const char* pText, xcolor Color )
{
    const xstring Text = Wrap( g_UiMgr->FindFont( "small" ), pText, m_ChatBox.GetWidth() - 2 * MARGIN );
    char          Row[256];
    s32           k = 0;
    for( const char* p = (const char*)Text; ; p++ )
    {
        if( *p && (*p != '\n') )
        {
            if( k < (s32)sizeof(Row) - 1 )
                Row[k++] = *p;
            continue;
        }
        Row[k] = 0;
        k      = 0;
        if( n == Max )                          // the oldest goes
        {
            for( s32 i = 1; i < Max; i++ )
                pRows[i - 1] = pRows[i];
            n--;
        }
        pRows[n].Text    = Row;
        pRows[n++].Color = Color;
        if( *p == 0 )
            break;
    }
}

//==============================================================================

static s32 TextWidth( const char* pText )
{
    const ui_font* pFont = g_UiMgr->GetFont( g_UiMgr->FindFont( "small" ) );
    irect          Size;
    Size.Clear();
    if( pFont )
        pFont->TextSize( Size, pText );
    return Size.GetWidth();
}

//  The home network's row; its name gets shorter where "(hide)" has no room behind the address.
//  Covered it is the name alone: the blur and "(show)" are drawn behind it.
static xstring HomeRow( const coop_lobby::address& A, xbool bShown, s32 Width )
{
    const char* pRest  = A.Label + 12;                  // "Home network", and what follows
    xstring     Name( A.Label );
    if( TextWidth( xfs( "%s: %s (hide)", A.Label, A.IP ) ) > Width )
        Name = xstring( xfs( "Home%s", pRest ) );
    return xstring( bShown ? xfs( "%s: %s (hide)", (const char*)Name, A.IP ) : xfs( "%s: ", (const char*)Name ) );
}

void coop_lobby_panel::Layout( const irect& Dialog )
{
    const irect Screen = g_UIRenderer.GetViewport().GetLogicalClipBounds();
    if( (m_Revision == coop_lobby::Revision()) && (Dialog == m_Dialog) && (Screen == m_Screen) )
        return;
    m_Revision = coop_lobby::Revision();
    m_Dialog   = Dialog;
    m_Screen   = Screen;

    const ui_font* pFont = g_UiMgr->GetFont( g_UiMgr->FindFont( "small" ) );
    m_Line = pFont ? MAX( 12, pFont->GetLineHeight() + 1 ) : 16;

    // between the menu and the edge of the screen; on a narrow screen over the menu's frame
    const s32 R = Screen.r - 12;
    const s32 L = MIN( Dialog.r + 10, R - 180 );
    const s32 T = Screen.t + 16;
    const s32 B = Screen.b - 30;                // the button help is below

    m_ListBox.Set( L, T, R, T + m_Line + 4 + 4 * PLAYER_ROW + 4 );
    for( s32 i = 0; i < 4; i++ )
        m_PlayerBox[i].Set( L + 2, T + m_Line + 4 + i * PLAYER_ROW, R - 2, T + m_Line + 4 + (i + 1) * PLAYER_ROW );
    m_ChatBox.Set( L, m_ListBox.b + 6, R, B );  // the width is needed for the texts

    m_nInfo    = 0;
    m_HomeRows = 0;
    if( m_bHost )
    {
        coop_lobby::address List[4];
        const s32 n = coop_lobby::Addresses( List, 4 );
        AddRows( m_Info, m_nInfo, MAX_ROWS, "YOUR ADDRESS", s_Title );
        for( s32 i = 0; i < n; i++ )
        {
            const xbool   bHome = (x_strncmp( List[i].Label, "Home network", 12 ) == 0);
            const xstring Row( bHome ? HomeRow( List[i], m_bHomeShown, m_ChatBox.GetWidth() - 2 * MARGIN ) : xstring( xfs( "%s: %s", List[i].Label, List[i].IP ) ) );
            const s32     First = m_nInfo;
            AddRows( m_Info, m_nInfo, MAX_ROWS, Row, s_Body );
            for( s32 k = First; bHome && (k < m_nInfo); k++ )       // on a narrow screen it takes two
                m_HomeRows |= 1u << k;
        }
        if( n == 0 )
            AddRows( m_Info, m_nInfo, MAX_ROWS, "No network found.", s_Body );
        // the longest help that leaves the chat enough rows
        static const char* s_pHelp[] =
        {
            "All PCs must be on the same home network or VPN. Join finds this game, or type the address.",
            "Everyone: same network or VPN.",
            NULL
        };
        const s32 nAddress = m_nInfo;
        for( s32 i = 0; s_pHelp[i]; i++ )
        {
            m_nInfo = nAddress;
            AddRows( m_Info, m_nInfo, MAX_ROWS, s_pHelp[i], s_Dim );
            if( (B - 2 * m_Line - 30) - (m_ListBox.b + m_nInfo * m_Line + 8) >= 4 * m_Line )
                break;
            m_nInfo = nAddress;
        }
    }
    m_InfoBox.Set( L, m_ListBox.b + 6, R, m_ListBox.b + 6 + (m_bHost ? m_nInfo * m_Line + 8 : 0) );
    m_ChatBox.Set( L, m_bHost ? m_InfoBox.b + 6 : m_ListBox.b + 6, R, B );
    m_SayBox.Set( L + 4, B - m_Line - 10, R - 4, B - 4 );

    m_nChat = 0;
    const s32 nRoom = MAX( 1, MIN( (s32)MAX_ROWS, (m_SayBox.t - m_ChatBox.t - m_Line - 6) / m_Line ) );
    for( s32 i = 0; i < coop_lobby::LineCount(); i++ )
    {
        const coop_lobby::line& Said = coop_lobby::Line( i );
        const xstring           Text( xfs( Said.bNote ? "%s %s" : "%s: %s", Said.Name, Said.Text ) );
        AddRows( m_Chat, m_nChat, nRoom, Text, Said.bNote ? s_Dim : s_Body );
    }

#ifdef A51_LOCAL_COOP_QA
    {
        // TEST ONLY: does every line fit, and does nothing overlap?
        s32 Widest = 0;
        for( s32 i = 0; pFont && (i < m_nInfo + m_nChat); i++ )
        {
            irect Size;
            pFont->TextSize( Size, (i < m_nInfo) ? m_Info[i].Text : m_Chat[i - m_nInfo].Text );
            Widest = MAX( Widest, Size.GetWidth() );
        }
        const xbool bFits = (Widest <= R - L - 2 * MARGIN) && (m_InfoBox.b < m_ChatBox.b) && (m_ChatBox.b <= Screen.b) && (R <= Screen.r) && (nRoom >= 3);
        qa_bot_Log( "online lobby layout: %s screen=%d,%d,%d,%d menu=%d..%d panel=%d..%d widest=%d of %d info=%d rows chat=%d of %d rows line=%d",
                    bFits ? "ok" : "BAD", (int)Screen.l, (int)Screen.t, (int)Screen.r, (int)Screen.b, (int)Dialog.l, (int)Dialog.r, (int)L, (int)R,
                    (int)Widest, (int)(R - L - 2 * MARGIN), (int)m_nInfo, (int)m_nChat, (int)nRoom, (int)m_Line );
    }
#endif
}

//==============================================================================

static void RenderBox( const irect& Box )
{
    const xcolor Back( 8, 30, 14, 200 );
    g_UiMgr->RenderGouraudRect( Box, Back, Back, Back, Back, FALSE );
    g_UiMgr->RenderRect( Box, xcolor( 79, 160, 80, 255 ), TRUE );
}

//  As the band behind the chosen row of a menu: brightest in the middle, slowly pulsing.
void coop_lobby_panel::RenderBand( const irect& Box )
{
    const s32    Middle = (Box.t + Box.b) / 2;
    const xcolor Edge( 210, 235, 205, 0 );
    const xcolor Lit ( 210, 235, 205, (u8)(56 + g_UiMgr->GetHighlightAlpha()) );
    g_UiMgr->RenderGouraudRect( irect( Box.l, Box.t, Box.r, Middle ), Edge, Lit, Lit, Edge, FALSE );
    g_UiMgr->RenderGouraudRect( irect( Box.l, Middle, Box.r, Box.b ), Lit, Edge, Edge, Lit, FALSE );
}

xbool coop_lobby_panel::IsPointedAt( const irect& Box ) const
{
    if( m_bTyping || (g_UiMgr->GetInputDevice( m_UserID ) != ui_input_device::Mouse) )
        return FALSE;
    s32 x, y;
    g_UiMgr->GetMousePos( m_UserID, x, y );
    return Box.PointInRect( x, y );
}

void coop_lobby_panel::Render( const irect& Dialog )
{
    if( !m_bOn || !m_bShow || g_UiMgr->IsScreenScaling() )
        return;
    Layout( Dialog );

    const s32 iFont = g_UiMgr->FindFont( "small" );
    const u32 Left  = ui_font::h_left | ui_font::v_top;
    const s32 L     = m_ListBox.l + MARGIN;
    const s32 R     = m_ListBox.r - MARGIN;
    const s32 nHere = coop_lobby::PlayerCount();

    // the players
    RenderBox( m_ListBox );
    g_UiMgr->RenderText( iFont, irect( L, m_ListBox.t + 3, R, m_ListBox.t + 3 + m_Line + 4 ), Left, s_Title, "LOBBY" );
    g_UiMgr->RenderText( iFont, irect( L, m_ListBox.t + 3, R, m_ListBox.t + 3 + m_Line + 4 ), ui_font::h_right | ui_font::v_top, s_Title,
                         (const char*)xfs( "%d of 4", (int)nHere ) );
    for( s32 i = 0; i < 4; i++ )
    {
        const irect& Box = m_PlayerBox[i];
        if( i >= nHere )
        {
            g_UiMgr->RenderText( iFont, irect( L, Box.t, R, Box.b ), ui_font::h_left | ui_font::v_center, s_Dim, "free place" );
            continue;
        }
        const coop_lobby::player& P = coop_lobby::Player( i );
        const xbool bLit = P.bMine && ((m_Focus == P.Local) || IsPointedAt( Box ));
        if( bLit )
            RenderBand( Box );
        const s32 Picture = (P.Skin >= 12) ? (P.Skin - 12) : P.Skin;      // HD Hazmat N: the picture of Hazmat N, marked "HD"
        if( IN_RANGE( 0, Picture, 11 ) && (m_Portrait[Picture] != -1) )
            g_UiMgr->RenderBitmap( m_Portrait[Picture], irect( L, Box.t + 2, L + PLAYER_ROW - 4, Box.b - 2 ) );
        if( P.Skin >= 12 )
            g_UiMgr->RenderText( iFont, irect( L, Box.t + 2, L + PLAYER_ROW - 6, Box.b - 2 ), ui_font::h_right | ui_font::v_bottom, xcolor( 255, 230, 90, 255 ), "HD" );
        const irect Text( L + PLAYER_ROW, Box.t, R, Box.t + PLAYER_ROW / 2 + 2 );
        const irect Below( L + PLAYER_ROW, Box.t + PLAYER_ROW / 2 - 1, R, Box.b + 2 );
        g_UiMgr->RenderText( iFont, Text, Left | ui_font::clip_ellipsis, P.bMine ? xcolor( 255, 255, 255, 255 ) : s_Body, P.Name );
        g_UiMgr->RenderText( iFont, Below, Left, s_Dim, SkinName( P.Skin ) );
        if( P.bMine )
            g_UiMgr->RenderText( iFont, Below, ui_font::h_right | ui_font::v_top, bLit ? s_Title : s_Dim, "change" );
        else if( P.bHost )
            g_UiMgr->RenderText( iFont, Below, ui_font::h_right | ui_font::v_top, s_Dim, "host" );
    }

    // the addresses
    if( m_bHost )
    {
        RenderBox( m_InfoBox );
        const xbool bHomeLit = m_HomeRows && ((m_Focus == coop_lobby::LocalCount()) || IsPointedAt( HomeBox() ));
        if( bHomeLit )
            RenderBand( HomeBox() );
        for( s32 i = 0; i < m_nInfo; i++ )
        {
            if( m_bHomeShown || !(m_HomeRows & (1u << i)) )
                continue;
            // blurred: zeros, not the real digits, drawn several times side by side; fewer where
            // "(show)" has no room
            const s32   Y      = m_InfoBox.t + 3 + i * m_Line;
            const s32   X      = L + TextWidth( (const char*)m_Info[i].Text ) + 4;
            const s32   Show   = TextWidth( "(show)" );
            const char* pZeros = "000.000.000.00";
            while( pZeros[4] && (X + TextWidth( pZeros ) + 8 + Show > R) )
                pZeros++;
            for( s32 k = 0; k < 9; k++ )
            {
                const s32 dx = (k % 3) * 2 - 2, dy = k / 3 - 1;
                g_UiMgr->RenderText( iFont, irect( X + dx, Y + dy, R + 4, Y + dy + m_Line + 4 ), Left, xcolor( 200, 235, 200, 45 ), pZeros );
            }
            const s32 S = X + TextWidth( pZeros ) + 8;
            g_UiMgr->RenderText( iFont, irect( S, Y, S + Show + 4, Y + m_Line + 4 ), Left, bHomeLit ? s_Title : s_Body, "(show)" );
        }
        for( s32 i = 0; i < m_nInfo; i++ )
            g_UiMgr->RenderText( iFont, irect( L, m_InfoBox.t + 3 + i * m_Line, R, m_InfoBox.t + 7 + (i + 1) * m_Line ), Left, m_Info[i].Color, (const char*)m_Info[i].Text );
    }

    // the chat
    RenderBox( m_ChatBox );
    g_UiMgr->RenderText( iFont, irect( L, m_ChatBox.t + 3, R, m_ChatBox.t + 7 + m_Line ), Left, s_Title, "CHAT" );
    for( s32 i = 0; i < m_nChat; i++ )
        g_UiMgr->RenderText( iFont, irect( L, m_ChatBox.t + 3 + (i + 1) * m_Line, R, m_ChatBox.t + 7 + (i + 2) * m_Line ), Left, m_Chat[i].Color, (const char*)m_Chat[i].Text );
    const xbool bChat = m_bWriting || ((m_Focus == ChatFocus()) && !m_bSent);      // (the mouse over it: no frame)
    const irect Text( m_SayBox.l + 4, m_SayBox.t, m_SayBox.r - 4, m_SayBox.b );
    g_UiMgr->RenderRect( m_SayBox, xcolor( 0, 0, 0, 120 ), FALSE );
    if( bChat || IsPointedAt( m_ChatBox ) )
        RenderBand( m_SayBox );
    g_UiMgr->RenderRect( m_SayBox, bChat ? s_Title : xcolor( 79, 160, 80, 255 ), TRUE );
    if( !m_bWriting )
    {
        const xbool bPad = (g_UiMgr->GetInputDevice( m_UserID ) == ui_input_device::Gamepad);
        g_UiMgr->RenderText( iFont, Text, ui_font::h_left | ui_font::v_center, bChat ? s_Body : s_Dim,
                             (bPad && (m_Focus < 0)) ? "Right: skin and chat" : (m_bSent && !bPad) ? "Enter: write a message" : "Write a message" );
        return;
    }

    // the end of the line, with the cursor behind it
    ui_font*    pFont = g_UiMgr->GetFont( iFont );
    const char* pShow = m_Say;
    irect       Size;
    Size.Clear();
    for( ; pFont && *pShow; pShow++ )
    {
        pFont->TextSize( Size, pShow );
        if( Size.GetWidth() <= Text.GetWidth() - 4 )
            break;
    }
    if( !*pShow )
        Size.Clear();
    if( m_nSay )
        g_UiMgr->RenderText( iFont, Text, ui_font::h_left | ui_font::v_center, xcolor( 255, 255, 255, 255 ), pShow );
    else
        g_UiMgr->RenderText( iFont, irect( Text.l + 4, Text.t, Text.r, Text.b ), ui_font::h_left | ui_font::v_center, s_Dim, "Write a message" );
    if( x_fmod( g_UiMgr->GetAlphaTime() * 2.0f, 1.0f ) < 0.6f )
        g_UiMgr->RenderRect( irect( Text.l + Size.GetWidth() + 1, m_SayBox.t + 5, Text.l + Size.GetWidth() + 2, m_SayBox.b - 5 ), s_Title, FALSE );
}

//==============================================================================

//  The bar reads Enter from the keyboard itself.  As the menu's Accept it got lost: after a click
//  into the bar the joining PC's menu had no button that took it, and with controllers connected it
//  could count as one of theirs (owner 2027-01-02).
static xbool IsEnterDown( void )
{
    const input_snapshot& Keys = g_Input.GetFrameSnapshot();
    return Keys.IsPressed( INPUT_KBD_RETURN )      || Keys.WasPressed( INPUT_KBD_RETURN ) ||
           Keys.IsPressed( INPUT_KBD_NUMPADENTER ) || Keys.WasPressed( INPUT_KBD_NUMPADENTER );
}

void coop_lobby_panel::Update( f32 DeltaTime )
{
    if( !m_bOn )
        return;
    const xbool bEnterDown = IsEnterDown();
    const xbool bEnter     = bEnterDown && !m_bEnter;
    m_bEnter      = bEnterDown;
    m_bEnterUsed &= bEnterDown;

    // no two alike: who came later changes
    for( s32 i = 0; i < coop_lobby::PlayerCount(); i++ )
    {
        const coop_lobby::player P = coop_lobby::Player( i );
        if( !P.bMine || !IsTaken( P.Skin, i ) )
            continue;
        s32 Skin = P.Skin;
        for( s32 Try = 0; (Try < 16) && IsTaken( Skin, 4 ); Try++ )
            Skin = LocalCoop_SkinListAt( LocalCoop_SkinListPos( Skin ) + 1 );
        StoreSkin( P.Local, Skin );
    }

    // the on-screen keyboard's line
    if( m_bTyping && m_bTypeDone )
    {
        m_bTyping = FALSE;
        if( m_bTypeOk )
            coop_lobby::Say( xstring( m_Typed ) );
    }

#ifdef A51_LOCAL_COOP_QA
    if( (m_QaHold > 0) && (--m_QaHold == 0) )
        qa_bot_Key( 28, FALSE );
    if( (m_QaHold == 0) && !m_bEnter && m_bSent && !m_bWriting && (m_QaNext < m_QaKeys.GetLength()) )
    {
        m_bSent    = FALSE;                     // Enter again
        m_bWriting = TRUE;
        m_Keys.Reset();
    }
#endif

    // the bar
    if( m_bWriting )
    {
        char Typed[8];
        const s32 n = m_Keys.Read( Typed, 8, DeltaTime );
#ifdef A51_LOCAL_COOP_QA
        if( m_QaHold > 0 )
            {}
        else if( m_QaNext < m_QaKeys.GetLength() )
        {
            // as if the system had delivered it: read in the next frame
            const char Key[2] = { m_QaKeys.GetAt( m_QaNext++ ), 0 };
            if( Key[0] == '\n' )
            {
                m_QaHold = 4;                   // the real key, down for some frames
                qa_bot_Key( 28, TRUE );
            }
            else if( input_IsTextOn() )
                input_PushText( Key );
            else
                m_QaNext--;                     // not on yet
        }
#endif
        for( s32 i = 0; i < n; i++ )
        {
            if( m_nSay < MIN( (s32)sizeof(m_Say), (s32)coop_lobby::TEXT_LENGTH ) - 1 )
                m_Say[m_nSay++] = Typed[i];
            else
                g_AudioMgr.Play( "InvalidEntry" );
            m_Say[m_nSay] = 0;
        }
        if( bEnter )
        {
            m_bEnterUsed = TRUE;
#ifdef A51_LOCAL_COOP_QA
            if( m_QaHold == 0 )
            {
                const input_snapshot& Keys = g_Input.GetFrameSnapshot();
                qa_bot_Log( "online lobby bar: an Enter the test didn't press, held=%d was=%d pad=%d", (int)Keys.IsPressed( INPUT_KBD_RETURN ),
                            (int)Keys.WasPressed( INPUT_KBD_RETURN ), (int)Keys.IsPressed( INPUT_KBD_NUMPADENTER ) );
            }
#endif
            SendLine();
        }
    }
}

//  Backspace comes from the menu, which also repeats it.
xbool coop_lobby_panel::Delete( void )
{
    if( !m_bOn || !m_bWriting )
        return FALSE;
    if( m_nSay > 0 )
        m_Say[--m_nSay] = 0;
    return TRUE;
}

//  Enter: the message goes out and the bar lets go (owner 2027-01-01).  The next Enter is still
//  the chat's, so it opens the bar again and doesn't press a button of the menu.
void coop_lobby_panel::SendLine( void )
{
    if( m_nSay == 0 )
    {
        StopWriting();
        m_Focus = -1;
        return;
    }
    const s32 nLetters = m_nSay;
    coop_lobby::Say( m_Say );
    StopWriting();
    m_Focus = ChatFocus();
    m_bSent = TRUE;
    (void)nLetters;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online lobby bar: sent %d letters, still writing=%d", (int)nLetters, (int)m_bWriting );
#endif
}

void coop_lobby_panel::StopWriting( void )
{
    m_bSent    = FALSE;
    m_bWriting = FALSE;
    m_Say[0]   = 0;
    m_nSay     = 0;
}

void coop_lobby_panel::OpenChat( void )
{
    if( m_bTyping || m_bWriting || !m_bOn || !m_bShow )
        return;
    const xbool bEnterDown = IsEnterDown();
    if( bEnterDown || (g_UiMgr->GetInputDevice( m_UserID ) != ui_input_device::Gamepad) )
    {
        StopWriting();
        m_bEnter   = bEnterDown;                // the press that opens it doesn't send
        m_bWriting = TRUE;
        m_Focus    = ChatFocus();
        m_Keys.Reset();
        return;
    }
    irect r = g_UiMgr->GetUserBounds( m_UserID );
    ui_dlg_vkeyboard* pKeyboard = (ui_dlg_vkeyboard*)g_UiMgr->OpenDialog( m_UserID, "ui_vkeyboard", r, NULL, ui_win::WF_VISIBLE | ui_win::WF_INPUTMODAL );
    if( !pKeyboard )
        return;
    m_Typed = xwstring( "" );
    pKeyboard->Configure( FALSE );
    pKeyboard->ConnectString( &m_Typed, coop_lobby::TEXT_LENGTH );
    pKeyboard->SetReturn( &m_bTypeDone, &m_bTypeOk );
    pKeyboard->SetLabel( xwstring( "Write a message" ) );
    m_bTyping   = TRUE;
    m_bTypeDone = FALSE;
    m_bTypeOk   = FALSE;
}

#ifdef A51_LOCAL_COOP_QA
void coop_lobby_panel::QaType( const char* pText )
{
    StopWriting();
    m_bWriting = TRUE;
    m_Focus    = ChatFocus();
    m_Keys.Reset();
    m_QaKeys   = pText;
    m_QaNext   = 0;
}
#endif

//  Before the menu goes away by itself (the host has started).
void coop_lobby_panel::CloseChat( void )
{
    if( m_bTyping && !m_bTypeDone )
        g_UiMgr->EndDialog( m_UserID, TRUE );
    m_bTyping = FALSE;
    StopWriting();
}

//==============================================================================

s32 coop_lobby_panel::ChatFocus( void ) const
{
    return coop_lobby::LocalCount() + (m_HomeRows ? 1 : 0);
}

//  The rows with the home network's addresses (they follow each other).
irect coop_lobby_panel::HomeBox( void ) const
{
    s32 First = 0, Last = 0;
    for( s32 i = m_nInfo - 1; i >= 0; i-- )
        if( m_HomeRows & (1u << i) )
            First = i;
    for( s32 i = 0; i < m_nInfo; i++ )
        if( m_HomeRows & (1u << i) )
            Last = i;
    return irect( m_InfoBox.l + 2, m_InfoBox.t + 4 + First * m_Line, m_InfoBox.r - 2, m_InfoBox.t + 5 + (Last + 1) * m_Line );
}

void coop_lobby_panel::ToggleHome( void )
{
    m_bHomeShown = !m_bHomeShown;
    m_Dialog.Clear();                           // new texts at the next Layout
}

#ifdef A51_LOCAL_COOP_QA
void coop_lobby_panel::QaAddress( void )
{
    const irect Dialog = m_Dialog;
    xbool       bDigits[3];
    u32         Rows = 0;
    for( s32 k = 0; k < 3; k++ )                // covered, shown, covered
    {
        if( k > 0 )
            ToggleHome();
        Layout( Dialog );
        bDigits[k] = FALSE;
        Rows       = m_HomeRows;
        for( s32 i = 0; i < m_nInfo; i++ )
            for( const char* p = (const char*)m_Info[i].Text; (m_HomeRows & (1u << i)) && *p; p++ )
                bDigits[k] |= IN_RANGE( '0', *p, '9' );
    }
    coop_lobby::address Long;
    x_strcpy( Long.Label, "Home network" );
    x_strcpy( Long.IP,    "000.000.000.000" );
    const s32 Room = m_ChatBox.GetWidth() - 2 * MARGIN;
    qa_bot_Log( "online lobby address hint: '%s' %d of %d", (const char*)HomeRow( Long, TRUE, Room ), (int)TextWidth( HomeRow( Long, TRUE, Room ) ), (int)Room );
    qa_bot_Log( "online lobby address covered %d%d%d: %s", (int)bDigits[0], (int)bDigits[1], (int)bDigits[2], !Rows ? "no home network here" : (!bDigits[0] && bDigits[1] && !bDigits[2]) ? "ok" : "FAILED" );
}
#endif

xbool coop_lobby_panel::Navigate( ui_navigation Code )
{
    if( !m_bOn || !m_bShow )
        return FALSE;
    if( m_bWriting )
    {
        if( (g_UiMgr->GetInputDevice( m_UserID ) != ui_input_device::Gamepad) || (m_nSay > 0) )
            return TRUE;                        // a stick that is not quite still must not delete his line
        StopWriting();                          // he took the controller
    }
    m_bSent = FALSE;
    const s32 nRows = ChatFocus() + 1;
    if( m_Focus < 0 )
    {
        if( Code != ui_navigation::Right )
            return FALSE;
        m_Focus = 0;
    }
    else if( Code == ui_navigation::Left )
        m_Focus = -1;
    else if( Code == ui_navigation::Up )
        m_Focus = MAX( 0, m_Focus - 1 );
    else if( Code == ui_navigation::Down )
        m_Focus = MIN( nRows - 1, m_Focus + 1 );
    g_AudioMgr.Play( "Cusor_Norm" );
    return TRUE;
}

xbool coop_lobby_panel::Accept( void )
{
    if( m_bOn && (m_bWriting || m_bEnterUsed) && IsEnterDown() )
        return TRUE;                            // Update sends it
    if( !IsFocused() )
        return FALSE;
#ifdef A51_LOCAL_COOP_QA
    if( m_bWriting && (m_QaNext < m_QaKeys.GetLength()) )
        return TRUE;                            // the bot's blind A must not cut the test's line in two, or stop it before its first letter
#endif
    if( m_bWriting && (m_nSay > 0) && (g_UiMgr->GetInputDevice( m_UserID ) == ui_input_device::Gamepad) )
    {
        SendLine();                             // typed on the keyboard, sent with A
        return TRUE;
    }
    StopWriting();
    if( g_UiMgr->GetInputDevice( m_UserID ) == ui_input_device::Mouse )
    {
        m_Focus = -1;                           // a click on the menu
        return FALSE;
    }
    g_AudioMgr.Play( "Select_Norm" );
    if( m_Focus < coop_lobby::LocalCount() )
        NextSkin( m_Focus );
    else if( m_Focus < ChatFocus() )
        ToggleHome();
    else
        OpenChat();
    return TRUE;
}

xbool coop_lobby_panel::IsLit( void ) const
{
    return IsFocused() && !(m_bSent && (g_UiMgr->GetInputDevice( m_UserID ) == ui_input_device::Mouse));
}

xbool coop_lobby_panel::Cancel( void )
{
    if( !IsFocused() )
        return FALSE;
    StopWriting();
    m_Focus = -1;
    g_AudioMgr.Play( "Backup" );
    return TRUE;
}

xbool coop_lobby_panel::Hit( s32 x, s32 y ) const
{
    if( !m_bOn || !m_bShow || (m_Revision == 0) )
        return FALSE;
    for( s32 i = 0; i < coop_lobby::PlayerCount(); i++ )
        if( coop_lobby::Player( i ).bMine && m_PlayerBox[i].PointInRect( x, y ) )
            return TRUE;
    return m_ChatBox.PointInRect( x, y ) || (m_HomeRows && HomeBox().PointInRect( x, y ));
}

xbool coop_lobby_panel::PointerDown( s32 x, s32 y )
{
    if( !Hit( x, y ) )
        return FALSE;
    g_AudioMgr.Play( "Select_Norm" );
    for( s32 i = 0; i < coop_lobby::PlayerCount(); i++ )
    {
        if( coop_lobby::Player( i ).bMine && m_PlayerBox[i].PointInRect( x, y ) )
        {
            NextSkin( coop_lobby::Player( i ).Local );
            return TRUE;
        }
    }
    if( m_HomeRows && HomeBox().PointInRect( x, y ) )
    {
        ToggleHome();
        return TRUE;
    }
    OpenChat();
    return TRUE;
}

#endif // A51_LOCAL_COOP
