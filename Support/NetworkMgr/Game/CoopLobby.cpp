//==============================================================================
//
//  CoopLobby.cpp - see CoopLobby.hpp
//
//    HELLO  joining PC -> host, twice a second: who plays there, their bodies, his next chat line
//    STATE  host -> joining PC, as the answer and on every change: everyone, the last lines, and
//           whether the game has begun
//    WATCH  joining PC -> host, four times a second while a big movie plays: how many have pressed
//    TALLY  host -> joining PC, as the answer: all votes, and whether it is over
//    BYE    joining PC leaves;  CLOSED  the host leaves
//  Everything is repeated until it has arrived, so a lost packet does no harm.
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopLobby.hpp"
#include "CoopLog.hpp"

#ifdef A51_LOCAL_COOP

#include <stdlib.h>
#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Connection/GameServer.hpp"
#include "NetworkMgr/Game/GameMgr.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Match/MatchPacket.hpp"
#include "Dialogs/CoopChat.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

using namespace coop_lobby;

namespace
{
    const u32 MAGIC          = 0x4135314B;      // "A51K"
    const s32 VERSION        = 2;
#if defined(A51_COOP_BUILD)
    const s32 BUILD          = A51_COOP_BUILD;  // all PCs need the same one
#else
    const s32 BUILD          = 0;
#endif
    const s32 PACKET_SIZE    = 1300;
    const f32 INTERVAL       = 0.5f;
    const f32 MEMBER_TIMEOUT = 15.0f;
    const f32 HOST_TIMEOUT   = 90.0f;           // he may be loading a level
    enum { HELLO = 1, STATE, BYE, CLOSED, WATCH, TALLY };
    enum { MAX_MEMBERS = 3, MAX_OUTBOX = 4 };

    struct member                               // host: another PC
    {
        xbool       bUsed;
        net_address Address;
        u32         Token;
        s32         nLocal;
        s32         Skin[MAX_PLAYERS];
        char        Name[NAME_LENGTH];
        u32         Heard;                      // his last chat line that arrived
        f32         Silence;
    };

    link        s_LinkNow = LINK_NONE;
    phase       s_Phase   = PHASE_MENU;
    u32         s_Revision = 1;
    player      s_Players[MAX_PLAYERS];
    s32         s_nPlayers = 0;
    line        s_Lines[MAX_LINES];
    s32         s_nLines = 0;
    u32         s_LineId = 0;
    s32         s_nLocal = 1;
    s32         s_Skin[MAX_PLAYERS] = { 0, 1, 2, 3 };
    char        s_Name[NAME_LENGTH];
    member      s_Members[MAX_MEMBERS];
    net_address s_Host;
    u32         s_Token    = 0;
    char        s_Outbox[MAX_OUTBOX][TEXT_LENGTH];
    s32         s_nOutbox  = 0;
    u32         s_Said     = 0;                 // number of the first line in the outbox
    f32         s_Silence  = 0.0f;
    f32         s_NextSend = 0.0f;
    u32         s_SentRevision = 0;
    s32         s_HostBuild = 0;

    // the big movies
    const f64 WATCH_EVERY   = 0.25;
    const f64 WATCH_SILENCE = 3.0;
    const f64 WATCH_ALONE   = 6.0;              // joining PC: no answer for so long, the own players decide
    const f64 WATCH_ARRIVE  = 15.0;             // the others may begin so much later
    const f64 WATCH_LATE    = 60.0;             // "it was skipped" is an answer for so long
    struct watcher { net_address Address; s32 Movie, nPlayers, nVotes; f64 At; };
    watcher     s_Watchers[MAX_MEMBERS];
    s32         s_Movie = 0, s_MoviePlayers = 0, s_MovieVotes = 0;
    f64         s_MovieFrom = -1000.0;
    s32         s_LastMovie = 0;
    xbool       s_bLastSkipped = FALSE;
    f64         s_LastMovieAt = -1000.0;
    f64         s_WatchNext = 0.0;
    struct { s32 Movie, nVotes, nNeeded; xbool bGo; f64 At; } s_Tally = { 0, 0, 0, FALSE, -1000.0 };
    s32         s_HostMovie = 0;                // joining PC in the lobby
    xbool       s_bHostMovieTold = FALSE;
}

//==============================================================================

//  Only plain characters: the text comes from another PC.
static void Clean( char* pOut, const char* pText, s32 Size )
{
    s32 n = 0;
    for( ; pText && pText[n] && (n < Size - 1); n++ )
        pOut[n] = ((pText[n] >= 32) && (pText[n] < 127)) ? pText[n] : '?';
    pOut[n] = 0;
}

static void WriteText( match_packet& P, const char* pText )
{
    const s32 n = x_strlen( pText );
    P.Write( n, 1 );
    for( s32 i = 0; i < n; i++ )
        P.Write( (byte)pText[i], 1 );
}

static void ReadText( match_packet& P, char* pOut, s32 Size )
{
    char      Raw[256];
    const s32 n = (s32)P.Read( 1 );
    for( s32 i = 0; i < n; i++ )
        Raw[i] = (char)P.Read( 1 );
    Raw[P.IsValid() ? n : 0] = 0;
    Clean( pOut, Raw, Size );
}

static s32 ReadSkin( match_packet& P )
{
    const s32 Skin = (s32)P.Read( 1 );
    return IN_RANGE( 0, Skin, 15 ) ? Skin : 0;         // 12-15: HD Hazmat 1-4
}

