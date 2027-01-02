//==============================================================================
//
//  CoopMovie.hpp
//
//  Co-op (splitscreen and online): the big movies before and after a chapter.  They end early only
//  when every player has pressed A or Space (owner 2027-01-02); the scenes inside a level play as in
//  the original game.  Online the host counts (CoopLobby.cpp carries it), and the PCs that wait in
//  the lobby see the first movie together with him.
//
//==============================================================================

#ifndef COOP_MOVIE_HPP
#define COOP_MOVIE_HPP

#include "x_types.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

namespace coop_movie
{
    s32         IdOfFile    ( const char* pFile );      // 1 to 4; 0: none of the campaign's
    const char* NameOfId    ( s32 Id );
    s32         MapOfId     ( s32 Id );                 // the level it belongs to, or -1

    void        Together    ( xbool bTogether );        // for the next one: the campaign plays it, not the Extras menu
    void        Begin       ( const char* pFile );
    xbool       IsOn        ( void );                   // everybody has to press
    xbool       Update      ( xbool bPresses );         // once a frame.  TRUE: all have pressed
    void        Render      ( void );                   // the line at the bottom right
    void        End         ( void );

    void        RenderHold  ( void );                   // in a level: "Waiting for the other players"
}

#endif
#endif // COOP_MOVIE_HPP
