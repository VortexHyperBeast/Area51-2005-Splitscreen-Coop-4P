//=========================================================================
//
//  dlg_main_menu.cpp
//
//=========================================================================

#include "Entropy.hpp"

#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_control.hpp"
#include "UI/ui_combo.hpp"
#include "UI/ui_button.hpp"
#include "UI/ui_renderer.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#ifdef A51_LOCAL_COOP_QA
#include <stdlib.h>
#include "Input/backend/sdl/qa_bot.hpp"
#endif

#include "dlg_MainMenu.hpp"
#include "StateMgr/StateMgr.hpp"
#include "StringMgr/StringMgr.hpp"
#include "Configuration/GameConfig.hpp"


#include "../../Apps/GameApp/Config.hpp"    

//=========================================================================
//  Main Menu Dialog
//=========================================================================

ui_manager::control_tem MainMenuControls[] = 
{
#ifndef A51_LOCAL_COOP
    { IDC_MAIN_MENU_CAMPAIGN,           "IDS_MAIN_MENU_CAMPAIGN",   "button",   60, 40,  120, 40, 0, 0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_MULTI,              "IDS_MAIN_MENU_MULTI",      "button",   60, 80,  120, 40, 0, 1, 1, 1,  ui_win::WF_VISIBLE },
#else
    // Co-op build: "Single Player" and "Splitscreen Co-op" (labels set in Create).
    { IDC_MAIN_MENU_CAMPAIGN,           "IDS_MAIN_MENU_CAMPAIGN",   "button",   10, 40,  220, 40, 0, 0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_MULTI,              "IDS_MAIN_MENU_MULTI",      "button",   10, 80,  220, 40, 0, 1, 1, 1,  ui_win::WF_VISIBLE },
#endif
#ifndef A51_LOCAL_COOP
    { IDC_MAIN_MENU_ONLINE,             "IDS_MAIN_MENU_ONLINE",     "button",   60, 120, 120, 40, 0, 2, 1, 1,  ui_win::WF_VISIBLE },
#else
    // Co-op build: "Online" becomes "Co-op Settings" (label set in Create).
    { IDC_MAIN_MENU_ONLINE,             "IDS_MAIN_MENU_ONLINE",     "button",   10, 120, 220, 40, 0, 2, 1, 1,  ui_win::WF_VISIBLE },
#endif
    { IDC_MAIN_MENU_SETTINGS,           "IDS_MAIN_MENU_SETTINGS",   "button",   60, 160, 120, 40, 0, 3, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_PROFILES,           "IDS_MAIN_MENU_PROFILES",   "button",   60, 200, 120, 40, 0, 4, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_CREDITS,            "IDS_EXTRAS_ITEM_CREDITS",  "button",   60, 240, 120, 40, 0, 5, 1, 1,  ui_win::WF_VISIBLE },
#if defined(TARGET_DESKTOP)                                                                                           
    { IDC_MAIN_MENU_EXIT,               "IDS_MAIN_MENU_QUIT",       "button",   60, 280, 120, 40, 0, 6, 1, 1,  ui_win::WF_VISIBLE },
#endif                                                                                                           
#ifdef A51_LOCAL_COOP
    // The Co-op Settings page, shown in place of the main buttons (labels set in code).  The hidden
    // page's rows are disabled, so the controller moves only over the page that shows.
    { IDC_MAIN_MENU_COOP_ROW0 + 0,      "IDS_NULL",                 "button",   10,  40, 220, 40, 0,  7, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_COOP_ROW0 + 1,      "IDS_NULL",                 "button",   10,  80, 220, 40, 0,  8, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_COOP_ROW0 + 2,      "IDS_NULL",                 "button",   10, 120, 220, 40, 0,  9, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_COOP_ROW0 + 3,      "IDS_NULL",                 "button",   10, 160, 220, 40, 0, 10, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_COOP_ROW0 + 4,      "IDS_NULL",                 "button",   10, 200, 220, 40, 0, 11, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_COOP_ROW0 + 5,      "IDS_NULL",                 "button",   10, 240, 220, 40, 0, 12, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_COOP_ROW0 + 6,      "IDS_NULL",                 "button",   10, 280, 220, 40, 0, 13, 1, 1,  ui_win::WF_VISIBLE },
    // The players and inputs page: the keyboard/mouse button at the top, the inputs and the
    // screen preview in between (drawn in code), then players, start and back.
    { IDC_MAIN_MENU_SETUP_KBM,          "IDS_NULL",                 "button",   10,   2, 220, 32, 0, 14, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_SETUP_PLAYERS,      "IDS_NULL",                 "button",   10, 204, 220, 36, 0, 15, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_SETUP_START,        "IDS_NULL",                 "button",   10, 240, 220, 36, 0, 16, 1, 1,  ui_win::WF_VISIBLE },
    { IDC_MAIN_MENU_SETUP_BACK,         "IDS_NULL",                 "button",   10, 276, 220, 36, 0, 17, 1, 1,  ui_win::WF_VISIBLE },
#endif
}; 

ui_manager::dialog_tem MainMenuDialog =
{
    "IDS_MAIN_MENU",
#ifndef A51_LOCAL_COOP
    1, 9,
#else
    1, 18,
#endif
    sizeof(MainMenuControls)/sizeof(ui_manager::control_tem),
    &MainMenuControls[0],
    0
};

//=========================================================================
//  Defines
//=========================================================================

static const s32 MAIN_MENU_LOGO_WIDTH  = 128;
static const s32 MAIN_MENU_LOGO_HEIGHT =  32;
static const s32 MAIN_MENU_LOGO_TOP    =   2;

//=========================================================================
//  Registration function
//=========================================================================

void dlg_main_menu_register( ui_manager* pManager )
{
    pManager->RegisterDialogClass( "main menu", &MainMenuDialog, &dlg_main_menu_factory );
}

//=========================================================================
//  Factory function
//=========================================================================

ui_win* dlg_main_menu_factory( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData )
{
    dlg_main_menu* pDialog = new dlg_main_menu;
    pDialog->Create( UserID, pManager, pDialogTem, Position, pParent, Flags, pUserData );

    return (ui_win*)pDialog;
}

//=========================================================================
//  dlg_main_menu
//=========================================================================

dlg_main_menu::dlg_main_menu( void )
{
    m_LogoBitmapID = -1;
}

//=========================================================================

dlg_main_menu::~dlg_main_menu( void )
{
}

//=========================================================================

