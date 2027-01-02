//==============================================================================
//  dlg_OnlineCoop.cpp - see dlg_OnlineCoop.hpp
//==============================================================================

#include "Entropy.hpp"
#include "UI/ui_dlg_vkeyboard.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_button.hpp"
#include "UI/ui_edit.hpp"
#include "UI/ui_text.hpp"
#include "UI/ui_font.hpp"
#include "AudioMgr/AudioMgr.hpp"
#include "dlg_OnlineCoop.hpp"
#include "NetworkMgr/NetworkMgr.hpp"
#include "StateMgr/StateMgr.hpp"
#include "StringMgr/StringMgr.hpp"
#include "NetworkMgr/Game/CoopLobby.hpp"
#include "NetworkMgr/Voice/CoopVoice.hpp"

#ifdef A51_LOCAL_COOP
#include <stdlib.h>
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

//==============================================================================

//  The last game, to come back to its lobby.
struct last_game
{
    s32         What;               // 0 none, else the button: Host or Join
    xbool       bReturn;
    xbool       bLost;              // the connection broke off
    xbool       bSplit;
    s32         nLocal;
    f64         Started;
    server_info Host;
};
static last_game s_Last;            // all zero

#ifdef A51_LOCAL_COOP_QA
static xbool s_bQaCall = FALSE;      // TEST ONLY: the test itself presses, not the bot's blind A
#endif

enum
{
    IDC_OC_SPLIT,
    IDC_OC_HOST,
    IDC_OC_JOIN,
    IDC_OC_NAME,
    IDC_OC_BACK,
    IDC_OC_INFO,
    IDC_OC_FOUND0,
    IDC_OC_FOUND1,
    IDC_OC_FOUND2,
    IDC_OC_FOUND3,
    IDC_OC_ADDRESS,
    IDC_OC_CONNECT,
    IDC_OC_JOIN_BACK,
    IDC_OC_FOUND_TITLE,
    IDC_OC_STATUS,
    IDC_OC_SETUP0,              // the players and controllers page (CoopSetupPage.cpp)
    IDC_OC_SETUP1,
    IDC_OC_SETUP2,
    IDC_OC_SETUP3,
    IDC_OC_LOBBY_TEXT,          // joined: waiting for the host
    IDC_OC_LOBBY_SKIN0,
    IDC_OC_LOBBY_SKIN1,
    IDC_OC_LOBBY_SKIN2,
    IDC_OC_LOBBY_LEAVE,
    IDC_OC_VOICE,               // main page: opens the voice page
    IDC_OC_V_MIC,               // voice page
    IDC_OC_V_MODE,
    IDC_OC_V_MICVOL,
    IDC_OC_V_VOL,
    IDC_OC_V_MUTE0,
    IDC_OC_V_MUTE1,
    IDC_OC_V_MUTE2,
    IDC_OC_V_BACK,
    IDC_OC_LAST = IDC_OC_V_BACK
};

static ui_manager::control_tem OnlineCoopControls[] =
{
    { IDC_OC_SPLIT,     "IDS_NULL", "button",  20,  40, 240, 40, 0,  0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_HOST,      "IDS_NULL", "button",  40,  80, 200, 40, 0,  1, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_JOIN,      "IDS_NULL", "button",  40, 120, 200, 40, 0,  2, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_NAME,      "IDS_NULL", "button",  10, 160, 260, 40, 0,  3, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_BACK,      "IDS_NULL", "button",  40, 240, 200, 40, 0,  4, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_INFO,      "IDS_NULL", "text",    10, 284, 260, 40, 0,  5, 1, 1, ui_win::WF_VISIBLE | ui_win::WF_STATIC },
    { IDC_OC_FOUND0,    "IDS_NULL", "button",  10,  58, 260, 25, 0,  6, 1, 1, 0 },
    { IDC_OC_FOUND1,    "IDS_NULL", "button",  10,  83, 260, 25, 0,  7, 1, 1, 0 },
    { IDC_OC_FOUND2,    "IDS_NULL", "button",  10, 108, 260, 25, 0,  8, 1, 1, 0 },
    { IDC_OC_FOUND3,    "IDS_NULL", "button",  10, 133, 260, 25, 0,  9, 1, 1, 0 },
    { IDC_OC_ADDRESS,   "IDS_NULL", "edit",    20, 164, 240, 30, 0, 10, 1, 1, 0 },
    { IDC_OC_CONNECT,   "IDS_NULL", "button",  40, 198, 200, 32, 0, 11, 1, 1, 0 },
    { IDC_OC_JOIN_BACK, "IDS_NULL", "button",  40, 230, 200, 32, 0, 12, 1, 1, 0 },
    { IDC_OC_FOUND_TITLE, "IDS_NULL", "text",  10,  38, 260, 20, 0, 23, 1, 1, ui_win::WF_STATIC },
    { IDC_OC_STATUS,    "IDS_NULL", "text",    10, 266, 260, 50, 0, 13, 1, 1, ui_win::WF_STATIC },
    { IDC_OC_SETUP0,    "IDS_NULL", "button",  30, 192, 220, 30, 0, 14, 1, 1, 0 },
    { IDC_OC_SETUP1,    "IDS_NULL", "button",  30, 222, 220, 30, 0, 15, 1, 1, 0 },
    { IDC_OC_SETUP2,    "IDS_NULL", "button",  30, 252, 220, 30, 0, 16, 1, 1, 0 },
    { IDC_OC_SETUP3,    "IDS_NULL", "button",  30, 282, 220, 30, 0, 17, 1, 1, 0 },
    { IDC_OC_LOBBY_TEXT,  "IDS_NULL", "text",   10,  44, 260, 90, 0, 18, 1, 1, ui_win::WF_STATIC },
    { IDC_OC_LOBBY_SKIN0, "IDS_NULL", "button", 20, 140, 240, 32, 0, 19, 1, 1, 0 },
    { IDC_OC_LOBBY_SKIN1, "IDS_NULL", "button", 20, 172, 240, 32, 0, 20, 1, 1, 0 },
    { IDC_OC_LOBBY_SKIN2, "IDS_NULL", "button", 20, 204, 240, 32, 0, 21, 1, 1, 0 },
    { IDC_OC_LOBBY_LEAVE, "IDS_NULL", "button", 20, 244, 240, 32, 0, 22, 1, 1, 0 },
    { IDC_OC_VOICE,     "IDS_NULL", "button",  40, 200, 200, 40, 0, 24, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_V_MIC,     "IDS_NULL", "button",  10,  40, 260, 30, 0, 25, 1, 1, 0 },
    { IDC_OC_V_MODE,    "IDS_NULL", "button",  10,  70, 260, 30, 0, 26, 1, 1, 0 },
    { IDC_OC_V_MICVOL,  "IDS_NULL", "button",  10, 100, 260, 30, 0, 27, 1, 1, 0 },
    { IDC_OC_V_VOL,     "IDS_NULL", "button",  10, 130, 260, 30, 0, 28, 1, 1, 0 },
    { IDC_OC_V_MUTE0,   "IDS_NULL", "button",  10, 168, 260, 30, 0, 29, 1, 1, 0 },
    { IDC_OC_V_MUTE1,   "IDS_NULL", "button",  10, 198, 260, 30, 0, 30, 1, 1, 0 },
    { IDC_OC_V_MUTE2,   "IDS_NULL", "button",  10, 228, 260, 30, 0, 31, 1, 1, 0 },
    { IDC_OC_V_BACK,    "IDS_NULL", "button",  40, 268, 200, 32, 0, 32, 1, 1, 0 },
};

