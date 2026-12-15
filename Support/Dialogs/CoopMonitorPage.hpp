//==============================================================================
//
//  CoopMonitorPage.hpp
//
//  Local co-op (A51_LOCAL_COOP): the Monitors page of Co-op Settings (owner 2026-12-15,
//  "like Nucleus Co-op").  Shows the desktop's monitors at their real sizes and places,
//  how many are used, each one's layout, and which player plays on which part.  Players
//  are dragged with the mouse or moved with LB / RB on their own controller.  Done saves
//  (a51_coop_monitors.cfg) and applies; B leaves without changes.  The host dialog owns
//  the row buttons and forwards accept, left/right, updates, rendering and the mouse.
//
//==============================================================================

#ifndef COOP_MONITOR_PAGE_HPP
#define COOP_MONITOR_PAGE_HPP

#ifdef A51_LOCAL_COOP

#include "x_types.hpp"
#include "x_math.hpp"
#include "CoopMonitors.hpp"

class ui_button;

class coop_monitor_page
{
public:
    enum
    {
        ROW_COUNT = 0,      // Monitors used: 1 (off) .. all
        ROW_SELECT,         // Edit: Monitor N
        ROW_LAYOUT,         // that monitor's layout
        ROW_REFRESH,        // match the refresh rates or not
        ROW_AUTO,           // place the players automatically
        ROW_DONE,
        ROWS
    };
    enum result { RESULT_NONE, RESULT_CHANGED, RESULT_DONE };

                coop_monitor_page   ( void );

    void        Init                ( ui_button* const pRows[ROWS] );
    void        Show                ( xbool bShow );
    xbool       IsShown             ( void ) const { return m_bShow; }
    s32         FocusedRow          ( void ) const;
    ui_button*  RowButton           ( s32 Row ) const { return m_pRow[Row]; }
    void        SetDialogRect       ( const irect& Rect ) { m_Dialog = Rect; }

    // A (+1) or left/right (-1/+1) on a row.
    result      Change              ( s32 Row, s32 Direction );
    void        Update              ( f32 DeltaTime );
    void        Render              ( void );
    xbool       PointerDown         ( s32 x, s32 y );
    xbool       PointerMove         ( s32 x, s32 y );
    xbool       PointerUp           ( s32 x, s32 y );

    // The page's state and steps (public for the test self-check).
    void        UpdateLabels        ( void );
    void        SetUsedCount        ( s32 Count );
    void        MovePlayer          ( s32 Player, s32 Direction );
    void        PutPlayer           ( s32 Player, s32 Monitor, s32 Slot );
    s32         Players             ( void ) const { return m_Players; }

    coop_monitor_setup  m_Edit;         // the setup being changed (saved by Done)
    s32                 m_Selected;     // the monitor edited by the Layout row

protected:
    irect       MonitorBox          ( s32 Monitor ) const;     // UI coordinates
    irect       SlotBox             ( s32 Monitor, s32 Slot ) const;
    irect       PlayerBox           ( s32 Player ) const;
    void        RenderHelp          ( void );

    ui_button*  m_pRow[ROWS];
    xbool       m_bShow;
    irect       m_Dialog;
    s32         m_Players;              // players of the co-op game (2 to 4)
    f32         m_Flash[COOP_MON_PLAYERS];
    s32         m_Shoulder[COOP_MON_PLAYERS];   // last LB/RB of each player's pad (edges)
    s32         m_Drag;                 // player + 1 dragged with the mouse (0 = none)
    s32         m_DragX, m_DragY;
};

#endif // A51_LOCAL_COOP
#endif // COOP_MONITOR_PAGE_HPP
