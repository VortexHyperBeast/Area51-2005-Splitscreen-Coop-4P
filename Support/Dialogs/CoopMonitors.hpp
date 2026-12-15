//==============================================================================
//
//  CoopMonitors.hpp
//
//  Local co-op (A51_LOCAL_COOP): split-screen over several monitors (owner 2026-12-15,
//  "like Nucleus Co-op").  One borderless game window spans the monitors in use; each
//  monitor has a layout (full, 2 side by side, 2 stacked, 3, 4) and each player is put
//  on a part ("slot") of a monitor.  Menus and cutscenes show on player 1's monitor.
//  Optional: while the window spans, the monitors run at the highest refresh rate they
//  all have (Windows, temporary; put back when the span ends or the game exits).
//
//  Kept in a51_coop_monitors.cfg next to the game:
//      enabled=0/1             use several monitors in Splitscreen Co-op
//      match_refresh=0/1       match the refresh rates (default 1)
//      monitor=X,Y,W,H,layout  one line per monitor (found again by its desktop place)
//      player=N,X,Y,slot       player N (1-4) on the monitor at X,Y, part slot
//
//==============================================================================

#ifndef COOP_MONITORS_HPP
#define COOP_MONITORS_HPP

#ifdef A51_LOCAL_COOP

#include "x_types.hpp"
#include "x_math.hpp"

enum coop_monitor_layout
{
    COOP_MON_OFF = 0,       // not used
    COOP_MON_FULL,          // one player
    COOP_MON_SIDE,          // 2 side by side
    COOP_MON_STACK,         // 2 stacked (top / bottom)
    COOP_MON_THREE,         // 3: one on top, two below
    COOP_MON_QUAD,          // 4: quarters
    COOP_MON_LAYOUTS
};

const s32 COOP_MON_MAX       = 8;
const s32 COOP_MON_MAX_SLOTS = 4;
const s32 COOP_MON_PLAYERS   = 4;

struct coop_monitor
{
    s32     X, Y, W, H;     // desktop pixels
    s32     RefreshHz;
    xbool   bPrimary;
    char    Name[48];
    s32     Layout;         // coop_monitor_layout
};

struct coop_monitor_setup
{
    s32             nMonitors;                      // found on the desktop, left to right
    coop_monitor    Monitors[COOP_MON_MAX];
    xbool           bEnabled;
    xbool           bMatchRefresh;
    s32             PlayerMonitor[COOP_MON_PLAYERS];    // chosen monitor (-1: automatic)
    s32             PlayerSlot   [COOP_MON_PLAYERS];
};

//  The setup: the monitors found now with the saved layouts.  Load finds the monitors again.
coop_monitor_setup& CoopMonitors_Setup      ( void );
void        CoopMonitors_Load               ( void );
void        CoopMonitors_Save               ( void );       // writes the file and applies it

const char* CoopMonitors_LayoutName         ( s32 Layout );
s32         CoopMonitors_LayoutSlots        ( s32 Layout );
//  Part Slot of a monitor with Layout, inside the rectangle R (any coordinates).
irect       CoopMonitors_SlotRect           ( const irect& R, s32 Layout, s32 Slot );
s32         CoopMonitors_UsedCount          ( const coop_monitor_setup& Setup );
s32         CoopMonitors_SlotCount          ( const coop_monitor_setup& Setup );
//  Where each of nPlayers players plays: the chosen part if it is free, else the next free
//  part (monitors left to right).  FALSE when there are fewer parts than players.
xbool       CoopMonitors_Place              ( const coop_monitor_setup& Setup, s32 nPlayers,
                                              s32* pMonitor, s32* pSlot );

//  Once a frame (game loop): spans the window over the monitors in use while Splitscreen
//  Co-op is on and several monitors are chosen; back to the normal window otherwise.
void        CoopMonitors_Update             ( void );
xbool       CoopMonitors_IsActive           ( void );
s32         CoopMonitors_MatchedHz          ( void );       // the matched rate, 0 = none
//  Player's view (0-based) of nPlayers, in window pixels (XRes x YRes).  FALSE: not active.
//  pMonitor (optional): the whole monitor of that view, in window pixels.
xbool       CoopMonitors_ViewRect           ( s32 Player, s32 nPlayers, s32 XRes, s32 YRes, irect& Rect,
                                              irect* pMonitor = NULL );
//  Player 1's monitor in window pixels (menus, cutscenes, a single view).
xbool       CoopMonitors_MainRect           ( s32 XRes, s32 YRes, irect& Rect );
//  The parts of the window no view of nViews uses (black): up to Max rectangles.
s32         CoopMonitors_UnusedRects        ( s32 nViews, s32 XRes, s32 YRes, irect* pRects, s32 Max );

#endif // A51_LOCAL_COOP
#endif // COOP_MONITORS_HPP
