//=========================================================================
//
//  dlg_PauseMain.cpp
//
//=========================================================================

#include "Entropy.hpp"

#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_control.hpp"
#include "UI/ui_combo.hpp"
#include "UI/ui_button.hpp"

#include "dlg_PauseMain.hpp"
#include "StateMgr/StateMgr.hpp"
#include "StringMgr/StringMgr.hpp"
#include "Configuration/GameConfig.hpp"

#include "../../Apps/GameApp/Config.hpp"    

// display build info
#ifndef A51_LOCAL_COOP     // the co-op build shows no build number or date (owner request)
#define DISPLAY_BUILD_INFO
#endif

#if defined( DISPLAY_DEBUG_INFO )
#include "Objects/Player/Player.hpp"
#include "StateMgr/MapList.hpp"
#endif
#include "Objects/Player/Player.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Game/logic_Campaign.hpp"
#include "InputMgr/GamePad.hpp"
#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Game/GameMgr.hpp"
#include "NetworkMgr/Voice/CoopVoice.hpp"

extern          s32         g_Changelist;
extern  const   char*       g_pBuildDate;

//=========================================================================
//  Main Menu Dialog
//=========================================================================

ui_manager::control_tem PauseMenuControls[] = 
{
#if CONFIG_IS_DEMO
    { IDC_PAUSE_MENU_RESUME,    "IDS_PAUSE_MENU_RESUME",    "button",   60,  70, 120, 40, 0, 0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_QUIT,      "IDS_PAUSE_MENU_QUIT",      "button",   60, 130, 120, 40, 0, 1, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_INVERTY,   "IDS_PAUSE_MENU_INVERTY",   "button",   60, 190, 120, 40, 0, 2, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_VIBRATION, "IDS_RUMBLE",               "button",   60, 250, 120, 40, 0, 3, 1, 1, ui_win::WF_VISIBLE },
#else
    // Frames.
#ifndef A51_LOCAL_COOP
    { IDC_PAUSE_MENU_RESUME,    "IDS_PAUSE_MENU_RESUME",    "button",   60,  60, 120, 40, 0, 0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_QUIT,      "IDS_PAUSE_MENU_QUIT",      "button",   60, 100, 120, 40, 0, 1, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_OPTIONS,   "IDS_PAUSE_MENU_OPTIONS",   "button",   60, 140, 120, 40, 0, 2, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_SETTINGS,  "IDS_PAUSE_MENU_SETTINGS",  "button",   60, 180, 120, 40, 0, 3, 1, 1, ui_win::WF_VISIBLE },
#else
    // Co-op build: two pages.  Main page: the four rows of the game plus
    // "Splitscreen Co-op"; co-op page (in its place): controllers, P1 to P4
    // body (the players there are), Back.  The hidden page's rows are disabled, so the controller
    // moves only over the page that shows.
    { IDC_PAUSE_MENU_RESUME,    "IDS_PAUSE_MENU_RESUME",    "button",   60,  60, 120, 40, 0, 0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_QUIT,      "IDS_PAUSE_MENU_QUIT",      "button",   60, 100, 120, 40, 0, 1, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_OPTIONS,   "IDS_PAUSE_MENU_OPTIONS",   "button",   60, 140, 120, 40, 0, 2, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_SETTINGS,  "IDS_PAUSE_MENU_SETTINGS",  "button",   60, 180, 120, 40, 0, 3, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_COOP_OPEN, "IDS_NULL",                 "button",   10, 220, 220, 40, 0, 4, 1, 1, ui_win::WF_VISIBLE },
    // The co-op page (hidden unless co-op is running); labels are set in code.
    { IDC_PAUSE_MENU_COOP_SWAP, "IDS_NULL",                 "button",   10,  60, 220, 40, 0, 5, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_COOP_BODY1,"IDS_NULL",                 "button",   10, 100, 220, 40, 0, 6, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_COOP_BODY2,"IDS_NULL",                 "button",   10, 140, 220, 40, 0, 7, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_COOP_BODY3,"IDS_NULL",                 "button",   10, 180, 220, 40, 0, 8, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_COOP_BODY4,"IDS_NULL",                 "button",   10, 220, 220, 40, 0, 9, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_COOP_BACK, "IDS_NULL",                 "button",   10, 260, 220, 40, 0,10, 1, 1, ui_win::WF_VISIBLE },
    // "Controllers Swap": the players and controllers page (CoopSetupPage.cpp), as on the main menu.
    { IDC_PAUSE_MENU_SETUP_KBM,    "IDS_NULL",              "button",   10, 192, 220, 30, 0,11, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_SETUP_PLAYERS,"IDS_NULL",              "button",   10, 222, 220, 30, 0,12, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_SETUP_DONE,   "IDS_NULL",              "button",   10, 252, 220, 30, 0,13, 1, 1, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_SETUP_BACK,   "IDS_NULL",              "button",   10, 282, 220, 30, 0,14, 1, 1, ui_win::WF_VISIBLE },
    // co-op page: "Leave game" for the player who paused (2-4; player 1 always stays)
    { IDC_PAUSE_MENU_COOP_LEAVE,   "IDS_NULL",              "button",   10, 260, 220, 40, 0,15, 1, 1, ui_win::WF_VISIBLE },
#endif
#endif

#if defined(DISPLAY_DEBUG_INFO)
    { IDC_PAUSE_MENU_INVERTY,   "IDS_NULL",                 "text",     60,  30, 120, 40, 0, 0, 0, 0, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_ZONE,      "IDS_NULL",                 "text",     60, 260, 120, 40, 0, 0, 0, 0, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_LEVEL,     "IDS_NULL",                 "text",     60, 280, 120, 40, 0, 0, 0, 0, ui_win::WF_VISIBLE },
#endif
#if defined(DISPLAY_BUILD_INFO)
    { IDC_PAUSE_MENU_CHANGE,    "IDS_NULL",                 "text",     60, 300, 120, 40, 0, 0, 0, 0, ui_win::WF_VISIBLE },
    { IDC_PAUSE_MENU_BUILDDATE, "IDS_NULL",                 "text",     60, 320, 120, 40, 0, 0, 0, 0, ui_win::WF_VISIBLE },
#endif

};