static ui_manager::dialog_tem OnlineCoopDialog =
{
    "IDS_NULL", 1, 33,
    sizeof( OnlineCoopControls )/sizeof( ui_manager::control_tem ),
    OnlineCoopControls, 0
};

//==============================================================================

void dlg_online_coop_register( ui_manager* pManager )
{
    pManager->RegisterDialogClass( "online coop", &OnlineCoopDialog, &dlg_online_coop_factory );
}

//==============================================================================

ui_win* dlg_online_coop_factory( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData )
{
    dlg_online_coop* pDialog = new dlg_online_coop;
    pDialog->Create( UserID, pManager, pDialogTem, Position, pParent, Flags, pUserData );
    return pDialog;
}

//==============================================================================

dlg_online_coop::dlg_online_coop( void ) :
    m_pAddress  ( NULL ),
    m_pInfo     ( NULL ),
    m_pStatus   ( NULL ),
    m_nFound    ( 0 ),
    m_bJoinPage ( FALSE ),
    m_bVoicePage( FALSE ),
    m_bSplit    ( FALSE ),
    m_nLocal    ( 1 ),
    m_SetupFor  ( 0 ),
    m_bLobbyPage( FALSE ),
    m_QaStep    ( 0 ),
    m_bNaming   ( FALSE ),
    m_bNameDone ( FALSE ),
    m_bNameOk   ( FALSE ),
    m_bHosting  ( FALSE ),
    m_bResolving( FALSE ),
    m_SearchTime( 0.0f ),
    m_QaTime    ( 0.0f )
{
}

//==============================================================================

dlg_online_coop::~dlg_online_coop( void )
{
    if( m_bResolving )
        g_MatchMgr.CancelDirectConnection();
    if( m_bLobbyPage )
        coop_lobby::Stop();
    m_Lobby.Kill();
}

//==============================================================================

xbool dlg_online_coop::Create( s32                       UserID,
                               ui_manager*               pManager,
                               ui_manager::dialog_tem*   pDialogTem,
                               const irect&              Position,
                               ui_win*                   pParent,
                               s32                       Flags,
                               void*                     pUserData )
{
    (void)pUserData;

    if( !ui_dialog::Create( UserID, pManager, pDialogTem, Position, pParent, Flags ) )
        return FALSE;

    m_Label = xwstring( "Online Co-op" );
    FindChildByID( IDC_OC_HOST      )->SetLabel( xwstring( "Host" ) );
    FindChildByID( IDC_OC_JOIN      )->SetLabel( xwstring( "Join" ) );
    ((ui_button*)FindChildByID( IDC_OC_NAME ))->UseSmallText( TRUE );
    ((ui_button*)FindChildByID( IDC_OC_NAME ))->UseSoftHighlight( TRUE );
    FindChildByID( IDC_OC_BACK      )->SetLabel( xwstring( "Back" ) );
    FindChildByID( IDC_OC_VOICE     )->SetLabel( xwstring( "Voice chat" ) );
    FindChildByID( IDC_OC_V_BACK    )->SetLabel( xwstring( "Back" ) );
    for( s32 i = IDC_OC_V_MIC; i <= IDC_OC_V_MUTE2; i++ )
        ((ui_button*)FindChildByID( i ))->UseSmallText( TRUE );
    FindChildByID( IDC_OC_CONNECT   )->SetLabel( xwstring( "Connect to IP" ) );
    FindChildByID( IDC_OC_JOIN_BACK )->SetLabel( xwstring( "Back" ) );
    for( s32 i = 0; i < MAX_FOUND; i++ )
    {
        ((ui_button*)FindChildByID( IDC_OC_FOUND0 + i ))->UseSmallText( TRUE );
        ((ui_button*)FindChildByID( IDC_OC_FOUND0 + i ))->UseSoftHighlight( TRUE );
    }

    // only for a problem; the host's addresses are in his lobby (CoopLobbyPanel.cpp)
    m_pInfo = (ui_text*)FindChildByID( IDC_OC_INFO );
    m_pInfo->UseSmallText( TRUE );
    m_pInfo->SetLabelFlags( ui_font::h_center | ui_font::v_top );

    ui_text* pWait = (ui_text*)FindChildByID( IDC_OC_LOBBY_TEXT );
    pWait->UseSmallText( TRUE );
    pWait->SetLabelFlags( ui_font::h_center | ui_font::v_top );
    FindChildByID( IDC_OC_LOBBY_LEAVE )->SetLabel( xwstring( "Leave" ) );

    m_pStatus = (ui_text*)FindChildByID( IDC_OC_STATUS );
    m_pStatus->UseSmallText( TRUE );
    m_pStatus->SetLabelFlags( ui_font::h_center | ui_font::v_top );
    ((ui_text*)FindChildByID( IDC_OC_FOUND_TITLE ))->UseSmallText( TRUE );
    ((ui_text*)FindChildByID( IDC_OC_FOUND_TITLE ))->SetLabelFlags( ui_font::h_center | ui_font::v_center );

    m_pAddress = (ui_edit*)FindChildByID( IDC_OC_ADDRESS );
    m_pAddress->Configure( FALSE );
    m_pAddress->UseSoftHighlight( TRUE );
    m_pAddress->SetBufferSize( MATCH_ENDPOINT_LENGTH );
    m_pAddress->SetVirtualKeyboardTitle( xwstring( "IP address of the host" ) );
    m_pAddress->SetPlaceholder( xwstring( "Type the host's IP" ) );
    m_pAddress->SetLabel( xwstring( g_StateMgr.GetActiveProfile( g_StateMgr.GetProfileListIndex( 0 ) ).GetMultiplayerPreferences().Address ) );

    SetNavText( g_StringTableMgr( "ui", "IDS_NAV_SELECT" ) );
    InitScreenScaling( Position );
    g_UiMgr->DisableScreenHighlight();
    m_Setup.Init( (ui_button*)FindChildByID( IDC_OC_SETUP0 ), (ui_button*)FindChildByID( IDC_OC_SETUP1 ),
                  (ui_button*)FindChildByID( IDC_OC_SETUP2 ), (ui_button*)FindChildByID( IDC_OC_SETUP3 ) );
    LocalCoop_SetPlayerCount( 1 );
    UpdateSplitLabel();
    UpdateNameLabel();
    ShowPage( FALSE );

    m_State = DIALOG_STATE_ACTIVE;
    return TRUE;
}

