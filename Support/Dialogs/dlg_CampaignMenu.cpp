//=========================================================================
//
//  dlg_campaign_menu.cpp
//
//=========================================================================

#include "Entropy.hpp"

#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_control.hpp"
#include "UI/ui_button.hpp"

#include "dlg_PopUp.hpp"

#include "dlg_CampaignMenu.hpp"
#include "StateMgr/StateMgr.hpp"
#include "StringMgr/StringMgr.hpp"
#include "StateMgr/MapList.hpp"

#include "../../Apps/GameApp/Config.hpp"    

#include "Configuration/GameConfig.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Game/CoopLobby.hpp"
#include "SaveData/SaveDataMgr.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

//=========================================================================
//  Main Menu Dialog
//=========================================================================

ui_manager::control_tem CampaignMenuControls[] = 
{
    { IDC_CAMPAIGN_MENU_NEW_CAMPAIGN,       "IDS_CAMPAIGN_MENU_NEW_CAMPAIGN",   "button",   80,  60, 120, 40, 0, 0, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN,    "IDS_CAMPAIGN_MENU_RESUME_CAMPAIGN","button",   80, 100, 120, 40, 0, 1, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_EDIT_PROFILE,       "IDS_CAMPAIGN_MENU_EDIT_PROFILE",   "button",   80, 140, 120, 40, 0, 2, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_LORE,               "IDS_CAMPAIGN_MENU_LORE",           "button",   80, 180, 120, 40, 0, 3, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SECRETS,            "IDS_CAMPAIGN_MENU_SECRETS",        "button",   80, 220, 120, 40, 0, 4, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_EXTRAS,             "IDS_CAMPAIGN_MENU_EXTRAS",         "button",   80, 260, 120, 40, 0, 5, 1, 1, ui_win::WF_VISIBLE },
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)     // co-op build: Level Select in splitscreen co-op
    { IDC_CAMPAIGN_MENU_LEVEL_SELECT,       "IDS_CAMPAIGN_MENU_LEVEL_SELECT",   "button",   80, 300, 120, 40, 0, 6, 1, 1, ui_win::WF_VISIBLE },
#endif
#ifdef A51_LOCAL_COOP
    // Splitscreen Co-op layout (labels set in code; the hidden pages' rows are disabled).
    { IDC_CAMPAIGN_MENU_COOP_DIFFICULTY,    "IDS_NULL",                         "button",   10, 180, 260, 40, 0,  7, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_COOP_SETTINGS,      "IDS_NULL",                         "button",   60, 220, 160, 40, 0,  8, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_COOP_EXTRAS,        "IDS_NULL",                         "button",   60, 260, 160, 40, 0,  9, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_X_LEVEL,            "IDS_NULL",                         "button",   60,  60, 160, 40, 0,  10, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_X_LORE,             "IDS_NULL",                         "button",   60, 100, 160, 40, 0, 11, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_X_SECRETS,          "IDS_NULL",                         "button",   60, 140, 160, 40, 0, 12, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_X_BONUS,            "IDS_NULL",                         "button",   60, 180, 160, 40, 0, 13, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_X_BACK,             "IDS_NULL",                         "button",   60, 220, 160, 40, 0, 14, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 0,       "IDS_NULL",                         "button",   20,  40, 240, 40, 0, 15, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 1,       "IDS_NULL",                         "button",   20,  80, 240, 40, 0, 16, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 2,       "IDS_NULL",                         "button",   20, 120, 240, 40, 0, 17, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 3,       "IDS_NULL",                         "button",   20, 160, 240, 40, 0, 18, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 4,       "IDS_NULL",                         "button",   20, 200, 240, 40, 0, 19, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 5,       "IDS_NULL",                         "button",   20, 240, 240, 40, 0, 20, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SET_ROW0 + 6,       "IDS_NULL",                         "button",   20, 280, 240, 40, 0, 21, 1, 1, ui_win::WF_VISIBLE },
    // Controllers Swap: the players and controllers page (preview drawn in code, buttons under it).
    { IDC_CAMPAIGN_MENU_SETUP_KBM,          "IDS_NULL",                         "button",   30, 192, 220, 30, 0, 22, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SETUP_PLAYERS,      "IDS_NULL",                         "button",   30, 222, 220, 30, 0, 23, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SETUP_DONE,         "IDS_NULL",                         "button",   30, 252, 220, 30, 0, 24, 1, 1, ui_win::WF_VISIBLE },
    { IDC_CAMPAIGN_MENU_SETUP_BACK,         "IDS_NULL",                         "button",   30, 282, 220, 30, 0, 25, 1, 1, ui_win::WF_VISIBLE },
#endif
}; 

ui_manager::dialog_tem CampaignMenuDialog =
{
    "IDS_CAMPAIGN_MENU",
#ifdef A51_LOCAL_COOP
    1, 26,
#else
    1, 9,
#endif
    sizeof(CampaignMenuControls)/sizeof(ui_manager::control_tem),
    &CampaignMenuControls[0],
    0
};

//=========================================================================
//  Registration function
//=========================================================================

void dlg_campaign_menu_register( ui_manager* pManager )
{
    pManager->RegisterDialogClass( "campaign menu", &CampaignMenuDialog, &dlg_campaign_menu_factory );
}

//=========================================================================
//  Factory function
//=========================================================================

ui_win* dlg_campaign_menu_factory( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData )
{
    dlg_campaign_menu* pDialog = new dlg_campaign_menu;
    pDialog->Create( UserID, pManager, pDialogTem, Position, pParent, Flags, pUserData );

    return (ui_win*)pDialog;
}

//=========================================================================
//  dlg_campaign_menu
//=========================================================================

dlg_campaign_menu::dlg_campaign_menu( void )
{
}

//=========================================================================

dlg_campaign_menu::~dlg_campaign_menu( void )
{
    Destroy();
}

//=========================================================================

xbool dlg_campaign_menu::Create( s32                        UserID,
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

    m_pButtonNewCampaign    = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_NEW_CAMPAIGN  );
    m_pButtonResumeCampaign = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN );
    m_pButtonEditProfile    = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_EDIT_PROFILE  );
    m_pButtonLore           = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_LORE          );
    m_pButtonSecrets        = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_SECRETS       );
    m_pButtonExtras         = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_EXTRAS        );
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)     // co-op build: Level Select in splitscreen co-op
    m_pButtonLevelSelect    = (ui_button*)  FindChildByID( IDC_CAMPAIGN_MENU_LEVEL_SELECT  );
#if defined(CONFIG_RETAIL) && defined(A51_LOCAL_COOP)
    // The play build offers the level select only in Splitscreen Co-op, so a
    // co-op save can start at any part of the story (owner request).
    m_bCoopLevelSelect = LocalCoop_IsActive() || OnlineCoop_IsActive();
    if( m_pButtonLevelSelect )
    {
        m_pButtonLevelSelect->SetLabel( xwstring( "Level Select" ) );
        if( !m_bCoopLevelSelect )
            m_pButtonLevelSelect->SetFlag( ui_win::WF_DISABLED, TRUE );
    }
#else
    m_bCoopLevelSelect = TRUE;
#endif
#endif