ui_manager::dialog_tem PauseMenuDialog =
{
    "IDS_PAUSE_MENU",
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
    1, 16,
#else
    1, 11,
#endif
    sizeof(PauseMenuControls)/sizeof(ui_manager::control_tem),
    &PauseMenuControls[0],
    0
};

//=========================================================================
//  Registration function
//=========================================================================

void dlg_pause_main_register( ui_manager* pManager )
{
    pManager->RegisterDialogClass( "pause main", &PauseMenuDialog, &dlg_pause_main_factory );
}

//=========================================================================
//  Factory function
//=========================================================================

ui_win* dlg_pause_main_factory( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData )
{
    dlg_pause_main* pDialog = new dlg_pause_main;
    pDialog->Create( UserID, pManager, pDialogTem, Position, pParent, Flags, pUserData );

    return (ui_win*)pDialog;
}

//=========================================================================
//  dlg_pause_main
//=========================================================================

dlg_pause_main::dlg_pause_main( void )
{
}

//=========================================================================

dlg_pause_main::~dlg_pause_main( void )
{
    Destroy();
}

//=========================================================================
#if defined( DISPLAY_DEBUG_INFO )
static xwstring zoneText;
#endif 

xbool dlg_pause_main::Create( s32                        UserID,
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

    // get button handles
    m_pButtonResume     = (ui_button*)  FindChildByID( IDC_PAUSE_MENU_RESUME    );
    m_pButtonQuit       = (ui_button*)  FindChildByID( IDC_PAUSE_MENU_QUIT      );

#if defined( DISPLAY_DEBUG_INFO )
    m_pInvertYText      = (ui_text*)    FindChildByID( IDC_PAUSE_MENU_INVERTY   );
    m_pZoneText         = (ui_text*)    FindChildByID( IDC_PAUSE_MENU_ZONE      );
    m_pLevelText        = (ui_text*)    FindChildByID( IDC_PAUSE_MENU_LEVEL     );
#endif
#if defined(DISPLAY_BUILD_INFO)
    m_pChangeText       = (ui_text*)    FindChildByID( IDC_PAUSE_MENU_CHANGE    );
    m_pBuildText        = (ui_text*)    FindChildByID( IDC_PAUSE_MENU_BUILDDATE );
#endif

#if CONFIG_IS_DEMO
    m_pButtonInvert     = (ui_button*)  FindChildByID( IDC_PAUSE_MENU_INVERTY   );
    m_pButtonVibration  = (ui_button*)  FindChildByID( IDC_PAUSE_MENU_VIBRATION );
    ASSERT( m_pButtonInvert );
    ASSERT( m_pButtonVibration );
    m_pButtonInvert   ->SetFlag( ui_win::WF_VISIBLE, FALSE );
    m_pButtonVibration->SetFlag( ui_win::WF_VISIBLE, FALSE );
#else
    m_pButtonOptions    = (ui_button*)  FindChildByID( IDC_PAUSE_MENU_OPTIONS   );
    m_pButtonSettings   = (ui_button*)  FindChildByID( IDC_PAUSE_MENU_SETTINGS  );
    m_pButtonOptions ->SetFlag(ui_win::WF_VISIBLE, FALSE);    
    m_pButtonSettings->SetFlag(ui_win::WF_VISIBLE, FALSE);    
#ifdef A51_LOCAL_COOP
    if( LocalCoop_IsActive() || OnlineCoop_IsActive() )
        m_pButtonOptions->SetLabel( xwstring( "Controls" ) );       // it opens them at once
#endif
#endif

    for( s32 i = 0; i < 5; i++ )
        m_pButtonCoop[i] = NULL;
    m_pButtonCoopOpen = m_pButtonCoopBack = NULL;
    m_pButtonCoopLeave = NULL;
    m_bCoopPage = FALSE;
    m_bMutePage = FALSE;
    for( s32 i = 0; i < 3; i++ )
        m_pButtonMute[i] = NULL;
    for( s32 i = 0; i < 16; i++ )
        m_CoopPortrait[i] = -1;
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
    const xbool bCoopPage = LocalCoop_IsActive() || OnlineCoop_IsActive();
    for( s32 Row = 0; Row < 5; Row++ )
    {
        ui_button* pButton = (ui_button*)FindChildByID( IDC_PAUSE_MENU_COOP_SWAP + Row );
        if( !pButton )
            continue;
        pButton->SetFlag( ui_win::WF_VISIBLE, FALSE );
        // Row 0: "Controllers Swap" (opens the players and controllers page, any player count).
        // Body rows only for the players there are.
        const xbool bUsed = bCoopPage && ( (Row == 0) ? LocalCoop_IsActive() : (Row <= LocalCoop_PlayerCount()) );
        if( bUsed )
            m_pButtonCoop[Row] = pButton;
        else
            pButton->SetFlag( ui_win::WF_DISABLED, TRUE );
    }
    for( s32 i = 0; i < 2; i++ )
    {
        ui_button* pButton = (ui_button*)FindChildByID( (i == 0) ? IDC_PAUSE_MENU_COOP_OPEN : IDC_PAUSE_MENU_COOP_BACK );
        if( !pButton )
            continue;
        pButton->SetFlag( ui_win::WF_VISIBLE, FALSE );
        if( bCoopPage )
        {
            pButton->SetLabel( xwstring( (i == 0) ? (OnlineCoop_IsActive() ? "Online Co-op" : "Splitscreen Co-op") : "Back" ) );
            if( i == 0 ) m_pButtonCoopOpen = pButton; else m_pButtonCoopBack = pButton;
        }
        else
        {
            pButton->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
    }
    {
        ui_button* pSetup[4];
        for( s32 i = 0; i < 4; i++ )
        {
            pSetup[i] = (ui_button*)FindChildByID( IDC_PAUSE_MENU_SETUP_KBM + i );
            if( pSetup[i] && !LocalCoop_IsActive() )
            {
                pSetup[i]->SetFlag( ui_win::WF_VISIBLE,  FALSE );
                pSetup[i]->SetFlag( ui_win::WF_DISABLED, TRUE );
                pSetup[i] = NULL;
            }
        }
        if( LocalCoop_IsActive() )
            m_Setup.Init( pSetup[0], pSetup[1], pSetup[2], pSetup[3] );
    }
    {
        // "Leave game": the player who paused, if he is player 2-4 and more than 2 play
        ui_button* pLeave = (ui_button*)FindChildByID( IDC_PAUSE_MENU_COOP_LEAVE );
        if( pLeave )
        {
            pLeave->SetFlag( ui_win::WF_VISIBLE, FALSE );
            const s32 Slot = LocalCoop_IsActive() ? g_StateMgr.CoopPausingLocalSlot() : 0;
            if( OnlineCoop_IsActive() )
            {
                // Online Co-op: the button is "Mute voices" (it opens the page with one button for each other player)
                pLeave->SetLabel( xwstring( "Mute voices" ) );
                pLeave->SetFlag( ui_win::WF_VISIBLE, FALSE );
                m_pButtonCoopLeave = pLeave;
                for( s32 i = 0; i < 3; i++ )
                {
                    m_pButtonMute[i] = (ui_button*)FindChildByID( IDC_PAUSE_MENU_COOP_BODY1 + i );
                    if( m_pButtonMute[i] )
                        m_pButtonMute[i]->SetFlag( ui_win::WF_VISIBLE, FALSE );
                }
            }
            else if( LocalCoop_IsActive() && (Slot > 0) && (LocalCoop_PlayerCount() > 2) && !OnlineCoop_IsActive() && logic_campaign::CoopActive() )
            {
                pLeave->SetLabel( xwstring( (const char*)xfs( "Leave game (Player %d)", (int)g_StateMgr.CoopPlayerNumber( Slot ) ) ) );
                m_pButtonCoopLeave = pLeave;
            }
            else
            {
                pLeave->SetFlag( ui_win::WF_DISABLED, TRUE );
            }
        }
    }
    if( bCoopPage )
    {
        // The same pictures as the multiplayer avatar select screen.
        static const char* const s_Files[16] =
        {
            "AVATARS/UI_AVATAR_HAZ_1.XBMP",  "AVATARS/UI_AVATAR_HAZ_2.XBMP",  "AVATARS/UI_AVATAR_HAZ_3.XBMP",  "AVATARS/UI_AVATAR_HAZ_4.XBMP",
            "AVATARS/UI_AVATAR_SPEC_1.XBMP", "AVATARS/UI_AVATAR_SPEC_2.XBMP", "AVATARS/UI_AVATAR_SPEC_3.XBMP", "AVATARS/UI_AVATAR_SPEC_4.XBMP",
            "AVATARS/UI_AVATAR_TECH_1.XBMP", "AVATARS/UI_AVATAR_TECH_2.XBMP", "AVATARS/UI_AVATAR_TECH_3.XBMP", "AVATARS/UI_AVATAR_TECH_4.XBMP",
            "AVATARS/UI_AVATAR_SCI_1.XBMP",  "AVATARS/UI_AVATAR_SCI_2.XBMP",  "AVATARS/UI_AVATAR_SCI_3.XBMP",  "AVATARS/UI_AVATAR_SCI_4.XBMP",
        };
        for( s32 i = 0; i < 16; i++ )
            m_CoopPortrait[i] = g_UiMgr->LoadBitmap( xfs( "coopavatar%d", (int)i ), s_Files[i] );
    }
    CoopUpdateLabels();
#endif



    //s32 iControl = g_StateMgr.GetCurrentControl();
    //if( (iControl == -1) || (GotoControl(iControl)==NULL) )
    //{
        GotoControl( (ui_control*)m_pButtonResume );
        m_CurrentControl = IDC_PAUSE_MENU_RESUME;
    //}
    //else
    //{
    //    m_CurrentControl = iControl;
    //}

    m_CurrHL = 0;
    m_PopUp = NULL;

    // switch off the buttons to start
    m_pButtonResume  ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonQuit    ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#if defined( DISPLAY_DEBUG_INFO )
    m_pInvertYText   ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pZoneText      ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pLevelText     ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#endif
#if defined(DISPLAY_BUILD_INFO)
    m_pChangeText    ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pBuildText     ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#endif

    // set up nav text
    xwstring navText(g_StringTableMgr( "ui", "IDS_NAV_SELECT" ));
    navText += g_StringTableMgr( "ui", "IDS_NAV_UNPAUSE" );   
    SetNavText( navText );

    // set up debug info text
#if defined( DISPLAY_DEBUG_INFO )
    // invertY toggle
    player_profile& Profile = g_StateMgr.GetActiveProfile( 0 );
    if( Profile.IsAxisInverted( profile_control_device::Gamepad, profile_control_axis::Y ) )
    {
        m_pInvertYText->SetLabel( xwstring( "Y-Axis INVERTED" ) );
    }
    else
    {
        m_pInvertYText->SetLabel( xwstring( "Y-Axis NORMAL" ) );
    }
    m_pInvertYText->SetLabelFlags( ui_font::h_center|ui_font::v_top );
    m_pInvertYText->UseSmallText(TRUE);

    // zone
    player* pPlayer = SMP_UTIL_GetActivePlayer();

    xstring zone = "";
    if( pPlayer )
    {
        s32 playerZone = static_cast<s32>( pPlayer->GetPlayerObjectZone() );
        zone.Format("Zone: %d", playerZone);
    }
    zoneText = zone;
    m_pZoneText->SetLabel( zoneText );
    m_pZoneText->SetLabelFlags( ui_font::h_center|ui_font::v_top );
    m_pZoneText->UseSmallText(TRUE);

    // level name
    s32 levelID = g_ActiveConfig.GetLevelID();
    xwstring levelText;
    if( DecodeFontText( g_MapList.GetDisplayName( levelID ), levelText ) )
    {
        m_pLevelText->SetLabel( levelText );
    }
    m_pLevelText->SetLabelFlags( ui_font::h_center|ui_font::v_top );
    m_pLevelText->UseSmallText(TRUE);
#endif

#if defined(DISPLAY_BUILD_INFO)
    // change list 
    static xwstring changeText  = (const char *)xfs( "build: %d", g_Changelist );
    m_pChangeText->SetLabel( changeText );
    m_pChangeText->SetLabelFlags( ui_font::h_center|ui_font::v_top );
    m_pChangeText->UseSmallText(TRUE);

    // build date
    static xwstring buildText  = (const char *)xfs( "%s", g_pBuildDate );
    m_pBuildText->SetLabel( buildText );
    m_pBuildText->SetLabelFlags( ui_font::h_center|ui_font::v_top );
    m_pBuildText->UseSmallText(TRUE);
#endif

    // initialize screen scaling
    InitScreenScaling( Position );

    // set the frame to be disabled (if coming from off screen)
    if (g_UiMgr->IsScreenOn() == FALSE)
        SetFlag( WF_DISABLED, TRUE );

    // make the dialog active
    m_State = DIALOG_STATE_ACTIVE;

    // Return success code
    return Success;
}

//=========================================================================

void dlg_pause_main::Destroy( void )
{
    ui_dialog::Destroy();

    for( s32 i = 0; i < 16; i++ )
    {
        if( m_CoopPortrait[i] != -1 )
        {
            g_UiMgr->UnloadBitmap( xfs( "coopavatar%d", (int)i ) );
            m_CoopPortrait[i] = -1;
        }
    }

    // kill screen wipe
    g_UiMgr->ResetScreenWipe();
}

//=========================================================================

void dlg_pause_main::Render( s32 ox, s32 oy )
{
    const s32 offset = (s32)(g_UiMgr->GetAlphaTime() * 60.0f) % 10;
    static s32 gap      =  9;
    static s32 width    =  4;

    irect rb;

    // render background filter
    rb = g_UiMgr->GetUserBounds( m_UserID );
    u8 FilterAlpha = 180;
#ifdef A51_LOCAL_COOP
    // Local co-op: the menu's user area is player 1's half only, so the top
    // view went dark and the bottom one did not (owner, 2026-11-25).  The
    // owner wants both views left as they are: the game is paused for both,
    // the menu shows over the clear picture, no dimming.
    if( LocalCoop_IsActive() )
        FilterAlpha = 0;
#endif
    if( FilterAlpha > 0 )
        g_UiMgr->RenderGouraudRect(rb, xcolor(0,0,0,FilterAlpha),
                                       xcolor(0,0,0,FilterAlpha),
                                       xcolor(0,0,0,FilterAlpha),
                                       xcolor(0,0,0,FilterAlpha),FALSE);
    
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

    // local co-op: picture of the body selected on the P1/P2 body row
    if( g_UiMgr->IsScreenOn() )
        CoopRenderPortrait();
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
    // local co-op: the players and controllers page ("Controllers Swap")
    if( g_UiMgr->IsScreenOn() )
    {
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.Render();
    }
#endif

    // render the glow bar
    g_UiMgr->RenderGlowBar();
}

//=========================================================================

void dlg_pause_main::OnAccept( ui_win* pWin )
{
    (void)pWin;

    if ( m_State == DIALOG_STATE_ACTIVE )
    {
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
        if( m_bMutePage )
        {
            // Online Co-op, mute page: a player's button toggles his voice, Back returns
            for( s32 i = 0; i < 3; i++ )
            {
                if( m_pButtonMute[i] && (pWin == (ui_win*)m_pButtonMute[i]) )
                {
                    g_AudioMgr.Play("Select_Norm");
                    const char* pName = coop_voice::SeenName( i );
                    coop_voice::SetMuted( pName, !coop_voice::IsMuted( pName ) );
                    MuteUpdateLabels();
                    return;
                }
            }
            if( m_pButtonCoopBack && (pWin == (ui_win*)m_pButtonCoopBack) )
            {
                g_AudioMgr.Play("Select_Norm");
                MuteShowPage( FALSE );
            }
            return;
        }
        if( OnlineCoop_IsActive() && m_pButtonCoopLeave && (pWin == (ui_win*)m_pButtonCoopLeave) )
        {
            g_AudioMgr.Play("Select_Norm");
            MuteShowPage( TRUE );
            return;
        }
#endif
        if( pWin == (ui_win*)m_pButtonResume )
        {
            g_AudioMgr.Play("Select_Norm");
            g_UiMgr->DisableScreenHighlight();
            m_CurrentControl = IDC_PAUSE_MENU_RESUME;
            m_State = DIALOG_STATE_SELECT;
        }
        else if( pWin == (ui_win*)m_pButtonQuit )
        {
          

            if( m_PopUp == NULL )
            {
                // Open a dialog to confirm quitting the online game component
                irect r = g_UiMgr->GetUserBounds( g_UiUserID );
                m_PopUp = (dlg_popup*)g_UiMgr->OpenDialog(  m_UserID, "popup", r, NULL, ui_win::WF_VISIBLE|ui_win::WF_BORDER|ui_win::WF_DLG_CENTER|WF_INPUTMODAL );

                // get message text
                xwstring Message( g_StringTableMgr( "ui", "IDS_QUIT_DESTRUCTIVE_MSG" )); 

                // set nav text
                xwstring navText(g_StringTableMgr( "ui", "IDS_NAV_YES" ));
                navText += g_StringTableMgr( "ui", "IDS_NAV_NO" );
                SetNavTextVisible( FALSE );

                m_PopUp->Configure( g_StringTableMgr( "ui", "IDS_QUIT_POPUP" ), TRUE, TRUE, FALSE, Message, navText, &m_PopUpResult );
            }
        }
#if CONFIG_IS_DEMO
        else if( pWin == m_pButtonInvert )
        {
            // toggle invert Y
            player_profile& Profile = g_StateMgr.GetActiveProfile(0);
            xbool const IsInverted = Profile.IsAxisInverted( profile_control_device::Gamepad, profile_control_axis::Y );
            Profile.SetAxisInverted( profile_control_device::Gamepad, profile_control_axis::Y, !IsInverted );
        }
        else if( pWin == m_pButtonVibration )
        {
            // toggle invert Y
            player_profile& Profile = g_StateMgr.GetActiveProfile(0);
            Profile.SetVibration( !Profile.GetVibration() );
            g_Input.EnableFeedback( Profile.GetVibration() );
        }
#else
        else if( pWin == (ui_win*)m_pButtonOptions )
        {
#ifdef A51_LOCAL_COOP
            g_StateMgr.InitPendingProfile( g_StateMgr.CoopPausingProfileIndex() );
#else
            g_StateMgr.InitPendingProfile( 0 );
#endif
            m_CurrentControl = IDC_PAUSE_MENU_OPTIONS;
            m_State = DIALOG_STATE_SELECT;
            g_AudioMgr.Play("Select_Norm");
        }
        else if( pWin ==(ui_win*)m_pButtonSettings )
        {
            m_CurrentControl = IDC_PAUSE_MENU_SETTINGS;
            m_State = DIALOG_STATE_SELECT;
            g_AudioMgr.Play("Select_Norm");
        }
#endif
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
        else if( m_Setup.FocusedRow() >= 0 )
        {
            g_AudioMgr.Play("Select_Norm");
            const coop_setup_page::result Result = m_Setup.Accept( m_Setup.FocusedRow() );
            if( Result != coop_setup_page::RESULT_NONE )
                SetupShowPage( FALSE );     // Done (applied) or Back: to the co-op page
        }
#endif
        else if( m_pButtonCoopOpen && (pWin == (ui_win*)m_pButtonCoopOpen) )
        {
            g_AudioMgr.Play("Select_Norm");
            CoopShowPage( TRUE );
        }
        else if( m_pButtonCoopBack && (pWin == (ui_win*)m_pButtonCoopBack) )
        {
            g_AudioMgr.Play("Select_Norm");
            CoopShowPage( FALSE );
        }
        else if( m_pButtonCoopLeave && (pWin == (ui_win*)m_pButtonCoopLeave) )
        {
            // drop-out: he leaves now, the game goes on (resume)
            logic_campaign* pCampaign = logic_campaign::CoopActive();
            if( pCampaign && pCampaign->CoopDropOut( g_StateMgr.CoopPausingLocalSlot() ) )
            {
                g_AudioMgr.Play("Select_Norm");
                g_UiMgr->DisableScreenHighlight();
                m_CurrentControl = IDC_PAUSE_MENU_RESUME;
                m_State = DIALOG_STATE_SELECT;
            }
            else
            {
                g_AudioMgr.Play("Backup");
            }
        }
        else
        {
            for( s32 Row = 0; Row < 5; Row++ )
            {
                if( m_pButtonCoop[Row] && (pWin == (ui_win*)m_pButtonCoop[Row]) )
                {
                    CoopOnAccept( Row );
                    g_AudioMgr.Play("Select_Norm");
                }
            }
        }
    }
}

//=========================================================================
//  Local co-op rows: A on a row changes it, at once, and it is saved
//  (controllers in a51_coop.cfg, bodies in each player's profile).

static const char* const s_CoopBodyNames[4] = { "Hazmat", "Spec Ops", "Technician", "Grey" };

static player* CoopFindLocalPlayer( s32 LocalSlot )
{
    slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER );
    while( ID != SLOT_NULL )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectBySlot( ID );
        ID = g_ObjMgr.GetNext( ID );
        if( pPlayer && (pPlayer->GetLocalSlot() == LocalSlot) )
            return pPlayer;
    }
    return NULL;
}

