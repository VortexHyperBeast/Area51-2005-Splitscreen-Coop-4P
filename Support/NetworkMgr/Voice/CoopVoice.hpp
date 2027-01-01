//==============================================================================
//
//  CoopVoice.hpp
//
//  Online Co-op: proximity voice chat.
//
//  Every PC records its microphone (push-to-talk or voice activation), packs it with Opus
//  (16 kHz, about 20 kbit/s) and sends it to the host on the game's own connection, in its own
//  packet type.  The host plays it and passes it on to the other PCs.  Each PC plays what it
//  hears on its own audio stream: quieter with distance and from the direction of the speaker.
//  A helmet radio sound (band-pass, a little distortion, hiss, squelch clicks) is always on,
//  except for a player who is a mutant.
//
//  Players of one PC share its microphone (so they are one voice, at the first player's place).
//
//==============================================================================

#ifndef COOP_VOICE_HPP
#define COOP_VOICE_HPP

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include "x_types.hpp"

class conn_mgr;
class netstream;

namespace coop_voice
{
    enum mode { MODE_PUSH_TO_TALK, MODE_VOICE_ACTIVATION, MODE_OFF, MODE_COUNT };

    //  game
    void            Advance         ( f32 DeltaTime );                  // every frame while playing online
    void            Tick            ( conn_mgr& Conn );                 // every frame of each connection
    void            Receive         ( conn_mgr& Conn, netstream& Stream );
    void            Reset           ( void );                           // a level ends or the game is left
    void            SetTalkHeld     ( xbool bHeld );                    // a local player holds the talk button (every frame)

    //  who is heard (for the screen)
    xbool           IsSpeaking      ( s32 Slot );
    xbool           IsMicOpen       ( void );                           // this PC is sending now

    //  settings (a51_coop.cfg), used by the Voice page of the Online Co-op menu
    s32             MicCount        ( void );                           // 0 is the system's default
    const char*     MicName         ( s32 Index );
    s32             Mic             ( void );
    void            SetMic          ( s32 Index );
    s32             MicVolume       ( void );                           // percent, 0 to 200
    void            SetMicVolume    ( s32 Percent );
    s32             Volume          ( void );                           // of the others, percent, 0 to 200
    void            SetVolume       ( s32 Percent );
    s32             Mode            ( void );
    void            SetMode         ( s32 Mode );
    xbool           IsMuted         ( const char* pName );              // mute list, by player name
    void            SetMuted        ( const char* pName, xbool bMuted );
    s32             SeenCount       ( void );                           // the other players of the last game (for the mute list)
    const char*     SeenName        ( s32 Index );
    s32             Range           ( void );                           // meters at which a voice is gone
    f32             MicLevel        ( void );                           // 0..1, the last loudness of the microphone (test bar)

#ifdef A51_LOCAL_COOP_QA
    void            QaLog           ( void );                           // one line of counters
#endif
}

#endif
#endif // COOP_VOICE_HPP