#ifdef A51_LOCAL_COOP
    // Splitscreen Co-op layout (owner 2026-12-02): Co-op Settings moves here from the main menu,
    // and Level Select, Databank, Secrets and the game's Extras ("Bonus Content") go on an
    // Extras page.  Single Player keeps the original menu.
    m_bCoopMenu      = LocalCoop_IsActive() || OnlineCoop_IsActive();
    m_CoopPage       = PAGE_MAIN;
    m_pCoopFocus     = NULL;
    m_pCoopDifficulty = NULL;
    m_bLoreLocked    = FALSE;
    m_bSecretsLocked = FALSE;
    m_bResumeLocked  = FALSE;
    {
        static const char* const s_Labels[COOP_BUTTONS] = { "Co-op Settings", "Extras", "Level Select", "Databank", "Secrets", "Bonus Content", "Back" };
        for( s32 i = 0; i < COOP_BUTTONS; i++ )
        {
            m_pCoop[i] = (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_COOP_SETTINGS + i );
            if( !m_pCoop[i] )
                continue;
            m_pCoop[i]->SetLabel( xwstring( s_Labels[i] ) );
            m_pCoop[i]->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            m_pCoop[i]->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
        // Co-op Settings (6 rows) and the Difficulty page (7 rows) share the row buttons
        ui_button* pRows[coop_difficulty_page::ROWS];
        for( s32 i = 0; i < coop_difficulty_page::ROWS; i++ )
            pRows[i] = (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_SET_ROW0 + i );
        m_Settings.Init( pRows );
        m_Difficulty.Init( pRows );
        m_pCoopDifficulty = (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_COOP_DIFFICULTY );
        if( m_pCoopDifficulty )
        {
            m_pCoopDifficulty->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            m_pCoopDifficulty->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
        m_Setup.Init( (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_SETUP_KBM ),  (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_SETUP_PLAYERS ),
                      (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_SETUP_DONE ), (ui_button*)FindChildByID( IDC_CAMPAIGN_MENU_SETUP_BACK ) );
    }
#endif

    m_CurrHL            = 0;
    m_PopUp             = NULL;
    m_PopUpResult       = DLG_POPUP_IDLE;
    m_bCheckKeySequence = FALSE;

    // switch off the buttons to start
    m_pButtonNewCampaign    ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonResumeCampaign ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonEditProfile    ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonLore           ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonSecrets        ->SetFlag(ui_win::WF_VISIBLE, FALSE);
    m_pButtonExtras         ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)     // co-op build: Level Select in splitscreen co-op
    m_pButtonLevelSelect    ->SetFlag(ui_win::WF_VISIBLE, FALSE);
#endif
    // We cannot resume a campaign if we have no checkpoints
    player_profile& Profile = g_StateMgr.GetActiveProfile(0);
    xbool DisableCheckpoints=TRUE;

    s32 i;
    for( i=0; i<MAX_SAVED_LEVELS; i++ )
    {
        level_check_points& Checkpoint = Profile.GetCheckpoint(i);

        if( Checkpoint.MapID != -1 )
        {
            DisableCheckpoints = FALSE;
            break;
        }
    }

    m_pButtonResumeCampaign->SetFlag( ui_win::WF_DISABLED, DisableCheckpoints );

#ifdef OPM_REVIEW_BUILD
    // no lore or secrets for OPM review
    m_pButtonLore    ->SetFlag( ui_win::WF_DISABLED, TRUE );
    m_pButtonSecrets ->SetFlag( ui_win::WF_DISABLED, TRUE );
#else

#if 0 //defined (mbillington) || (jhowa) || (ksaffel) || (sbroumley)
#else
    xbool bFoundLore = FALSE;
    s32 m=0;
    while ( ( m < g_MapList.GetCount() ) && !bFoundLore )
    {
        const map_entry& Entry = *g_MapList.GetByIndex( m );
        s32 MapID = Entry.GetMapID();

        // check if of the correct game type
        if( ( Entry.GetGameType() == GAME_CAMPAIGN ) && ( MapID < 2000 ) )
        {
            // look up the vault by the mapID
            s32 VaultIndex;
            g_LoreList.GetVaultByMapID( MapID, VaultIndex );

            // see if we unlocked ANYTHING in this vault
            if( Profile.GetLoreAcquired( VaultIndex, -1 ) )
            {
                // found some lore!
                bFoundLore = TRUE;
            }
        }

        // check next map
        m++;
    }


    // check if any lore or secrets are unlocked
    if( !bFoundLore )
    {
        // no lore, therefore no secrets either!
        m_pButtonLore    ->SetFlag( ui_win::WF_DISABLED, TRUE );
        m_pButtonSecrets ->SetFlag( ui_win::WF_DISABLED, TRUE );
    }
    else
    {
        // check for new lore unlocked
        if( Profile.IsNewLoreUnlocked() )
        {
            m_pButtonLore->EnablePulse();
        }

        // some lore is unlocked, check for secrets
        if( Profile.GetNumSecretsUnlocked() == 0 )
        {
            m_pButtonSecrets ->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
        else if( Profile.IsNewSecretUnlocked() )
        {
            m_pButtonSecrets->EnablePulse();
        }
    }
#endif

#endif // OPM

#ifdef A51_LOCAL_COOP
    if( m_bCoopMenu )
    {
        // the title names the mode (owner 2027-01-01); alone it stays "Campaign Menu"
        m_Label = xwstring( OnlineCoop_IsActive() ? "Online Co-op" : "Splitscreen Co-op" );
#ifdef A51_LOCAL_COOP_QA
        qa_bot_Log( "campaign menu title: %s", (const char*)xstring( m_Label ) );
#endif
        // the Extras page's buttons take over the originals' locks and "new" pulses
        m_bResumeLocked  = DisableCheckpoints;
        m_bLoreLocked    = ( m_pButtonLore->GetFlags()    & ui_win::WF_DISABLED ) != 0;
        m_bSecretsLocked = ( m_pButtonSecrets->GetFlags() & ui_win::WF_DISABLED ) != 0;
        if( !m_bLoreLocked && Profile.IsNewLoreUnlocked() )
            CoopButton( IDC_CAMPAIGN_MENU_X_LORE )->EnablePulse();
        if( !m_bSecretsLocked && Profile.IsNewSecretUnlocked() )
            CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS )->EnablePulse();
        ui_button* const pOld[4] = { m_pButtonLore, m_pButtonSecrets, m_pButtonExtras, m_pButtonLevelSelect };
        for( s32 i = 0; i < 4; i++ )
        {
            if( !pOld[i] )
                continue;
            pOld[i]->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            pOld[i]->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
        // Edit Profile has no Campaign Difficulty in co-op (it is on this menu): renamed
        m_pButtonEditProfile->SetLabel( xwstring( "Edit Profiles / Campaign" ) );
        CoopDifficultyLabel();
        // back from Databank, Secrets, Bonus Content or Level Select: on the Extras page again
        CoopOpenAt( g_StateMgr.GetCurrentControl() );
    }
#endif

    s32 iControl = g_StateMgr.GetCurrentControl();
#ifdef A51_LOCAL_COOP
    if( m_bCoopMenu )
    {
        // the page shows when the screen has scaled in (OnUpdate)
    }
    else
#endif
    if( (iControl == -1) || (GotoControl( iControl )==NULL) )
    {
        if( DisableCheckpoints )
        {
            GotoControl( (ui_control*)m_pButtonNewCampaign );
            m_CurrentControl =  IDC_CAMPAIGN_MENU_NEW_CAMPAIGN;
        }
        else
        {
            GotoControl( (ui_control*)m_pButtonResumeCampaign );
            m_CurrentControl =  IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN;
        }
    }
    else
    {
        m_CurrentControl = iControl;
    }


    // set up nav text 
    xwstring navText(g_StringTableMgr( "ui", "IDS_NAV_SELECT" ));
    navText += g_StringTableMgr( "ui", "IDS_NAV_BACK" );

    SetNavText( xwstring(navText) );

    // set the number of players to 1 (2 only for the experimental local co-op)
    g_PendingConfig.SetPlayerCount( LocalCoop_PlayerCount() );

    if( !(CONFIG_IS_AUTOSERVER || CONFIG_IS_AUTOCLIENT) )
    {
        // clear in-use controller flags
        for( s32 i=0; i<MAX_LOCAL_PLAYERS; i++)
        {
            g_StateMgr.SetControllerRequested(i, FALSE);
        }
    }

#ifdef A51_LOCAL_COOP
    if( OnlineCoop_IsActive() && (coop_lobby::Link() == coop_lobby::LINK_HOST) )
        m_Lobby.Init( UserID, TRUE );
#endif

    // initialize the screen scaling
    InitScreenScaling( Position );

    // make the dialog active
    m_State = DIALOG_STATE_ACTIVE;

#if defined(A51_LOCAL_COOP) && defined(A51_LOCAL_COOP_QA)
    if( m_bCoopMenu && x_getenv( "A51_QA_CAMPAIGN_MENU_SELFTEST" ) )
        CoopSelfTest();
#endif

    // Return success code
    return Success;
}

//=========================================================================

void dlg_campaign_menu::Destroy( void )
{
#ifdef A51_LOCAL_COOP
    m_Lobby.Kill();
#endif
    ui_dialog::Destroy();

    // kill screen wipe
    g_UiMgr->ResetScreenWipe();
}

//=========================================================================

void dlg_campaign_menu::Render( s32 ox, s32 oy )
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
  
    // render the normal dialog stuff
    ui_dialog::Render( ox, oy );

    // render the glow bar
    g_UiMgr->RenderGlowBar();

#if defined(A51_LOCAL_COOP)
    {
        extern void LocalCoop_RenderFrontEndBanner( const char* pBackground );
        LocalCoop_RenderFrontEndBanner( NULL );     // only in Splitscreen Co-op
    }
    if( m_bCoopMenu )
    {
        m_Settings.RenderHelp( m_CurrPos, "Back to the campaign menu." );
        m_Difficulty.RenderHelp( m_CurrPos, "Back to the campaign menu." );
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.Render();
        m_Lobby.Render( m_CurrPos );
    }
#endif

}