static s32 CoopBodyOf( s32 LocalSlot )
{
    s32 Skin = LocalCoop_SkinOverride( LocalSlot );
    if( OnlineCoop_IsActive() )
    {
        player* pPlayer = CoopFindLocalPlayer( LocalSlot );
        if( pPlayer )
            Skin = pPlayer->net_GetSkin();
    }
    if( Skin < 0 )
    {
        const s32 ProfileIndex = g_StateMgr.GetProfileListIndex( LocalSlot );
        Skin = (ProfileIndex >= 0) ? g_StateMgr.GetActiveProfile( ProfileIndex ).GetAvatarID() : LocalSlot;
    }
    // 12-15 are "HD Hazmat 1-4" (the ids of the Grey aliens, which co-op never used); 0-11 the
    // multiplayer bodies.
    return ((Skin >= 0) && (Skin <= 15)) ? Skin : LocalSlot;
}

void dlg_pause_main::CoopUpdateLabels( void )
{
#ifdef A51_LOCAL_COOP
    if( m_pButtonCoop[0] )
    {
        m_pButtonCoop[0]->SetLabel( xwstring( "Controllers Swap" ) );
    }
    for( s32 Slot = 0; Slot < 4; Slot++ )
    {
        if( !m_pButtonCoop[1 + Slot] )
            continue;
        const s32 Skin = CoopBodyOf( Slot );
        if( Skin >= 12 )
            m_pButtonCoop[1 + Slot]->SetLabel( xwstring( (const char*)xfs( "P%d body: HD Hazmat %d", (int)g_StateMgr.CoopPlayerNumber( Slot ),
                                                                          (int)(Skin - 12 + 1) ) ) );
        else
            m_pButtonCoop[1 + Slot]->SetLabel( xwstring( (const char*)xfs( "P%d body: %s %d", (int)g_StateMgr.CoopPlayerNumber( Slot ),
                                                                          s_CoopBodyNames[Skin >> 2], (int)((Skin & 3) + 1) ) ) );
    }
#endif
}