//==============================================================================

void dlg_online_coop::Render( s32 ox, s32 oy )
{
    const s32 offset = (s32)(g_UiMgr->GetAlphaTime() * 60.0f) % 10;
    static s32 gap      =  9;
    static s32 width    =  4;

    irect rb;

    // render transparent screen
    rb.l = m_CurrPos.l + 22;
    rb.t = m_CurrPos.t;
    rb.r = m_CurrPos.r - 23;
    rb.b = m_CurrPos.b;

    g_UiMgr->RenderGouraudRect( rb, xcolor( 56, 115, 58, 64 ),
        xcolor( 56, 115, 58, 64 ),
        xcolor( 56, 115, 58, 64 ),
        xcolor( 56, 115, 58, 64 ), FALSE );

    // render the screen bars
    s32 y = rb.t + offset;

    while ( y < rb.b )
    {
        irect bar;

        if ( ( y + width ) > rb.b )
        {
            bar.Set( rb.l, y, rb.r, rb.b );
        }
        else
        {
            bar.Set( rb.l, y, rb.r, ( y + width ) );
        }

        // draw the bar
        g_UiMgr->RenderGouraudRect( bar, xcolor( 56, 115, 58, 30 ),
            xcolor( 56, 115, 58, 30 ),
            xcolor( 56, 115, 58, 30 ),
            xcolor( 56, 115, 58, 30 ), FALSE );

        y += gap;
    }

    // render the normal dialog stuff
    ui_dialog::Render( ox, oy );
    m_Setup.SetDialogRect( m_CurrPos );
    m_Setup.Render();
    m_Lobby.Render( m_CurrPos );

    // render the glow bar
    g_UiMgr->RenderGlowBar();
}

//==============================================================================

void dlg_online_coop::ShowControl( s32 ID, xbool bShow )
{
    ui_win* pWin = FindChildByID( ID );
    pWin->SetFlag( WF_VISIBLE,  bShow );
    pWin->SetFlag( WF_DISABLED, !bShow );
}

//==============================================================================

void dlg_online_coop::UpdateSplitLabel( void )
{
    FindChildByID( IDC_OC_SPLIT )->SetLabel( xwstring( m_bSplit ? "Splitscreen: Yes" : "Splitscreen: No" ) );
}

void dlg_online_coop::UpdateNameLabel( void )
{
    FindChildByID( IDC_OC_NAME )->SetLabel( xwstring( (const char*)xfs( "Name: %s", coop_lobby::MyName() ) ) );
}

//  How the others see this PC's players, in the lobby and in the game.
void dlg_online_coop::EditName( void )
{
    irect r = g_UiMgr->GetUserBounds( m_UserID );
    ui_dlg_vkeyboard* pKeyboard = (ui_dlg_vkeyboard*)g_UiMgr->OpenDialog( m_UserID, "ui_vkeyboard", r, NULL, ui_win::WF_VISIBLE | ui_win::WF_INPUTMODAL );
    if( !pKeyboard )
        return;
    m_Name = xwstring( coop_lobby::MyName() );
    pKeyboard->Configure( FALSE );
    pKeyboard->ConnectString( &m_Name, 16 );
    pKeyboard->SetReturn( &m_bNameDone, &m_bNameOk );
    pKeyboard->SetLabel( xwstring( "Your name" ) );
    m_bNaming   = TRUE;
    m_bNameDone = FALSE;
    m_bNameOk   = FALSE;
}

//==============================================================================

void dlg_online_coop::SetText( ui_text* pText, const char* pString )
{
    pText->SetLabel( xwstring( (const char*)coop_lobby_panel::Wrap( g_UiMgr->FindFont( "small" ), pString, 220 ) ) );   // inside the menu's frame
}

//==============================================================================
//  Joined: wait with the others until the host starts.  A host who is already playing lets the
//  player in at once.

void dlg_online_coop::EnterLobby( const server_info& Host )
{
    m_Target = Host;
    for( s32 i = IDC_OC_SPLIT; i <= IDC_OC_STATUS; i++ )
        ShowControl( i, FALSE );
    ShowControl( IDC_OC_VOICE, FALSE );
    LocalCoop_SetPlayerCount( m_bSplit ? m_nLocal : 1 );        // the other players' profiles keep their skins
    coop_lobby::Join( Host.Remote, LocalCoop_PlayerCount() );
    m_Lobby.Init( m_UserID, FALSE );
    m_bLobbyPage = TRUE;
    m_QaStep     = MIN( m_QaStep, 1 );
    ShowControl( IDC_OC_LOBBY_TEXT, TRUE );
    for( s32 i = 0; i < 3; i++ )
        ShowControl( IDC_OC_LOBBY_SKIN0 + i, i < coop_lobby::LocalCount() );
    ShowControl( IDC_OC_LOBBY_LEAVE, TRUE );
    GotoControl( IDC_OC_LOBBY_SKIN0 );
    UpdateLobby();
}

void dlg_online_coop::LeaveLobby( const char* pWhy )
{
    m_Lobby.CloseChat();
    m_Lobby.Kill();
    coop_lobby::Stop();
    m_bLobbyPage = FALSE;
    for( s32 i = IDC_OC_LOBBY_TEXT; i <= IDC_OC_LOBBY_LEAVE; i++ )
        ShowControl( i, FALSE );
    LocalCoop_SetPlayerCount( 1 );
    s_Last.bLost = FALSE;
    ShowPage( TRUE );
    if( pWhy )
        SetText( m_pStatus, pWhy );
}