//=========================================================================

void dlg_campaign_menu::OnAccept( ui_win* pWin )
{
    if( g_UiMgr->IsScreenScaling() )
        return;

    if ( m_State == DIALOG_STATE_ACTIVE )
    {
#ifdef A51_LOCAL_COOP
#ifdef A51_LOCAL_COOP_QA
        if( m_Lobby.IsOn() && x_getenv( "A51_QA_ONLINE_LOBBY" ) )
            return;                 // TEST ONLY: the bot's blind A must not start the game before the lobby test does
#endif
        if( m_Lobby.Accept() )
            return;
        if( m_bCoopMenu && CoopAccept( pWin ) )
            return;
#endif
        if( pWin == (ui_win*)m_pButtonNewCampaign )
        {
            g_StateMgr.SetActiveControllerID( g_UiMgr->GetActiveController() );
            g_StateMgr.SetControllerRequested( g_UiMgr->GetActiveController(), TRUE );

            player_profile& Profile = g_StateMgr.GetActiveProfile(0);

            // check if we beat the campaign on hard (or we have no checkpoints)
            if( Profile.GetAlienAvatarsOn() || ( m_pButtonResumeCampaign->GetFlags() & ui_win::WF_DISABLED ) )
            {
                // store the active controller
                m_CurrentControl =  IDC_CAMPAIGN_MENU_NEW_CAMPAIGN;
            }
            else
            {
                // warn the player that their checkpoint are about to be reset!
                irect r = g_UiMgr->GetUserBounds( g_UiUserID );
                m_PopUp = (dlg_popup*)g_UiMgr->OpenDialog(  m_UserID, "popup", r, NULL, ui_win::WF_VISIBLE|ui_win::WF_BORDER|ui_win::WF_DLG_CENTER|WF_INPUTMODAL );

                // set nav text
                xwstring navText(g_StringTableMgr( "ui", "IDS_NAV_YES" ));
                navText += g_StringTableMgr( "ui", "IDS_NAV_NO" );
                SetNavTextVisible( FALSE );

                // configure message
                m_PopUp->Configure( g_StringTableMgr( "ui", "IDS_CAMPAIGN_MENU_NEW_CAMPAIGN" ), 
                    TRUE, 
                    TRUE, 
                    FALSE, 
                    g_StringTableMgr( "ui", "IDS_RESET_CHECKPOINTS_MSG" ),
                    navText,
                    &m_PopUpResult );

                return;
            }
        }
        else if( pWin == (ui_win*)m_pButtonResumeCampaign )
        {
            m_CurrentControl = IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN;
        }
        else if( pWin == (ui_win*)m_pButtonEditProfile )
        {
            g_StateMgr.InitPendingProfile( 0 );
            m_CurrentControl = IDC_CAMPAIGN_MENU_EDIT_PROFILE;
        }
        else if( pWin == (ui_win*)m_pButtonLore )
        {
            m_CurrentControl = IDC_CAMPAIGN_MENU_LORE;
        }
        else if( pWin == (ui_win*)m_pButtonSecrets )
        {
            m_CurrentControl = IDC_CAMPAIGN_MENU_SECRETS;
        }
        else if( pWin == (ui_win*)m_pButtonExtras )
        {
            m_CurrentControl = IDC_CAMPAIGN_MENU_EXTRAS;
        }
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)     // co-op build: Level Select in splitscreen co-op
        else if( pWin == (ui_win*)m_pButtonLevelSelect )
        {
            m_CurrentControl = IDC_CAMPAIGN_MENU_LEVEL_SELECT;
        }
#endif
        m_State = DIALOG_STATE_SELECT;
        g_AudioMgr.Play("Select_Norm");
    }
}

//=========================================================================

void dlg_campaign_menu::OnCancel( ui_win* pWin )
{
    (void)pWin;

    if( g_UiMgr->IsScreenScaling() )
        return;

    if( m_State == DIALOG_STATE_ACTIVE )
    {
#ifdef A51_LOCAL_COOP
        // co-op pages: back one page (Controllers Swap -> Co-op Settings -> main page)
        if( m_Lobby.Cancel() )
            return;
        if( m_bCoopMenu && CoopBack() )
            return;
#endif
        m_State = DIALOG_STATE_BACK;
        g_AudioMgr.Play("Backup");
    }
}

//=========================================================================

void dlg_campaign_menu::OnUpdate ( ui_win* pWin, f32 DeltaTime )
{
    (void)pWin;
    (void)DeltaTime;

    s32 highLight = -1;

#ifdef A51_LOCAL_COOP
    if( m_bCoopMenu && m_Setup.IsShown() && (m_State == DIALOG_STATE_ACTIVE) )
    {
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.Update( DeltaTime );
    }
#endif

    // scale window if necessary
    if( g_UiMgr->IsScreenScaling() )
    {
#ifdef A51_LOCAL_COOP
        if( m_bCoopMenu )
        {
            if( UpdateScreenScaling( DeltaTime ) == FALSE )
                CoopShowPage( m_CoopPage, m_pCoopFocus );
        }
        else
#endif
        if( UpdateScreenScaling( DeltaTime ) == FALSE )
        {
            // turn on the buttons
            m_pButtonNewCampaign    ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonResumeCampaign ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonEditProfile    ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonLore           ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonSecrets        ->SetFlag(ui_win::WF_VISIBLE, TRUE);
            m_pButtonExtras         ->SetFlag(ui_win::WF_VISIBLE, TRUE);
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)     // co-op build: Level Select in splitscreen co-op
            m_pButtonLevelSelect    ->SetFlag(ui_win::WF_VISIBLE, m_bCoopLevelSelect);
#endif


            s32 iControl = g_StateMgr.GetCurrentControl();
            if( (iControl == -1) || (GotoControl( iControl )==NULL) )
            {
                if( m_pButtonResumeCampaign->GetFlags() & ui_win::WF_DISABLED )
                {
                    GotoControl( (ui_control*)m_pButtonNewCampaign );
                    g_UiMgr->SetScreenHighlight( m_pButtonNewCampaign->GetPosition() );
                    m_CurrentControl = IDC_CAMPAIGN_MENU_NEW_CAMPAIGN;
                }
                else
                {
                    GotoControl( (ui_control*)m_pButtonResumeCampaign );
                    g_UiMgr->SetScreenHighlight( m_pButtonResumeCampaign->GetPosition() );
                    m_CurrentControl = IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN;
                }
            }
            else
            {
                ui_control* pControl = GotoControl( iControl );
                ASSERT( pControl );
                g_UiMgr->SetScreenHighlight(pControl->GetPosition() );
                m_CurrentControl = iControl;
            }
        }
    }

    if( m_PopUp )
    {
        switch( m_PopUpResult )
        {
            case DLG_POPUP_IDLE:
                break;

            case DLG_POPUP_YES:
            {
                // clear the checkpoints
                player_profile& Profile = g_StateMgr.GetActiveProfile(0);
                for( s32 i=0; i<MAX_SAVED_LEVELS; i++ )
                {
                    // reinitialize checkpoint data
                    Profile.GetCheckpoint(i).Init( -1 );
                }
                m_CurrentControl =  IDC_CAMPAIGN_MENU_NEW_CAMPAIGN;
                m_State = DIALOG_STATE_SELECT;
                m_PopUp = NULL;
                return;
            }

            default:
                // Abort new campaign
                m_PopUp = NULL;
               
                // set controllers back to all
                if( g_StateMgr.GetActiveControllerID() != -1 )
                {
                    g_StateMgr.SetControllerRequested( g_StateMgr.GetActiveControllerID(), FALSE );
                    g_StateMgr.SetActiveControllerID( -1 );
                }

                break;
        }
    }

    // update button pulse
    m_pButtonLore    ->OnUpdate( pWin, DeltaTime );
    m_pButtonSecrets ->OnUpdate( pWin, DeltaTime );