//  While the cursor is on "P1 body" or "P2 body", that player's body is shown
//  to the right of the menu.
void dlg_pause_main::CoopRenderPortrait( void )
{
#ifdef A51_LOCAL_COOP
    s32 Row = -1;                               // 1 to 4: the focused body row (player 1 to 4)
    if( m_bMutePage )
        return;
    for( s32 r = 1; r <= 4; r++ )
        if( m_pButtonCoop[r] && m_pButtonCoop[r]->IsFocused() && (m_pButtonCoop[r]->GetFlags() & ui_win::WF_VISIBLE) )
            Row = r;
    if( Row < 0 )
        return;

    s32 Skin = CoopBodyOf( Row - 1 );
    const xbool IsHD = (Skin >= 12);
    if( Skin >= 12 )
        Skin -= 12;                             // HD Hazmat N: the picture of the Hazmat of that number
    if( m_CoopPortrait[Skin] == -1 )
        return;

    const s32 Size = 112;
    irect     Box( m_CurrPos.r + 8, m_CurrPos.t + 150, m_CurrPos.r + 8 + Size, m_CurrPos.t + 150 + Size );
    irect     Back( Box.l - 3, Box.t - 3, Box.r + 3, Box.b + 3 );
    g_UiMgr->RenderGouraudRect( Back, xcolor(0,0,0,200), xcolor(0,0,0,200), xcolor(0,0,0,200), xcolor(0,0,0,200), FALSE );
    g_UiMgr->RenderBitmap( m_CoopPortrait[Skin], Box );
    if( IsHD )
    {
        // "HD" in the top right corner of the picture, drawn as text so that the game's picture stays as it is
        const s32 iFont = g_UiMgr->FindFont( "small" );
        g_UiMgr->RenderText( iFont, irect( Box.l, Box.t + 3, Box.r - 4, Box.t + 22 ), ui_font::h_right | ui_font::v_top,
                             xcolor( 255, 210, 60, 255 ), "HD" );
    }
#endif
}

