//==============================================================================
//  
//  dlg_PauseMain.hpp
//  
//==============================================================================

#ifndef DLG_PAUSE_MAIN_HPP
#define DLG_PAUSE_MAIN_HPP

//==============================================================================
//  INCLUDES
//==============================================================================

#include "UI/ui_dialog.hpp"
#include "UI/ui_frame.hpp"
#include "UI/ui_text.hpp"
#include "UI/ui_combo.hpp"

#include "dlg_PopUp.hpp"
#include "CoopSetupPage.hpp"

//==============================================================================
//  DEFINES
//==============================================================================

enum pause_main_controls
{
    IDC_PAUSE_MENU_RESUME,
    IDC_PAUSE_MENU_QUIT,
    IDC_PAUSE_MENU_OPTIONS,
    IDC_PAUSE_MENU_SETTINGS,
    IDC_PAUSE_MENU_INVERTY,
    IDC_PAUSE_MENU_ZONE,  
    IDC_PAUSE_MENU_LEVEL,     
    IDC_PAUSE_MENU_CHANGE,    
    IDC_PAUSE_MENU_BUILDDATE, 
    IDC_PAUSE_MENU_VIBRATION,
    IDC_PAUSE_MENU_COOP_SWAP,       // local co-op: swap the controllers
    IDC_PAUSE_MENU_COOP_BODY1,      // local co-op: player 1's body
    IDC_PAUSE_MENU_COOP_BODY2,      // local co-op: player 2's body
    IDC_PAUSE_MENU_COOP_BODY3,      // local co-op: player 3's body (3-4 players)
    IDC_PAUSE_MENU_COOP_BODY4,      // local co-op: player 4's body (4 players)
    IDC_PAUSE_MENU_COOP_OPEN,       // local co-op: "Splitscreen Co-op" (opens the co-op page)
    IDC_PAUSE_MENU_COOP_BACK,       // local co-op: back to the main page
    IDC_PAUSE_MENU_SETUP_KBM,       // local co-op, "Controllers Swap" page: pair/unpair keyboard and mouse
    IDC_PAUSE_MENU_SETUP_PLAYERS,   //   players (shown, fixed in game)
    IDC_PAUSE_MENU_SETUP_DONE,      //   done (applies at once)
    IDC_PAUSE_MENU_SETUP_BACK,      //   back
    IDC_PAUSE_MENU_COOP_LEAVE,      // local co-op page: "Leave game" (players 2-4, drop-out)
};

#ifndef CONFIG_RETAIL
#define DISPLAY_DEBUG_INFO
#endif

//==============================================================================
//  dlg_pause_main
//==============================================================================

extern void     dlg_pause_main_register  ( ui_manager* pManager );
extern ui_win*  dlg_pause_main_factory   ( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData );

class ui_button;

class dlg_pause_main : public ui_dialog
{
public:
                        dlg_pause_main       ( void );
    virtual            ~dlg_pause_main       ( void );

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
    virtual void        OnPointerUp         ( ui_win* pWin, s32 x, s32 y );
    virtual void        OnPointerMove       ( ui_win* pWin, s32 x, s32 y );
#endif

protected:
    ui_frame*           m_pFrame1;
    ui_button*          m_pButtonResume;
    ui_button*          m_pButtonQuit;
    ui_button*          m_pButtonOptions;
    ui_button*          m_pButtonSettings;
    s32                 m_CurrHL;
    ui_button*          m_pButtonInvert;
    ui_button*          m_pButtonVibration;
    ui_button*          m_pButtonCoop[5];       // controllers, body 1-4 (NULL when not co-op / no such player)
    ui_button*          m_pButtonCoopOpen;      // "Splitscreen Co-op" on the main page
    ui_button*          m_pButtonCoopBack;      // "Back" on the co-op page
    ui_button*          m_pButtonCoopLeave;     // "Leave game" on the co-op page (the pausing player, 2-4)
    xbool               m_bCoopPage;            // the co-op page is showing
    xbool               m_bMutePage;            // Online Co-op: the page with the voice mute buttons is showing
    ui_button*          m_pButtonMute[3];       // one for each of the other players (names from the voice chat)
    void                MuteShowPage        ( xbool bShow );
    void                MuteUpdateLabels    ( void );
    void                CoopShowPage        ( xbool bCoopPage );
    void                CoopUpdateLabels    ( void );
    void                CoopOnAccept        ( s32 Row );
    void                CoopRenderPortrait  ( void );
    s32                 m_CoopPortrait[16];     // avatar portraits (multiplayer avatar select pictures)
#ifdef A51_LOCAL_COOP
    coop_setup_page     m_Setup;                // "Controllers Swap": the players and controllers page, in game
    void                SetupShowPage       ( xbool bShow );
#endif

#if defined(DISPLAY_DEBUG_INFO)
    ui_text*            m_pInvertYText;
    ui_text*            m_pZoneText;
    ui_text*            m_pLevelText;
#endif
    ui_text*            m_pChangeText;
    ui_text*            m_pBuildText;

    dlg_popup*          m_PopUp;
    s32                 m_PopUpResult;

};

//==============================================================================
#endif // DLG_PAUSE_MAIN_HPP
//==============================================================================
