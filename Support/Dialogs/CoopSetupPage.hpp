//==============================================================================
//
//  CoopSetupPage.hpp
//
//  Local co-op (A51_LOCAL_COOP): the players and controllers page, shared by the
//  main menu (before the co-op menus, and from Co-op Settings) and the pause menu
//  ("Controllers Swap", in game).  The host dialog owns the four buttons and
//  forwards updates, rendering, accept and the mouse to this object.
//
//==============================================================================

#ifndef COOP_SETUP_PAGE_HPP
#define COOP_SETUP_PAGE_HPP

#ifdef A51_LOCAL_COOP

#include "x_types.hpp"
#include "x_math.hpp"
#include "x_string.hpp"
#include "x_color.hpp"

class ui_button;

class coop_setup_page
{
public:
    // An input is 0 = none, 1 = keyboard and mouse, 2 + p = gamepad p.
    enum { ROWS = 4, MAX_INPUTS = 5 };
    enum { ROW_KBM, ROW_PLAYERS, ROW_DONE, ROW_BACK };
    enum result { RESULT_NONE, RESULT_DONE, RESULT_BACK };

                coop_setup_page     ( void );

    void        Init                ( ui_button* pKbm, ui_button* pPlayers, ui_button* pDone, ui_button* pBack );
    // bFromSettings: "Done" instead of "Start".  bInGame: the player count is fixed and
    // "Done" applies the inputs to the running game at once.
    void        Show                ( xbool bShow, xbool bFromSettings, xbool bInGame );
    xbool       IsShown             ( void ) const { return m_bShow; }
    xbool       IsFromSettings      ( void ) const { return m_bFromSettings; }
    s32         FocusedRow          ( void ) const;
    ui_button*  RowButton           ( s32 Row ) const { return m_pRow[Row]; }

    void        SetMaxPlayers       ( s32 Max )              { m_MaxPlayers = Max; }     // before Show
    void        SetDialogRect       ( const irect& Rect ) { m_Dialog = Rect; }
    void        Update              ( f32 DeltaTime );
    void        Render              ( void );
    result      Accept              ( s32 Row );
    xbool       PointerDown         ( s32 x, s32 y );
    xbool       PointerMove         ( s32 x, s32 y );
    xbool       PointerUp           ( s32 x, s32 y );

    // The page's state and steps (public for the test self-check).
    void        Load                ( void );
    void        Save                ( void );
    void        UpdateLabels        ( void );
    xbool       InputPresent        ( s32 Input ) const;
    s32         DeviceOf            ( s32 Input ) const;
    void        MoveInput           ( s32 Input, s32 Direction );
    void        Assign              ( s32 Input, s32 Player );
    void        SetKbm              ( xbool bOn );
    xbool       KbmPlays            ( void ) const;     // paired and on a player

    s32         m_Players;              // 2 to 4
    xbool       m_bKbm;                 // keyboard and mouse are paired as an input of their own
    s32         m_Assign[4];            // the input of each player (0 = none)

protected:
    irect       PartRect            ( s32 Player ) const;
    irect       IconRect            ( s32 Input ) const;
    void        RenderHelp          ( void );

    ui_button*  m_pRow[ROWS];
    xbool       m_bShow;
    xbool       m_bFromSettings;
    xbool       m_bInGame;
    s32         m_MaxPlayers;           // Online Co-op, joining: 3
    irect       m_Dialog;               // the host dialog's position (UI coordinates)
    f32         m_Flash[MAX_INPUTS];
    s32         m_StickDir[MAX_INPUTS]; // last left/right of each gamepad (edges)
    s32         m_Drag;                 // input being dragged with the mouse (0 = none)
    s32         m_DragX, m_DragY;
    enum { MAX_HELP = 8 };
    s32         m_HelpKey;              // what the help below was made for
    s32         m_nHelp;
    xstring     m_HelpText[MAX_HELP];
    xcolor      m_HelpColor[MAX_HELP];
    s32         m_HelpLines[MAX_HELP];
    f32         m_Message;              // seconds left of "every player needs an input"
};

#endif // A51_LOCAL_COOP
#endif // COOP_SETUP_PAGE_HPP