void dlg_pause_main::CoopOnAccept( s32 Row )
{
#ifdef A51_LOCAL_COOP
    if( Row == 0 )
    {
        // "Controllers Swap": the players and controllers page; Done applies it live.
    #if !CONFIG_IS_DEMO
        SetupShowPage( TRUE );
        return;
    #endif
    }
    else
    {
        // Next body for that player (12 human multiplayer skins), saved in its profile.
        const s32 Slot         = Row - 1;
        const s32 ProfileIndex = g_StateMgr.GetProfileListIndex( Slot );
        if( ProfileIndex >= 0 )
        {
            const s32 Skin = LocalCoop_SkinListAt( LocalCoop_SkinListPos( CoopBodyOf( Slot ) ) + 1 );   // HD Hazmat 1-4 first, then the 12 human bodies
            g_StateMgr.GetActiveProfile( ProfileIndex ).SetAvatarID( Skin );
            if( OnlineCoop_IsActive() )
                GameMgr.CoopSkin( g_NetworkMgr.GetLocalPlayerSlot( Slot ) ) = Skin;      // the others follow (CoopWorld.cpp)
            for( s32 Other = 0; Other < 4; Other++ )
            {
                player* pPlayer = CoopFindLocalPlayer( Other );
                if( pPlayer )
                    pPlayer->CoopApplySkin();       // both, in case the profiles are shared
            }
            g_StateMgr.CoopSaveProfilesNow();
        }
    }
    CoopUpdateLabels();
#else
    (void)Row;
#endif
}