static void Begin( match_packet& P, s32 Type )
{
    P.Write( MAGIC, 4 );
    P.Write( VERSION, 1 );
    P.Write( BUILD, 2 );
    P.Write( Type, 1 );
}

static void Send( const net_address& To, const byte* pData, const match_packet& P )
{
    net_socket& Socket = g_NetworkMgr.GetSocket();
    if( P.IsValid() && !Socket.IsEmpty() && !To.IsEmpty() )
        Socket.Send( To, pData, P.GetLength() );
}

static void SendShort( const net_address& To, s32 Type, u32 Token )
{
    byte         Data[16];
    match_packet P( Data, sizeof(Data) );
    Begin( P, Type );
    P.Write( Token, 4 );
    for( s32 i = 0; i < 3; i++ )                // not answered: a few times
        Send( To, Data, P );
}

static void AddLine( const char* pName, const char* pText, xbool bNote )
{
    if( s_nLines == MAX_LINES )
    {
        for( s32 i = 1; i < MAX_LINES; i++ )
            s_Lines[i - 1] = s_Lines[i];
        s_nLines--;
    }
    line& L = s_Lines[s_nLines++];
    L.Id    = ++s_LineId;
    L.bNote = bNote;
    Clean( L.Name, pName, sizeof(L.Name) );
    Clean( L.Text, pText, sizeof(L.Text) );
    s_Revision++;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online lobby line %d: %s: %s", (int)L.Id, L.Name, L.Text );
#endif
}

static void AddPlayers( const char* pName, s32 nLocal, const s32* pSkin, xbool bMine, xbool bHost )
{
    for( s32 i = 0; (i < nLocal) && (s_nPlayers < MAX_PLAYERS); i++ )
    {
        player& P = s_Players[s_nPlayers++];
        if( nLocal > 1 )
            x_sprintf( P.Name, "%.11s (%d)", pName, (int)(i + 1) );
        else
            x_strcpy( P.Name, pName );
        P.Skin  = pSkin[i];
        P.Local = i;
        P.bMine = bMine;
        P.bHost = bHost;
    }
}

//  Host: the list everyone sees.
static void BuildPlayers( void )
{
    s_nPlayers = 0;
    AddPlayers( s_Name, s_nLocal, s_Skin, TRUE, TRUE );
    for( s32 i = 0; i < MAX_MEMBERS; i++ )
        if( s_Members[i].bUsed )
            AddPlayers( s_Members[i].Name, s_Members[i].nLocal, s_Members[i].Skin, FALSE, FALSE );
    s_Revision++;
}

static void Reset( s32 nLocal )
{
#ifndef X_EDITOR
    coop_chat::Clear();
#endif
    s_Phase    = PHASE_MENU;
    s_nPlayers = s_nLines = s_nOutbox = 0;
    s_LineId   = s_Said = 0;
    s_Silence  = s_NextSend = 0.0f;
    s_nLocal   = MAX( 1, MIN( nLocal, (s32)MAX_PLAYERS ) );
    x_memset( s_Members, 0, sizeof(s_Members) );
    s_Host.Clear();
    x_memset( s_Watchers, 0, sizeof(s_Watchers) );
    s_Movie = s_LastMovie = s_HostMovie = 0;
    s_Tally.At = -1000.0;
    x_strcpy( s_Name, MyName() );
    s_Revision++;
}

const char* coop_lobby::MyName( void )
{
    static char s_Mine[16];
    char        Line[128] = "";
    s_Mine[0] = 0;
    FILE* pFile = fopen( LOCAL_COOP_CONFIG_FILE, "r" );
    while( pFile && fgets( Line, sizeof(Line), pFile ) )
    {
        if( x_strncmp( Line, "online_name=", 12 ) != 0 )
            continue;
        s32 n = x_strlen( Line );
        while( (n > 12) && ((u8)Line[n - 1] <= 32) )
            Line[--n] = 0;
        Clean( s_Mine, Line + 12, sizeof(s_Mine) );
    }
    if( pFile )
        fclose( pFile );
    if( s_Mine[0] )
        return s_Mine;
    const char* pName = getenv( "COMPUTERNAME" );
    if( !pName || !pName[0] )
        pName = getenv( "HOSTNAME" );
    Clean( s_Mine, (pName && pName[0]) ? pName : "Player", sizeof(s_Mine) );
    return s_Mine;
}

void coop_lobby::SetMyName( const char* pText )
{
    while( pText && (*pText == ' ') )
        pText++;
    char Name[16];
    Clean( Name, pText, sizeof(Name) );
    LocalCoop_SetConfigText( "online_name", Name );     // empty: the computer's name again
}

const char* coop_lobby::PlayerName( s32 Local, s32 nLocal )
{
    static char s_Text[24];
    if( nLocal > 1 )
        x_sprintf( s_Text, "%.11s (%d)", MyName(), (int)(Local + 1) );
    else
        x_strcpy( s_Text, MyName() );
    return s_Text;
}

//==============================================================================

void coop_lobby::Host( s32 nLocal )
{
    Stop();
    Reset( nLocal );
    s_LinkNow = LINK_HOST;
    BuildPlayers();
}

void coop_lobby::Join( const net_address& Host, s32 nLocal )
{
    Stop();
    Reset( nLocal );
    s_Host    = Host;
    s_Token   = (u32)x_GetTime() ^ ((u32)x_rand() << 8);
    s_LinkNow = LINK_ASKING;
}