xbool dlg_main_menu::Create( s32                        UserID,
                             ui_manager*                pManager,
                             ui_manager::dialog_tem*    pDialogTem,
                             const irect&               Position,
                             ui_win*                    pParent,
                             s32                        Flags,
                             void*                      pUserData )
{
    xbool   Success = FALSE;

    (void)pUserData;

    ASSERT( pManager );

    // Do dialog creation
    Success = ui_dialog::Create( UserID, pManager, pDialogTem, Position, pParent, Flags );

    // Place Area 51 logo here
    m_Label.Clear();
    m_LogoBitmapID = g_UiMgr->FindBitmap( "a51_logo" );
    ASSERT( m_LogoBitmapID >= 0 );

    m_pButtonCampaign       = (ui_button*)  FindChildByID( IDC_MAIN_MENU_CAMPAIGN           );
    m_pButtonMultiPlayer    = (ui_button*)  FindChildByID( IDC_MAIN_MENU_MULTI              );
    m_pButtonOnline         = (ui_button*)  FindChildByID( IDC_MAIN_MENU_ONLINE             );
    m_pButtonSettings       = (ui_button*)  FindChildByID( IDC_MAIN_MENU_SETTINGS           );
    m_pButtonProfiles       = (ui_button*)  FindChildByID( IDC_MAIN_MENU_PROFILES           );
    m_pButtonCredits        = (ui_button*)  FindChildByID( IDC_MAIN_MENU_CREDITS            );
#if defined(TARGET_DESKTOP)        
    m_pButtonExit           = (ui_button*)  FindChildByID( IDC_MAIN_MENU_EXIT               );
#endif    

    s32 iControl = g_StateMgr.GetCurrentControl();
    if( (iControl == -1) || (GotoControl(iControl)==NULL) )
    {
        GotoControl( (ui_control*)m_pButtonCampaign );
        m_CurrentControl =  IDC_MAIN_MENU_CAMPAIGN;
    }
    else
    {
        GotoControl( iControl );
        m_CurrentControl = iControl;
    }

    m_CurrHL = 0;
    m_bCheckKeySequence = FALSE;

    // switch off the buttons to start
    m_pButtonCampaign     ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonMultiPlayer  ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonOnline       ->SetFlag(ui_win::WF_VISIBLE, FALSE);    
    m_pButtonSettings     ->SetFlag(ui_win::WF_VISIBLE, FALSE);    
    m_pButtonProfiles     ->SetFlag(ui_win::WF_VISIBLE, FALSE);    
    m_pButtonCredits      ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#if defined(TARGET_DESKTOP)    
    m_pButtonExit         ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#endif    
#ifdef A51_LOCAL_COOP
    // Co-op build: the first button is the single-player campaign, the second
    // the splitscreen co-op campaign (enabled; the versus split screen of the
    // original menu stays unavailable in this port).
    m_pButtonCampaign   ->SetLabel( xwstring( "Single Player" ) );
    m_pButtonMultiPlayer->SetLabel( xwstring( "Splitscreen Co-op" ) );
    m_pButtonOnline     ->SetLabel( xwstring( "Co-op Settings" ) );
    m_bCoopPage = FALSE;
    for( s32 Row = 0; Row < COOP_ROWS; Row++ )
    {
        m_pButtonCoop[Row] = (ui_button*)FindChildByID( IDC_MAIN_MENU_COOP_ROW0 + Row );
        if( m_pButtonCoop[Row] )
        {
            m_pButtonCoop[Row]->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            m_pButtonCoop[Row]->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
    }
    CoopUpdateLabels();
    m_bSetupPage = FALSE;
    m_bSetupFromSettings = FALSE;
    m_SetupDrag = 0;
    m_SetupMessage = 0.0f;
    for( s32 Row = 0; Row < SETUP_ROWS; Row++ )
    {
        m_pButtonSetup[Row] = (ui_button*)FindChildByID( IDC_MAIN_MENU_SETUP_KBM + Row );
        if( m_pButtonSetup[Row] )
        {
            m_pButtonSetup[Row]->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            m_pButtonSetup[Row]->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
    }
    for( s32 i = 0; i < SETUP_MAX_INPUTS; i++ )
    {
        m_SetupFlash[i] = 0.0f;
        m_SetupStickDir[i] = 0;
    }
    SetupLoad();
#ifdef A51_LOCAL_COOP_QA
    if( getenv( "A51_QA_SETUP_SELFTEST" ) )
        SetupSelfTest();
#endif
#else
    m_pButtonMultiPlayer  ->SetFlag(ui_win::WF_DISABLED, TRUE);
#endif


    // set up nav text 
    xwstring navText(g_StringTableMgr( "ui", "IDS_NAV_SELECT" ));

    SetNavText( xwstring(navText) );

    // set the number of players to 0
    g_PendingConfig.SetPlayerCount( 0 );

    // initialize the screen scaling
    InitScreenScaling( Position );

    // set the frame to be disabled (if coming from off screen)
    if (g_UiMgr->IsScreenOn() == FALSE)
        SetFlag( WF_DISABLED, TRUE );

    // make the dialog active
    m_State = DIALOG_STATE_ACTIVE;

    m_PopUp = NULL;
    m_PopUpResult = DLG_POPUP_IDLE;

    // nuke any temporary profiles 
    //for( s32 i=0; i<SM_PROFILE_COUNT; i++ )
    //{
    //    g_StateMgr.ClearSelectedProfile( i );
    //}

    // Return success code
    return Success;
}

//=========================================================================

void dlg_main_menu::Destroy( void )
{
    ui_dialog::Destroy();

    // kill screen wipe
    g_UiMgr->ResetScreenWipe();
}

//=========================================================================

#if defined(A51_LOCAL_COOP)
// "SPLITSCREEN CO-OP  v0.90" in the top-left corner.  The version follows the co-op build number
// up to 0.95 (build 90 = 0.90), then stays at 0.95 with a patch number (build 96 = 0.95.1,
// build 97 = 0.95.2, ...), as the owner asked.  On the Splitscreen Co-op page the owner's thank-you lines
// follow underneath (both pages, owner request).  Not shown anywhere else.
void LocalCoop_RenderMenuBanner( xbool bThanks )
{
#if defined(A51_COOP_BUILD)
    const s32 Build = A51_COOP_BUILD;
#else
    const s32 Build = 0;
#endif
    static const char* s_Thanks[] =
    {
        "Thank you all for playing this passion",
        "project, this mod will ALWAYS be free.",
        "Made with love and passion,",
        "",
        "by VortexHyperBeast.",
        "",
        "",
        "Consider supporting me on my Kofi page",
        "or endorsing this mod on NexusMods!",
    };
    const s32   iFont  = g_UiMgr->FindFont( "small" );
    const irect Screen = g_UIRenderer.GetViewport().GetLogicalClipBounds();
    ui_font*    pFont  = g_UiMgr->GetFont( iFont );
    const s32   Line   = pFont ? MAX( 12, pFont->GetLineHeight() + 2 ) : 18;
    s32         y      = Screen.t + 16;
    g_UiMgr->RenderText( iFont, irect( Screen.l + 24, y, Screen.l + 524, y + Line + 6 ),
                         ui_font::h_left | ui_font::v_top, xcolor( 230, 255, 220, 255 ),
                         ( Build <= 95 ) ? (const char*)xfs( "SPLITSCREEN CO-OP  v0.%02d", Build )
                                         : (const char*)xfs( "SPLITSCREEN CO-OP  v0.95.%d", Build - 95 ) );
    if( !bThanks )
        return;
    y += 2 * Line;                      // the title, then one empty line
    for( s32 i = 0; i < (s32)( sizeof( s_Thanks ) / sizeof( s_Thanks[0] ) ); i++, y += Line )
    {
        if( s_Thanks[i][0] == 0 )
            continue;                   // an empty line: just the space
        g_UiMgr->RenderText( iFont, irect( Screen.l + 24, y, Screen.l + 524, y + Line + 6 ),
                             ui_font::h_left | ui_font::v_top, xcolor( 200, 235, 200, 255 ), s_Thanks[i] );
    }
}

// Drawn by the main menu and the campaign menu dialogs: on the main menu, and on the campaign menu
// only in Splitscreen Co-op (owner request).
void LocalCoop_RenderFrontEndBanner( const char* pBackground )
{
    (void)pBackground;      // the menus show a movie behind them, not "background1": go by state
    // Only the main menu and the Splitscreen Co-op menu (the campaign menu in co-op), as the
    // owner asked; every other screen stays clean.
    const s32 State = g_StateMgr.GetState();
    const xbool bMain = ( State == SM_MAIN_MENU );
    const xbool bCoop = ( State == SM_CAMPAIGN_MENU ) && LocalCoop_IsActive();
    if( !bMain && !bCoop )
        return;
    LocalCoop_RenderMenuBanner( TRUE );
}
#endif

void dlg_main_menu::Render( s32 ox, s32 oy )
{
    const s32 offset = (s32)(g_UiMgr->GetAlphaTime() * 60.0f) % 10;
    static s32 gap      =  9;
    static s32 width    =  4;

    irect rb;
    
    // render the screen (if we're correctly sized)
    if (g_UiMgr->IsScreenOn())
    {
        // render transparent screen
        rb.l = m_CurrPos.l + 22;
        rb.t = m_CurrPos.t;
        rb.r = m_CurrPos.r - 23;
        rb.b = m_CurrPos.b;

        g_UiMgr->RenderGouraudRect(rb, xcolor(56,115,58,64),
                                       xcolor(56,115,58,64),
                                       xcolor(56,115,58,64),
                                       xcolor(56,115,58,64),FALSE);


        // render the screen bars
        s32 y = rb.t + offset;    

        while (y < rb.b)
        {
            irect bar;

            if ((y+width) > rb.b)
            {
                bar.Set(rb.l, y, rb.r, rb.b);
            }
            else
            {
                bar.Set(rb.l, y, rb.r, y+width);
            }

            // draw the bar
            g_UiMgr->RenderGouraudRect(bar, xcolor(56,115,58,30),
                                            xcolor(56,115,58,30),
                                            xcolor(56,115,58,30),
                                            xcolor(56,115,58,30),FALSE);

            y+=gap;
        }
    }
  
    // render the normal dialog stuff
    ui_dialog::Render( ox, oy );

    if( !g_UiMgr->IsScreenScaling() && (m_LogoBitmapID >= 0) )
    {
        const s32 LogoLeft = m_Position.l + ox + (m_Position.GetWidth() - MAIN_MENU_LOGO_WIDTH) / 2;
        const s32 LogoTop  = m_Position.t + oy + MAIN_MENU_LOGO_TOP;
        const irect LogoPosition( LogoLeft,
                                  LogoTop,
                                  LogoLeft + MAIN_MENU_LOGO_WIDTH,
                                  LogoTop  + MAIN_MENU_LOGO_HEIGHT );
        g_UiMgr->RenderBitmap( m_LogoBitmapID, LogoPosition, XCOLOR_WHITE );
    }

    // render the glow bar
    g_UiMgr->RenderGlowBar();

#if defined(A51_LOCAL_COOP)
    LocalCoop_RenderFrontEndBanner( NULL );
    CoopRenderHelp();
    SetupRender();
#endif
}

//=========================================================================

void dlg_main_menu::OnAccept( ui_win* pWin )
{
    if ( m_State == DIALOG_STATE_ACTIVE )
    {
        if( pWin == (ui_win*)m_pButtonCampaign )
        {
            g_AudioMgr.Play("Select_Norm");
            m_CurrentControl =  IDC_MAIN_MENU_CAMPAIGN;
            m_State = DIALOG_STATE_SELECT;
        }
        else if( pWin == (ui_win*)m_pButtonMultiPlayer )
        {
            g_AudioMgr.Play("Select_Norm");
#ifdef A51_LOCAL_COOP
            // Splitscreen Co-op: first the players and inputs page.
            SetupShowPage( TRUE, FALSE );
#else
            m_CurrentControl = IDC_MAIN_MENU_MULTI;
            m_State = DIALOG_STATE_SELECT;
#endif
        }
        else if( pWin == (ui_win*)m_pButtonOnline )
        {
            g_AudioMgr.Play("Select_Norm");
#ifdef A51_LOCAL_COOP
            // "Co-op Settings": open the page in this dialog.
            CoopShowPage( TRUE );
#else
            m_CurrentControl = IDC_MAIN_MENU_ONLINE;
            m_State = DIALOG_STATE_SELECT;
#endif
        }
#ifdef A51_LOCAL_COOP
        else if( m_bSetupPage && (SetupFocusedRow() >= 0) )
        {
            g_AudioMgr.Play("Select_Norm");
            switch( SetupFocusedRow() )
            {
                case 0:     // keyboard and mouse as an input of their own
                    m_bSetupKbm = !m_bSetupKbm;
                    for( s32 i = 0; i < 4; i++ )
                        if( m_SetupAssign[i] == 1 )
                            m_SetupAssign[i] = 0;
                    if( m_bSetupKbm )
                    {
                        for( s32 i = 0; i < m_SetupPlayers; i++ )
                            if( m_SetupAssign[i] == 0 ) { m_SetupAssign[i] = 1; break; }
                    }
                    break;
                case 1:     // players: 2, 3, 4
                    m_SetupPlayers = (m_SetupPlayers >= LOCAL_COOP_MAX_PLAYERS) ? 2 : (m_SetupPlayers + 1);
                    for( s32 i = m_SetupPlayers; i < 4; i++ )
                        m_SetupAssign[i] = 0;
                    break;
                case 2:     // start / done
                {
                    xbool bAll = TRUE;
                    for( s32 i = 0; i < m_SetupPlayers; i++ )
                        if( (m_SetupAssign[i] == 0) || !SetupInputPresent( m_SetupAssign[i] ) )
                            bAll = FALSE;
                    if( !bAll )
                    {
                        m_SetupMessage = 3.0f;
                        break;
                    }
                    SetupSave();
                    const xbool bFromSettings = m_bSetupFromSettings;
                    SetupShowPage( FALSE, FALSE );
                    if( bFromSettings )
                    {
                        CoopShowPage( TRUE );
                    }
                    else
                    {
                        m_CurrentControl = IDC_MAIN_MENU_MULTI;
                        m_State = DIALOG_STATE_SELECT;
                    }
                    return;
                }
                default:    // back
                {
                    const xbool bFromSettings = m_bSetupFromSettings;
                    SetupShowPage( FALSE, FALSE );
                    if( bFromSettings )
                        CoopShowPage( TRUE );
                    return;
                }
            }
            SetupUpdateLabels();
        }
        else if( m_bCoopPage && (CoopFocusedRow() >= 0) )
        {
            const s32 Row = CoopFocusedRow();
            g_AudioMgr.Play("Select_Norm");
            if( Row == COOP_ROWS - 1 )
                CoopShowPage( FALSE );          // Back
            else
                CoopChange( Row, 1 );
        }
#endif
        else if( pWin == (ui_win*)m_pButtonSettings )
        {
            g_AudioMgr.Play("Select_Norm");
            m_CurrentControl = IDC_MAIN_MENU_SETTINGS;
            m_State = DIALOG_STATE_SELECT;
        }
        else if( pWin == (ui_win*)m_pButtonProfiles )
        {
            g_AudioMgr.Play("Select_Norm");
            m_CurrentControl = IDC_MAIN_MENU_PROFILES;
            m_State = DIALOG_STATE_SELECT;
        }
        else if( pWin == (ui_win*)m_pButtonCredits )
        {
            g_AudioMgr.Play("Select_Norm");
            m_CurrentControl = IDC_MAIN_MENU_CREDITS;
            m_State = DIALOG_STATE_SELECT;
        }
#if defined(TARGET_DESKTOP)            
        else if( pWin == (ui_win*)m_pButtonExit )
        {
            g_AudioMgr.Play("Select_Norm");
            if( m_PopUp == NULL )
            {
                m_PopUpResult = DLG_POPUP_IDLE;
                irect r = g_UiMgr->GetUserBounds( m_UserID );
                m_PopUp = (dlg_popup*)g_UiMgr->OpenDialog( m_UserID, "popup", r, NULL, ui_win::WF_VISIBLE|ui_win::WF_BORDER|ui_win::WF_DLG_CENTER|ui_win::WF_INPUTMODAL );

                xwstring navText( g_StringTableMgr( "ui", "IDS_NAV_YES" ) );
                navText += g_StringTableMgr( "ui", "IDS_NAV_NO" );
                SetNavTextVisible( FALSE );

                m_PopUp->Configure( g_StringTableMgr( "ui", "IDS_APP_EXIT_VERIFY_TITLE" ),
                                    TRUE,
                                    TRUE,
                                    FALSE,
                                    g_StringTableMgr( "ui", "IDS_APP_EXIT_VERIFY_MSG" ),
                                    navText,
                                    &m_PopUpResult );
            }
        }
#endif
    }
}

//=========================================================================

void dlg_main_menu::OnUpdate ( ui_win* pWin, f32 DeltaTime )
{
    (void)pWin;
    (void)DeltaTime;

    s32 highLight = -1;

#ifdef A51_LOCAL_COOP
    if( m_bSetupPage && (m_State == DIALOG_STATE_ACTIVE) )
        SetupUpdate( DeltaTime );
#endif

    // scale window if necessary
    if( g_UiMgr->IsScreenScaling() )
    {
        if( UpdateScreenScaling( DeltaTime ) == FALSE )
        {
            // turn on the buttons
            m_pButtonCampaign     ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonMultiPlayer  ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonOnline       ->SetFlag(ui_win::WF_VISIBLE, TRUE); 
            m_pButtonSettings     ->SetFlag(ui_win::WF_VISIBLE, TRUE);    
            m_pButtonProfiles     ->SetFlag(ui_win::WF_VISIBLE, TRUE);    
            m_pButtonCredits      ->SetFlag(ui_win::WF_VISIBLE, TRUE);
#if defined(TARGET_DESKTOP)            
            m_pButtonExit         ->SetFlag(ui_win::WF_VISIBLE, TRUE);
#endif            

            s32 iControl = g_StateMgr.GetCurrentControl();
            if( (iControl == -1) || (GotoControl(iControl)==NULL) )
            {
                GotoControl( (ui_control*)m_pButtonCampaign );
                g_UiMgr->SetScreenHighlight( m_pButtonCampaign->GetPosition() );
                m_CurrentControl =  IDC_MAIN_MENU_CAMPAIGN;
            }
            else
            {
                ui_control* pControl = GotoControl( iControl );
                ASSERT( pControl );
                g_UiMgr->SetScreenHighlight(pControl->GetPosition() );
                m_CurrentControl = iControl;
            }

            if (g_UiMgr->IsScreenOn() == FALSE)
            {
                // enable the frame
                SetFlag( WF_DISABLED, FALSE );
                g_UiMgr->SetScreenOn(TRUE);
            }
        }
    }

#if defined(TARGET_DESKTOP)
    // check exit popup result
    if( m_PopUp )
    {
        if( m_PopUpResult != DLG_POPUP_IDLE )
        {
            if( m_PopUpResult == DLG_POPUP_YES )
            {
                g_StateMgr.Reboot( REBOOT_QUIT );
            }
            else
            {
                // re-enable the dialog
                m_State = DIALOG_STATE_ACTIVE;
            }

            // clear popup 
            m_PopUp = NULL;

            // turn on nav text
            SetNavTextVisible( TRUE );
        }
    }
#endif    

    // update the glow bar
    g_UiMgr->UpdateGlowBar(DeltaTime);

    if( m_pButtonCampaign->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonCampaign->GetPosition() );
        highLight = 0;
    }
    else if( m_pButtonMultiPlayer->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonMultiPlayer->GetPosition() );
        highLight = 1;
    }
    else if( m_pButtonOnline->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonOnline->GetPosition() );
        highLight = 2;
    }
    else if( m_pButtonSettings->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonSettings->GetPosition() );
        highLight = 3;
    }
    else if( m_pButtonProfiles->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonProfiles->GetPosition() );
        highLight = 4;
    }
    else if( m_pButtonCredits->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonCredits->GetPosition() );
        highLight = 5;
    }