//=========================================================================

void dlg_pause_main::OnCancel( ui_win* pWin )
{
    (void)pWin;
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
    // Back on the players and controllers page returns to the co-op page (nothing applied).
    if( m_Setup.IsShown() )
    {
        g_AudioMgr.Play("Backup");
        SetupShowPage( FALSE );
        return;
    }
#endif
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
    if( m_bMutePage )
    {
        g_AudioMgr.Play("Backup");
        MuteShowPage( FALSE );
        return;
    }
#endif
    // Back on the co-op page returns to the main page.
    if( m_bCoopPage )
        CoopShowPage( FALSE );
}

#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
//  "Controllers Swap": the players and controllers page in place of the co-op page.
void dlg_pause_main::SetupShowPage( xbool bShow )
{
    if( !m_pButtonCoopBack )
        return;
    ui_button* const pCoop[6] = { m_pButtonCoop[0], m_pButtonCoop[1], m_pButtonCoop[2], m_pButtonCoop[3], m_pButtonCoop[4], m_pButtonCoopBack };
    for( s32 i = 0; i < 6; i++ )
    {
        if( !pCoop[i] )
            continue;
        pCoop[i]->SetFlag( ui_win::WF_VISIBLE,  !bShow );
        pCoop[i]->SetFlag( ui_win::WF_DISABLED,  bShow );
    }
    m_Setup.SetDialogRect( m_CurrPos );
    m_Setup.Show( bShow, TRUE, TRUE );

    ui_button* pFocus = bShow ? m_Setup.RowButton( coop_setup_page::ROW_DONE ) : m_pButtonCoop[0];
    if( pFocus )
    {
        GotoControl( (ui_control*)pFocus );
        g_UiMgr->SetScreenHighlight( pFocus->GetPosition() );
    }
    CoopUpdateLabels();
}

void dlg_pause_main::OnNavigate( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX, xbool WrapY )
{
    // Players and controllers page: left/right on a controller moves that controller's icon.
    if( m_Setup.IsShown() && ((Code == ui_navigation::Left) || (Code == ui_navigation::Right)) )
        return;
    ui_dialog::OnNavigate( pWin, Code, Presses, Repeats, WrapX, WrapY );
}

void dlg_pause_main::OnPointerDown( ui_win* pWin, s32 x, s32 y )
{
    if( (m_State == DIALOG_STATE_ACTIVE) && m_Setup.PointerDown( x, y ) )
        return;
    ui_dialog::OnPointerDown( pWin, x, y );
}

void dlg_pause_main::OnPointerMove( ui_win* pWin, s32 x, s32 y )
{
    if( m_Setup.PointerMove( x, y ) )
        return;
    ui_dialog::OnPointerMove( pWin, x, y );
}

