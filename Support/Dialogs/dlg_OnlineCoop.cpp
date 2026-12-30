//==============================================================================
//  dlg_OnlineCoop.cpp - see dlg_OnlineCoop.hpp
//==============================================================================

#include "Entropy.hpp"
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

#ifdef A51_LOCAL_COOP
#include <stdlib.h>
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

//==============================================================================

enum
{
    IDC_OC_HOST,
    IDC_OC_JOIN,
    IDC_OC_BACK,
    IDC_OC_INFO,
    IDC_OC_FOUND0,
    IDC_OC_FOUND1,
    IDC_OC_FOUND2,
    IDC_OC_FOUND3,
    IDC_OC_ADDRESS,
    IDC_OC_CONNECT,
    IDC_OC_JOIN_BACK,
    IDC_OC_STATUS,
};

static ui_manager::control_tem OnlineCoopControls[] =
{
    { IDC_OC_HOST,      "IDS_NULL", "button",  60,  40, 200, 40, 0,  0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_JOIN,      "IDS_NULL", "button",  60,  80, 200, 40, 0,  1, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_BACK,      "IDS_NULL", "button",  60, 120, 200, 40, 0,  2, 1, 1, ui_win::WF_VISIBLE },
    { IDC_OC_INFO,      "IDS_NULL", "text",    30, 180, 260, 110, 0,  3, 1, 1, ui_win::WF_VISIBLE | ui_win::WF_STATIC },
    { IDC_OC_FOUND0,    "IDS_NULL", "button",  30,  40, 260, 28, 0,  4, 1, 1, 0 },
    { IDC_OC_FOUND1,    "IDS_NULL", "button",  30,  68, 260, 28, 0,  5, 1, 1, 0 },
    { IDC_OC_FOUND2,    "IDS_NULL", "button",  30,  96, 260, 28, 0,  6, 1, 1, 0 },
    { IDC_OC_FOUND3,    "IDS_NULL", "button",  30, 124, 260, 28, 0,  7, 1, 1, 0 },
    { IDC_OC_ADDRESS,   "IDS_NULL", "edit",    40, 164, 240, 30, 0,  8, 1, 1, 0 },
    { IDC_OC_CONNECT,   "IDS_NULL", "button",  60, 198, 200, 32, 0,  9, 1, 1, 0 },
    { IDC_OC_JOIN_BACK, "IDS_NULL", "button",  60, 230, 200, 32, 0, 10, 1, 1, 0 },
    { IDC_OC_STATUS,    "IDS_NULL", "text",    30, 266, 260, 50, 0, 11, 1, 1, ui_win::WF_STATIC },
};

