//==============================================================================
//
//  CoopSkip.hpp
//
//  Co-op (splitscreen and online): skipping a cutscene inside a level (owner 2027-01-01).  When every
//  player who can has pressed A or Space, the scene is fast-forwarded behind a black picture: the
//  world goes on in many small steps per frame, so all scripts run exactly as when it is watched.
//  Online the host counts the votes and every PC fast-forwards its own scene.
//
//==============================================================================

#ifndef COOP_SKIP_HPP
#define COOP_SKIP_HPP

#include "x_types.hpp"
#include "x_math.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

class input_snapshot;

namespace coop_skip
{
    void    Update      ( const input_snapshot& Snapshot, xbool bInLevel );     // once a frame
    xbool   IsSkipping  ( void );               // sounds are cut short and silent
    xbool   NextStep    ( void );               // after the frame's own step: TRUE = another one
    xbool   InStep      ( void );               // inside such a step: its seconds are not real ones

    void    Voted       ( s32 Slot );                               // host: a player on another PC
    void    FromHost    ( s32 nVotes, s32 nNeeded, xbool bGo );     // client

    void    Cover       ( const irect& Viewport );                  // the black picture (screen space)
    void    Render      ( const rect& Area );                       // the line at the bottom right (HUD space)

    void    RenderHold  ( void );               // "Waiting for the other players"
}

#endif
#endif // COOP_SKIP_HPP