void dlg_online_coop::UpdateLobby( void )
{
    const char* pText = "";
    xbool       bIn   = FALSE;
    switch( coop_lobby::Link() )
    {
        case coop_lobby::LINK_CLOSED:   LeaveLobby( "The host has closed the lobby." );     return;
        case coop_lobby::LINK_VERSION:  LeaveLobby( coop_lobby::VersionText() );            return;
        case coop_lobby::LINK_LOST:     LeaveLobby( "The host no longer answers." );        return;
        case coop_lobby::LINK_ASKING:
            pText = s_Last.bLost ? "CONNECTION LOST\n \nConnecting to the host again. You go on playing as soon as the host answers." :
                    (coop_lobby::Silence() < 8.0f) ? "Connecting to the host..." :
                    "The host does not answer. Check the address, the VPN, and that Windows Firewall on the host's PC lets the game through. Still trying...";
            break;
        case coop_lobby::LINK_FULL:
            pText = "There are not enough free places in this game. You join when somebody leaves.";
            break;
        default:
            bIn = (coop_lobby::HostPhase() == coop_lobby::PHASE_INGAME);
            pText = (coop_lobby::HostPhase() == coop_lobby::PHASE_STARTING) ? "WAITING FOR THE HOST\n \nThe game is starting..." :
                    (coop_lobby::Silence() > 8.0f) ? "WAITING FOR THE HOST\n \nThe host's PC is busy or loading." :
                    "WAITING FOR THE HOST\n \nThe game begins when the host starts or resumes a campaign. Choose your skin and chat until then.";
            break;
    }
    if( const s32 Movie = coop_lobby::HostMovie() )     // his campaign begins: watch it with him
    {
        m_Lobby.CloseChat();
        g_StateMgr.CoopLobbyMovie( Movie );
        return;
    }
    static const char* s_pShown = NULL;         // broken into lines only when it changes
    if( (s_pShown != pText) || (((ui_text*)FindChildByID( IDC_OC_LOBBY_TEXT ))->GetLabel().GetLength() == 0) )
    {
        s_pShown = pText;
        SetText( (ui_text*)FindChildByID( IDC_OC_LOBBY_TEXT ), pText );
    }
    for( s32 i = 0; i < coop_lobby::LocalCount(); i++ )
    {
        const char* pSkin = coop_lobby_panel::SkinName( coop_lobby::Skin( i ) );
        FindChildByID( IDC_OC_LOBBY_SKIN0 + i )->SetLabel( xwstring( (coop_lobby::LocalCount() == 1) ? (const char*)xfs( "Skin: %s", pSkin ) :
                                                                                                       (const char*)xfs( "Skin %d: %s", (int)i + 1, pSkin ) ) );
    }
    if( !bIn )
        return;

    // the newest answer of the host, if the search has found him
    for( s32 i = 0; i < m_nFound; i++ )
        if( m_Found[i].Remote == m_Target.Remote )
            m_Target = m_Found[i];
    m_Lobby.CloseChat();
    g_PendingConfig.GetConfig() = m_Target;
    m_bHosting = FALSE;
    Done();
}

//==============================================================================
//  Host or Join was chosen.  With splitscreen the players of this PC take their controllers first.

void dlg_online_coop::Choose( s32 What )
{
    if( m_bSplit && (m_SetupFor == 0) )
    {
        m_SetupFor = What;
        for( s32 i = IDC_OC_SPLIT; i <= IDC_OC_STATUS; i++ )
            ShowControl( i, FALSE );
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.SetMaxPlayers( (What == IDC_OC_JOIN) ? LOCAL_COOP_MAX_PLAYERS - 1 : LOCAL_COOP_MAX_PLAYERS );  // the host needs a place too
        m_Setup.Show( TRUE, FALSE, FALSE );
        GotoControl( IDC_OC_SETUP2 );
        return;
    }

    if( What == IDC_OC_JOIN )
    {
        ShowPage( TRUE );
        return;
    }
    if( !g_MatchMgr.PrepareHost( NET_GAME_PORT ) )
    {
        ShowPage( FALSE );
        SetText( m_pInfo, xfs( "Hosting failed: UDP port %d is in use. Close other copies of the game and try again.", NET_GAME_PORT ) );
        return;
    }
    m_bHosting = TRUE;
    Done();
}

//==============================================================================

void dlg_online_coop::SetupAccept( s32 Row )
{
    const coop_setup_page::result Result = m_Setup.Accept( Row );
    if( Result == coop_setup_page::RESULT_NONE )
        return;
    const s32 What = m_SetupFor;
    m_Setup.Show( FALSE, FALSE, FALSE );
    if( Result == coop_setup_page::RESULT_DONE )
    {
        m_nLocal = m_Setup.m_Players;
        Choose( What );             // m_SetupFor is still set: straight on
    }
    else
        ShowPage( FALSE );
    m_SetupFor = 0;
}

//==============================================================================

void dlg_online_coop::OnNavigate( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX, xbool WrapY )
{
    const xbool bLeftRight = (Code == ui_navigation::Left) || (Code == ui_navigation::Right);
    if( m_bLobbyPage && (m_State == DIALOG_STATE_ACTIVE) && (m_Lobby.Navigate( Code ) || bLeftRight) )
        return;
    if( bLeftRight && (m_State == DIALOG_STATE_ACTIVE) )
    {
        if( m_Setup.IsShown() )
            return;                 // left/right moves that controller's icon (Update)
        if( FindChildByID( IDC_OC_SPLIT )->GetFlags() & WF_VISIBLE )
        {
            if( ((ui_control*)FindChildByID( IDC_OC_SPLIT ))->IsFocused() )
            {
                g_AudioMgr.Play( "Cusor_Norm" );
                m_bSplit = !m_bSplit;
                UpdateSplitLabel();
            }
            return;
        }
    }
    ui_dialog::OnNavigate( pWin, Code, Presses, Repeats, WrapX, WrapY );
}

void dlg_online_coop::OnPointerDown( ui_win* pWin, s32 x, s32 y )
{
    if( (m_State != DIALOG_STATE_ACTIVE) || (!m_Setup.PointerDown( x, y ) && !m_Lobby.PointerDown( x, y )) )
        ui_dialog::OnPointerDown( pWin, x, y );
}

void dlg_online_coop::OnDelete( ui_win* pWin )
{
    if( !m_Lobby.Delete() )
        ui_dialog::OnDelete( pWin );
}

