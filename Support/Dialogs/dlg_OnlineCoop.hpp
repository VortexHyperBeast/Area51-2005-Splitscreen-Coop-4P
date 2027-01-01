//==============================================================================
//  dlg_OnlineCoop.hpp - Online Co-op: Host, or Join a host on this network (a home network or a
//  virtual one such as Radmin VPN), found by itself or by typing his IP address.
//==============================================================================

#ifndef DLG_ONLINE_COOP_HPP
#define DLG_ONLINE_COOP_HPP

#include "Configuration/GameConfig.hpp"
#include "UI/ui_dialog.hpp"
#include "NetworkMgr/Match/MatchMgr.hpp"
#include "CoopSetupPage.hpp"
#include "CoopLobbyPanel.hpp"

class ui_button;
class ui_edit;
class ui_text;

extern void    dlg_online_coop_register( ui_manager* pManager );
extern ui_win* dlg_online_coop_factory ( s32 UserID, ui_manager* pManager, ui_manager::dialog_tem* pDialogTem, const irect& Position, ui_win* pParent, s32 Flags, void* pUserData );

class dlg_online_coop : public ui_dialog
{
public:
                        dlg_online_coop       ( void );
    virtual            ~dlg_online_coop       ( void );
    virtual xbool       Create                ( s32                       UserID,
                                                ui_manager*               pManager,
                                                ui_manager::dialog_tem*   pDialogTem,
                                                const irect&              Position,
                                                ui_win*                   pParent,
                                                s32                       Flags,
                                                void*                     pUserData );
    virtual void        Render                ( s32 ox=0, s32 oy=0 );
    virtual void        OnAccept              ( ui_win* pWin );
    virtual void        OnCancel              ( ui_win* pWin );
    virtual void        OnUpdate              ( ui_win* pWin, f32 DeltaTime );
    virtual void        OnNavigate            ( ui_win* pWin, ui_navigation Code, s32 Presses, s32 Repeats, xbool WrapX = FALSE, xbool WrapY = FALSE );
    virtual void        OnPointerDown         ( ui_win* pWin, s32 x, s32 y );
    virtual void        OnDelete         ( ui_win* pWin );
    virtual void        OnPointerMove         ( ui_win* pWin, s32 x, s32 y );
    virtual void        OnPointerUp           ( ui_win* pWin, s32 x, s32 y );
    virtual ui_win*     GetWindowAtXY         ( s32 x, s32 y ) const;       // the lobby is beside the dialog

    xbool               IsHosting             ( void ) const { return m_bHosting; }

    //  The game is over.  The host opens his lobby again, and the others wait there for him; also
    //  after a lost connection.  FALSE: nothing to go back to (a game that ended at once).
    static xbool        ReturnAfterGame       ( exit_reason Reason );

private:
    enum { MAX_FOUND = 4 };

    void                ShowPage              ( xbool bJoin );
    void                ShowControl           ( s32 ID, xbool bShow );
    void                ShowVoicePage         ( xbool bShow );
    void                UpdateVoiceLabels     ( void );
    void                VoiceAccept           ( s32 ID );
    void                UpdateFound           ( void );
    void                JoinFound             ( s32 Index );
    void                Connect               ( void );
    void                ConnectResult         ( match_result Result );
    void                Done                  ( void );
    void                SaveAddress           ( void );
    void                UpdateSplitLabel      ( void );
    void                UpdateNameLabel       ( void );
    void                EditName              ( void );
    void                Choose                ( s32 What );
    void                SetupAccept           ( s32 Row );
    void                SetText               ( ui_text* pText, const char* pString );      // broken to fit the menu
    void                ComeBack              ( void );
    void                EnterLobby            ( const server_info& Host );
    void                LeaveLobby            ( const char* pWhy );
    void                UpdateLobby           ( void );

    ui_edit*            m_pAddress;
    ui_text*            m_pInfo;
    ui_text*            m_pStatus;
    server_info         m_Found[MAX_FOUND];
    s32                 m_FoundBuild[MAX_FOUND];    // the version of the mod there
    s32                 m_nFound;
    xbool               m_bJoinPage;
    xbool               m_bVoicePage;
    xbool               m_bSplit;               // more than one player on this PC
    s32                 m_nLocal;               // how many (from the controllers page)
    s32                 m_SetupFor;             // Host or Join, while the controllers page is shown
    coop_setup_page     m_Setup;
    coop_lobby_panel    m_Lobby;
    xbool               m_bLobbyPage;           // joined, waiting for the host
    server_info         m_Target;               // that host
    s32                 m_QaStep;
    xbool               m_bNaming;              // the keyboard for the name is open
    xbool               m_bNameDone;
    xbool               m_bNameOk;
    xwstring            m_Name;
    xbool               m_bHosting;
    xbool               m_bResolving;
    f32                 m_SearchTime;
    f32                 m_QaTime;
};

#endif // DLG_ONLINE_COOP_HPP
