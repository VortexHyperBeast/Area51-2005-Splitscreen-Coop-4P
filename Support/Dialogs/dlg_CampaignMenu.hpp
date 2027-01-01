//==============================================================================
//  
//  dlg_CampaignMenu.hpp
//  
//==============================================================================

#ifndef DLG_CAMPAIGN_MENU_HPP
#define DLG_CAMPAIGN_MENU_HPP

//==============================================================================
//  INCLUDES
//==============================================================================

#include "UI/ui_dialog.hpp"
#include "UI/ui_frame.hpp"
#include "UI/ui_text.hpp"
#include "UI/ui_combo.hpp"

#include "dlg_PopUp.hpp"
#include "CoopSetupPage.hpp"
#include "CoopSettingsPage.hpp"
#include "CoopLobbyPanel.hpp"

//==============================================================================
//  DEFINES
//==============================================================================

enum campaign_menu_controls
{
    IDC_CAMPAIGN_MENU_NEW_CAMPAIGN,
    IDC_CAMPAIGN_MENU_RESUME_CAMPAIGN,
    IDC_CAMPAIGN_MENU_EDIT_PROFILE,
    IDC_CAMPAIGN_MENU_LORE,
    IDC_CAMPAIGN_MENU_SECRETS,
    IDC_CAMPAIGN_MENU_EXTRAS,
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)
    IDC_CAMPAIGN_MENU_LEVEL_SELECT,
#endif
#ifdef A51_LOCAL_COOP
    // Splitscreen Co-op layout (owner 2026-12-02): main page, the Extras page, Co-op Settings
    // and Controllers Swap.  The Extras page's buttons act as Lore / Secrets / Extras / Level
    // Select above (the state manager goes by those).
    IDC_CAMPAIGN_MENU_COOP_SETTINGS,
    IDC_CAMPAIGN_MENU_COOP_EXTRAS,
    IDC_CAMPAIGN_MENU_X_LEVEL,
    IDC_CAMPAIGN_MENU_X_LORE,
    IDC_CAMPAIGN_MENU_X_SECRETS,
    IDC_CAMPAIGN_MENU_X_BONUS,
    IDC_CAMPAIGN_MENU_X_BACK,
    IDC_CAMPAIGN_MENU_SET_ROW0,
    IDC_CAMPAIGN_MENU_SET_LAST = IDC_CAMPAIGN_MENU_SET_ROW0 + 6,
    IDC_CAMPAIGN_MENU_SETUP_KBM,
    IDC_CAMPAIGN_MENU_SETUP_PLAYERS,
    IDC_CAMPAIGN_MENU_SETUP_DONE,
    IDC_CAMPAIGN_MENU_SETUP_BACK,
    IDC_CAMPAIGN_MENU_COOP_DIFFICULTY,      // the game's Campaign Difficulty (player 1's profile)
#endif
};


//==============================================================================
//  dlg_campaign_menu
//==============================================================================

extern void     dlg_campaign_menu_register  ( ui_manager* pManager );
extern ui_win*  dlg_campaign_menu_factory   ( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData );

class ui_button;

class dlg_campaign_menu : public ui_dialog
{
public:
                        dlg_campaign_menu       ( void );
    virtual            ~dlg_campaign_menu       ( void );

    xbool               Create              ( s32                       UserID,
                                              ui_manager*               pManager,
                                              ui_manager::dialog_tem*   pDialogTem,
                                              const irect&              Position,
                                              ui_win*                   pParent,
                                              s32                       Flags,
                                              void*                     pUserData);
    virtual void        Destroy             ( void );

    virtual void        Render              ( s32 ox=0, s32 oy=0 );

    virtual void        OnAccept         ( ui_win* pWin );
    virtual void        OnCancel           ( ui_win* pWin );
    virtual void        OnUpdate            ( ui_win* pWin, f32 DeltaTime );
#ifdef A51_LOCAL_COOP
    virtual void        OnNavigate          ( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX = FALSE, xbool WrapY = FALSE );
    virtual void        OnPointerDown       ( ui_win* pWin, s32 x, s32 y );
    virtual void        OnDelete         ( ui_win* pWin );
    virtual void        OnPointerUp         ( ui_win* pWin, s32 x, s32 y );
    virtual void        OnPointerMove       ( ui_win* pWin, s32 x, s32 y );
    virtual ui_win*     GetWindowAtXY       ( s32 x, s32 y ) const;         // the lobby is beside the dialog
#ifdef A51_LOCAL_COOP_QA
    xbool               QaLobbyReady        ( void );
#endif
#endif

protected:
    ui_frame*           m_pFrame1;
    ui_button*          m_pButtonNewCampaign;
    ui_button*          m_pButtonResumeCampaign;
    ui_button*          m_pButtonEditProfile; 
    ui_button*          m_pButtonLore;
    ui_button*          m_pButtonSecrets;
    ui_button*          m_pButtonExtras;
#if !defined(CONFIG_RETAIL) || defined(A51_LOCAL_COOP)
    ui_button*          m_pButtonLevelSelect;       
    xbool               m_bCoopLevelSelect;     // level select shown (always in dev builds; co-op only in the play build)
#endif

    dlg_popup*          m_PopUp;
    s32                 m_PopUpResult;

    s32                 m_CurrHL;

    xbool               m_bCheckKeySequence;

#ifdef A51_LOCAL_COOP
    // Splitscreen Co-op layout: New / Resume / Edit Profile / Co-op Settings / Extras, and the
    // Extras page Level Select / Databank / Secrets / Bonus Content / Back.
    enum coop_page { PAGE_MAIN, PAGE_EXTRAS, PAGE_SETTINGS, PAGE_SWAP, PAGE_DIFFICULTY };
    enum { COOP_BUTTONS = 7 };
    xbool               m_bCoopMenu;            // the co-op layout is in use
    coop_page           m_CoopPage;
    ui_button*          m_pCoop[COOP_BUTTONS];  // Co-op Settings, Extras, Level, Databank, Secrets, Bonus, Back
    xbool               m_bLoreLocked;
    xbool               m_bSecretsLocked;
    xbool               m_bResumeLocked;
    ui_button*          m_pCoopFocus;           // the button focused when the page shows
    ui_button*          m_pCoopDifficulty;      // "Difficulty...": opens the Difficulty page (owner 2026-12-04)
    void                CoopDifficultyLabel ( void );
    s32                 CoopDifficultyIndex ( void );   // 0-2 the profile's, 3 Realistic Co-op
    void                CoopChangeDifficulty( s32 Direction );
    coop_settings_page  m_Settings;
    coop_difficulty_page m_Difficulty;          // every difficulty option, same row buttons as m_Settings
    coop_setup_page     m_Setup;
    coop_lobby_panel    m_Lobby;                // Online Co-op: who is there, the host's addresses, chat
    void                CoopShowPage        ( coop_page Page, ui_button* pFocus );
    xbool               CoopAccept          ( ui_win* pWin );
    xbool               CoopBack            ( void );
    void                CoopOpenAt          ( s32 iControl );
    ui_button*          CoopButton          ( s32 Id ) const { return m_pCoop[ Id - IDC_CAMPAIGN_MENU_COOP_SETTINGS ]; }
#ifdef A51_LOCAL_COOP_QA
    void                CoopSelfTest        ( void );
#endif
#endif
};

//==============================================================================
#endif // DLG_CAMPAIGN_MENU_HPP
//==============================================================================