ui_win* dlg_online_coop::GetWindowAtXY( s32 x, s32 y ) const
{
    if( (m_State == DIALOG_STATE_ACTIVE) && m_Lobby.Hit( x + m_Position.l, y + m_Position.t ) )
        return (ui_win*)this;
    return ui_dialog::GetWindowAtXY( x, y );
}

void dlg_online_coop::OnPointerMove( ui_win* pWin, s32 x, s32 y )
{
    if( !m_Setup.PointerMove( x, y ) )
        ui_dialog::OnPointerMove( pWin, x, y );
}

void dlg_online_coop::OnPointerUp( ui_win* pWin, s32 x, s32 y )
{
    if( !m_Setup.PointerUp( x, y ) )
        ui_dialog::OnPointerUp( pWin, x, y );
}

//==============================================================================

void dlg_online_coop::ShowPage( xbool bJoin )
{
    m_bJoinPage = bJoin;
    m_bVoicePage = FALSE;
    for( s32 i = IDC_OC_SPLIT; i <= IDC_OC_INFO; i++ )
        ShowControl( i, !bJoin );
    ShowControl( IDC_OC_VOICE, !bJoin );
    for( s32 i = IDC_OC_V_MIC; i <= IDC_OC_V_BACK; i++ )
        ShowControl( i, FALSE );
    m_pInfo->SetLabel( xwstring( "" ) );
    for( s32 i = IDC_OC_ADDRESS; i <= IDC_OC_STATUS; i++ )
        ShowControl( i, bJoin );
    for( s32 i = 0; i < MAX_FOUND; i++ )
        ShowControl( IDC_OC_FOUND0 + i, FALSE );
    m_nFound = 0;

    if( bJoin )
    {
        g_MatchMgr.StartAcquisition( ACQUIRE_SERVERS );
        m_SearchTime = 0.0f;
        m_pStatus->SetLabel( xwstring( "" ) );
        FindChildByID( IDC_OC_FOUND_TITLE )->SetLabel( xwstring( "Searching for games..." ) );
    }
    GotoControl( bJoin ? IDC_OC_ADDRESS : IDC_OC_HOST );
#ifdef A51_LOCAL_COOP_QA
    // TEST ONLY: the bot's menu presses must not open the on-screen keyboard.
    if( bJoin && getenv( "A51_QA_ONLINE" ) )
    {
        m_pAddress->SetFlag( WF_DISABLED, TRUE );
        GotoControl( IDC_OC_CONNECT );
    }
#endif
}

//==============================================================================
//  Voice page: microphone, talk mode, volumes, and who to mute (the others of the last game).

static const char* Short( const char* pText, s32 Max )
{
    static char s_Text[64];
    x_strncpy( s_Text, pText, MIN( Max, 60 ) );
    s_Text[ MIN( Max, 60 ) ] = 0;
    return s_Text;
}

void dlg_online_coop::UpdateVoiceLabels( void )
{
    static const char* Modes[] = { "Push to talk", "Voice activation", "Off" };
    FindChildByID( IDC_OC_V_MIC )->SetLabel( xwstring( (const char*)xfs( "Mic: %s", Short( coop_voice::MicName( coop_voice::Mic() ), 28 ) ) ) );
    FindChildByID( IDC_OC_V_MODE )->SetLabel( xwstring( (const char*)xfs( "Talk: %s", Modes[ MINMAX( 0, coop_voice::Mode(), 2 ) ] ) ) );
    FindChildByID( IDC_OC_V_MICVOL )->SetLabel( xwstring( (const char*)xfs( "Mic volume: %d%%", (int)coop_voice::MicVolume() ) ) );
    FindChildByID( IDC_OC_V_VOL )->SetLabel( xwstring( (const char*)xfs( "Voice volume: %d%%", (int)coop_voice::Volume() ) ) );
    for( s32 i = 0; i < 3; i++ )
    {
        ui_win* pWin = FindChildByID( IDC_OC_V_MUTE0 + i );
        ShowControl( IDC_OC_V_MUTE0 + i, m_bVoicePage && (i < coop_voice::SeenCount()) );
        if( i < coop_voice::SeenCount() )
            pWin->SetLabel( xwstring( (const char*)xfs( "%s: %s", Short( coop_voice::SeenName( i ), 14 ),
                                                        coop_voice::IsMuted( coop_voice::SeenName( i ) ) ? "muted" : "heard" ) ) );
    }
}

void dlg_online_coop::ShowVoicePage( xbool bShow )
{
    m_bVoicePage = bShow;
    for( s32 i = IDC_OC_SPLIT; i <= IDC_OC_INFO; i++ )
        ShowControl( i, !bShow );
    ShowControl( IDC_OC_VOICE, !bShow );
    for( s32 i = IDC_OC_V_MIC; i <= IDC_OC_V_BACK; i++ )
        ShowControl( i, bShow );
    if( bShow )
        UpdateVoiceLabels();
    GotoControl( bShow ? IDC_OC_V_MIC : IDC_OC_VOICE );
}

void dlg_online_coop::VoiceAccept( s32 ID )
{
    switch( ID )
    {
        case IDC_OC_V_MIC:
            coop_voice::SetMic( (coop_voice::Mic() + 1) % MAX( 1, coop_voice::MicCount() ) );
            break;
        case IDC_OC_V_MODE:
            coop_voice::SetMode( (coop_voice::Mode() + 1) % coop_voice::MODE_COUNT );
            break;
        case IDC_OC_V_MICVOL:
            coop_voice::SetMicVolume( (coop_voice::MicVolume() >= 200) ? 0 : (coop_voice::MicVolume() / 20 + 1) * 20 );
            break;
        case IDC_OC_V_VOL:
            coop_voice::SetVolume( (coop_voice::Volume() >= 200) ? 0 : (coop_voice::Volume() / 20 + 1) * 20 );
            break;
        case IDC_OC_V_MUTE0:
        case IDC_OC_V_MUTE1:
        case IDC_OC_V_MUTE2:
        {
            const char* pName = coop_voice::SeenName( ID - IDC_OC_V_MUTE0 );
            coop_voice::SetMuted( pName, !coop_voice::IsMuted( pName ) );
            break;
        }
        case IDC_OC_V_BACK:
            ShowVoicePage( FALSE );
            return;
        default:
            return;
    }
    UpdateVoiceLabels();
}

//==============================================================================
//  The co-op hosts that answered on this network, as buttons.