#if defined(TARGET_DESKTOP)    
    else if( m_pButtonExit->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonExit->GetPosition() );
        highLight = 6;
    }
#endif
#ifdef A51_LOCAL_COOP
    else if( CoopFocusedRow() >= 0 )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonCoop[ CoopFocusedRow() ]->GetPosition() );
        highLight = 7 + CoopFocusedRow();
    }
    else if( SetupFocusedRow() >= 0 )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonSetup[ SetupFocusedRow() ]->GetPosition() );
        highLight = 14 + SetupFocusedRow();
    }
#endif
    if( highLight != m_CurrHL )
    {
        if( highLight != -1 )
            g_AudioMgr.Play("Cusor_Norm");

        m_CurrHL = highLight;
    }

#ifndef CONFIG_RETAIL
#if defined(TARGET_DESKTOP)
    // check for enabling autoclient/server
    if( !m_bCheckKeySequence )
    {
        if( g_Input.GetFrameSnapshot().IsPressed( INPUT_PS2_BTN_START,   0 ) &&
            g_Input.GetFrameSnapshot().IsPressed( INPUT_PS2_BTN_SELECT,  0 ) )
        {
            // enable escape sequence checking
            m_bCheckKeySequence = TRUE;
        }
    }
    else
    {
        if( g_Input.GetFrameSnapshot().WasPressed( INPUT_PS2_BTN_L_UP,  0 ) )
        {
            g_Config.AutoServer = TRUE;
        }
        else if( g_Input.GetFrameSnapshot().WasPressed( INPUT_PS2_BTN_L_DOWN, 0 ) )
        {
            g_Config.AutoClient = TRUE;
        }
    }
