//==============================================================================
//
//  CoopLobby.hpp
//
//  Online Co-op: who is there before the game starts.  The host is in his campaign menu, the
//  others wait; everyone sees everyone, chooses a body and can write.  Runs on the game's own
//  socket and port (own packets, told apart by their first four bytes).  No user interface here,
//  see Dialogs/CoopLobbyPanel.cpp.
//
//==============================================================================

#ifndef COOP_LOBBY_HPP
#define COOP_LOBBY_HPP

#ifdef A51_LOCAL_COOP

#include "x_types.hpp"
#include "e_Network.hpp"

struct server_info;

namespace coop_lobby
{
    enum { MAX_PLAYERS = 4, NAME_LENGTH = 20, TEXT_LENGTH = 72, MAX_LINES = 8 };
    enum link
    {
        LINK_NONE,              // no lobby
        LINK_HOST,              // this PC's own
        LINK_ASKING,            // no answer yet
        LINK_IN,
        LINK_FULL,              // not enough free places (asks on)
        LINK_CLOSED,            // the host closed it
        LINK_LOST,              // the host is silent
        LINK_VERSION,           // the host has another version of the mod
    };
    enum phase { PHASE_MENU, PHASE_STARTING, PHASE_INGAME };

    struct player
    {
        char    Name[NAME_LENGTH];
        s32     Skin;           // 0 to 11
        s32     Local;          // the how manieth on his PC
        xbool   bMine;          // plays on this PC
        xbool   bHost;
    };
    struct line
    {
        u32     Id;
        xbool   bNote;          // "... joined"
        char    Name[NAME_LENGTH];
        char    Text[TEXT_LENGTH];
    };

    void            Host            ( s32 nLocal );
    void            Join            ( const net_address& Host, s32 nLocal );
    void            Stop            ( void );
    void            Update          ( f32 DeltaTime );
    xbool           Receive         ( const net_address& Remote, const void* pData, s32 Length );

    link            Link            ( void );
    phase           HostPhase       ( void );
    const char*     VersionText     ( void );           // LINK_VERSION, for the player
    const char*     VersionText     ( s32 HostBuild );
    s32             Build           ( void );           // of the mod on this PC
    void            PutBuild        ( server_info& Info );      // in the answer to a PC that searches for games
    s32             TakeBuild       ( server_info& Info );      // out again; -1: a version that does not say it
    f32             Silence         ( void );           // seconds since the host's last answer
    u32             Revision        ( void );           // changes with everything below
    s32             PlayerCount     ( void );
    const player&   Player          ( s32 Index );
    s32             LineCount       ( void );
    const line&     Line            ( s32 Index );      // oldest first

    // This PC's name for the others, 1 to 15 characters (online_name in a51_coop.cfg, else the
    // computer's name), and that of each player of a PC with several.
    const char*     MyName          ( void );
    void            SetMyName       ( const char* pText );
    const char*     PlayerName      ( s32 Local, s32 nLocal );

    void            Say             ( const char* pText );
    s32             LocalCount      ( void );
    s32             Skin            ( s32 Local );
    void            SetSkin         ( s32 Local, s32 Skin );

    // The big movies (Dialogs/CoopMovie.cpp): every PC tells the host how many of its players have
    // pressed, he adds them up.  Who is silent, gone or not there after 15 s holds nobody up.
    void            MovieBegin      ( s32 Id, s32 nPlayers );
    xbool           MovieCount      ( s32 nHere, s32& nVotes, s32& nNeeded );   // every frame.  TRUE: all want to go on
    void            MovieEnd        ( xbool bSkipped );
    s32             HostMovie       ( void );           // in the lobby: the host's has just begun (told once), or 0

    // This PC's addresses for the partners to type, named after their network.
    struct address
    {
        char    Label[32];      // "Home network", "Radmin VPN", ...
        char    IP[20];
    };
    s32             Addresses       ( address* pList, s32 Max );
#ifdef A51_LOCAL_COOP_QA
    xbool           SelfTest        ( void );
#endif
}

#endif // A51_LOCAL_COOP
#endif // COOP_LOBBY_HPP