#ifdef A51_LOCAL_COOP
    if( m_bCoopMenu )
    {
        CoopButton( IDC_CAMPAIGN_MENU_X_LORE    )->OnUpdate( pWin, DeltaTime );
        CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS )->OnUpdate( pWin, DeltaTime );
    }
#endif

    // update the glow bar
    g_UiMgr->UpdateGlowBar(DeltaTime);

    if( m_pButtonNewCampaign->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonNewCampaign->GetPosition() );
        highLight = 0;
    }
    else if( m_pButtonResumeCampaign->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonResumeCampaign->GetPosition() );
        highLight = 1;
    }
    else if( m_pButtonEditProfile->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonEditProfile->GetPosition() );
        highLight = 2;
    }
    else if( m_pButtonLore->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonLore->GetPosition() );
        highLight = 3;
    }
    else if( m_pButtonSecrets->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonSecrets->GetPosition() );
        highLight = 4;
    }
    else if( m_pButtonExtras->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonExtras->GetPosition() );
        highLight = 5;
    }
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)     // co-op build: Level Select in splitscreen co-op
    else if( m_pButtonLevelSelect->IsFocused() )
    {
        g_UiMgr->SetScreenHighlight( m_pButtonLevelSelect->GetPosition() );
        highLight = 6;
    }
#endif
#ifdef A51_LOCAL_COOP
    else if( m_bCoopMenu )
    {
        // the co-op pages' buttons: 7.. (main page and Extras), 14.. (settings), 21.. (swap)
        for( s32 i = 0; i < COOP_BUTTONS; i++ )
            if( m_pCoop[i] && m_pCoop[i]->IsFocused() )
            {
                g_UiMgr->SetScreenHighlight( m_pCoop[i]->GetPosition() );
                highLight = 7 + i;
            }
        if( m_pCoopDifficulty && m_pCoopDifficulty->IsFocused() )
        {
            g_UiMgr->SetScreenHighlight( m_pCoopDifficulty->GetPosition() );
            highLight = 26;
        }
        if( m_Settings.FocusedRow() >= 0 )
        {
            g_UiMgr->SetScreenHighlight( m_Settings.RowButton( m_Settings.FocusedRow() )->GetPosition() );
            highLight = 14 + m_Settings.FocusedRow();
        }
        if( m_Difficulty.FocusedRow() >= 0 )
        {
            g_UiMgr->SetScreenHighlight( m_Difficulty.RowButton( m_Difficulty.FocusedRow() )->GetPosition() );
            highLight = 14 + m_Difficulty.FocusedRow();
        }
        if( m_Setup.FocusedRow() >= 0 )
        {
            g_UiMgr->SetScreenHighlight( m_Setup.RowButton( m_Setup.FocusedRow() )->GetPosition() );
            highLight = 21 + m_Setup.FocusedRow();
        }
    }
    if( m_bCoopMenu )                               // whatever is lit: a typed message must not wait
    {
        m_Lobby.Show( m_CoopPage != PAGE_SWAP );    // that page has its help there
        m_Lobby.Update( DeltaTime );
        if( m_Lobby.IsFocused() )
            g_UiMgr->DisableScreenHighlight();      // the lobby lights up instead
    }
#endif

    if( highLight != m_CurrHL )
    {
        if( highLight != -1 )
            g_AudioMgr.Play("Cusor_Norm");

        m_CurrHL = highLight;
    }
}

//=========================================================================

#ifdef A51_LOCAL_COOP
//=========================================================================
//  Splitscreen Co-op layout (owner 2026-12-02)
//    main page:  New Campaign, Resume Campaign, Edit Profile, Co-op Settings, Extras
//    Extras:     Level Select, Databank, Secrets, Bonus Content (the game's Extras), Back
//    Co-op Settings (CoopSettingsPage.cpp) and its Controllers Swap (CoopSetupPage.cpp)
//=========================================================================

static void CoopShowButton( ui_button* pButton, xbool bShow, xbool bLocked )
{
    if( !pButton )
        return;
    pButton->SetFlag( ui_win::WF_VISIBLE,  bShow );
    pButton->SetFlag( ui_win::WF_DISABLED, !bShow || bLocked );
}

void dlg_campaign_menu::CoopShowPage( coop_page Page, ui_button* pFocus )
{
    m_CoopPage = Page;
    const xbool bMain   = (Page == PAGE_MAIN);
    const xbool bExtras = (Page == PAGE_EXTRAS);
    CoopShowButton( m_pButtonNewCampaign,    bMain, FALSE );
    CoopShowButton( m_pButtonResumeCampaign, bMain, m_bResumeLocked );
    CoopShowButton( m_pButtonEditProfile,    bMain, FALSE );
    CoopShowButton( m_pCoopDifficulty,       bMain, FALSE );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_COOP_SETTINGS ), bMain, FALSE );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_COOP_EXTRAS ),   bMain, FALSE );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_X_LEVEL ),   bExtras, !m_bCoopLevelSelect );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_X_LORE ),    bExtras, m_bLoreLocked );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS ), bExtras, m_bSecretsLocked );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_X_BONUS ),   bExtras, FALSE );
    CoopShowButton( CoopButton( IDC_CAMPAIGN_MENU_X_BACK ),    bExtras, FALSE );
    // the two pages share their row buttons: hide first, then show
    if( m_Settings.IsShown() && (Page != PAGE_SETTINGS) )
        m_Settings.Show( FALSE );
    if( m_Difficulty.IsShown() && (Page != PAGE_DIFFICULTY) )
        m_Difficulty.Show( FALSE );
    if( (Page == PAGE_SETTINGS) && !m_Settings.IsShown() )
        m_Settings.Show( TRUE );
    if( (Page == PAGE_DIFFICULTY) && !m_Difficulty.IsShown() )
    {
        m_Difficulty.SetCampaign( CoopDifficultyIndex() );
        m_Difficulty.Show( TRUE );
    }
    {
        // Co-op Settings has one row less: the 7th button only on the Difficulty page
        ui_button* pLast = m_Difficulty.RowButton( coop_difficulty_page::ROWS - 1 );
        if( pLast && (Page != PAGE_DIFFICULTY) )
        {
            pLast->SetFlag( ui_win::WF_VISIBLE,  FALSE );
            pLast->SetFlag( ui_win::WF_DISABLED, TRUE );
        }
    }
    if( m_Setup.IsShown() != (Page == PAGE_SWAP) )
    {
        m_Setup.SetDialogRect( m_CurrPos );
        m_Setup.Show( Page == PAGE_SWAP, TRUE, TRUE );  // the player count is chosen: inputs only
    }

    // the focus: the one asked for if it can be used, else the page's first usable button
    if( pFocus && ( pFocus->GetFlags() & ui_win::WF_DISABLED ) )
        pFocus = NULL;
    if( !pFocus )
    {
        switch( Page )
        {
            case PAGE_MAIN:     pFocus = m_bResumeLocked ? m_pButtonNewCampaign : m_pButtonResumeCampaign; break;
            case PAGE_EXTRAS:   pFocus = m_bCoopLevelSelect ? CoopButton( IDC_CAMPAIGN_MENU_X_LEVEL ) : CoopButton( IDC_CAMPAIGN_MENU_X_BONUS ); break;
            case PAGE_SETTINGS: pFocus = m_Settings.RowButton( 0 ); break;
            case PAGE_DIFFICULTY: pFocus = m_Difficulty.RowButton( 0 ); break;
            default:            pFocus = m_Setup.RowButton( coop_setup_page::ROW_DONE ); break;
        }
    }
    m_pCoopFocus = pFocus;
    if( pFocus )
    {
        GotoControl( (ui_control*)pFocus );
        g_UiMgr->SetScreenHighlight( pFocus->GetPosition() );
    }
}