void dlg_pause_main::OnPointerUp( ui_win* pWin, s32 x, s32 y )
{
    if( m_Setup.PointerUp( x, y ) )
        return;
    ui_dialog::OnPointerUp( pWin, x, y );
}
#elif defined( A51_LOCAL_COOP )
void dlg_pause_main::OnNavigate( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX, xbool WrapY )
{
    ui_dialog::OnNavigate( pWin, Code, Presses, Repeats, WrapX, WrapY );
}
void dlg_pause_main::OnPointerDown( ui_win* pWin, s32 x, s32 y ) { ui_dialog::OnPointerDown( pWin, x, y ); }
void dlg_pause_main::OnPointerMove( ui_win* pWin, s32 x, s32 y ) { ui_dialog::OnPointerMove( pWin, x, y ); }
void dlg_pause_main::OnPointerUp  ( ui_win* pWin, s32 x, s32 y ) { ui_dialog::OnPointerUp( pWin, x, y ); }
#endif

#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
//  Online Co-op: "Mute voices", one button for each other player of the game (CoopVoice.cpp).
void dlg_pause_main::MuteUpdateLabels( void )
{
    for( s32 i = 0; i < 3; i++ )
    {
        if( !m_pButtonMute[i] )
            continue;
        const xbool bShow = m_bMutePage && (i < coop_voice::SeenCount());
        m_pButtonMute[i]->SetFlag( ui_win::WF_VISIBLE,   bShow );
        m_pButtonMute[i]->SetFlag( ui_win::WF_DISABLED, !bShow );
        if( i < coop_voice::SeenCount() )
        {
            const char* pName = coop_voice::SeenName( i );
            m_pButtonMute[i]->SetLabel( xwstring( (const char*)xfs( "%s: %s", pName, coop_voice::IsMuted( pName ) ? "muted" : "heard" ) ) );
        }
    }
}

void dlg_pause_main::MuteShowPage( xbool bShow )
{
    if( !m_pButtonCoopLeave || !m_pButtonCoopBack )
        return;
    m_bMutePage = bShow;
    ui_button* const pMain[6] = { m_pButtonResume, m_pButtonQuit, m_pButtonOptions, m_pButtonSettings, m_pButtonCoopOpen, m_pButtonCoopLeave };
    for( s32 i = 0; i < 6; i++ )
    {
        if( !pMain[i] )
            continue;
        pMain[i]->SetFlag( ui_win::WF_VISIBLE,  !bShow );
        pMain[i]->SetFlag( ui_win::WF_DISABLED,  bShow );
    }
    m_pButtonCoopBack->SetFlag( ui_win::WF_VISIBLE,   bShow );
    m_pButtonCoopBack->SetFlag( ui_win::WF_DISABLED, !bShow );
    MuteUpdateLabels();
    ui_button* pFocus = bShow ? ((coop_voice::SeenCount() > 0 && m_pButtonMute[0]) ? m_pButtonMute[0] : m_pButtonCoopBack) : m_pButtonCoopLeave;
    GotoControl( (ui_control*)pFocus );
    g_UiMgr->SetScreenHighlight( pFocus->GetPosition() );
}
#endif

//  Switch between the main page and the co-op page (local co-op only).
void dlg_pause_main::CoopShowPage( xbool bCoopPage )
{
    if( !m_pButtonCoopOpen || !m_pButtonCoopBack )
        return;

    m_bCoopPage = bCoopPage;

    ui_button* const pMain[6] = { m_pButtonResume, m_pButtonQuit, m_pButtonOptions, m_pButtonSettings, m_pButtonCoopOpen, m_pButtonCoopLeave };
    for( s32 i = 0; i < 6; i++ )
    {
        if( !pMain[i] )
            continue;
        pMain[i]->SetFlag( ui_win::WF_VISIBLE,  !bCoopPage );
        pMain[i]->SetFlag( ui_win::WF_DISABLED,  bCoopPage );
    }
    ui_button* const pCoop[6] = { m_pButtonCoop[0], m_pButtonCoop[1], m_pButtonCoop[2], m_pButtonCoop[3], m_pButtonCoop[4], m_pButtonCoopBack };
    for( s32 i = 0; i < 6; i++ )
    {
        if( !pCoop[i] )
            continue;
        pCoop[i]->SetFlag( ui_win::WF_VISIBLE,   bCoopPage );
        pCoop[i]->SetFlag( ui_win::WF_DISABLED, !bCoopPage );
    }

    ui_button* pFocus = bCoopPage ? (m_pButtonCoop[0] ? m_pButtonCoop[0] : (m_pButtonCoop[1] ? m_pButtonCoop[1] : m_pButtonCoopBack)) : m_pButtonCoopOpen;
    GotoControl( (ui_control*)pFocus );
    g_UiMgr->SetScreenHighlight( pFocus->GetPosition() );
}

//=========================================================================

