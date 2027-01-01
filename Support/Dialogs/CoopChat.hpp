//==============================================================================
//
//  CoopChat.hpp
//
//  Online Co-op: writing to each other during a level (owner 2027-01-01).  Enter opens a bar, Enter
//  sends, Escape closes it.  The game goes on; while somebody writes, the keyboard and mouse do
//  nothing else, the controllers of a splitscreen PC are not touched.  New messages are shown for some
//  seconds.  Transport: coop_world.  The lobby has its own chat (CoopLobbyPanel.cpp).
//
//==============================================================================

#ifndef COOP_CHAT_HPP
#define COOP_CHAT_HPP

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include "x_types.hpp"
#include "x_math.hpp"

class input_snapshot;

namespace coop_chat
{
    // Once a frame, before anything else sees the input.  TRUE: keyboard and mouse belong to the chat.
    xbool   Update      ( const input_snapshot& Snapshot, f32 DeltaTime, xbool bInLevel );
    xbool   IsWriting   ( void );

    void    Add         ( const char* pName, const char* pText );       // from another PC
    void    Clear       ( void );                                       // a new game

    // In the HUD of one view.  Area: between its margins.  Shown once per screen: in the view of the
    // player with the keyboard.
    void    Render      ( const rect& Area, s32 LocalPlayer, xbool bOneView );
#ifdef A51_LOCAL_COOP_QA
    void    QaType      ( const char* pText );                          // TEST ONLY: one key a frame
#endif
}

#endif
#endif // COOP_CHAT_HPP