//  The page and button to show for a control the state manager remembers (coming back from
//  Databank, Secrets, Bonus Content, Level Select or Edit Profile).
void dlg_campaign_menu::CoopOpenAt( s32 iControl )
{
    coop_page   Page   = PAGE_MAIN;
    ui_button*  pFocus = NULL;
    switch( iControl )
    {
        case IDC_CAMPAIGN_MENU_LORE:         Page = PAGE_EXTRAS; pFocus = CoopButton( IDC_CAMPAIGN_MENU_X_LORE );    break;
        case IDC_CAMPAIGN_MENU_SECRETS:      Page = PAGE_EXTRAS; pFocus = CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS ); break;
        case IDC_CAMPAIGN_MENU_EXTRAS:       Page = PAGE_EXTRAS; pFocus = CoopButton( IDC_CAMPAIGN_MENU_X_BONUS );   break;
        case IDC_CAMPAIGN_MENU_LEVEL_SELECT: Page = PAGE_EXTRAS; pFocus = CoopButton( IDC_CAMPAIGN_MENU_X_LEVEL );   break;
        case IDC_CAMPAIGN_MENU_EDIT_PROFILE:                     pFocus = m_pButtonEditProfile;                     break;
        case IDC_CAMPAIGN_MENU_NEW_CAMPAIGN:                     pFocus = m_pButtonNewCampaign;                     break;
        default: break;
    }
    // shown when the screen has scaled in; until then only remembered
    m_CoopPage = Page;
    if( pFocus && ( Page == PAGE_EXTRAS ) &&
        ( ( (pFocus == CoopButton( IDC_CAMPAIGN_MENU_X_LORE ))    && m_bLoreLocked ) ||
          ( (pFocus == CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS )) && m_bSecretsLocked ) ) )
        pFocus = NULL;
    m_pCoopFocus = pFocus;
    m_CurrentControl = (Page == PAGE_EXTRAS) ? iControl : IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN;
}

//  "Campaign Difficulty: Medium": the game's difficulty of player 1's profile (the campaign save).
//  Realistic Co-op (owner 2026-12-04) comes after Hard: the profile on Medium plus
//  realistic_coop=1 in a51_coop.cfg (see LocalCoop_IsRealistic).
s32 dlg_campaign_menu::CoopDifficultyIndex( void )
{
    const s32 Level = MIN( 2, (s32)g_StateMgr.GetPendingProfile().GetDifficultyLevel() );   // the profile this menu shows
    return ( (Level == 1) && !OnlineCoop_IsActive() && LocalCoop_ReviveRules().bRealistic ) ? 3 : Level;
}

void dlg_campaign_menu::CoopDifficultyLabel( void )
{
    // owner 2026-12-04: every difficulty option on one page
    if( m_pCoopDifficulty )
        m_pCoopDifficulty->SetLabel( xwstring( "Difficulty..." ) );
    m_Difficulty.SetCampaign( CoopDifficultyIndex() );
    if( m_Difficulty.IsShown() )
        m_Difficulty.UpdateLabels();
}

//  Easy -> Medium -> Hard -> Realistic Co-op (A or right; left goes back), as Edit Profile did:
//  the profile is changed the same way (a started campaign is marked as changed, as in the
//  original game) and saved at once.
void dlg_campaign_menu::CoopChangeDifficulty( s32 Direction )
{
    // the campaign menu shows the pending profile (player 1's, chosen before this menu)
    player_profile& Profile = g_StateMgr.GetPendingProfile();
    const s32 Count = OnlineCoop_IsActive() ? 3 : 4;        // no Realistic Co-op online
    const s32 Index = ( CoopDifficultyIndex() + Direction + Count ) % Count;
    const s32 Level = (Index == 3) ? 1 : Index;             // Realistic Co-op plays on Medium
    if( !OnlineCoop_IsActive() && (( Index == 3 ) != ( LocalCoop_ReviveRules().bRealistic != FALSE )) )
    {
        LocalCoop_SetConfigValue( "realistic_coop", (Index == 3) ? 1 : 0 );
        LocalCoop_ReloadRules();
    }
    if( (s32)Profile.GetDifficultyLevel() != Level )
    {
        if( Profile.GetCheckpoint( 0 ).MapID != -1 )
            Profile.SetDifficultyChanged( TRUE );
        Profile.SetDifficultyLevel( (u8)Level );
    }
    const s32 Idx = g_StateMgr.GetPendingProfileIndex();
    if( (Idx < 0) || (Idx >= SM_PROFILE_COUNT) )
    {
        CoopDifficultyLabel();                  // no profile slot yet: kept in the pending profile
        return;
    }
    g_StateMgr.ActivatePendingProfile();
    if( !g_StateMgr.GetProfileNotSaved( Idx ) )
    {
        player_profile& Active = g_StateMgr.GetActiveProfile( Idx );
        if( g_SaveDataMgr.CoopSaveProfileSync( Idx, Active ) )
            Active.Checksum();
    }
    CoopDifficultyLabel();
}

//  B on a co-op page: back one page.  FALSE on the main page (back to the main menu as before).
xbool dlg_campaign_menu::CoopBack( void )
{
    if( m_CoopPage == PAGE_MAIN )
        return FALSE;
    g_AudioMgr.Play("Backup");
    if( m_CoopPage == PAGE_SWAP )
        CoopShowPage( PAGE_SETTINGS, m_Settings.RowButton( coop_settings_page::ROW_SWAP ) );
    else if( m_CoopPage == PAGE_DIFFICULTY )
        CoopShowPage( PAGE_MAIN, m_pCoopDifficulty );
    else
        CoopShowPage( PAGE_MAIN, (m_CoopPage == PAGE_SETTINGS) ? CoopButton( IDC_CAMPAIGN_MENU_COOP_SETTINGS )
                                                              : CoopButton( IDC_CAMPAIGN_MENU_COOP_EXTRAS ) );
    return TRUE;
}

//  A on a co-op button.  TRUE when handled here.
xbool dlg_campaign_menu::CoopAccept( ui_win* pWin )
{
    // the Extras page's games screens: the state manager goes by the original controls
    static const s32 s_Act[4][2] =
    {
        { IDC_CAMPAIGN_MENU_X_LEVEL,   IDC_CAMPAIGN_MENU_LEVEL_SELECT },
        { IDC_CAMPAIGN_MENU_X_LORE,    IDC_CAMPAIGN_MENU_LORE },
        { IDC_CAMPAIGN_MENU_X_SECRETS, IDC_CAMPAIGN_MENU_SECRETS },
        { IDC_CAMPAIGN_MENU_X_BONUS,   IDC_CAMPAIGN_MENU_EXTRAS },
    };
    for( s32 i = 0; i < 4; i++ )
    {
        if( pWin == (ui_win*)CoopButton( s_Act[i][0] ) )
        {
            m_CurrentControl = s_Act[i][1];
            m_State = DIALOG_STATE_SELECT;
            g_AudioMgr.Play("Select_Norm");
            return TRUE;
        }
    }
    if( m_pCoopDifficulty && (pWin == (ui_win*)m_pCoopDifficulty) )
    {
        g_AudioMgr.Play("Select_Norm");
        CoopShowPage( PAGE_DIFFICULTY, NULL );
        return TRUE;
    }
    const s32 DifRow = m_Difficulty.FocusedRow();
    if( (DifRow >= 0) && (pWin == (ui_win*)m_Difficulty.RowButton( DifRow )) )
    {
        g_AudioMgr.Play("Select_Norm");
        switch( m_Difficulty.Change( DifRow, 1 ) )
        {
            case coop_difficulty_page::RESULT_CAMPAIGN: CoopChangeDifficulty( 1 ); break;
            case coop_difficulty_page::RESULT_BACK:     CoopShowPage( PAGE_MAIN, m_pCoopDifficulty ); break;
            default: break;
        }
        return TRUE;
    }
    if( pWin == (ui_win*)CoopButton( IDC_CAMPAIGN_MENU_COOP_SETTINGS ) )
    {
        g_AudioMgr.Play("Select_Norm");
        CoopShowPage( PAGE_SETTINGS, NULL );
        return TRUE;
    }
    if( pWin == (ui_win*)CoopButton( IDC_CAMPAIGN_MENU_COOP_EXTRAS ) )
    {
        g_AudioMgr.Play("Select_Norm");
        CoopShowPage( PAGE_EXTRAS, NULL );
        return TRUE;
    }
    if( pWin == (ui_win*)CoopButton( IDC_CAMPAIGN_MENU_X_BACK ) )
    {
        g_AudioMgr.Play("Backup");
        CoopShowPage( PAGE_MAIN, CoopButton( IDC_CAMPAIGN_MENU_COOP_EXTRAS ) );
        return TRUE;
    }
    const s32 SetRow = m_Settings.FocusedRow();
    if( (SetRow >= 0) && (pWin == (ui_win*)m_Settings.RowButton( SetRow )) )
    {
        g_AudioMgr.Play("Select_Norm");
        switch( m_Settings.Change( SetRow, 1 ) )
        {
            case coop_settings_page::RESULT_SWAP: CoopShowPage( PAGE_SWAP, NULL ); break;
            case coop_settings_page::RESULT_BACK: CoopShowPage( PAGE_MAIN, CoopButton( IDC_CAMPAIGN_MENU_COOP_SETTINGS ) ); break;
            default: break;
        }
        return TRUE;
    }
    const s32 SetupRow = m_Setup.FocusedRow();
    if( (SetupRow >= 0) && (pWin == (ui_win*)m_Setup.RowButton( SetupRow )) )
    {
        g_AudioMgr.Play("Select_Norm");
        switch( m_Setup.Accept( SetupRow ) )
        {
            case coop_setup_page::RESULT_DONE:
            case coop_setup_page::RESULT_BACK:
                CoopShowPage( PAGE_SETTINGS, m_Settings.RowButton( coop_settings_page::ROW_SWAP ) );
                break;
            default:
                break;
        }
        return TRUE;
    }
    return FALSE;
}