#endif
#endif
}

//=========================================================================

#ifdef A51_LOCAL_COOP
//=========================================================================
//  Co-op Settings page.  Each row shows a setting of a51_coop.cfg; A (or left/right) changes it,
//  the file is written at once and the game uses the new value from the next hit / next down.
//=========================================================================

namespace
{
    enum coop_row
    {
        COOP_ROW_DIFFICULTY = 0,
        COOP_ROW_DOWNED,
        COOP_ROW_BLEEDOUT,
        COOP_ROW_REVIVE_TIME,
        COOP_ROW_REVIVE_HEALTH,
        COOP_ROW_SWAP,
        COOP_ROW_BACK,
    };

    const s32 s_BleedoutChoices[]     = { 15, 25, 40, 60 };
    const s32 s_ReviveTimeChoices[]   = { 2, 4, 6 };
    const s32 s_ReviveHealthChoices[] = { 25, 35, 50, 100 };

    // The next choice after Value in Direction (+1/-1), wrapping.  A value not in the list
    // (set by hand in the file) goes to the first or last choice.
    s32 CoopNextChoice( const s32* pChoices, s32 Count, f32 Value, s32 Direction )
    {
        for( s32 i = 0; i < Count; i++ )
            if( x_abs( Value - (f32)pChoices[i] ) < 0.5f )
                return pChoices[ (i + Direction + Count) % Count ];
        return (Direction > 0) ? pChoices[0] : pChoices[Count - 1];
    }
}

s32 dlg_main_menu::CoopFocusedRow( void ) const
{
    if( !m_bCoopPage )
        return -1;
    for( s32 Row = 0; Row < COOP_ROWS; Row++ )
        if( m_pButtonCoop[Row] && m_pButtonCoop[Row]->IsFocused() )
            return Row;
    return -1;
}