void coop_lobby::Stop( void )
{
    if( s_LinkNow == LINK_HOST )
    {
        for( s32 i = 0; i < MAX_MEMBERS; i++ )
            if( s_Members[i].bUsed )
                SendShort( s_Members[i].Address, CLOSED, s_Members[i].Token );
    }
    else if( (s_LinkNow == LINK_IN) || (s_LinkNow == LINK_ASKING) || (s_LinkNow == LINK_FULL) )
        SendShort( s_Host, BYE, s_Token );
    s_LinkNow  = LINK_NONE;
    s_nPlayers = s_nLines = 0;
    s_Revision++;
}

//==============================================================================

static void SendState( const member& M, xbool bFull )
{
    byte         Data[PACKET_SIZE];
    match_packet P( Data, sizeof(Data) );
    Begin( P, STATE );
    P.Write( M.Token, 4 );
    P.Write( bFull, 1 );
    P.Write( s_Phase, 1 );
    P.Write( (s_Movie && (x_GetTimeSec() - s_MovieFrom < 10.0)) ? s_Movie : 0, 1 );
    P.Write( M.Heard, 4 );
    s32 First = s_nLocal;                       // his own places in the list
    for( const member* p = s_Members; p < &M && !bFull; p++ )
        First += p->bUsed ? p->nLocal : 0;
    P.Write( First, 1 );
    P.Write( s_nLocal, 1 );
    P.Write( s_nPlayers, 1 );
    for( s32 i = 0; i < s_nPlayers; i++ )
    {
        P.Write( s_Players[i].Skin, 1 );
        P.Write( s_Players[i].Local, 1 );
        WriteText( P, s_Players[i].Name );
    }
    P.Write( s_nLines, 1 );
    for( s32 i = 0; i < s_nLines; i++ )
    {
        P.Write( s_Lines[i].Id, 4 );
        P.Write( s_Lines[i].bNote, 1 );
        WriteText( P, s_Lines[i].Name );
        WriteText( P, s_Lines[i].Text );
    }
    Send( M.Address, Data, P );
}

static void SendHello( void )
{
    byte         Data[256];
    match_packet P( Data, sizeof(Data) );
    Begin( P, HELLO );
    P.Write( s_Token, 4 );
    P.Write( s_nLocal, 1 );
    for( s32 i = 0; i < s_nLocal; i++ )
        P.Write( s_Skin[i], 1 );
    WriteText( P, s_Name );
    P.Write( s_nOutbox ? s_Said + 1 : 0, 4 );
    WriteText( P, s_nOutbox ? s_Outbox[0] : "" );
    Send( s_Host, Data, P );
}

//==============================================================================

static void ReceiveHello( const net_address& Remote, match_packet& P )
{
    member New;
    x_memset( &New, 0, sizeof(New) );
    New.bUsed   = TRUE;
    New.Address = Remote;
    New.Token   = (u32)P.Read( 4 );
    New.nLocal  = (s32)P.Read( 1 );
    if( !IN_RANGE( 1, New.nLocal, MAX_PLAYERS ) )
        return;
    for( s32 i = 0; i < New.nLocal; i++ )
        New.Skin[i] = ReadSkin( P );
    ReadText( P, New.Name, 16 );
    const u32 Number = (u32)P.Read( 4 );
    char      Text[TEXT_LENGTH];
    ReadText( P, Text, sizeof(Text) );
    if( !P.IsComplete() )
        return;

    member* pMember = NULL;
    member* pFree   = NULL;
    for( s32 i = 0; i < MAX_MEMBERS; i++ )
    {
        if( s_Members[i].bUsed && (s_Members[i].Address == Remote) )
            pMember = &s_Members[i];
        else if( !s_Members[i].bUsed && !pFree )
            pFree = &s_Members[i];
    }
    xbool bChanged = FALSE;
    if( pMember && ((pMember->Token != New.Token) || (pMember->nLocal != New.nLocal)) )
    {
        pMember->bUsed = FALSE;                 // he left and came back
        pFree    = pMember;
        pMember  = NULL;
        bChanged = TRUE;
    }
    if( !pMember )
    {
        s32 nHere = s_nLocal;
        for( s32 i = 0; i < MAX_MEMBERS; i++ )
            nHere += s_Members[i].bUsed ? s_Members[i].nLocal : 0;
        if( s_Phase == PHASE_INGAME )           // those from the lobby keep their places until they are in
            nHere = MAX( nHere, (s32)GameMgr.GetScore().NConnected );
        if( !pFree || (nHere + New.nLocal > MAX_PLAYERS) )
        {
            if( bChanged )
                BuildPlayers();
            SendState( New, TRUE );
            return;
        }
        pMember  = pFree;
        *pMember = New;
        BuildPlayers();
        if( s_Phase == PHASE_MENU )
            AddLine( New.Name, "joined", TRUE );
    }
    else if( x_memcmp( pMember->Skin, New.Skin, sizeof(New.Skin) ) != 0 )
    {
        x_memcpy( pMember->Skin, New.Skin, sizeof(New.Skin) );
        BuildPlayers();
    }
    pMember->Silence = 0.0f;
    if( Number == pMember->Heard + 1 )
    {
        pMember->Heard = Number;
        if( Text[0] )
            AddLine( pMember->Name, Text, FALSE );
    }
    SendState( *pMember, FALSE );
}