void dlg_campaign_menu::OnNavigate( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX, xbool WrapY )
{
    const xbool bLeftRight = (Code == ui_navigation::Left) || (Code == ui_navigation::Right);
    if( (m_State == DIALOG_STATE_ACTIVE) && (m_Lobby.IsFocused() || (m_CoopPage == PAGE_MAIN) || (m_CoopPage == PAGE_EXTRAS)) && m_Lobby.Navigate( Code ) )
        return;
    if( m_bCoopMenu && bLeftRight && (m_State == DIALOG_STATE_ACTIVE) )
    {
        // Controllers Swap: left/right on a controller moves that controller's icon (Update)
        if( m_CoopPage == PAGE_SWAP )
            return;
        // Difficulty page: left/right on a setting changes it (A goes forward)
        const s32 DifRow = m_Difficulty.FocusedRow();
        if( (DifRow >= 0) && (DifRow < coop_difficulty_page::ROW_BACK) )
        {
            g_AudioMgr.Play("Cusor_Norm");
            const s32 Dir = (Code == ui_navigation::Right) ? 1 : -1;
            if( m_Difficulty.Change( DifRow, Dir ) == coop_difficulty_page::RESULT_CAMPAIGN )
                CoopChangeDifficulty( Dir );
            return;
        }
        // Co-op Settings: left/right on a setting changes it (A goes forward)
        const s32 Row = m_Settings.FocusedRow();
        if( (Row >= 0) && (Row < coop_settings_page::ROW_SWAP) )
        {
            g_AudioMgr.Play("Cusor_Norm");
            m_Settings.Change( Row, (Code == ui_navigation::Right) ? 1 : -1 );
            return;
        }
    }
    ui_dialog::OnNavigate( pWin, Code, Presses, Repeats, WrapX, WrapY );
}

void dlg_campaign_menu::OnPointerDown( ui_win* pWin, s32 x, s32 y )
{
    if( m_bCoopMenu && (m_State == DIALOG_STATE_ACTIVE) && (m_Setup.PointerDown( x, y ) || m_Lobby.PointerDown( x, y )) )
        return;
    ui_dialog::OnPointerDown( pWin, x, y );
}

void dlg_campaign_menu::OnDelete( ui_win* pWin )
{
    if( !m_Lobby.Delete() )
        ui_dialog::OnDelete( pWin );
}

ui_win* dlg_campaign_menu::GetWindowAtXY( s32 x, s32 y ) const
{
    if( (m_State == DIALOG_STATE_ACTIVE) && m_Lobby.Hit( x + m_Position.l, y + m_Position.t ) )
        return (ui_win*)this;
    return ui_dialog::GetWindowAtXY( x, y );
}

#ifdef A51_LOCAL_COOP_QA
//  TEST ONLY: A51_QA_ONLINE_LOBBY=<n>: the host waits in this menu until n players are there and have
//  written; closes the lobby and opens it again once; changes his body, answers and then starts.
//  Without it he starts at once.
xbool dlg_campaign_menu::QaLobbyReady( void )
{
    const char* pWait = x_getenv( "A51_QA_ONLINE_LOBBY" );
    static s32  s_Step = 0;
    static s32  s_Frames = 0;
    if( !pWait || (s_Step == 4) )
        return TRUE;
    if( g_UiMgr->IsScreenScaling() || !m_Lobby.IsOn() || (m_State != DIALOG_STATE_ACTIVE) )
        return FALSE;
    s_Frames++;
    s32 nSaid = 0;
    for( s32 i = 0; i < coop_lobby::LineCount(); i++ )
        nSaid += !coop_lobby::Line( i ).bNote;
    const xbool bThere = (coop_lobby::PlayerCount() >= x_atoi( pWait )) && (nSaid > 0);
    if( (s_Step == 0) && bThere )
    {
        coop_lobby::SelfTest();
        qa_bot_Log( "online lobby host: closes" );
        s_Step = 1;
        OnCancel( this );
    }
    else if( s_Step == 1 )
    {
        OnNavigate( this, ui_navigation::Right, 1, 0 );     // as with a controller: into the lobby, next body, out again
        const s32 Before = coop_lobby::Skin( 0 );
        m_Lobby.NextSkin( 0 );
        const xbool bIn = m_Lobby.IsFocused();
        OnNavigate( this, ui_navigation::Left, 1, 0 );
        qa_bot_Log( "online lobby host: focus in=%d out=%d body %d -> %d", (int)bIn, (int)!m_Lobby.IsFocused(), (int)Before, (int)coop_lobby::Skin( 0 ) );
        s_Step = 2;
    }
    else if( (s_Step == 2) && bThere )
    {
        m_Lobby.QaType( "hello from the host, a longer line that has to be broken in two\n" );
        s_Step   = 3;
        s_Frames = 0;
    }
    else if( (s_Step == 3) && (s_Frames > 300) )
    {
        s_Step = 4;
        qa_bot_Log( "online lobby host: starts" );
    }
    return FALSE;
}
#endif

void dlg_campaign_menu::OnPointerMove( ui_win* pWin, s32 x, s32 y )
{
    if( m_bCoopMenu && m_Setup.PointerMove( x, y ) )
        return;
    ui_dialog::OnPointerMove( pWin, x, y );
}

void dlg_campaign_menu::OnPointerUp( ui_win* pWin, s32 x, s32 y )
{
    if( m_bCoopMenu && m_Setup.PointerUp( x, y ) )
        return;
    ui_dialog::OnPointerUp( pWin, x, y );
}