void dlg_online_coop::UpdateFound( void )
{
    const s32 nBefore = m_nFound;

    m_nFound = 0;
    g_MatchMgr.LockLists();
    for( s32 i = 0; (i < g_MatchMgr.GetServerCount()) && (m_nFound < MAX_FOUND); i++ )
    {
        const server_info& Info = *g_MatchMgr.GetServerInfo( i );
        if( Info.GameTypeID != GAME_CAMPAIGN )
            continue;
        m_FoundBuild[m_nFound] = coop_lobby::TakeBuild( m_Found[m_nFound] = Info );
        m_nFound++;
    }
    g_MatchMgr.UnlockLists();

    // one row for each game: who hosts it, and how many are there
    for( s32 i = 0; i < MAX_FOUND; i++ )
    {
        ShowControl( IDC_OC_FOUND0 + i, i < m_nFound );
        if( i < m_nFound )
        {
            const s32 nMax = MIN( m_Found[i].MaxPlayers, (s32)LOCAL_COOP_MAX_PLAYERS );
            xwstring  Label( m_Found[i].Name );
            Label += xwstring( (m_FoundBuild[i] != coop_lobby::Build()) ? "  (other version)" :
                               (m_Found[i].Players >= nMax)             ? "  (full)" :
                                                                          (const char*)xfs( "  %d of %d", (int)m_Found[i].Players, (int)nMax ) );
            FindChildByID( IDC_OC_FOUND0 + i )->SetLabel( Label );
#ifdef A51_LOCAL_COOP_QA
            static xstring s_Logged[MAX_FOUND];
            const xstring  Row( Label );
            if( x_strcmp( s_Logged[i], Row ) != 0 )
                qa_bot_Log( "online join row %d: %s", (int)i, (const char*)Row );
            s_Logged[i] = Row;
#endif
        }
    }

    if( m_bLobbyPage )
    {
        for( s32 i = 0; i < MAX_FOUND; i++ )
            ShowControl( IDC_OC_FOUND0 + i, FALSE );
        return;
    }
    if( (m_nFound > 0) && (nBefore == 0) )
    {
        FindChildByID( IDC_OC_FOUND_TITLE )->SetLabel( xwstring( "Choose a game to join:" ) );
        GotoControl( IDC_OC_FOUND0 );
    }
    else if( (m_nFound == 0) && (nBefore > 0) )
    {
        FindChildByID( IDC_OC_FOUND_TITLE )->SetLabel( xwstring( "Searching for games..." ) );
        GotoControl( IDC_OC_ADDRESS );
    }
}

//==============================================================================

void dlg_online_coop::Done( void )
{
    g_StateMgr.SetActiveControllerID( g_UiMgr->GetActiveController() );
    g_StateMgr.SetControllerRequested( g_UiMgr->GetActiveController(), TRUE );
    LocalCoop_SetPlayerCount( m_bSplit ? m_nLocal : 1 );    // with the inputs from the controllers page
    g_PendingConfig.SetPlayerCount( LocalCoop_PlayerCount() );
    s_Last.What    = m_bHosting ? IDC_OC_HOST : IDC_OC_JOIN;
    s_Last.bReturn = FALSE;
    s_Last.bLost   = FALSE;
    s_Last.bSplit  = m_bSplit;
    s_Last.nLocal  = m_nLocal;
    s_Last.Started = x_GetTimeSec();
    s_Last.Host    = m_Target;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online: %s with %d players on this PC", m_bHosting ? "hosting" : "joining", (int)LocalCoop_PlayerCount() );
#endif
    m_State = DIALOG_STATE_SELECT;
}

//==============================================================================

xbool dlg_online_coop::ReturnAfterGame( exit_reason Reason )
{
    const xbool bHost = (s_Last.What == IDC_OC_HOST);
    xbool       bBack = FALSE;
    switch( Reason )
    {
        case GAME_EXIT_PLAYER_QUIT:         bBack = bHost;      break;
        case GAME_EXIT_GAME_COMPLETE:       bBack = TRUE;       break;
        case GAME_EXIT_SERVER_SHUTDOWN:
        case GAME_EXIT_SESSION_ENDED:
        case GAME_EXIT_CONNECTION_LOST:     bBack = !bHost;     break;
        default:                                                break;
    }
    if( (s_Last.What == 0) || (x_GetTimeSec() - s_Last.Started < 20.0) )
        bBack = FALSE;
    s_Last.bReturn = bBack;
    s_Last.bLost   = (Reason == GAME_EXIT_CONNECTION_LOST);
#ifdef A51_LOCAL_COOP_QA
    if( bBack )
    {
        qa_bot_Log( "online: back to the lobby as %s, reason %d", bHost ? "host" : "guest", (int)Reason );
        qa_bot_Disarm( "back in the menus" );          // the test presses A again, as at the start
    }
#endif
    return bBack;
}

void dlg_online_coop::ComeBack( void )
{
    s_Last.bReturn = FALSE;
    m_bSplit = s_Last.bSplit;
    m_nLocal = s_Last.nLocal;               // the controllers are still assigned
    UpdateSplitLabel();
    if( s_Last.What == IDC_OC_HOST )
    {
        m_SetupFor = IDC_OC_HOST;           // not the controllers page again
        Choose( IDC_OC_HOST );
        m_SetupFor = 0;
        return;
    }
    ShowPage( TRUE );
    m_QaStep = 2;
    EnterLobby( server_info( s_Last.Host ) );
}

//==============================================================================

void dlg_online_coop::JoinFound( s32 Index )
{
    if( (Index < 0) || (Index >= m_nFound) )
        return;
    if( m_FoundBuild[Index] != coop_lobby::Build() )
    {
        SetText( m_pStatus, coop_lobby::VersionText( m_FoundBuild[Index] ) );
        return;
    }
    const s32 nFree = MAX( 0, MIN( m_Found[Index].MaxPlayers, (s32)LOCAL_COOP_MAX_PLAYERS ) - m_Found[Index].Players );
    if( nFree < (m_bSplit ? m_nLocal : 1) )
    {
        SetText( m_pStatus, (nFree == 0) ? "This game is full." :
                            (const char*)xfs( "Only %d free %s in this game, you are %d players.", (int)nFree, (nFree == 1) ? "place" : "places", (int)m_nLocal ) );
        return;
    }
    EnterLobby( server_info( m_Found[Index] ) );
}

//==============================================================================

