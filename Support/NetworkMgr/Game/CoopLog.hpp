//==============================================================================
//
//  CoopLog.hpp
//
//  Online Co-op: what happened, in a51_online.log next to the game, also in the version people play.
//  Who joined and left, how long each PC loaded, movies and cutscenes, where everybody is, how the
//  connection was.  Players are numbers: no names, no addresses, no chat.
//
//==============================================================================

#ifndef COOP_LOG_HPP
#define COOP_LOG_HPP

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

namespace coop_log
{
    void    Line    ( const char* pFormat, ... );
};

#endif
#endif