#ifdef A51_LOCAL_COOP_QA
//  Test only (A51_QA_CAMPAIGN_MENU_SELFTEST): goes through the co-op campaign menu's pages the
//  way a player does (the same accept / back / left-right code) and checks what shows, what can
//  be selected and what each Extras button opens.  Puts the settings back afterwards.
void dlg_campaign_menu::CoopSelfTest( void )
{
    s32 nChecks = 0, nFailed = 0;
    #define CM_CHECK( Cond, What ) do { nChecks++; if( !(Cond) ) { nFailed++; qa_bot_Log( "campaign menu selftest FAIL: %s", What ); } } while( 0 )
    #define CM_USABLE( p ) ( (p) && ( (p)->GetFlags() & ui_win::WF_VISIBLE ) && !( (p)->GetFlags() & ui_win::WF_DISABLED ) )
    #define CM_HIDDEN( p ) ( !(p) || !( (p)->GetFlags() & ui_win::WF_VISIBLE ) )
    ui_button* const pSettings = CoopButton( IDC_CAMPAIGN_MENU_COOP_SETTINGS );
    ui_button* const pExtras   = CoopButton( IDC_CAMPAIGN_MENU_COOP_EXTRAS );

    // main page
    CoopShowPage( PAGE_MAIN, NULL );
    CM_CHECK( CM_USABLE( m_pButtonNewCampaign ) && CM_USABLE( m_pButtonEditProfile ) && CM_USABLE( pSettings ) && CM_USABLE( pExtras ),
              "main page: New Campaign, Edit Profile, Co-op Settings and Extras usable" );
    CM_CHECK( CM_HIDDEN( m_pButtonLore ) && CM_HIDDEN( m_pButtonSecrets ) && CM_HIDDEN( m_pButtonExtras ) && CM_HIDDEN( m_pButtonLevelSelect ),
              "main page: Databank, Secrets, Bonus Content and Level Select not on it" );
    CM_CHECK( CM_HIDDEN( CoopButton( IDC_CAMPAIGN_MENU_X_LEVEL ) ) && CM_HIDDEN( CoopButton( IDC_CAMPAIGN_MENU_X_BACK ) ) && (m_Settings.FocusedRow() < 0),
              "main page: other pages hidden" );

    // Extras page, and what each of its buttons opens
    CM_CHECK( CoopAccept( pExtras ) && (m_CoopPage == PAGE_EXTRAS), "Extras opens the Extras page" );
    CM_CHECK( CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_LEVEL ) ) && CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_BONUS ) ) &&
              CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_BACK ) ) && CM_HIDDEN( m_pButtonNewCampaign ) && CM_HIDDEN( pSettings ),
              "Extras page: Level Select, Bonus Content and Back usable, main page hidden" );
    CM_CHECK( ( m_bLoreLocked    ? !CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_LORE ) )    : CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_LORE ) ) ) &&
              ( m_bSecretsLocked ? !CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS ) ) : CM_USABLE( CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS ) ) ) &&
              !CM_HIDDEN( CoopButton( IDC_CAMPAIGN_MENU_X_LORE ) ) && !CM_HIDDEN( CoopButton( IDC_CAMPAIGN_MENU_X_SECRETS ) ),
              "Extras page: Databank and Secrets shown, locked as before" );
    static const s32 s_Act[4][2] = { { IDC_CAMPAIGN_MENU_X_LEVEL, IDC_CAMPAIGN_MENU_LEVEL_SELECT }, { IDC_CAMPAIGN_MENU_X_LORE, IDC_CAMPAIGN_MENU_LORE },
                                     { IDC_CAMPAIGN_MENU_X_SECRETS, IDC_CAMPAIGN_MENU_SECRETS },   { IDC_CAMPAIGN_MENU_X_BONUS, IDC_CAMPAIGN_MENU_EXTRAS } };
    static const char* const s_ActName[4] = { "Level Select opens the level select", "Databank opens the Databank",
                                              "Secrets opens Secrets", "Bonus Content opens the game's Extras" };
    for( s32 i = 0; i < 4; i++ )
    {
        m_State = DIALOG_STATE_ACTIVE;
        const xbool bOk = CoopAccept( CoopButton( s_Act[i][0] ) );
        CM_CHECK( bOk && (m_State == DIALOG_STATE_SELECT) && (m_CurrentControl == s_Act[i][1]), s_ActName[i] );
    }
    m_State = DIALOG_STATE_ACTIVE;
    for( s32 i = 0; i < 4; i++ )
    {
        CoopOpenAt( s_Act[i][1] );
        CoopShowPage( m_CoopPage, m_pCoopFocus );
        const xbool bLocked = ( (i == 1) && m_bLoreLocked ) || ( (i == 2) && m_bSecretsLocked );
        CM_CHECK( (m_CoopPage == PAGE_EXTRAS) && ( bLocked || (m_pCoopFocus == CoopButton( s_Act[i][0] )) ),
                  "coming back from an Extras screen returns to the Extras page on that button" );
    }
    CM_CHECK( CoopAccept( CoopButton( IDC_CAMPAIGN_MENU_X_BACK ) ) && (m_CoopPage == PAGE_MAIN) && (m_pCoopFocus == pExtras),
              "Extras page Back returns to the main page" );

    // Co-op Settings: rows, a change both ways, Controllers Swap and back
    CM_CHECK( CoopAccept( pSettings ) && (m_CoopPage == PAGE_SETTINGS), "Co-op Settings opens its page" );
    xbool bRows = TRUE;
    for( s32 r = 0; r < coop_settings_page::ROWS; r++ )
        bRows &= CM_USABLE( m_Settings.RowButton( r ) );
    CM_CHECK( bRows && CM_HIDDEN( m_pButtonNewCampaign ) && CM_HIDDEN( m_Difficulty.RowButton( coop_difficulty_page::ROWS - 1 ) ),
              "Co-op Settings page: all 6 rows usable (no difficulty), main page hidden" );
    const xbool bDownedBefore = LocalCoop_ReviveRules().bEnabled;
    m_Settings.Change( coop_settings_page::ROW_DOWNED, 1 );
    const xbool bDownedNext = LocalCoop_ReviveRules().bEnabled;
    m_Settings.Change( coop_settings_page::ROW_DOWNED, 1 );
    CM_CHECK( (bDownedNext != bDownedBefore) && (LocalCoop_ReviveRules().bEnabled == bDownedBefore), "Co-op Settings: downed and revive toggles and back" );
    GotoControl( (ui_control*)m_Settings.RowButton( coop_settings_page::ROW_SWAP ) );
    CM_CHECK( CoopAccept( m_Settings.RowButton( coop_settings_page::ROW_SWAP ) ) && (m_CoopPage == PAGE_SWAP) && m_Setup.IsShown() &&
              CM_USABLE( m_Setup.RowButton( coop_setup_page::ROW_DONE ) ) && !CM_USABLE( m_Setup.RowButton( coop_setup_page::ROW_PLAYERS ) ),
              "Controllers Swap opens the controllers page (player count fixed)" );
    CM_CHECK( (m_Setup.m_Players == LocalCoop_PlayerCount()), "Controllers Swap shows the chosen player count" );
    GotoControl( (ui_control*)m_Setup.RowButton( coop_setup_page::ROW_BACK ) );
    CM_CHECK( CoopAccept( m_Setup.RowButton( coop_setup_page::ROW_BACK ) ) && (m_CoopPage == PAGE_SETTINGS) && !m_Setup.IsShown(),
              "controllers page Back returns to Co-op Settings" );
    GotoControl( (ui_control*)m_Settings.RowButton( coop_settings_page::ROW_BACK ) );
    CM_CHECK( CoopAccept( m_Settings.RowButton( coop_settings_page::ROW_BACK ) ) && (m_CoopPage == PAGE_MAIN) && (m_pCoopFocus == pSettings),
              "Co-op Settings Back returns to the main page" );
    CM_CHECK( (m_Settings.FocusedRow() < 0) && CM_HIDDEN( m_Settings.RowButton( 0 ) ), "main page again: settings rows hidden" );

    // Difficulty page (owner 2026-12-04): every difficulty option in one place
    CM_CHECK( CM_USABLE( m_pCoopDifficulty ) && (x_strcmp( xstring( m_pCoopDifficulty->GetLabel() ), "Difficulty..." ) == 0),
              "main page: Difficulty... usable" );
    CM_CHECK( x_strcmp( xstring( m_pButtonEditProfile->GetLabel() ), "Edit Profiles / Campaign" ) == 0, "Edit Profile is named Edit Profiles / Campaign" );
    CM_CHECK( CoopAccept( m_pCoopDifficulty ) && (m_CoopPage == PAGE_DIFFICULTY) && CM_HIDDEN( m_pButtonNewCampaign ) && (m_Settings.FocusedRow() < 0),
              "Difficulty... opens the Difficulty page" );
    {
        xbool bDifRows = TRUE;
        for( s32 r = 0; r < coop_difficulty_page::ROWS; r++ )
            bDifRows &= CM_USABLE( m_Difficulty.RowButton( r ) );
        CM_CHECK( bDifRows, "Difficulty page: all 7 rows usable" );

        const s32   Idx      = g_StateMgr.GetPendingProfileIndex();
        const xbool bSlot    = (Idx >= 0) && (Idx < SM_PROFILE_COUNT);
        const s32   Before   = g_StateMgr.GetPendingProfile().GetDifficultyLevel();
        const xbool bChanged = g_StateMgr.GetPendingProfile().GetDifficultyChanged();
        extern s32 g_Difficulty;
        const s32   IdxBefore = CoopDifficultyIndex();
        const xbool bRealBefore = LocalCoop_ReviveRules().bRealistic;
        ui_button* const pCampaign = m_Difficulty.RowButton( coop_difficulty_page::ROW_CAMPAIGN );

        // the co-op enemy health and the extra enemies change and change back (on a non-Realistic difficulty)
        if( IdxBefore == 3 )
            CoopChangeDifficulty( 1 );
        const f32 PctBefore = LocalCoop_ReviveRules().EnemyHealthPct;
        m_Difficulty.Change( coop_difficulty_page::ROW_ENEMY_HEALTH, 1 );
        const f32 PctNext = LocalCoop_ReviveRules().EnemyHealthPct;
        m_Difficulty.Change( coop_difficulty_page::ROW_ENEMY_HEALTH, -1 );
        const f32 PctBack = LocalCoop_ReviveRules().EnemyHealthPct;
        qa_bot_Log( "campaign menu selftest: enemy health %.0f -> %.0f -> %.0f", PctBefore, PctNext, PctBack );
        CM_CHECK( (PctNext != PctBefore) && (PctBack == PctBefore), "Difficulty page: enemy health changes and changes back" );
        const f32 ExtraBefore = LocalCoop_ReviveRules().RealisticExtraPct;
        m_Difficulty.Change( coop_difficulty_page::ROW_EXTRA, -1 );
        const f32 ExtraNext = LocalCoop_ReviveRules().RealisticExtraPct;
        m_Difficulty.Change( coop_difficulty_page::ROW_EXTRA, 1 );
        qa_bot_Log( "campaign menu selftest: extra enemies %.0f -> %.0f -> %.0f, label \"%s\"", ExtraBefore, ExtraNext,
                    LocalCoop_ReviveRules().RealisticExtraPct, (const char*)xstring( m_Difficulty.RowButton( coop_difficulty_page::ROW_EXTRA )->GetLabel() ) );
        CM_CHECK( (ExtraNext != ExtraBefore) && (LocalCoop_ReviveRules().RealisticExtraPct == ExtraBefore),
                  "Difficulty page: extra enemy amount changes and changes back" );
        while( CoopDifficultyIndex() != IdxBefore )
            CoopChangeDifficulty( 1 );

        // the campaign row cycles Easy, Medium, Hard, Realistic Co-op with A, as a player does
        s32 Seen[4];
        s32 SeenLevel[4];
        for( s32 k = 0; k < 4; k++ )
        {
            GotoControl( (ui_control*)pCampaign );
            CoopAccept( pCampaign );
            Seen[k]      = CoopDifficultyIndex();
            SeenLevel[k] = g_StateMgr.GetPendingProfile().GetDifficultyLevel();
        }
        qa_bot_Log( "campaign menu selftest: campaign difficulty %d -> %d -> %d -> %d -> %d (profile slot %d, game %d) label \"%s\"", (int)IdxBefore,
                    (int)Seen[0], (int)Seen[1], (int)Seen[2], (int)Seen[3], (int)Idx, (int)g_Difficulty, (const char*)xstring( pCampaign->GetLabel() ) );
        xbool bCycle = (Seen[3] == IdxBefore) && (!bSlot || (g_Difficulty == Before));
        for( s32 k = 0; k < 4; k++ )
            bCycle &= (Seen[k] == (IdxBefore + k + 1) % 4) && (SeenLevel[k] == ((Seen[k] == 3) ? 1 : Seen[k]));
        CM_CHECK( bCycle, "Difficulty page: campaign cycles Easy, Medium, Hard, Realistic Co-op and back (and the game follows)" );

        // Realistic Co-op: enemy health fixed at 100%, bosses +50% per player
        while( CoopDifficultyIndex() != 3 )
            CoopChangeDifficulty( 1 );
        const f32 PctReal = LocalCoop_ReviveRules().EnemyHealthPct;
        const xbool bLocked = ( m_Difficulty.Change( coop_difficulty_page::ROW_ENEMY_HEALTH, 1 ) == coop_difficulty_page::RESULT_NONE ) &&
                              ( LocalCoop_ReviveRules().EnemyHealthPct == PctReal );
        CM_CHECK( LocalCoop_ReviveRules().bRealistic && (g_StateMgr.GetPendingProfile().GetDifficultyLevel() == 1) && bLocked &&
                  (x_strcmp( xstring( pCampaign->GetLabel() ), "Campaign: Realistic Co-op" ) == 0) &&
                  (x_strcmp( xstring( m_Difficulty.RowButton( coop_difficulty_page::ROW_ENEMY_HEALTH )->GetLabel() ), "Enemy health: 100%" ) == 0) &&
                  ( !bSlot || ( LocalCoop_IsRealistic() && (LocalCoop_HealthPctFor( FALSE, 4 ) == 100.0f) &&
                                (LocalCoop_HealthPctFor( TRUE, 4 ) == 100.0f + 4.0f * LocalCoop_ReviveRules().BossHealthPerPlayerPct) ) ),
                  "Realistic Co-op: profile on Medium, enemy health 100% and fixed, bosses +50% per player" );
        while( CoopDifficultyIndex() != IdxBefore )
            CoopChangeDifficulty( 1 );
        GotoControl( (ui_control*)pCampaign );
        m_Difficulty.Change( coop_difficulty_page::ROW_CAMPAIGN, -1 );
        CoopChangeDifficulty( -1 );
        CM_CHECK( CoopDifficultyIndex() == (IdxBefore + 3) % 4, "Difficulty page: left goes back one" );
        CoopChangeDifficulty( 1 );
        CM_CHECK( (CoopDifficultyIndex() == IdxBefore) && ((LocalCoop_ReviveRules().bRealistic != FALSE) == (bRealBefore != FALSE)),
                  "Difficulty page: back where it was" );
        g_StateMgr.GetPendingProfile().SetDifficultyChanged( bChanged );     // as it was
        if( bSlot )
            g_StateMgr.GetActiveProfile( Idx ).SetDifficultyChanged( bChanged );

        GotoControl( (ui_control*)m_Difficulty.RowButton( coop_difficulty_page::ROW_BACK ) );
        CM_CHECK( CoopAccept( m_Difficulty.RowButton( coop_difficulty_page::ROW_BACK ) ) && (m_CoopPage == PAGE_MAIN) &&
                  (m_pCoopFocus == m_pCoopDifficulty) && (m_Difficulty.FocusedRow() < 0) && CM_HIDDEN( m_Difficulty.RowButton( 0 ) ),
                  "Difficulty page Back returns to the main page" );
    }

    // the B button goes back one page at a time
    CoopAccept( pSettings );
    GotoControl( (ui_control*)m_Settings.RowButton( coop_settings_page::ROW_SWAP ) );
    CoopAccept( m_Settings.RowButton( coop_settings_page::ROW_SWAP ) );
    CoopBack();
    CM_CHECK( m_CoopPage == PAGE_SETTINGS, "B on Controllers Swap: back to Co-op Settings" );
    CoopBack();
    CM_CHECK( m_CoopPage == PAGE_MAIN, "B on Co-op Settings: back to the main page" );
    CoopAccept( pExtras );
    CoopBack();
    CM_CHECK( (m_CoopPage == PAGE_MAIN) && (m_State == DIALOG_STATE_ACTIVE), "B on Extras: back to the main page" );
    CoopAccept( m_pCoopDifficulty );
    CoopBack();
    CM_CHECK( (m_CoopPage == PAGE_MAIN) && (m_pCoopFocus == m_pCoopDifficulty), "B on Difficulty: back to the main page" );

    // back to how a player finds the menu
    m_State = DIALOG_STATE_ACTIVE;
    CoopOpenAt( -1 );
    CoopShowPage( m_CoopPage, m_pCoopFocus );
    qa_bot_Log( "campaign menu selftest: %s (%d checks, %d failed)", nFailed ? "FAIL" : "PASS", (int)nChecks, (int)nFailed );
    #undef CM_HIDDEN
    #undef CM_USABLE
    #undef CM_CHECK
}
#endif
#endif // A51_LOCAL_COOP