void dlg_pause_main::OnUpdate ( ui_win* pWin, f32 DeltaTime )
{
    (void)pWin;
    (void)DeltaTime;

    s32 highLight = -1;

    //
    // Figure out if we have invitations to be friends or join games
    //

#if CONFIG_IS_DEMO
    player_profile& Profile = g_StateMgr.GetActiveProfile( 0 );

    xfs Vibration( "Vibration %s", Profile.GetVibration() ? "Enabled" : "Disabled" );
    xfs InvertY  ( "Invert Y %s",
                   Profile.IsAxisInverted( profile_control_device::Gamepad, profile_control_axis::Y )
                       ? "Enabled"
                       : "Disabled" );

    m_pButtonVibration->SetLabel( (const xwchar*)xwstring( (const char*)Vibration ) );
    m_pButtonInvert->SetLabel( (const xwchar*)xwstring( (const char*)InvertY ) );

#endif

    // scale window if necessary
    if( g_UiMgr->IsScreenScaling() )
    {
        if( UpdateScreenScaling( DeltaTime ) == FALSE )
        {
            // turn on the buttons
            m_pButtonResume     ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonQuit       ->SetFlag(ui_win::WF_VISIBLE, TRUE);
#if CONFIG_IS_DEMO
            m_pButtonVibration  ->SetFlag( ui_win::WF_VISIBLE, TRUE );
            m_pButtonInvert     ->SetFlag( ui_win::WF_VISIBLE, TRUE );
#else
            m_pButtonOptions    ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonSettings   ->SetFlag(ui_win::WF_VISIBLE, TRUE);
#endif
            if( m_pButtonCoopOpen )
            {
                // main page first; the co-op rows wait behind "Splitscreen Co-op"
                m_pButtonCoopOpen->SetFlag( ui_win::WF_VISIBLE, TRUE );
                if( m_pButtonCoopLeave )    // "Leave game" sits under "Splitscreen Co-op"
                {
                    m_pButtonCoopLeave->SetFlag( ui_win::WF_VISIBLE,  TRUE );
                    m_pButtonCoopLeave->SetFlag( ui_win::WF_DISABLED, FALSE );
                }
                for( s32 Row = 0; Row < 5; Row++ )
                    if( m_pButtonCoop[Row] )
                        m_pButtonCoop[Row]->SetFlag( ui_win::WF_DISABLED, TRUE );
                if( m_pButtonCoopBack )
                    m_pButtonCoopBack->SetFlag( ui_win::WF_DISABLED, TRUE );
            }

#if defined( DISPLAY_DEBUG_INFO )
            m_pInvertYText      ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pZoneText         ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pLevelText        ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            
            // update zone information (may have chnaged).
            player* pPlayer = SMP_UTIL_GetActivePlayer();
            xstring zone = "";
            if( pPlayer )
            {
                s32 playerZone = static_cast<s32>( pPlayer->GetPlayerObjectZone() );
                zone.Format("Zone: %d", playerZone);
            }
            zoneText = zone;
            m_pZoneText->SetLabel( zoneText );
#endif
#if defined(DISPLAY_BUILD_INFO)
            m_pChangeText    ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pBuildText     ->SetFlag(ui_win::WF_VISIBLE, TRUE);
#endif
    
            //s32 iControl = g_StateMgr.GetCurrentControl();
            //if( (iControl == -1) || (GotoControl(iControl)==NULL) )
            //{
                GotoControl( (ui_control*)m_pButtonResume );
                g_UiMgr->SetScreenHighlight( m_pButtonResume->GetPosition() );
                m_CurrentControl =  IDC_PAUSE_MENU_RESUME;
            //}
            //else
            //{
            //    ui_control* pControl = GotoControl( iControl );
            //    g_UiMgr->SetScreenHighlight(pControl->GetPosition() );
            //    m_CurrentControl = iControl;
            //}

            if (g_UiMgr->IsScreenOn() == FALSE)
            {
                // enable the frame
                SetFlag( WF_DISABLED, FALSE );
                g_UiMgr->SetScreenOn(TRUE);
            }
        }
    }

    // check popup dialog
    if ( m_PopUp )
    {
        if ( m_PopUpResult != DLG_POPUP_IDLE )
        {
            if ( m_PopUpResult == DLG_POPUP_YES )
            {
                // quit game
                g_UiMgr->DisableScreenHighlight();
                m_CurrentControl = IDC_PAUSE_MENU_QUIT;
                m_State = DIALOG_STATE_SELECT;
            }

            // clear popup 
            m_PopUp = NULL;

            // turn on nav text
            SetNavTextVisible( TRUE );
        }
    }

    // update the glow bar
    g_UiMgr->UpdateGlowBar(DeltaTime);

#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
    if( m_Setup.IsShown() && (m_State == DIALOG_STATE_ACTIVE) )
    {
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.Update( DeltaTime );
    }
#endif

    if( m_pButtonResume->IsFocused() )
    {
        highLight = 0;
        g_UiMgr->SetScreenHighlight( m_pButtonResume->GetPosition() );
    }
    else if( m_pButtonQuit->IsFocused() )
    {
        highLight = 1;
        g_UiMgr->SetScreenHighlight( m_pButtonQuit->GetPosition() );
    }
#if CONFIG_IS_DEMO
    else if( m_pButtonInvert->IsFocused() )
    {
        highLight = 2;
        g_UiMgr->SetScreenHighlight( m_pButtonInvert->GetPosition() );

    }
    else if( m_pButtonVibration->IsFocused() )
    {
        highLight = 3;
        g_UiMgr->SetScreenHighlight( m_pButtonVibration->GetPosition() );
    }
#else
    else if( m_pButtonOptions->IsFocused() )
    {
        highLight = 2;
        g_UiMgr->SetScreenHighlight( m_pButtonOptions->GetPosition() );
    }
    else if( m_pButtonSettings->IsFocused() )
    {
        highLight = 3;
        g_UiMgr->SetScreenHighlight( m_pButtonSettings->GetPosition() );
    }
#endif
    else
    {
        // Local co-op rows: the highlight bar follows them too.
        if( m_pButtonCoopOpen && m_pButtonCoopOpen->IsFocused() )
        {
            highLight = 7;
            g_UiMgr->SetScreenHighlight( m_pButtonCoopOpen->GetPosition() );
        }
        else if( m_pButtonCoopBack && m_pButtonCoopBack->IsFocused() )
        {
            highLight = 10;
            g_UiMgr->SetScreenHighlight( m_pButtonCoopBack->GetPosition() );
        }
        else if( m_pButtonCoopLeave && m_pButtonCoopLeave->IsFocused() )
        {
            highLight = 15;
            g_UiMgr->SetScreenHighlight( m_pButtonCoopLeave->GetPosition() );
        }
        for( s32 Row = 0; Row < 5; Row++ )
        {
            if( m_pButtonCoop[Row] && m_pButtonCoop[Row]->IsFocused() )
            {
                highLight = 4 + Row;
                g_UiMgr->SetScreenHighlight( m_pButtonCoop[Row]->GetPosition() );
                break;
            }
        }
#if defined( A51_LOCAL_COOP ) && !CONFIG_IS_DEMO
        if( m_Setup.FocusedRow() >= 0 )
        {
            highLight = 11 + m_Setup.FocusedRow();
            g_UiMgr->SetScreenHighlight( m_Setup.RowButton( m_Setup.FocusedRow() )->GetPosition() );
        }
#endif
    }

    if( highLight != m_CurrHL )
    {
        if( highLight != -1 )
            g_AudioMgr.Play("Cusor_Norm");

        m_CurrHL = highLight;
    }
}

//=========================================================================