static void ReceiveState( match_packet& P )
{
    if( (u32)P.Read( 4 ) != s_Token )
        return;
    const xbool bFull  = (P.Read( 1 ) != 0);
    const s32   Phase  = (s32)P.Read( 1 );
    const s32   Movie  = (s32)P.Read( 1 );
    const u32   Heard  = (u32)P.Read( 4 );
    const s32   First  = (s32)P.Read( 1 );
    const s32   nHost  = (s32)P.Read( 1 );
    const s32   nCount = (s32)P.Read( 1 );
    player      Players[MAX_PLAYERS];
    line        Lines[MAX_LINES];
    x_memset( Players, 0, sizeof(Players) );
    x_memset( Lines, 0, sizeof(Lines) );
    if( !P.IsValid() || (Phase > PHASE_INGAME) || (nCount > MAX_PLAYERS) )
        return;
    for( s32 i = 0; i < nCount; i++ )
    {
        Players[i].Skin  = ReadSkin( P );
        Players[i].Local = (s32)P.Read( 1 );
        ReadText( P, Players[i].Name, NAME_LENGTH );
        Players[i].bHost = (i < nHost);
        Players[i].bMine = !bFull && (i >= First) && (i < First + s_nLocal);
        if( Players[i].bMine )
        {
            Players[i].Local = i - First;
            Players[i].Skin  = s_Skin[i - First];   // the newest, his answer may be older
        }
    }
    const s32 nLines = (s32)P.Read( 1 );
    if( !P.IsValid() || (nLines > MAX_LINES) )
        return;
    for( s32 i = 0; i < nLines; i++ )
    {
        Lines[i].Id    = (u32)P.Read( 4 );
        Lines[i].bNote = (P.Read( 1 ) != 0);
        ReadText( P, Lines[i].Name, NAME_LENGTH );
        ReadText( P, Lines[i].Text, TEXT_LENGTH );
    }
    if( !P.IsComplete() )
        return;

    s_Silence = 0.0f;
    if( Movie != s_HostMovie )
    {
        s_HostMovie      = Movie;
        s_bHostMovieTold = FALSE;
    }
    const link Link = bFull ? LINK_FULL : LINK_IN;
    if( (Link != s_LinkNow) || (Phase != s_Phase) )
    {
        s_LinkNow = Link;
        s_Phase   = (phase)Phase;
        s_Revision++;
    }
    if( !bFull && s_nOutbox && (Heard == s_Said + 1) )
    {
        s_Said++;
        s_nOutbox--;
        for( s32 i = 0; i < s_nOutbox; i++ )
            x_strcpy( s_Outbox[i], s_Outbox[i + 1] );
        s_NextSend = 0.0f;                      // the next one at once
    }
    if( (nCount != s_nPlayers) || (x_memcmp( Players, s_Players, sizeof(Players[0]) * nCount ) != 0) )
    {
        x_memcpy( s_Players, Players, sizeof(Players) );
        s_nPlayers = nCount;
        s_Revision++;
    }
    if( (nLines != s_nLines) || (nLines && (Lines[nLines - 1].Id != s_Lines[nLines - 1].Id)) )
    {
        x_memcpy( s_Lines, Lines, sizeof(Lines) );
        s_nLines = nLines;
        s_Revision++;
    }
}

//==============================================================================
//  The big movies

static xbool IsMovieHost( void )
{
    return OnlineCoop_IsActive() && ((s_LinkNow == LINK_HOST) || g_NetworkMgr.IsServer());
}

//  Host: the votes for this movie.
static xbool Tally( s32 Movie, s32& nVotes, s32& nNeeded )
{
    const f64 Now = x_GetTimeSec();
    nVotes = nNeeded = 0;
    if( s_Movie == Movie )
    {
        nVotes  = s_MovieVotes;
        nNeeded = s_MoviePlayers;
    }
    else if( s_LastMovie != Movie )
        nNeeded = LocalCoop_PlayerCount();      // his own begins in a moment
    for( s32 i = 0; i < MAX_MEMBERS; i++ )
    {
        const watcher& W = s_Watchers[i];
        if( (W.Movie != Movie) || (Now - W.At > WATCH_SILENCE) )
            continue;
        nVotes  += W.nVotes;
        nNeeded += W.nPlayers;
    }
    if( (s_Movie == Movie) && (Now - s_MovieFrom < WATCH_ARRIVE) )
    {
        // who is in the lobby or in the game but doesn't see it yet
        s32 nAll = (s_LinkNow == LINK_HOST) ? s_nPlayers : 0;
        if( g_NetworkMgr.IsServer() )
        {
            game_server& Server = g_NetworkMgr.GetServerObject();
            s32          n      = LocalCoop_PlayerCount();
            for( s32 i = 0; i < Server.GetMaxClients(); i++ )
                if( Server.IsClientConnected( i ) )
                    n += MAX( 0, Server.GetClientPlayerCount( i ) );
            nAll = MAX( nAll, n );
        }
        nNeeded = MAX( nNeeded, MIN( nAll, (s32)MAX_PLAYERS ) );
    }
    if( (s_LastMovie == Movie) && (s_Movie != Movie) && s_bLastSkipped && (Now - s_LastMovieAt < WATCH_LATE) )
        return TRUE;
    return (nNeeded > 0) && (nVotes >= nNeeded);
}

static void SendTally( const watcher& W )
{
    s32          nVotes, nNeeded;
    const xbool  bGo = Tally( W.Movie, nVotes, nNeeded );
    byte         Data[32];
    match_packet P( Data, sizeof(Data) );
    Begin( P, TALLY );
    P.Write( W.Movie, 1 );
    P.Write( nVotes, 1 );
    P.Write( nNeeded, 1 );
    P.Write( bGo ? 1 : 0, 1 );
    Send( W.Address, Data, P );
}