void dlg_online_coop::SaveAddress( void )
{
    multiplayer_preferences& Preferences = g_StateMgr.GetActiveProfile( g_StateMgr.GetProfileListIndex( 0 ) ).GetMultiplayerPreferences();
    const xstring            Address( m_pAddress->GetLabel() );
    if( x_strcmp( Preferences.Address, Address ) == 0 )
        return;
    x_strncpy( Preferences.Address, Address, MATCH_ENDPOINT_LENGTH - 1 );
    Preferences.Address[MATCH_ENDPOINT_LENGTH - 1] = 0;
    g_StateMgr.SaveMultiplayerPreferences();
}

//==============================================================================

void dlg_online_coop::Connect( void )
{
    if( !m_bResolving )
        ConnectResult( g_MatchMgr.PrepareDirectConnection( xstring( m_pAddress->GetLabel() ) ) );
}

//==============================================================================

void dlg_online_coop::ConnectResult( match_result Result )
{
    m_bResolving = (Result == MATCH_RESULT_PENDING);
    if( Result == MATCH_RESULT_OK )
    {
        SaveAddress();
        server_info Host = g_PendingConfig.GetConfig();
        Host.Remote = g_PendingConfig.GetRemoteAddress();
        EnterLobby( Host );
        return;
    }

    const char* pMessage = "IDS_ONLINE_NETWORK_DOWN";
    switch( Result )
    {
        case MATCH_RESULT_PENDING:          pMessage = "IDS_DIRECT_RESOLVING";          break;
        case MATCH_RESULT_INVALID_ADDRESS:  pMessage = "IDS_DIRECT_INVALID_ADDRESS";    break;
        case MATCH_RESULT_NAME_NOT_FOUND:   pMessage = "IDS_DIRECT_RESOLVE_FAILED";     break;
        case MATCH_RESULT_TIMEOUT:          pMessage = "IDS_DIRECT_RESOLVE_TIMEOUT";    break;
        default:                                                                        break;
    }
    SetText( m_pStatus, xstring( g_StringTableMgr( "ui", pMessage ) ) );
}

//==============================================================================

void dlg_online_coop::OnAccept( ui_win* pWin )
{
    if( (m_State != DIALOG_STATE_ACTIVE) || m_bResolving || (pWin == NULL) )
        return;
    if( m_bLobbyPage && m_Lobby.IsWriting() && m_Lobby.Accept() )
        return;
    if( pWin == (ui_win*)this )                 // after a click into the lobby no button has the focus
    {
#ifdef A51_LOCAL_COOP_QA
        if( getenv( "A51_QA_ONLINE" ) )
            return;
#endif
        if( m_bLobbyPage )
            m_Lobby.Accept();
        return;
    }

    const s32 ID = ((ui_control*)pWin)->GetControlID();
#ifdef A51_LOCAL_COOP_QA
    // TEST ONLY: the bot's menu presses on the joining PC must not host.
    const char* pQa = getenv( "A51_QA_ONLINE" );
    if( pQa && (x_strcmp( pQa, "join" ) == 0) && ((ID == IDC_OC_HOST) || (ID == IDC_OC_BACK) || (ID == IDC_OC_JOIN_BACK)) )
        return;
    if( pQa && (m_bLobbyPage || (ID == IDC_OC_SPLIT) || (ID == IDC_OC_NAME)) && !s_bQaCall )
        return;                     // nor leave the lobby
#endif
    if( m_bLobbyPage )
    {
        if( m_Lobby.Accept() )
            return;
        if( ID == IDC_OC_LOBBY_LEAVE )
        {
            OnCancel( pWin );
            return;
        }
        g_AudioMgr.Play( "Select_Norm" );
        if( IN_RANGE( IDC_OC_LOBBY_SKIN0, ID, IDC_OC_LOBBY_SKIN2 ) )
            coop_lobby_panel::NextSkin( ID - IDC_OC_LOBBY_SKIN0 );
        return;
    }
    if( m_bVoicePage )
    {
        g_AudioMgr.Play( "Select_Norm" );
        VoiceAccept( ID );
        return;
    }
    if( m_Setup.IsShown() )
    {
        g_AudioMgr.Play( "Select_Norm" );
        if( IN_RANGE( IDC_OC_SETUP0, ID, IDC_OC_SETUP3 ) )
            SetupAccept( ID - IDC_OC_SETUP0 );
        return;
    }
    switch( ID )
    {
        case IDC_OC_SPLIT:
            g_AudioMgr.Play( "Select_Norm" );
            m_bSplit = !m_bSplit;
            UpdateSplitLabel();
            break;
        case IDC_OC_NAME:
            g_AudioMgr.Play( "Select_Norm" );
            EditName();
            break;
        case IDC_OC_VOICE:
            g_AudioMgr.Play( "Select_Norm" );
            ShowVoicePage( TRUE );
            break;
        case IDC_OC_HOST:
        case IDC_OC_JOIN:
            g_AudioMgr.Play( "Select_Norm" );
            Choose( ID );
            break;
        case IDC_OC_BACK:
        case IDC_OC_JOIN_BACK:
            OnCancel( pWin );
            break;
        case IDC_OC_FOUND0:
        case IDC_OC_FOUND1:
        case IDC_OC_FOUND2:
        case IDC_OC_FOUND3:
            g_AudioMgr.Play( "Select_Norm" );
            JoinFound( ID - IDC_OC_FOUND0 );
            break;
        case IDC_OC_CONNECT:
            g_AudioMgr.Play( "Select_Norm" );
            Connect();
            break;
        default:
            break;
    }
}

//==============================================================================

void dlg_online_coop::OnCancel( ui_win* pWin )
{
    (void)pWin;

    if( m_State != DIALOG_STATE_ACTIVE )
        return;

    if( m_bLobbyPage )
    {
        if( m_Lobby.Cancel() )
            return;
        g_AudioMgr.Play( "Backup" );
        LeaveLobby( NULL );
        return;
    }
    g_AudioMgr.Play( "Backup" );
    if( m_bResolving )
    {
        g_MatchMgr.CancelDirectConnection();
        m_bResolving = FALSE;
        m_pStatus->SetLabel( xwstring( "" ) );
        return;
    }
    if( m_bVoicePage )
        ShowVoicePage( FALSE );
    else if( m_Setup.IsShown() )
        SetupAccept( coop_setup_page::ROW_BACK );
    else if( m_bJoinPage )
        ShowPage( FALSE );
    else
        m_State = DIALOG_STATE_BACK;
}

//==============================================================================