void dlg_main_menu::CoopUpdateLabels( void )
{
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    const s32 Level = LocalCoop_DifficultyOf( Rules.EnemyHealthPct );
    for( s32 Row = 0; Row < COOP_ROWS; Row++ )
    {
        if( !m_pButtonCoop[Row] )
            continue;
        char Text[64];
        switch( Row )
        {
            case COOP_ROW_DIFFICULTY:
                if( Level >= 0 ) x_sprintf( Text, "Difficulty: %s", LocalCoop_DifficultyName( Level ) );
                else             x_sprintf( Text, "Difficulty: Custom %d%%", (int)(Rules.EnemyHealthPct + 0.5f) );
                break;
            case COOP_ROW_DOWNED:        x_sprintf( Text, "Downed and revive: %s", Rules.bEnabled ? "On" : "Off" );       break;
            case COOP_ROW_BLEEDOUT:      x_sprintf( Text, "Bleed-out time: %d s", (int)(Rules.BleedoutSec + 0.5f) );     break;
            case COOP_ROW_REVIVE_TIME:   x_sprintf( Text, "Revive time: %d s", (int)(Rules.ReviveSec + 0.5f) );          break;
            case COOP_ROW_REVIVE_HEALTH: x_sprintf( Text, "Revive health: %d%%", (int)(Rules.ReviveHealthPct + 0.5f) );  break;
            case COOP_ROW_SWAP:
                if( (LocalCoop_ChosenPlayerCount() > 2) || LocalCoop_KbmSeparate() )
                    x_strcpy( Text, "Players and controllers..." );
                else
                    x_sprintf( Text, "Controllers: %s", LocalCoop_SwapPads() ? "swapped" : "normal" );
                break;
            default:                     x_strcpy( Text, "Back" );                                                       break;
        }
        m_pButtonCoop[Row]->SetLabel( xwstring( (const char*)Text ) );
    }
}

void dlg_main_menu::CoopChange( s32 Row, s32 Direction )
{
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    switch( Row )
    {
        case COOP_ROW_DIFFICULTY:
        {
            s32 Level = LocalCoop_DifficultyOf( Rules.EnemyHealthPct );
            Level = (Level < 0) ? 1 : (Level + Direction + LOCAL_COOP_DIFFICULTY_COUNT) % LOCAL_COOP_DIFFICULTY_COUNT;
            LocalCoop_SetConfigValue( "enemy_health_percent", LocalCoop_DifficultyPercent( Level ) );
            break;
        }
        case COOP_ROW_DOWNED:
            LocalCoop_SetConfigValue( "downed", Rules.bEnabled ? 0 : 1 );
            break;
        case COOP_ROW_BLEEDOUT:
            LocalCoop_SetConfigValue( "bleedout_seconds",
                CoopNextChoice( s_BleedoutChoices, (s32)(sizeof(s_BleedoutChoices) / sizeof(s32)), Rules.BleedoutSec, Direction ) );
            break;
        case COOP_ROW_REVIVE_TIME:
            LocalCoop_SetConfigValue( "revive_seconds",
                CoopNextChoice( s_ReviveTimeChoices, (s32)(sizeof(s_ReviveTimeChoices) / sizeof(s32)), Rules.ReviveSec, Direction ) );
            break;
        case COOP_ROW_REVIVE_HEALTH:
            LocalCoop_SetConfigValue( "revive_health_percent",
                CoopNextChoice( s_ReviveHealthChoices, (s32)(sizeof(s_ReviveHealthChoices) / sizeof(s32)), Rules.ReviveHealthPct, Direction ) );
            break;
        case COOP_ROW_SWAP:
            if( (LocalCoop_ChosenPlayerCount() > 2) || LocalCoop_KbmSeparate() )
            {
                // 3-4 players or keyboard and mouse on their own: the players and inputs page.
                CoopShowPage( FALSE );
                SetupShowPage( TRUE, TRUE );
                return;
            }
            LocalCoop_SetSwapPads( !LocalCoop_SwapPads() );
            break;
        default:
            return;
    }
    LocalCoop_ReloadRules();
    CoopUpdateLabels();
}

void dlg_main_menu::CoopShowPage( xbool bCoopPage )
{
    m_bCoopPage = bCoopPage;

    ui_button* const pMain[] = { m_pButtonCampaign, m_pButtonMultiPlayer, m_pButtonOnline, m_pButtonSettings,
                                 m_pButtonProfiles, m_pButtonCredits,
#if defined(TARGET_DESKTOP)
                                 m_pButtonExit,
#endif
                               };
    for( s32 i = 0; i < (s32)(sizeof(pMain) / sizeof(pMain[0])); i++ )
    {
        if( !pMain[i] )
            continue;
        pMain[i]->SetFlag( ui_win::WF_VISIBLE,  !bCoopPage );
        pMain[i]->SetFlag( ui_win::WF_DISABLED,  bCoopPage );
    }
    for( s32 Row = 0; Row < COOP_ROWS; Row++ )
    {
        if( !m_pButtonCoop[Row] )
            continue;
        m_pButtonCoop[Row]->SetFlag( ui_win::WF_VISIBLE,   bCoopPage );
        m_pButtonCoop[Row]->SetFlag( ui_win::WF_DISABLED, !bCoopPage );
    }
    if( bCoopPage )
        CoopUpdateLabels();

    ui_button* pFocus = bCoopPage ? m_pButtonCoop[0] : m_pButtonOnline;
    if( pFocus )
    {
        GotoControl( (ui_control*)pFocus );
        g_UiMgr->SetScreenHighlight( pFocus->GetPosition() );
    }
    m_CurrentControl = IDC_MAIN_MENU_ONLINE;
}

void dlg_main_menu::OnCancel( ui_win* pWin )
{
    // Back on the players and inputs page: to the main buttons (or Co-op Settings).
    if( m_bSetupPage && (m_State == DIALOG_STATE_ACTIVE) )
    {
        g_AudioMgr.Play("Backup");
        const xbool bFromSettings = m_bSetupFromSettings;
        SetupShowPage( FALSE, FALSE );
        if( bFromSettings )
            CoopShowPage( TRUE );
        return;
    }
    // Back on the Co-op Settings page returns to the main buttons.
    if( m_bCoopPage && (m_State == DIALOG_STATE_ACTIVE) )
    {
        g_AudioMgr.Play("Backup");
        CoopShowPage( FALSE );
        return;
    }
    ui_dialog::OnCancel( pWin );
}

void dlg_main_menu::OnNavigate( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX, xbool WrapY )
{
    // Players and inputs page: left/right on a controller moves that controller's icon
    // (SetupUpdate reads each controller), so they do nothing here.
    if( m_bSetupPage && ((Code == ui_navigation::Left) || (Code == ui_navigation::Right)) )
        return;

    // Left/right on a setting changes it (A goes forward).
    const s32 Row = CoopFocusedRow();
    if( (m_State == DIALOG_STATE_ACTIVE) && (Row >= 0) && (Row < COOP_ROWS - 1) &&
        ((Code == ui_navigation::Left) || (Code == ui_navigation::Right)) )
    {
        g_AudioMgr.Play("Cusor_Norm");
        CoopChange( Row, (Code == ui_navigation::Right) ? 1 : -1 );
        return;
    }
    ui_dialog::OnNavigate( pWin, Code, Presses, Repeats, WrapX, WrapY );
}