static void ReceiveWatch( const net_address& Remote, match_packet& P )
{
    const s32 Movie    = (s32)P.Read( 1 );
    const s32 nPlayers = (s32)P.Read( 1 );
    const s32 nVotes   = (s32)P.Read( 1 );
    if( !P.IsComplete() || !IsMovieHost() || !IN_RANGE( 1, nPlayers, MAX_PLAYERS ) || (nVotes > nPlayers) )
        return;
    s32 k = 0;                                  // his place, or else the oldest
    for( s32 i = 0; i < MAX_MEMBERS; i++ )
    {
        if( (s_Watchers[i].nPlayers > 0) && (s_Watchers[i].Address == Remote) )
        {
            k = i;
            break;
        }
        if( s_Watchers[i].At < s_Watchers[k].At )
            k = i;
    }
    watcher& W = s_Watchers[k];
    W.Address  = Remote;
    W.Movie    = Movie;
    W.nPlayers = nPlayers;
    W.nVotes   = nVotes;
    W.At       = x_GetTimeSec();
    SendTally( W );
}

void coop_lobby::MovieBegin( s32 Id, s32 nPlayers )
{
    s_Movie        = Id;
    s_MoviePlayers = MAX( 1, nPlayers );
    s_MovieVotes   = 0;
    s_MovieFrom    = x_GetTimeSec();
    s_WatchNext    = 0.0;
    s_Tally.At     = s_MovieFrom;               // the host may take a moment
    s_Tally.Movie  = 0;
    s_Revision++;                               // the lobby is told at once
}

xbool coop_lobby::MovieCount( s32 nHere, s32& nVotes, s32& nNeeded )
{
    const f64 Now = x_GetTimeSec();
    s_MovieVotes = nHere;
    nVotes       = nHere;
    nNeeded      = s_MoviePlayers;
    if( !OnlineCoop_IsActive() )
        return nVotes >= nNeeded;
    if( IsMovieHost() )
        return Tally( s_Movie, nVotes, nNeeded );

    if( Now >= s_WatchNext )
    {
        s_WatchNext = Now + WATCH_EVERY;
        byte         Data[32];
        match_packet P( Data, sizeof(Data) );
        Begin( P, WATCH );
        P.Write( s_Movie, 1 );
        P.Write( s_MoviePlayers, 1 );
        P.Write( nHere, 1 );
        Send( s_Host, Data, P );
    }
    if( Now - s_Tally.At > WATCH_ALONE )        // no host any more: his own players decide
        return nVotes >= nNeeded;
    if( s_Tally.Movie != s_Movie )
    {
        nNeeded = MAX( nNeeded + 1, s_nPlayers );       // no answer yet
        return FALSE;
    }
    nVotes  = MAX( nHere, s_Tally.nVotes );
    nNeeded = MAX( s_MoviePlayers, s_Tally.nNeeded );
    return s_Tally.bGo;
}

void coop_lobby::MovieEnd( xbool bSkipped )
{
    s_LastMovie    = s_Movie;
    s_bLastSkipped = bSkipped;
    s_LastMovieAt  = x_GetTimeSec();
    s_Movie        = 0;
    for( s32 i = 0; bSkipped && IsMovieHost() && (i < MAX_MEMBERS); i++ )
        if( (s_Watchers[i].Movie == s_LastMovie) && (s_LastMovieAt - s_Watchers[i].At < WATCH_SILENCE) )
            SendTally( s_Watchers[i] );         // at once, not with his next question
}

s32 coop_lobby::HostMovie( void )
{
    if( (s_LinkNow != LINK_IN) || s_bHostMovieTold || (s_HostMovie == 0) )
        return 0;
    s_bHostMovieTold = TRUE;
    return s_HostMovie;
}

//==============================================================================

xbool coop_lobby::Receive( const net_address& Remote, const void* pData, s32 Length )
{
    match_packet P( (void*)pData, Length );
    if( !pData || (Length < 4) || ((u32)P.Read( 4 ) != MAGIC) )
        return FALSE;
    const s32 Version = (s32)P.Read( 1 );
    const s32 Build   = (s32)P.Read( 2 );
    const s32 Type    = (s32)P.Read( 1 );
    if( !P.IsValid() )
        return TRUE;
    if( (Version != VERSION) || (Build != BUILD) )
    {
        // Another version of the mod: the joining PC says so instead of waiting for ever.
        if( (s_LinkNow == LINK_HOST) && (Version >= 2) && (Type == HELLO) )
            SendShort( Remote, CLOSED, 0 );
        else if( (Remote == s_Host) && ((s_LinkNow == LINK_ASKING) || (s_LinkNow == LINK_IN) || (s_LinkNow == LINK_FULL)) )
        {
            s_HostBuild = (Version >= 2) ? Build : 0;
            s_LinkNow   = LINK_VERSION;
            s_Revision++;
        }
        return TRUE;
    }

    if( Type == WATCH )
    {
        ReceiveWatch( Remote, P );
        return TRUE;
    }
    if( Type == TALLY )
    {
        const s32 Movie   = (s32)P.Read( 1 );
        const s32 nVotes  = (s32)P.Read( 1 );
        const s32 nNeeded = (s32)P.Read( 1 );
        const s32 bGo     = (s32)P.Read( 1 );
        if( P.IsComplete() && (Remote == s_Host) )
        {
            s_Tally.Movie   = Movie;
            s_Tally.nVotes  = MIN( nVotes, (s32)MAX_PLAYERS );
            s_Tally.nNeeded = MIN( nNeeded, (s32)MAX_PLAYERS );
            s_Tally.bGo     = (bGo != 0);
            s_Tally.At      = x_GetTimeSec();
        }
        return TRUE;
    }

    if( s_LinkNow == LINK_HOST )
    {
        if( Type == HELLO )
            ReceiveHello( Remote, P );
        else if( Type == BYE )
        {
            const u32 Token = (u32)P.Read( 4 );
            for( s32 i = 0; i < MAX_MEMBERS; i++ )
            {
                member& M = s_Members[i];
                if( !M.bUsed || (M.Address != Remote) || (M.Token != Token) )
                    continue;
                M.bUsed = FALSE;
                BuildPlayers();
                if( s_Phase == PHASE_MENU )
                    AddLine( M.Name, "left", TRUE );
            }
        }
    }
    else if( (Remote == s_Host) && ((s_LinkNow == LINK_IN) || (s_LinkNow == LINK_ASKING) || (s_LinkNow == LINK_FULL)) )
    {
        if( Type == STATE )
            ReceiveState( P );
        else if( (Type == CLOSED) && ((u32)P.Read( 4 ) == s_Token) )
        {
            s_LinkNow = LINK_CLOSED;
            s_Revision++;
#ifdef A51_LOCAL_COOP_QA
            qa_bot_Log( "online lobby: link=5 (closed by the host)" );
#endif
        }
    }
    return TRUE;
}