void dlg_online_coop::OnUpdate( ui_win* pWin, f32 DeltaTime )
{
    (void)pWin;

    if( g_UiMgr->IsScreenScaling() )
        UpdateScreenScaling( DeltaTime );
    g_UiMgr->UpdateGlowBar( DeltaTime );

    // the light band: on the row under the mouse, otherwise on the chosen one
    ui_win* pLit = NULL;
    for( s32 i = IDC_OC_SPLIT; i <= IDC_OC_LAST; i++ )
    {
        ui_win* pControl = FindChildByID( i );
        if( !(pControl->GetFlags() & WF_VISIBLE) || (pControl->GetFlags() & WF_STATIC) )
            continue;
        if( pControl->IsHovered() || (!pLit && pControl->IsFocused()) )
            pLit = pControl;
    }
    if( pLit )
        g_UiMgr->SetScreenHighlight( pLit->GetPosition() );

    if( m_Lobby.IsLit() )
        g_UiMgr->DisableScreenHighlight();      // the lobby lights up instead

    if( m_State != DIALOG_STATE_ACTIVE )
        return;

    if( m_bNaming )
    {
        if( !m_bNameDone )
            return;
        m_bNaming = FALSE;
        if( m_bNameOk )
            coop_lobby::SetMyName( xstring( m_Name ) );
        UpdateNameLabel();
    }

    if( s_Last.bReturn )
    {
        ComeBack();
        return;
    }

    if( m_bResolving )
    {
        const match_result Result = g_MatchMgr.PollDirectConnection( DeltaTime );
        if( Result != MATCH_RESULT_PENDING )
            ConnectResult( Result );
        return;
    }

    if( m_Setup.IsShown() )
    {
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.Update( DeltaTime );
    }

    if( m_bJoinPage )
    {
        m_SearchTime += DeltaTime;
        if( m_SearchTime >= 0.5f )
        {
            m_SearchTime = 0.0f;
            UpdateFound();
        }
    }

    if( m_bLobbyPage )
    {
        m_Lobby.Update( DeltaTime );
        UpdateLobby();
        if( m_State != DIALOG_STATE_ACTIVE )
            return;
    }

#ifdef A51_LOCAL_COOP_QA
    // TEST ONLY: A51_QA_ONLINE=host or join presses the buttons; join takes the host it finds, or
    // A51_QA_ONLINE_ADDR's address.
    const char* pQa = getenv( "A51_QA_ONLINE" );
    if( pQa && m_bLobbyPage )
    {
        // in the lobby: with A51_QA_ONLINE_LOBBY another body, as with a controller, and a few lines
        if( getenv( "A51_QA_ONLINE_LOBBY" ) && (coop_lobby::Link() == coop_lobby::LINK_IN) && (m_QaStep == 0) )
        {
            m_QaStep = 1;                       // first he leaves and comes back
            s_bQaCall = TRUE;
            OnAccept( FindChildByID( IDC_OC_LOBBY_LEAVE ) );
            s_bQaCall = FALSE;
            qa_bot_Log( "online lobby join: left, still here=%d", (int)m_bLobbyPage );
        }
        else if( getenv( "A51_QA_ONLINE_LOBBY" ) && (coop_lobby::Link() == coop_lobby::LINK_IN) && (m_QaStep == 1) )
        {
            m_QaStep = 2;
            s_bQaCall = TRUE;
            OnAccept( FindChildByID( IDC_OC_LOBBY_SKIN0 ) );
            s_bQaCall = FALSE;
            OnNavigate( this, ui_navigation::Right, 1, 0 );
            const xbool bIn = m_Lobby.IsFocused();
            OnCancel( this );
            qa_bot_Log( "online lobby join: focus in=%d out=%d still here=%d body %d", (int)bIn, (int)!m_Lobby.IsFocused(), (int)m_bLobbyPage, (int)coop_lobby::Skin( 0 ) );
            g_UiMgr->SetFocusWindow( m_UserID, this );      // as after a click into the chat
            m_Lobby.QaType( "hello\nA Second LINE, 100% plain: <b>? {x}\n" );
        }
        return;
    }
    if( pQa )
    {
        m_QaTime += DeltaTime;
        if( m_QaTime < 1.0f )
            return;
        // A51_QA_ONLINE_LOCAL=2 to 4: splitscreen on this PC.
        const char* pLocal = getenv( "A51_QA_ONLINE_LOCAL" );
        const s32   nLocal = pLocal ? atoi( pLocal ) : 1;
        if( (nLocal > 1) && !m_bSplit )
        {
            s_bQaCall = TRUE;
            OnAccept( FindChildByID( IDC_OC_SPLIT ) );
            s_bQaCall = FALSE;
            qa_bot_Log( "online: splitscreen %d", (int)m_bSplit );
            m_QaTime = 0.0f;
            return;
        }
        if( m_Setup.IsShown() )
        {
            for( s32 i = 0; (i < 4) && (m_Setup.m_Players != nLocal); i++ )
                SetupAccept( coop_setup_page::ROW_PLAYERS );
            for( s32 i = 0; i < nLocal; i++ )
                m_Setup.m_Assign[i] = 2 + i;        // each on his own controller
            qa_bot_Log( "online: controllers page, players=%d inputs %d %d %d %d", (int)m_Setup.m_Players, (int)m_Setup.m_Assign[0],
                        (int)m_Setup.m_Assign[1], (int)m_Setup.m_Assign[2], (int)m_Setup.m_Assign[3] );
            m_QaTime = 0.0f;
            SetupAccept( coop_setup_page::ROW_DONE );
            return;
        }
        if( x_strcmp( pQa, "host" ) == 0 )
        {
            qa_bot_Log( "online: pressing Host" );
            OnAccept( FindChildByID( IDC_OC_HOST ) );
        }
        else if( !m_bJoinPage )
        {
            qa_bot_Log( "online: pressing Join" );
            OnAccept( FindChildByID( IDC_OC_JOIN ) );
        }
        else if( m_nFound > 0 )
        {
            qa_bot_Log( "online: host found by itself, joining" );
            OnAccept( FindChildByID( IDC_OC_FOUND0 ) );
        }
        else if( getenv( "A51_QA_ONLINE_ADDR" ) && (m_QaTime > 20.0f) )
        {
            m_QaTime = 15.0f;       // again in 5 s
            qa_bot_Log( "online: no host found, connecting to %s", getenv( "A51_QA_ONLINE_ADDR" ) );
            m_pAddress->SetLabel( xwstring( getenv( "A51_QA_ONLINE_ADDR" ) ) );
            OnAccept( FindChildByID( IDC_OC_CONNECT ) );
        }
    }
#endif
}

#endif // A51_LOCAL_COOP