static ui_manager::dialog_tem OnlineCoopDialog =
{
    "IDS_NULL", 1, 12,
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
    FindChildByID( IDC_OC_BACK      )->SetLabel( xwstring( "Back" ) );
    FindChildByID( IDC_OC_CONNECT   )->SetLabel( xwstring( "Connect to IP" ) );
    FindChildByID( IDC_OC_JOIN_BACK )->SetLabel( xwstring( "Back" ) );
    for( s32 i = 0; i < MAX_FOUND; i++ )
        ((ui_button*)FindChildByID( IDC_OC_FOUND0 + i ))->UseSmallText( TRUE );

    // This PC's addresses: the partner types one of them if his PC does not find this one.
    m_pInfo = (ui_text*)FindChildByID( IDC_OC_INFO );
    m_pInfo->UseSmallText( TRUE );
    m_pInfo->SetLabelFlags( ui_font::h_center | ui_font::v_top );
    xstring Text( "Both PCs must be on the same network\n(home network or Radmin VPN).\nIP of this PC:" );
    s32     nShown = 0;
    for( s32 i = 0; (i < 64) && (nShown < 3); i++ )
    {
        interface_info Interface;
        net_GetInterfaceInfo( i, Interface );
        if( !Interface.IsAvailable || !Interface.Address || (((u32)Interface.Address >> 24) == 127) )
            continue;
        Text += "\n";
        Text += net_address( Interface.Address, 0 ).GetStrIP();
        nShown++;
    }
    if( nShown == 0 )
        Text += "\nno network found";
    m_pInfo->SetLabel( xwstring( (const char*)Text ) );

    m_pStatus = (ui_text*)FindChildByID( IDC_OC_STATUS );
    m_pStatus->UseSmallText( TRUE );
    m_pStatus->SetLabelFlags( ui_font::h_center | ui_font::v_top );

    m_pAddress = (ui_edit*)FindChildByID( IDC_OC_ADDRESS );
    m_pAddress->Configure( FALSE );
    m_pAddress->SetBufferSize( MATCH_ENDPOINT_LENGTH );
    m_pAddress->SetVirtualKeyboardTitle( xwstring( "IP address of the host" ) );
    m_pAddress->SetPlaceholder( xwstring( "Type the host's IP" ) );
    m_pAddress->SetLabel( xwstring( g_StateMgr.GetActiveProfile( g_StateMgr.GetProfileListIndex( 0 ) ).GetMultiplayerPreferences().Address ) );

    SetNavText( g_StringTableMgr( "ui", "IDS_NAV_SELECT" ) );
    InitScreenScaling( Position );
    g_UiMgr->DisableScreenHighlight();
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

void dlg_online_coop::ShowPage( xbool bJoin )
{
    m_bJoinPage = bJoin;
    for( s32 i = IDC_OC_HOST; i <= IDC_OC_INFO; i++ )
        ShowControl( i, !bJoin );
    for( s32 i = IDC_OC_ADDRESS; i <= IDC_OC_STATUS; i++ )
        ShowControl( i, bJoin );
    for( s32 i = 0; i < MAX_FOUND; i++ )
        ShowControl( IDC_OC_FOUND0 + i, FALSE );
    m_nFound = 0;

    if( bJoin )
    {
        g_MatchMgr.StartAcquisition( ACQUIRE_SERVERS );
        m_SearchTime = 0.0f;
        m_pStatus->SetLabel( xwstring( "Searching for a host..." ) );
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
//  The co-op hosts that answered on this network, as buttons.

void dlg_online_coop::UpdateFound( void )
{
    const s32 nBefore = m_nFound;

    m_nFound = 0;
    g_MatchMgr.LockLists();
    for( s32 i = 0; (i < g_MatchMgr.GetServerCount()) && (m_nFound < MAX_FOUND); i++ )
    {
        const server_info& Info = *g_MatchMgr.GetServerInfo( i );
        if( Info.GameTypeID == GAME_CAMPAIGN )
            m_Found[m_nFound++] = Info;
    }
    g_MatchMgr.UnlockLists();

    for( s32 i = 0; i < MAX_FOUND; i++ )
    {
        ShowControl( IDC_OC_FOUND0 + i, i < m_nFound );
        if( i < m_nFound )
        {
            xwstring Label( "Join " );
            Label += m_Found[i].Name;
            Label += xwstring( (const char*)xfs( "  (%s)", m_Found[i].Remote.GetStrIP() ) );
            FindChildByID( IDC_OC_FOUND0 + i )->SetLabel( Label );
        }
    }

    if( (m_nFound > 0) && (nBefore == 0) )
    {
        m_pStatus->SetLabel( xwstring( "Host found." ) );
        GotoControl( IDC_OC_FOUND0 );
    }
    else if( (m_nFound == 0) && (nBefore > 0) )
    {
        m_pStatus->SetLabel( xwstring( "Searching for a host..." ) );
        GotoControl( IDC_OC_ADDRESS );
    }
}

//==============================================================================

void dlg_online_coop::Done( void )
{
    g_StateMgr.SetActiveControllerID( g_UiMgr->GetActiveController() );
    g_StateMgr.SetControllerRequested( g_UiMgr->GetActiveController(), TRUE );
    m_State = DIALOG_STATE_SELECT;
}

//==============================================================================

void dlg_online_coop::JoinFound( s32 Index )
{
    if( (Index < 0) || (Index >= m_nFound) )
        return;
    g_PendingConfig.GetConfig() = m_Found[Index];
    g_PendingConfig.SetPlayerCount( 1 );
    m_bHosting = FALSE;
    Done();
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
        m_bHosting = FALSE;
        Done();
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
    m_pStatus->SetLabel( g_StringTableMgr( "ui", pMessage ) );
}

//==============================================================================

void dlg_online_coop::OnAccept( ui_win* pWin )
{
    if( (m_State != DIALOG_STATE_ACTIVE) || m_bResolving || (pWin == NULL) || (pWin == (ui_win*)this) )
        return;

    const s32 ID = ((ui_control*)pWin)->GetControlID();
#ifdef A51_LOCAL_COOP_QA
    // TEST ONLY: the bot's menu presses on the joining PC must not host.
    const char* pQa = getenv( "A51_QA_ONLINE" );
    if( pQa && (x_strcmp( pQa, "join" ) == 0) && ((ID == IDC_OC_HOST) || (ID == IDC_OC_BACK) || (ID == IDC_OC_JOIN_BACK)) )
        return;
#endif
    switch( ID )
    {
        case IDC_OC_HOST:
            g_AudioMgr.Play( "Select_Norm" );
            if( !g_MatchMgr.PrepareHost( NET_GAME_PORT ) )
            {
                m_pInfo->SetLabel( xwstring( (const char*)xfs( "Hosting failed: UDP port %d is in use.\nClose other copies of the game\nand try again.", NET_GAME_PORT ) ) );
                break;
            }
            m_bHosting = TRUE;
            Done();
            break;
        case IDC_OC_JOIN:
            g_AudioMgr.Play( "Select_Norm" );
            ShowPage( TRUE );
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

    g_AudioMgr.Play( "Backup" );
    if( m_bResolving )
    {
        g_MatchMgr.CancelDirectConnection();
        m_bResolving = FALSE;
        m_pStatus->SetLabel( xwstring( "Searching for a host..." ) );
        return;
    }
    if( m_bJoinPage )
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

    for( s32 i = IDC_OC_HOST; i <= IDC_OC_JOIN_BACK; i++ )
    {
        ui_win* pControl = FindChildByID( i );
        if( (pControl->GetFlags() & WF_VISIBLE) && ((ui_control*)pControl)->IsFocused() )
            g_UiMgr->SetScreenHighlight( pControl->GetPosition() );
    }

    if( m_State != DIALOG_STATE_ACTIVE )
        return;

    if( m_bResolving )
    {
        const match_result Result = g_MatchMgr.PollDirectConnection( DeltaTime );
        if( Result != MATCH_RESULT_PENDING )
            ConnectResult( Result );
        return;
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

#ifdef A51_LOCAL_COOP_QA
    // TEST ONLY: A51_QA_ONLINE=host or join presses the buttons; join takes the host it finds, or
    // A51_QA_ONLINE_ADDR's address.
    const char* pQa = getenv( "A51_QA_ONLINE" );
    if( pQa )
    {
        m_QaTime += DeltaTime;
        if( m_QaTime < 1.0f )
            return;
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