//  One or two lines under the menu about the focused setting.
void dlg_main_menu::CoopRenderHelp( void )
{
    const s32 Row = CoopFocusedRow();
    if( Row < 0 )
        return;
    static const char* const s_Help[COOP_ROWS][2] =
    {
        { "Easy: enemies as in single player.",          "Normal: 1.5x health (default). Hard: 2x health." },
        { "On: a player with no health goes down",        "and the partner can revive him. Off: checkpoint." },
        { "How long a downed player waits for help",      "before the checkpoint restarts." },
        { "How long the partner holds USE to revive.",    "" },
        { "Health a revived player gets back.",           "" },
        { "Swapped: controller 2 plays the top view.",    "" },
        { "Back to the main menu.",                       "" },
    };
    const s32   iFont = g_UiMgr->FindFont( "small" );
    ui_font*    pFont = g_UiMgr->GetFont( iFont );
    const s32   Line  = pFont ? MAX( 12, pFont->GetLineHeight() + 2 ) : 18;
    s32 y = m_CurrPos.b + 6;
    for( s32 i = 0; i < 2; i++, y += Line )
    {
        if( s_Help[Row][i][0] == 0 )
            continue;
        g_UiMgr->RenderText( iFont, irect( m_CurrPos.l, y, m_CurrPos.r, y + Line + 6 ),
                             ui_font::h_center | ui_font::v_top, xcolor( 200, 235, 200, 255 ), s_Help[Row][i] );
    }
}

//=========================================================================
//  Players and inputs page (Splitscreen Co-op, owner 2026-11-26).
//    How many players (2 to 4), whether keyboard and mouse are an input of their own, and which
//    input plays which part of the screen.  Inputs are shown as icons; drag one with the mouse
//    onto a part of the screen, or press left/right on a controller to move its own icon.  Any
//    button on an input makes its icon flash.  Saved to a51_coop.cfg (players, kbm_separate,
//    input_p1..p4) and used from the next level start.
//=========================================================================

namespace
{
    const xcolor s_InputColors[5] = { xcolor( 90, 90, 90, 255 ),  xcolor( 230, 230, 230, 255 ),
                                      xcolor( 70, 160, 255, 255 ), xcolor( 255, 90, 80, 255 ),
                                      xcolor( 90, 220, 110, 255 ) };
    const s32 SETUP_PREVIEW_T = 72;     // dialog-relative box of the screen preview
    const s32 SETUP_PREVIEW_B = 198;
    const s32 SETUP_PREVIEW_L = 20;
    const s32 SETUP_PREVIEW_R = 220;
    const s32 SETUP_ICON_W    = 44;
    const s32 SETUP_ICON_H    = 22;
}

s32 dlg_main_menu::SetupFocusedRow( void ) const
{
    if( !m_bSetupPage )
        return -1;
    for( s32 Row = 0; Row < SETUP_ROWS; Row++ )
        if( m_pButtonSetup[Row] && m_pButtonSetup[Row]->IsFocused() )
            return Row;
    return -1;
}

//  The game device of an input with the layout in use right now.
s32 dlg_main_menu::SetupDeviceOf( s32 Input ) const
{
    if( Input == 1 )
        return 0;                                       // keyboard and mouse
    return (Input - 2) + input_GetPadDeviceOffset();    // gamepad p
}

xbool dlg_main_menu::SetupInputPresent( s32 Input ) const
{
    if( Input == 1 )
        return m_bSetupKbm;
    if( (Input < 2) || (Input >= SETUP_MAX_INPUTS + 1) )
        return FALSE;
    const s32 Device = SetupDeviceOf( Input );
    return (Device >= 0) && (Device < 4) && g_Input.IsDevicePresent( INPUT_DEVICE_GAMEPAD, Device );
}

//  From a51_coop.cfg (or automatic: inputs in order).
void dlg_main_menu::SetupLoad( void )
{
    m_SetupPlayers = LocalCoop_ChosenPlayerCount();
    m_bSetupKbm    = LocalCoop_KbmSeparate();
    static const char* const s_Keys[4] = { "input_p1", "input_p2", "input_p3", "input_p4" };
    for( s32 i = 0; i < 4; i++ )
    {
        m_SetupAssign[i] = 0;
        const s32 Device = (s32)x_floor( LocalCoop_ConfigF32( s_Keys[i], NULL, -1.0f ) + 0.5f );
        if( (Device < 0) || (Device > 3) || (i >= m_SetupPlayers) )
            continue;
        if( m_bSetupKbm )
            m_SetupAssign[i] = (Device == 0) ? 1 : (2 + Device - 1);
        else
            m_SetupAssign[i] = 2 + Device;
    }
    // automatic for the players with none: keyboard/mouse first (if on), then the gamepads
    for( s32 i = 0; i < m_SetupPlayers; i++ )
    {
        if( m_SetupAssign[i] != 0 )
            continue;
        for( s32 In = (m_bSetupKbm ? 1 : 2); In < SETUP_MAX_INPUTS + 1; In++ )
        {
            xbool bUsed = FALSE;
            for( s32 k = 0; k < 4; k++ )
                bUsed |= (m_SetupAssign[k] == In);
            if( !bUsed )
            {
                m_SetupAssign[i] = In;
                break;
            }
        }
    }
}

void dlg_main_menu::SetupSave( void )
{
    LocalCoop_SetConfigValue( "players", m_SetupPlayers );
    LocalCoop_SetConfigValue( "kbm_separate", m_bSetupKbm ? 1 : 0 );
    static const char* const s_Keys[4] = { "input_p1", "input_p2", "input_p3", "input_p4" };
    for( s32 i = 0; i < 4; i++ )
    {
        s32 Device = -1;
        if( (i < m_SetupPlayers) && (m_SetupAssign[i] != 0) )
            Device = (m_SetupAssign[i] == 1) ? 0 : ((m_SetupAssign[i] - 2) + (m_bSetupKbm ? 1 : 0));
        LocalCoop_SetConfigValue( s_Keys[i], Device );
    }
    LocalCoop_ReloadRules();
    LocalCoop_SetPlayerCount( m_SetupPlayers );     // applies the layout and the input map
    LocalCoop_SetPlayerCount( 1 );                  // the menus stay single until a game starts
}

void dlg_main_menu::SetupUpdateLabels( void )
{
    if( !m_pButtonSetup[0] )
        return;
    m_pButtonSetup[0]->SetLabel( xwstring( m_bSetupKbm ? "Keyboard and mouse: own player" : "Use keyboard and mouse for 1 player" ) );
    m_pButtonSetup[1]->SetLabel( xwstring( (const char*)xfs( "Players: %d", (int)m_SetupPlayers ) ) );
    m_pButtonSetup[2]->SetLabel( xwstring( m_bSetupFromSettings ? "Done" : "Start" ) );
    m_pButtonSetup[3]->SetLabel( xwstring( "Back" ) );
}

void dlg_main_menu::SetupShowPage( xbool bShow, xbool bFromSettings )
{
    m_bSetupPage = bShow;
    m_bSetupFromSettings = bFromSettings;
    m_SetupDrag = 0;
    m_SetupMessage = 0.0f;
    if( bShow )
        SetupLoad();

    ui_button* const pMain[] = { m_pButtonCampaign, m_pButtonMultiPlayer, m_pButtonOnline, m_pButtonSettings,
                                 m_pButtonProfiles, m_pButtonCredits,
#if defined(TARGET_DESKTOP)
                                 m_pButtonExit,
#endif
                               };
    for( s32 i = 0; i < (s32)(sizeof(pMain) / sizeof(pMain[0])); i++ )
    {
        if( !pMain[i] )
            continue;
        pMain[i]->SetFlag( ui_win::WF_VISIBLE,  !bShow );
        pMain[i]->SetFlag( ui_win::WF_DISABLED,  bShow );
    }
    for( s32 Row = 0; Row < SETUP_ROWS; Row++ )
    {
        if( !m_pButtonSetup[Row] )
            continue;
        m_pButtonSetup[Row]->SetFlag( ui_win::WF_VISIBLE,   bShow );
        m_pButtonSetup[Row]->SetFlag( ui_win::WF_DISABLED, !bShow );
    }
    SetupUpdateLabels();

    ui_button* pFocus = bShow ? m_pButtonSetup[2] : m_pButtonMultiPlayer;
    if( pFocus )
    {
        GotoControl( (ui_control*)pFocus );
        g_UiMgr->SetScreenHighlight( pFocus->GetPosition() );
    }
    m_CurrentControl = IDC_MAIN_MENU_MULTI;
#ifdef A51_LOCAL_COOP_QA
    if( bShow )
    {
        qa_bot_Log( "setup page: players=%d kbm=%d inputs %d %d %d %d", (int)m_SetupPlayers, (int)m_bSetupKbm,
                    (int)m_SetupAssign[0], (int)m_SetupAssign[1], (int)m_SetupAssign[2], (int)m_SetupAssign[3] );
    }
#endif
}