//==============================================================================

void coop_lobby::Update( f32 DeltaTime )
{
    if( (s_LinkNow == LINK_NONE) || (s_LinkNow == LINK_CLOSED) || (s_LinkNow == LINK_LOST) || (s_LinkNow == LINK_VERSION) )
        return;
    DeltaTime   = MIN( DeltaTime, 0.25f );      // a PC that was loading has not waited
    s_NextSend -= DeltaTime;

    if( s_LinkNow == LINK_HOST )
    {
        const phase Phase = !g_NetworkMgr.IsServer() ? PHASE_MENU : GameMgr.GameInProgress() ? PHASE_INGAME : PHASE_STARTING;
        if( Phase != s_Phase )
        {
            s_Phase = Phase;
            s_Revision++;
        }
        for( s32 i = 0; i < MAX_MEMBERS; i++ )
        {
            member& M = s_Members[i];
            M.Silence += DeltaTime;
            if( M.bUsed && (M.Silence > MEMBER_TIMEOUT) )
            {
                M.bUsed = FALSE;
                BuildPlayers();
                if( s_Phase == PHASE_MENU )
                    AddLine( M.Name, "left", TRUE );
            }
        }
        if( s_Revision != s_SentRevision )
        {
            s_SentRevision = s_Revision;
            for( s32 i = 0; i < MAX_MEMBERS; i++ )
                if( s_Members[i].bUsed )
                    SendState( s_Members[i], FALSE );
        }
    }
    else
    {
        s_Silence += DeltaTime;
        if( (s_Silence > HOST_TIMEOUT) && (s_LinkNow != LINK_ASKING) )
        {
            s_LinkNow = LINK_LOST;
            s_Revision++;
        }
        else if( s_NextSend <= 0.0f )
        {
            s_NextSend = INTERVAL;
            SendHello();
        }
    }

    static s32 s_LoggedLink = -1, s_LoggedPhase = -1, s_LoggedPlayers = -1;
    if( (s_LoggedLink != (s32)s_LinkNow) || (s_LoggedPhase != (s32)s_Phase) || (s_LoggedPlayers != s_nPlayers) )
    {
        s_LoggedLink    = (s32)s_LinkNow;
        s_LoggedPhase   = (s32)s_Phase;
        s_LoggedPlayers = s_nPlayers;
        coop_log::Line( "lobby: link=%d phase=%d players=%d", (int)s_LinkNow, (int)s_Phase, (int)s_nPlayers );
    }
#ifdef A51_LOCAL_COOP_QA
    static u32 s_Logged = 0;
    if( (s_Logged != s_Revision) && (s_Phase != PHASE_INGAME) )
    {
        s_Logged = s_Revision;
        xstring Who;
        for( s32 i = 0; i < s_nPlayers; i++ )
            Who += xfs( " %s=%d%s%s", s_Players[i].Name, (int)s_Players[i].Skin, s_Players[i].bMine ? "/mine" : "", s_Players[i].bHost ? "/host" : "" );
        qa_bot_Log( "online lobby: link=%d phase=%d lines=%d players=%d%s", (int)s_LinkNow, (int)s_Phase, (int)s_nLines, (int)s_nPlayers, (const char*)Who );
    }
#endif
}

//==============================================================================

link          coop_lobby::Link        ( void )        { return s_LinkNow; }
s32           coop_lobby::Build       ( void )        { return BUILD; }
const char*   coop_lobby::VersionText ( void )        { return VersionText( s_HostBuild ); }

static const char s_GameType[] = "Online Co-op";

void coop_lobby::PutBuild( server_info& Info )
{
    x_wstrcpy( Info.GameType, xwstring( (const char*)xfs( "%s %d", s_GameType, (int)BUILD ) ) );
}

s32 coop_lobby::TakeBuild( server_info& Info )
{
    const xstring Type( Info.GameType );
    const s32     n = sizeof(s_GameType) - 1;
    const s32     Found = (Type.GetLength() > n + 1) ? x_atoi( (const char*)Type + n + 1 ) : -1;
    x_wstrcpy( Info.GameType, xwstring( s_GameType ) );
    return MAX( Found, -1 );
}

const char*   coop_lobby::VersionText ( s32 HostBuild )
{
    static char s_Text[2][16];
    static char s_Line[160];
    const s32 Builds[2] = { MAX( HostBuild, 0 ), BUILD };
    for( s32 i = 0; i < 2; i++ )                // as on the main menu
        x_strcpy( s_Text[i], (Builds[i] == 0) ? "another" : (Builds[i] <= 95) ? (const char*)xfs( "v0.%02d", (int)Builds[i] ) :
                                                                                (const char*)xfs( "v0.95.%d", (int)Builds[i] - 95 ) );
    x_sprintf( s_Line, "The host has version %s of this mod, this PC has %s. All PCs need the same version.", s_Text[0], s_Text[1] );
    return s_Line;
}
phase         coop_lobby::HostPhase   ( void )        { return s_Phase; }
f32           coop_lobby::Silence     ( void )        { return s_Silence; }
u32           coop_lobby::Revision    ( void )        { return s_Revision; }
s32           coop_lobby::PlayerCount ( void )        { return s_nPlayers; }
const player& coop_lobby::Player      ( s32 Index )   { return s_Players[Index]; }
s32           coop_lobby::LineCount   ( void )        { return s_nLines; }
const line&   coop_lobby::Line        ( s32 Index )   { return s_Lines[Index]; }
s32           coop_lobby::LocalCount  ( void )        { return s_nLocal; }
s32           coop_lobby::Skin        ( s32 Local )   { return IN_RANGE( 0, Local, MAX_PLAYERS - 1 ) ? s_Skin[Local] : 0; }

void coop_lobby::SetSkin( s32 Local, s32 Skin )
{
    if( !IN_RANGE( 0, Local, MAX_PLAYERS - 1 ) || !IN_RANGE( 0, Skin, 15 ) || (s_Skin[Local] == Skin) )
        return;
    s_Skin[Local] = Skin;
    for( s32 i = 0; i < s_nPlayers; i++ )
        if( s_Players[i].bMine && (s_Players[i].Local == Local) )
            s_Players[i].Skin = Skin;
    s_NextSend = 0.0f;
    s_Revision++;
}

void coop_lobby::Say( const char* pText )
{
    while( pText && (*pText == ' ') )
        pText++;
    if( !pText || !pText[0] )
        return;
    if( s_LinkNow == LINK_HOST )
        AddLine( s_Name, pText, FALSE );
    else if( (s_LinkNow == LINK_IN) && (s_nOutbox < MAX_OUTBOX) )
    {
        Clean( s_Outbox[s_nOutbox++], pText, TEXT_LENGTH );
        s_NextSend = 0.0f;
    }
}

//==============================================================================
//  The addresses, named.  The adapter's own name tells a VPN for certain; where the system does not
//  give names, some VPNs are known by their address.
//==============================================================================

enum address_kind { KIND_HOME, KIND_VPN, KIND_OTHER, KIND_VIRTUAL, KIND_USELESS };

static address_kind NameAddress( u32 IP, const char* pAdapter, const char*& pLabel )
{
    static const struct { const char* pPart; const char* pLabel; } s_Vpn[] =
    {
        { "radmin",     "Radmin VPN" }, { "hamachi",   "Hamachi"   }, { "zerotier", "ZeroTier"   }, { "tailscale", "Tailscale" },
        { "nordlynx",   "NordVPN"    }, { "nordvpn",   "NordVPN"   }, { "softether", "SoftEther" }, { "wireguard", "WireGuard" },
        { "openvpn",    "OpenVPN"    }, { "tap-windows", "OpenVPN" }, { "gameranger", "GameRanger" }, { "vpn",     "VPN"       },
    };
    static const char* const s_Virtual[] = { "hyper-v", "vethernet", "virtualbox", "vmware", "docker", "wsl", "virbr", "veth" };
    const u32 A = IP >> 24, B = (IP >> 16) & 255;

    pLabel = "Other network";
    if( (IP == 0) || (A == 127) || ((A == 169) && (B == 254)) )     // itself, or an adapter without a network
        return KIND_USELESS;
    for( s32 i = 0; i < (s32)(sizeof(s_Vpn) / sizeof(s_Vpn[0])); i++ )
    {
        if( x_stristr( pAdapter, s_Vpn[i].pPart ) )
        {
            pLabel = s_Vpn[i].pLabel;
            return KIND_VPN;
        }
    }
    for( s32 i = 0; i < (s32)(sizeof(s_Virtual) / sizeof(s_Virtual[0])); i++ )
    {
        if( x_stristr( pAdapter, s_Virtual[i] ) )
        {
            pLabel = "Virtual machine";
            return KIND_VIRTUAL;
        }
    }
    if( A == 26 )                         { pLabel = "Radmin VPN"; return KIND_VPN; }
    if( A == 25 )                         { pLabel = "Hamachi";    return KIND_VPN; }
    if( (A == 100) && ((B & 192) == 64) ) { pLabel = "Tailscale";  return KIND_VPN; }
    if( (A == 10) || ((A == 172) && ((B & 240) == 16)) || ((A == 192) && (B == 168)) )
    {
        pLabel = "Home network";
        return KIND_HOME;
    }
    return KIND_OTHER;
}