//  Puts Input on Player's part (-1: off every part).  The input that was there goes to where
//  Input came from, so no two players ever share an input.
void dlg_main_menu::SetupAssign( s32 Input, s32 Player )
{
    s32 From = -1;
    for( s32 i = 0; i < 4; i++ )
        if( m_SetupAssign[i] == Input )
            From = i;
    if( Player == From )
        return;
    const s32 There = (Player >= 0) ? m_SetupAssign[Player] : 0;
    if( From >= 0 )
        m_SetupAssign[From] = There;
    if( Player >= 0 )
        m_SetupAssign[Player] = Input;
}

//  Left/right on an input: its icon to the next/previous part (or off).
void dlg_main_menu::SetupMoveInput( s32 Input, s32 Direction )
{
    s32 From = -1;
    for( s32 i = 0; i < m_SetupPlayers; i++ )
        if( m_SetupAssign[i] == Input )
            From = i;
    // the positions are: off (-1), part 0 .. part n-1
    s32 Pos = From + Direction;
    if( Pos >= m_SetupPlayers ) Pos = -1;
    if( Pos < -1 )              Pos = m_SetupPlayers - 1;
    SetupAssign( Input, Pos );
    g_AudioMgr.Play( "Cusor_Norm" );
}

void dlg_main_menu::SetupUpdate( f32 DeltaTime )
{
    if( m_SetupMessage > 0.0f )
        m_SetupMessage -= DeltaTime;

    const input_snapshot& Snap = g_Input.GetFrameSnapshot();
    for( s32 In = 1; In < SETUP_MAX_INPUTS + 1; In++ )
    {
        const s32 k = In - 1;
        if( m_SetupFlash[k] > 0.0f )
            m_SetupFlash[k] -= DeltaTime;
        if( !SetupInputPresent( In ) )
        {
            m_SetupStickDir[k] = 0;
            continue;
        }
        xbool bAny = FALSE;
        s32   Dir  = 0;
        if( In == 1 )
        {
            // keyboard and mouse: any of the usual keys or a mouse button
            static const input_gadget s_Keys[] = { INPUT_KBD_W, INPUT_KBD_A, INPUT_KBD_S, INPUT_KBD_D, INPUT_KBD_SPACE,
                                                  INPUT_KBD_RETURN, INPUT_KBD_E, INPUT_KBD_LSHIFT,
                                                  INPUT_MOUSE_BTN_L, INPUT_MOUSE_BTN_R };
            for( s32 g = 0; g < (s32)(sizeof(s_Keys) / sizeof(s_Keys[0])); g++ )
                bAny |= Snap.IsPressed( s_Keys[g], 0 );
        }
        else
        {
            const s32 Device = SetupDeviceOf( In );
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
            m_SetupFlash[k] = 0.4f;
        if( (Dir != 0) && (Dir != m_SetupStickDir[k]) )
            SetupMoveInput( In, Dir );
        m_SetupStickDir[k] = Dir;
    }
    // an input that is gone leaves its part
    for( s32 i = 0; i < 4; i++ )
        if( (m_SetupAssign[i] != 0) && (!SetupInputPresent( m_SetupAssign[i] ) || (i >= m_SetupPlayers)) )
            m_SetupAssign[i] = 0;
}

//  Part of the screen preview for Player (absolute UI coordinates).
irect dlg_main_menu::SetupPartRect( s32 Player ) const
{
    const s32 L = m_CurrPos.l + SETUP_PREVIEW_L, R = m_CurrPos.l + SETUP_PREVIEW_R;
    const s32 T = m_CurrPos.t + SETUP_PREVIEW_T, B = m_CurrPos.t + SETUP_PREVIEW_B;
    const s32 MX = (L + R) / 2, MY = (T + B) / 2;
    switch( m_SetupPlayers )
    {
        case 3:  return (Player == 0) ? irect( L, T, R, MY ) : (Player == 1) ? irect( L, MY, MX, B ) : irect( MX, MY, R, B );
        case 4:  return irect( (Player & 1) ? MX : L, (Player < 2) ? T : MY, (Player & 1) ? R : MX, (Player < 2) ? MY : B );
        default: return (Player == 0) ? irect( L, T, R, MY ) : irect( L, MY, R, B );
    }
}

//  Where an input's icon is drawn: in its player's part, or in the row of free inputs.
irect dlg_main_menu::SetupIconRect( s32 Input ) const
{
    for( s32 i = 0; i < m_SetupPlayers; i++ )
    {
        if( m_SetupAssign[i] == Input )
        {
            const irect P = SetupPartRect( i );
            const s32 CX = (P.l + P.r) / 2, CY = (P.t + P.b) / 2 + 8;
            return irect( CX - SETUP_ICON_W / 2, CY - SETUP_ICON_H / 2, CX + SETUP_ICON_W / 2, CY + SETUP_ICON_H / 2 );
        }
    }
    // free inputs: in a row above the preview
    s32 n = 0;
    for( s32 In = 1; In < Input; In++ )
    {
        xbool bAssigned = FALSE;
        for( s32 i = 0; i < m_SetupPlayers; i++ )
            bAssigned |= (m_SetupAssign[i] == In);
        if( SetupInputPresent( In ) && !bAssigned )
            n++;
    }
    const s32 X = m_CurrPos.l + 12 + n * (SETUP_ICON_W + 6);
    const s32 Y = m_CurrPos.t + 42;
    return irect( X, Y, X + SETUP_ICON_W, Y + SETUP_ICON_H );
}

void dlg_main_menu::SetupRender( void )
{
    if( !m_bSetupPage )
        return;
    const s32 iFont = g_UiMgr->FindFont( "small" );

    // the screen preview, one part per player
    for( s32 i = 0; i < m_SetupPlayers; i++ )
    {
        const irect P = SetupPartRect( i );
        const xbool bEmpty = (m_SetupAssign[i] == 0);
        const xcolor Fill = bEmpty ? xcolor( 60, 20, 20, 200 ) : xcolor( 20, 40, 30, 200 );
        g_UiMgr->RenderGouraudRect( irect( P.l + 1, P.t + 1, P.r - 1, P.b - 1 ), Fill, Fill, Fill, Fill, FALSE );
        g_UiMgr->RenderRect( P, xcolor( 200, 200, 200, 255 ), TRUE );
        g_UiMgr->RenderText( iFont, irect( P.l, P.t + 3, P.r, P.t + 20 ), ui_font::h_center | ui_font::v_top,
                             xcolor( 230, 230, 230, 255 ), (const char*)xfs( "PLAYER %d", (int)(i + 1) ) );
    }

    // the inputs
    if( g_UiMgr->FindFont( "small" ) >= 0 )
    {
        g_UiMgr->RenderText( iFont, irect( m_CurrPos.l, m_CurrPos.t + 30, m_CurrPos.r, m_CurrPos.t + 42 ),
                             ui_font::h_center | ui_font::v_top, xcolor( 180, 180, 180, 255 ), "Inputs:" );
    }
    for( s32 In = 1; In < SETUP_MAX_INPUTS + 1; In++ )
    {
        if( !SetupInputPresent( In ) )
            continue;
        irect Box = SetupIconRect( In );
        if( m_SetupDrag == In )
            Box = irect( m_SetupDragX - SETUP_ICON_W / 2, m_SetupDragY - SETUP_ICON_H / 2,
                         m_SetupDragX + SETUP_ICON_W / 2, m_SetupDragY + SETUP_ICON_H / 2 );
        const xbool bFlash = (m_SetupFlash[In - 1] > 0.0f);
        const xcolor Col = bFlash ? XCOLOR_WHITE : s_InputColors[In - 1];
        g_UiMgr->RenderGouraudRect( Box, Col, Col, Col, Col, FALSE );
        g_UiMgr->RenderRect( Box, bFlash ? xcolor( 255, 220, 0, 255 ) : XCOLOR_BLACK, TRUE );
        g_UiMgr->RenderText( iFont, Box, ui_font::h_center | ui_font::v_center,
                             bFlash ? XCOLOR_BLACK : XCOLOR_BLACK,
                             (In == 1) ? "KB+M" : (const char*)xfs( "PAD %d", (int)(In - 1) ) );
    }

    // help under the menu
    const s32 Line = 14;
    s32 y = m_CurrPos.b + 6;
    const char* pLines[3] = { "Drag an input onto a player, or press left/right",
                              "on your controller. Press a button to find yours.",
                              (m_SetupMessage > 0.0f) ? "Every player needs an input." :
                              (!m_bSetupKbm ? "Keyboard and mouse also control the player of PAD 1." : "") };
    for( s32 i = 0; i < 3; i++, y += Line )
    {
        if( !pLines[i][0] )
            continue;
        const xcolor C = ((i == 2) && (m_SetupMessage > 0.0f)) ? xcolor( 255, 120, 100, 255 ) : xcolor( 200, 235, 200, 255 );
        g_UiMgr->RenderText( iFont, irect( m_CurrPos.l - 60, y, m_CurrPos.r + 60, y + Line + 4 ),
                             ui_font::h_center | ui_font::v_top, C, pLines[i] );
    }
}

void dlg_main_menu::OnPointerDown( ui_win* pWin, s32 x, s32 y )
{
    if( m_bSetupPage && (m_State == DIALOG_STATE_ACTIVE) )
    {
        for( s32 In = 1; In < SETUP_MAX_INPUTS + 1; In++ )
        {
            if( SetupInputPresent( In ) && SetupIconRect( In ).PointInRect( x, y ) )
            {
                m_SetupDrag  = In;
                m_SetupDragX = x;
                m_SetupDragY = y;
                return;
            }
        }
    }
    ui_dialog::OnPointerDown( pWin, x, y );
}

void dlg_main_menu::OnPointerMove( ui_win* pWin, s32 x, s32 y )
{
    if( m_SetupDrag != 0 )
    {
        m_SetupDragX = x;
        m_SetupDragY = y;
        return;
    }
    ui_dialog::OnPointerMove( pWin, x, y );
}

void dlg_main_menu::OnPointerUp( ui_win* pWin, s32 x, s32 y )
{
    if( m_SetupDrag != 0 )
    {
        s32 Target = -1;
        for( s32 i = 0; i < m_SetupPlayers; i++ )
            if( SetupPartRect( i ).PointInRect( x, y ) )
                Target = i;
        SetupAssign( m_SetupDrag, Target );
        m_SetupDrag = 0;
        g_AudioMgr.Play( "Select_Norm" );
        return;
    }
    ui_dialog::OnPointerUp( pWin, x, y );
}

#ifdef A51_LOCAL_COOP_QA
//  Test only (A51_QA_SETUP_SELFTEST): drives the players and inputs page's own code the way a
//  player would (left/right on a controller, a mouse drop, the keyboard/mouse button, Start's
//  save) and logs each result for the scorer (coopqa_n.py check "setup_page").  Puts the
//  settings file and the player count back afterwards.
void dlg_main_menu::SetupSelfTest( void )
{
    const s32 CountBefore = LocalCoop_PlayerCount();
    SetupShowPage( TRUE, FALSE );
    #define SETUP_LOG( Step ) qa_bot_Log( "setup selftest %s: players=%d kbm=%d assign=%d,%d,%d,%d present=%d%d%d%d%d", Step, \
        (int)m_SetupPlayers, (int)m_bSetupKbm, (int)m_SetupAssign[0], (int)m_SetupAssign[1], (int)m_SetupAssign[2], (int)m_SetupAssign[3], \
        (int)SetupInputPresent( 1 ), (int)SetupInputPresent( 2 ), (int)SetupInputPresent( 3 ), (int)SetupInputPresent( 4 ), (int)SetupInputPresent( 5 ) )

    m_SetupPlayers = 4;
    m_bSetupKbm    = FALSE;
    for( s32 i = 0; i < 4; i++ )
        m_SetupAssign[i] = 2 + i;                   // pad 1..4 on players 1..4
    SETUP_LOG( "start" );
    SetupMoveInput( 2, 1 );                         // pad 1: right -> player 2 (pad 2 goes to player 1)
    SETUP_LOG( "right" );
    SetupMoveInput( 2, -1 );                        // pad 1: left -> back to player 1
    SetupMoveInput( 2, -1 );                        // pad 1: left again -> off every part
    SETUP_LOG( "left2" );
    SetupAssign( 2, 3 );                            // pad 1 dropped with the mouse on player 4
    SETUP_LOG( "drop" );
    m_bSetupKbm = TRUE;                             // the keyboard/mouse button (as OnAccept row 0)
    for( s32 i = 0; i < m_SetupPlayers; i++ )
        if( m_SetupAssign[i] == 0 ) { m_SetupAssign[i] = 1; break; }
    SETUP_LOG( "kbm" );

    SetupSave();
    static const char* const s_Keys[4] = { "input_p1", "input_p2", "input_p3", "input_p4" };
    qa_bot_Log( "setup selftest saved: players=%d kbm=%d input=%d,%d,%d,%d",
                (int)(LocalCoop_ConfigF32( "players", NULL, -9.0f ) + 0.5f), (int)(LocalCoop_ConfigF32( "kbm_separate", NULL, -9.0f ) + 0.5f),
                (int)x_floor( LocalCoop_ConfigF32( s_Keys[0], NULL, -9.0f ) + 0.5f ), (int)x_floor( LocalCoop_ConfigF32( s_Keys[1], NULL, -9.0f ) + 0.5f ),
                (int)x_floor( LocalCoop_ConfigF32( s_Keys[2], NULL, -9.0f ) + 0.5f ), (int)x_floor( LocalCoop_ConfigF32( s_Keys[3], NULL, -9.0f ) + 0.5f ) );

    // put everything back: automatic inputs, defaults, the player count of this run
    for( s32 i = 0; i < 4; i++ )
        LocalCoop_SetConfigValue( s_Keys[i], -1 );
    LocalCoop_SetConfigValue( "players", 2 );
    LocalCoop_SetConfigValue( "kbm_separate", 0 );
    LocalCoop_ReloadRules();
    LocalCoop_SetPlayerCount( CountBefore );
    SetupShowPage( FALSE, FALSE );
    qa_bot_Log( "setup selftest done: count=%d", (int)LocalCoop_PlayerCount() );
    #undef SETUP_LOG
}
#endif
#endif