static s32 NameAddresses( const net_adapter* pAdapters, s32 nAdapters, address* pList, s32 Max )
{
    s32 n = 0, nHome = 0;
    for( s32 i = 0; i < nAdapters; i++ )
    {
        const char* pLabel;
        nHome += (NameAddress( (u32)pAdapters[i].Address, pAdapters[i].Name, pLabel ) == KIND_HOME);
    }
    // the home network first, then VPNs, then what is not known; virtual machines only if there is nothing else
    for( s32 Kind = KIND_HOME; Kind <= KIND_VIRTUAL; Kind++ )
    {
        if( (Kind == KIND_VIRTUAL) && (n > 0) )
            break;
        for( s32 i = 0; (i < nAdapters) && (n < Max); i++ )
        {
            const char* pLabel;
            if( NameAddress( (u32)pAdapters[i].Address, pAdapters[i].Name, pLabel ) != Kind )
                continue;
            xbool bTwice = FALSE;
            const char* pIP = net_address( pAdapters[i].Address, 0 ).GetStrIP();
            for( s32 k = 0; k < n; k++ )
                bTwice |= (x_strcmp( pList[k].IP, pIP ) == 0);
            if( bTwice )
                continue;
            x_strcpy( pList[n].Label, pLabel );
            if( (Kind == KIND_HOME) && (nHome > 1) )
                x_strcat( pList[n].Label, pAdapters[i].IsWireless ? " (Wi-Fi)" : " (cable)" );
            x_strncpy( pList[n].IP, pIP, sizeof(pList[n].IP) - 1 );
            pList[n].IP[sizeof(pList[n].IP) - 1] = 0;
            n++;
        }
    }
    return n;
}

s32 coop_lobby::Addresses( address* pList, s32 Max )
{
    net_adapter Adapters[32];
    x_memset( Adapters, 0, sizeof(Adapters) );
    s32 n = net_GetAdapters( Adapters, 32 );
    for( s32 i = 0; (n == 0) && (i < 32); i++ )
    {
        interface_info Info;
        net_GetInterfaceInfo( i, Info );
        if( !Info.IsAvailable )
        {
            // no names from the system: the plain list
            for( s32 k = 0; k < i; k++ )
            {
                net_GetInterfaceInfo( k, Info );
                Adapters[k].Address = Info.Address;
            }
            n = i;
            break;
        }
    }
    return NameAddresses( Adapters, n, pList, Max );
}

#ifdef A51_LOCAL_COOP_QA
//  TEST ONLY: the addresses of a made-up PC with several networks.
xbool coop_lobby::SelfTest( void )
{
    static const struct { const char* pIP; xbool bWifi; const char* pName; const char* pExpect; } s_Test[] =
    {
        { "169.254.83.107", FALSE, "Local Area Connection* 2|Microsoft Wi-Fi Direct Virtual Adapter", "" },
        { "26.1.2.3",  FALSE, "Radmin VPN|Famatech Radmin VPN Ethernet Adapter",                 "Radmin VPN" },
        { "192.168.1.20", FALSE, "Ethernet|Realtek Gaming 2.5GbE Family Controller",                "Home network" },
        { "172.28.0.1",     FALSE, "vEthernet (WSL)|Hyper-V Virtual Ethernet Adapter",                "" },
        { "10.147.20.5",    FALSE, "ZeroTier One [1234]|ZeroTier Virtual Port",                       "ZeroTier" },
        { "100.101.1.2",    FALSE, "tailscale0",                                                      "Tailscale" },
        { "8.8.4.4",        FALSE, "Ethernet 3|Something",                                            "Other network" },
    };
    const s32   nTest = (s32)(sizeof(s_Test) / sizeof(s_Test[0]));
    net_adapter Adapters[nTest];
    address     List[8];
    for( s32 i = 0; i < nTest; i++ )
    {
        Adapters[i].Address    = net_address( s_Test[i].pIP, 0 ).GetIP();
        Adapters[i].IsWireless = s_Test[i].bWifi;
        x_strcpy( Adapters[i].Name, s_Test[i].pName );
    }
    const s32 n   = NameAddresses( Adapters, nTest, List, 8 );
    xbool     bOk = (n == 5) && (x_strcmp( List[0].IP, "192.168.1.20" ) == 0);
    for( s32 i = 0; i < nTest; i++ )
    {
        const char* pGot = "";
        for( s32 k = 0; k < n; k++ )
            if( x_strcmp( List[k].IP, s_Test[i].pIP ) == 0 )
                pGot = List[k].Label;
        bOk &= (x_strcmp( pGot, s_Test[i].pExpect ) == 0);
    }
    qa_bot_Log( "online lobby address test: %s", bOk ? "ok" : "FAILED" );

    // an answer from a host with the next version of the mod
    {
        const link        Link  = s_LinkNow;
        const net_address Host  = s_Host;
        byte              Data[16];
        match_packet      P( Data, sizeof(Data) );
        P.Write( MAGIC, 4 );
        P.Write( VERSION, 1 );
        P.Write( BUILD + 1, 2 );
        P.Write( CLOSED, 1 );
        P.Write( 0, 4 );
        s_Host    = net_address( "10.0.0.1", 3658 );
        s_LinkNow = LINK_ASKING;
        const xbool bTaken = Receive( s_Host, Data, P.GetLength() );
        const xbool bSeen  = bTaken && (s_LinkNow == LINK_VERSION) && (s_HostBuild == BUILD + 1);
        qa_bot_Log( "online lobby version test: %s: %s", bSeen ? "ok" : "FAILED", VersionText() );
        s_LinkNow = Link;
        s_Host    = Host;
        bOk      &= bSeen;
    }
    return bOk;
}
#endif

#endif // A51_LOCAL_COOP
