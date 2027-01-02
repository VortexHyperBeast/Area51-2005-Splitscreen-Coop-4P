//==============================================================================
//  CoopVoice.cpp - see CoopVoice.hpp
//==============================================================================

#include "Entropy.hpp"
#include "CoopVoice.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Connection/ConnMgr.hpp"
#include "NetworkMgr/Game/GameMgr.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Replication/NetObjMgr.hpp"
#include "Objects/Player/Player.hpp"
#include "Objects/NetGhost.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif

#include <SDL3/SDL.h>
#include <opus.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace coop_voice
{

//==============================================================================
//  Constants
//==============================================================================

enum
{
    RATE            = 16000,
    FRAME           = 320,                  // 20 ms
    MAX_SPEAKERS    = 32,                   // net slots
    MAX_FRAME_BYTES = 120,
    FRAMES_PER_PACKET = 2,
    MAX_OUT_PACKETS = 12,
    PLAY_AHEAD      = RATE / 1000 * 80,     // samples kept queued in the output stream
    JITTER_START    = FRAME * 2,            // samples to have before a voice starts
    RING_MAX        = FRAME * 10
};

enum { FLAG_MUTANT = 1, FLAG_END = 2 };

typedef std::vector<u8> bytes;

//==============================================================================
//  Settings
//==============================================================================

static std::string s_Seen;                  // names of the others in the last game, separated by ';'
static f32         s_SeenTime = 0.0f;

struct settings
{
    xbool       bLoaded;
    s32         Mode;
    s32         MicVolume;
    s32         Volume;
    s32         Range;                      // meters
    std::string Mic;                        // device name, empty: default
    std::string Muted;                      // names, each inside ';'
};
static settings s_Set;

static std::string ConfigText( const char* pKey )
{
    std::string Out;
    FILE* pFile = fopen( LOCAL_COOP_CONFIG_FILE, "r" );
    if( !pFile )
        return Out;
    char      Line[256];
    const s32 KeyLen = x_strlen( pKey );
    while( fgets( Line, sizeof(Line), pFile ) )
    {
        if( (x_strncmp( Line, pKey, KeyLen ) == 0) && (Line[KeyLen] == '=') )
        {
            Out = Line + KeyLen + 1;
            while( !Out.empty() && ((Out[Out.size()-1] == '\n') || (Out[Out.size()-1] == '\r')) )
                Out.erase( Out.size() - 1 );
        }
    }
    fclose( pFile );
    return Out;
}

static void Load( void )
{
    if( s_Set.bLoaded )
        return;
    s_Set.bLoaded   = TRUE;
    s_Set.Mode      = MINMAX( 0, (s32)LocalCoop_ConfigF32( "voice_mode",       "A51_VOICE_MODE",   0.0f ), MODE_COUNT - 1 );
    s_Set.MicVolume = MINMAX( 0, (s32)LocalCoop_ConfigF32( "voice_mic_volume", NULL,             100.0f ), 200 );
    s_Set.Volume    = MINMAX( 0, (s32)LocalCoop_ConfigF32( "voice_volume",     NULL,             100.0f ), 200 );
    s_Set.Range     = MINMAX( 5, (s32)LocalCoop_ConfigF32( "voice_range_m",    NULL,             40.0f ), 200 );
    s_Set.Mic       = ConfigText( "voice_mic" );
    s_Set.Muted     = ConfigText( "voice_muted" );
    s_Seen          = ConfigText( "voice_seen" );
}

//  Remembers who played with us, so that the menu can offer them for muting.
static void UpdateSeen( f32 DeltaTime )
{
    s_SeenTime -= DeltaTime;
    if( s_SeenTime > 0.0f )
        return;
    s_SeenTime = 3.0f;
    std::string Now;
    for( s32 i = 0; i < NET_MAX_PLAYERS; i++ )
    {
        if( g_NetworkMgr.IsLocal( i ) )
            continue;
        const char* pName = GameMgr.GetScore().Player[ i ].NName;
        if( !pName || !pName[0] || strchr( pName, ';' ) || !NetObjMgr.GetObjFromSlot( i ) )
            continue;
        if( !Now.empty() )
            Now += ";";
        Now += pName;
    }
    if( !Now.empty() && (Now != s_Seen) )
    {
        s_Seen = Now;
        LocalCoop_SetConfigText( "voice_seen", s_Seen.c_str() );
    }
}

static void SaveNumber( const char* pKey, s32 Value )
{
    LocalCoop_SetConfigValue( pKey, Value );
}

//==============================================================================
//  SDL audio (microphone in, voices out)
//==============================================================================

static xbool                s_bSdl          = FALSE;
static SDL_AudioStream*     s_pCapture      = NULL;
static SDL_AudioStream*     s_pPlayback     = NULL;
static std::string          s_CaptureName;
static f32                  s_RetryTime     = 0.0f;

static xbool InitSdl( void )
{
    if( !s_bSdl )
        s_bSdl = SDL_InitSubSystem( SDL_INIT_AUDIO );
    return s_bSdl;
}

struct mic_list
{
    std::vector<SDL_AudioDeviceID>  ID;
    std::vector<std::string>        Name;       // [0]: the default
};
static mic_list s_Mics;
static xbool    s_bMicsRead = FALSE;

static void ReadMics( void )
{
    if( s_bMicsRead || !InitSdl() )
        return;
    s_bMicsRead = TRUE;
    s_Mics.ID.clear();
    s_Mics.Name.clear();
    s_Mics.ID.push_back( SDL_AUDIO_DEVICE_DEFAULT_RECORDING );
    s_Mics.Name.push_back( "Default microphone" );
    int                 Count = 0;
    SDL_AudioDeviceID*  pIDs  = SDL_GetAudioRecordingDevices( &Count );
    for( int i = 0; pIDs && (i < Count); i++ )
    {
        const char* pName = SDL_GetAudioDeviceName( pIDs[i] );
        s_Mics.ID.push_back( pIDs[i] );
        s_Mics.Name.push_back( pName ? pName : "Microphone" );
    }
    if( pIDs )
        SDL_free( pIDs );
}

static void CloseCapture( void )
{
    if( s_pCapture )
    {
        SDL_DestroyAudioStream( s_pCapture );
        s_pCapture = NULL;
    }
}

static void OpenCapture( void )
{
    Load();
#ifdef A51_LOCAL_COOP_QA
    // The test build never listens to a real microphone (the tone stands in for it) unless A51_VOICE_REAL_MIC=1 is set.
    if( !(x_getenv( "A51_VOICE_REAL_MIC" ) && x_getenv( "A51_VOICE_REAL_MIC" )[0] == '1') )
        return;
#endif
    if( !InitSdl() )
        return;
    ReadMics();
    SDL_AudioDeviceID Device = SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
    for( size_t i = 1; i < s_Mics.Name.size(); i++ )
        if( s_Mics.Name[i] == s_Set.Mic )
            Device = s_Mics.ID[i];
    SDL_AudioSpec Spec;
    memset( &Spec, 0, sizeof(Spec) );
    Spec.format   = SDL_AUDIO_S16;
    Spec.channels = 1;
    Spec.freq     = RATE;
    s_pCapture = SDL_OpenAudioDeviceStream( Device, &Spec, NULL, NULL );
    if( s_pCapture )
    {
        SDL_ResumeAudioStreamDevice( s_pCapture );
        s_CaptureName = s_Set.Mic;
    }
}

static void OpenPlayback( void )
{
    if( s_pPlayback || !InitSdl() )
        return;
    SDL_AudioSpec Spec;
    memset( &Spec, 0, sizeof(Spec) );
    Spec.format   = SDL_AUDIO_S16;
    Spec.channels = 2;
    Spec.freq     = RATE;
    s_pPlayback = SDL_OpenAudioDeviceStream( SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &Spec, NULL, NULL );
    if( s_pPlayback )
        SDL_ResumeAudioStreamDevice( s_pPlayback );
}

//==============================================================================
//  Radio sound: band-pass, a little distortion, hiss, squelch
//==============================================================================

struct biquad
{
    f32 b0, b1, b2, a1, a2;
    f32 z1, z2;
    void Set( xbool bHigh, f32 Hz )
    {
        const f32 w  = 2.0f * 3.14159265f * Hz / (f32)RATE;
        const f32 c  = cosf( w );
        const f32 al = sinf( w ) / (2.0f * 0.7071f);
        const f32 a0 = 1.0f + al;
        if( bHigh )
        {
            b0 = (1.0f + c) * 0.5f / a0;  b1 = -(1.0f + c) / a0;  b2 = b0;
        }
        else
        {
            b0 = (1.0f - c) * 0.5f / a0;  b1 =  (1.0f - c) / a0;  b2 = b0;
        }
        a1 = -2.0f * c / a0;
        a2 = (1.0f - al) / a0;
        z1 = z2 = 0.0f;
    }
    f32 Run( f32 x )
    {
        const f32 y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

static u32 s_Noise = 12345;
static f32 Noise( void )
{
    s_Noise = s_Noise * 1664525u + 1013904223u;
    return (f32)((s_Noise >> 8) & 0xFFFF) / 32768.0f - 1.0f;
}

//==============================================================================
//  One voice heard
//==============================================================================

struct voice
{
    OpusDecoder*    pDecoder    = NULL;
    std::deque<f32> Ring;
    xbool           bSeq        = FALSE;
    u8              NextSeq     = 0;
    xbool           bPlaying    = FALSE;
    xbool           bEnding     = FALSE;
    xbool           bMutant     = FALSE;
    f32             SinceRx     = 99.0f;
    f32             Gain        = 0.0f;
    f32             ClickLeft   = 0.0f;         // seconds of squelch noise still to add
    f32             Loudness    = 0.0f;         // 0..1
    f32             Speaking    = 0.0f;         // seconds the voice still counts as speaking
    biquad          Hp[2];
    biquad          Lp[2];
    s32             Frames      = 0;
    s32             Lost        = 0;
    f32             LastGain    = 0.0f;
    f32             LastPan     = 0.0f;
};
static voice        s_Voices[ MAX_SPEAKERS ];

static void VoiceReset( voice& V )
{
    if( V.pDecoder )
        opus_decoder_destroy( V.pDecoder );
    V.pDecoder = NULL;
    V.Ring.clear();
    V.bSeq = V.bPlaying = V.bEnding = V.bMutant = FALSE;
    V.SinceRx = 99.0f;
    V.Gain = V.ClickLeft = V.Loudness = V.Speaking = 0.0f;
}

static void VoiceFilterInit( voice& V )
{
    V.Hp[0].Set( TRUE,  320.0f );
    V.Hp[1].Set( TRUE,  320.0f );
    V.Lp[0].Set( FALSE, 3200.0f );
    V.Lp[1].Set( FALSE, 3200.0f );
}

//==============================================================================
//  State
//==============================================================================

static OpusEncoder*             s_pEncoder      = NULL;
static std::deque<s16>          s_CapRing;
static xbool                    s_bTalkHeld     = FALSE;
static xbool                    s_bTalkHeldNow  = FALSE;        // set during this frame
static xbool                    s_bSending      = FALSE;
static f32                      s_Hangover      = 0.0f;
static u8                       s_Seq           = 0;
static bytes                    s_Pending;                      // frames not sent yet: [len][data]...
static s32                      s_nPending      = 0;
static f32                      s_MicLevel      = 0.0f;
static f32                      s_IdleTime      = 99.0f;                // seconds since the talk button was held
static std::deque<bytes>        s_ClientOut;                    // client: to the host
static std::map<conn_mgr*, std::deque<bytes> > s_HostOut;       // host: to each PC
static s32                      s_nSent         = 0;
static s32                      s_nReceived     = 0;
static s32                      s_nPlayed       = 0;
static xbool                    s_bWasActive    = FALSE;
static xbool                    s_bFakeMic      = FALSE;
static f32                      s_FakePhase     = 0.0f;
static f32                      s_FakeTime      = 0.0f;

//==============================================================================
//  Places
//==============================================================================

static actor* ActorOfSlot( s32 Slot )
{
    object* p = IN_RANGE( 0, Slot, 31 ) ? (object*)NetObjMgr.GetObjFromSlot( Slot ) : NULL;
    return ( p && ((p->GetType() == object::TYPE_PLAYER) || (p->GetType() == object::TYPE_NET_GHOST)) ) ? (actor*)p : NULL;
}

static player* LocalPlayer( s32 Index )
{
    const s32 Slot = g_NetworkMgr.GetLocalPlayerSlot( Index );
    object*   pObj = IN_RANGE( 0, Slot, 31 ) ? (object*)NetObjMgr.GetObjFromSlot( Slot ) : NULL;
    return ( pObj && (pObj->GetType() == object::TYPE_PLAYER) ) ? (player*)pObj : NULL;
}

static s32 LocalCount( void )
{
    return MINMAX( 1, g_NetworkMgr.GetLocalPlayerCount(), 4 );
}

//  How loud the voice of Slot is for the players of this PC, and from where (-1 left, +1 right).
//  The nearest local player decides.
static void Hearing( s32 Slot, f32& Gain, f32& Pan )
{
    Gain = 1.0f;
    Pan  = 0.0f;
    actor* pSpeaker = ActorOfSlot( Slot );
    if( !pSpeaker )
        return;                                     // not in the world (yet): heard close by
    const vector3 At = pSpeaker->GetPosition();
    const f32     Full = 6.0f * 100.0f;              // units are centimeters
    const f32     Far  = (f32)s_Set.Range * 100.0f;
    f32           Best = -1.0f;
    for( s32 i = 0; i < LocalCount(); i++ )
    {
        player* pMe = LocalPlayer( i );
        if( !pMe )
            continue;
        if( pMe == (player*)pSpeaker )
            continue;
        view&          View = pMe->GetSimulationView();
        const vector3  Ear  = View.GetPosition();
        const f32      d    = (At - Ear).Length();
        f32            g    = 1.0f;
        if( d > Full )
        {
            const f32 t = MAX( 0.0f, (Far - d) / MAX( Far - Full, 1.0f ) );
            g = t * t;
        }
        if( g > Best )
        {
            Best = g;
            Gain = g;
            const vector3 L = View.ConvertW2V( At );        // x: to the right
            const f32     Flat = x_sqrt( L.GetX() * L.GetX() + L.GetZ() * L.GetZ() );
            Pan = (Flat > 50.0f) ? MINMAX( -1.0f, L.GetX() / Flat, 1.0f ) * 0.85f : 0.0f;
        }
    }
    if( Best < 0.0f )
    {
        Gain = 1.0f;
        Pan  = 0.0f;
    }
}

static xbool IsMutedSlot( s32 Slot )
{
    if( s_Set.Muted.empty() || !IN_RANGE( 0, Slot, NET_MAX_PLAYERS - 1 ) )
        return FALSE;
    const char* pName = GameMgr.GetScore().Player[ Slot ].NName;
    return pName && pName[0] && IsMuted( pName );
}

//==============================================================================
//  Sending
//==============================================================================

static s32 MySlot( void )
{
    return g_NetworkMgr.GetLocalPlayerSlot( 0 );
}

static xbool IAmMutant( void )
{
    player* pMe = LocalPlayer( 0 );
    return pMe && pMe->IsMutated();
}

static void BuildPacket( bytes& Out, s32 Slot, u8 Flags, u8 Seq, const u8* pFrames, s32 nFrames, s32 FrameBytes )
{
    Out.clear();
    Out.push_back( (u8)Slot );
    Out.push_back( Flags );
    Out.push_back( Seq );
    Out.push_back( (u8)nFrames );
    for( s32 i = 0; i < FrameBytes; i++ )
        Out.push_back( pFrames[i] );
}

static void Queue( const bytes& Packet, conn_mgr* pExcept )
{
    if( g_NetworkMgr.IsServer() )
    {
        for( std::map<conn_mgr*, std::deque<bytes> >::iterator it = s_HostOut.begin(); it != s_HostOut.end(); ++it )
        {
            if( it->first == pExcept )
                continue;
            it->second.push_back( Packet );
            while( it->second.size() > MAX_OUT_PACKETS )
                it->second.pop_front();
        }
    }
    else
    {
        s_ClientOut.push_back( Packet );
        while( s_ClientOut.size() > MAX_OUT_PACKETS )
            s_ClientOut.pop_front();
    }
}

static u8 s_PendingFirstSeq = 0;

static void Flush( xbool bEnd )
{
    if( s_nPending == 0 && !bEnd )
        return;
    bytes Packet;
    u8 Flags = (u8)((IAmMutant() ? FLAG_MUTANT : 0) | (bEnd ? FLAG_END : 0));
    BuildPacket( Packet, MySlot(), Flags, s_PendingFirstSeq, s_Pending.empty() ? NULL : &s_Pending[0], s_nPending, (s32)s_Pending.size() );
    Queue( Packet, NULL );
    s_nSent += s_nPending;
    s_Pending.clear();
    s_nPending = 0;
}

static void Encode( const s16* pPcm )
{
    u8 Out[ MAX_FRAME_BYTES ];
    const int n = opus_encode( s_pEncoder, pPcm, FRAME, Out, MAX_FRAME_BYTES );
    if( n <= 0 )
        return;
    if( s_nPending == 0 )
        s_PendingFirstSeq = s_Seq;
    s_Seq++;
    s_Pending.push_back( (u8)n );
    s_Pending.insert( s_Pending.end(), Out, Out + n );
    s_nPending++;
    if( s_nPending >= FRAMES_PER_PACKET )
        Flush( FALSE );
}

static void Capture( f32 DeltaTime )
{
    if( !s_pCapture )
    {
        if( !s_bFakeMic )
            return;
    }
    else
    {
        s16 Buffer[ FRAME * 4 ];
        for( ;; )
        {
            const int Got = SDL_GetAudioStreamData( s_pCapture, Buffer, (int)sizeof(Buffer) );
            if( Got <= 0 )
                break;
            for( int i = 0; i < Got / 2; i++ )
                s_CapRing.push_back( Buffer[i] );
            if( Got < (int)sizeof(Buffer) )
                break;
        }
    }

    if( s_bFakeMic )
    {
        //  TEST ONLY: a pulsing tone in place of a voice, and the talk button pressed.
        s_FakeTime += DeltaTime;
        const s32 n = (s32)(DeltaTime * RATE);
        for( s32 i = 0; i < n; i++ )
        {
            s_FakePhase += 2.0f * 3.14159265f * 220.0f / RATE;
            if( s_FakePhase > 6.2831853f )
                s_FakePhase -= 6.2831853f;
            const f32 Env = (fmodf( s_FakeTime, 2.0f ) < 1.2f) ? 1.0f : 0.0f;
            s_CapRing.push_back( (s16)(sinf( s_FakePhase ) * 9000.0f * Env) );
        }
    }

    while( (s32)s_CapRing.size() >= FRAME )
    {
        s16 Pcm[ FRAME ];
        f64 Energy = 0.0;
        const f32 Mul = (f32)s_Set.MicVolume / 100.0f;
        for( s32 i = 0; i < FRAME; i++ )
        {
            f32 v = (f32)s_CapRing.front() * Mul;
            s_CapRing.pop_front();
            v = MINMAX( -32000.0f, v, 32000.0f );
            Pcm[i] = (s16)v;
            Energy += (f64)v * (f64)v;
        }
        const f32 Rms = (f32)x_sqrt( (f32)(Energy / FRAME) ) / 32768.0f;
        s_MicLevel = MAX( Rms * 4.0f, s_MicLevel * 0.9f );

        xbool bTalk = FALSE;
        if( s_Set.Mode == MODE_PUSH_TO_TALK )
            bTalk = s_bTalkHeld || s_bFakeMic;
        else if( s_Set.Mode == MODE_VOICE_ACTIVATION )
        {
            if( Rms > 0.012f )
                s_Hangover = 0.4f;
            bTalk = s_Hangover > 0.0f;
            s_Hangover -= 0.02f;
        }
        if( s_bFakeMic )
            bTalk = (fmodf( s_FakeTime, 2.0f ) < 1.2f);

        if( bTalk )
        {
            s_bSending = TRUE;
            Encode( Pcm );
        }
        else if( s_bSending )
        {
            s_bSending = FALSE;
            Flush( TRUE );
        }
    }
    (void)DeltaTime;
}

//==============================================================================
//  Receiving and mixing
//==============================================================================

static void PlayFrames( s32 Slot, u8 Flags, u8 Seq, const u8* pData, s32 nFrames, s32 Bytes )
{
    if( !IN_RANGE( 0, Slot, MAX_SPEAKERS - 1 ) || IsMutedSlot( Slot ) || s_Set.Mode == MODE_OFF )
        return;
    if( g_NetworkMgr.IsLocal( Slot ) )
        return;
    OpenPlayback();
    voice& V = s_Voices[ Slot ];
    if( !V.pDecoder )
    {
        int Err = 0;
        V.pDecoder = opus_decoder_create( RATE, 1, &Err );
        if( !V.pDecoder )
            return;
        VoiceFilterInit( V );
    }
    V.bMutant = (Flags & FLAG_MUTANT) != 0;
    V.SinceRx = 0.0f;
    s32 At = 0;
    for( s32 f = 0; f < nFrames; f++ )
    {
        if( At >= Bytes )
            break;
        const s32 Len = pData[At++];
        if( (Len <= 0) || (At + Len > Bytes) )
            break;
        const u8 ThisSeq = (u8)(Seq + f);
        f32      Pcm[ FRAME ];
        //  lost frames: let the decoder guess
        if( V.bSeq )
        {
            s32 Missing = (s32)(u8)(ThisSeq - V.NextSeq);
            if( Missing > 0 && Missing < 4 )
            {
                for( s32 m = 0; m < Missing; m++ )
                {
                    if( opus_decode_float( V.pDecoder, NULL, 0, Pcm, FRAME, 0 ) == FRAME )
                        for( s32 i = 0; i < FRAME; i++ )
                            V.Ring.push_back( Pcm[i] );
                    V.Lost++;
                }
            }
            else if( Missing >= 4 && Missing < 128 )
            {
                V.Ring.clear();
            }
        }
        V.bSeq    = TRUE;
        V.NextSeq = (u8)(ThisSeq + 1);
        const int n = opus_decode_float( V.pDecoder, pData + At, Len, Pcm, FRAME, 0 );
        At += Len;
        if( n != FRAME )
            continue;
        f32 Sum = 0.0f;
        for( s32 i = 0; i < FRAME; i++ )
        {
            V.Ring.push_back( Pcm[i] );
            Sum += Pcm[i] * Pcm[i];
        }
        V.Loudness = MINMAX( 0.0f, x_sqrt( Sum / FRAME ) * 4.0f, 1.0f );
        V.Frames++;
        s_nReceived++;
    }
    if( (s32)V.Ring.size() > RING_MAX )
        V.Ring.erase( V.Ring.begin(), V.Ring.begin() + (V.Ring.size() - RING_MAX / 2) );
    V.bEnding = (Flags & FLAG_END) != 0;
    V.Speaking = 0.35f;
}

static void MixChunk( f32* pLeft, f32* pRight, xbool bLog )
{
    for( s32 i = 0; i < FRAME; i++ )
        pLeft[i] = pRight[i] = 0.0f;
    const f32 Master = (f32)s_Set.Volume / 100.0f;
    for( s32 Slot = 0; Slot < MAX_SPEAKERS; Slot++ )
    {
        voice& V = s_Voices[ Slot ];
        if( !V.pDecoder )
            continue;
        if( !V.bPlaying )
        {
            if( (s32)V.Ring.size() >= JITTER_START )
            {
                V.bPlaying = TRUE;
                if( !V.bMutant )
                    V.ClickLeft = 0.04f;
            }
            else
                continue;
        }
        f32 Voice[ FRAME ];
        s32 nHave = MIN( (s32)V.Ring.size(), (s32)FRAME );
        for( s32 i = 0; i < FRAME; i++ )
        {
            if( i < nHave )
            {
                Voice[i] = V.Ring.front();
                V.Ring.pop_front();
            }
            else
                Voice[i] = 0.0f;
        }
        xbool bStop = FALSE;
        if( nHave < FRAME )
            bStop = TRUE;                           // ran dry
        if( V.bEnding && V.Ring.empty() )
            bStop = TRUE;

        f32 Gain, Pan;
        Hearing( Slot, Gain, Pan );
        V.LastGain = Gain;
        V.LastPan  = Pan;
        const f32 Start = V.Gain;
        V.Gain = Gain;

        //  constant power pan
        const f32 Angle = (Pan + 1.0f) * 0.78539816f;
        const f32 L = cosf( Angle );
        const f32 R = sinf( Angle );

        for( s32 i = 0; i < FRAME; i++ )
        {
            f32 x = Voice[i];
            if( !V.bMutant )
            {
                x = V.Lp[1].Run( V.Lp[0].Run( V.Hp[1].Run( V.Hp[0].Run( x ) ) ) );
                x = tanhf( x * 2.2f ) * 0.62f;      // a little grit
                x += Noise() * 0.012f;              // radio hiss
                if( V.ClickLeft > 0.0f )
                {
                    x += Noise() * 0.22f;
                    V.ClickLeft -= 1.0f / RATE;
                }
            }
            const f32 g = (Start + (Gain - Start) * ((f32)i / FRAME)) * Master;
            pLeft [i] += x * g * L * 1.41f;
            pRight[i] += x * g * R * 1.41f;
        }
        if( bStop )
        {
            V.bPlaying = FALSE;
            V.bEnding  = FALSE;
            V.bSeq     = FALSE;
            V.Ring.clear();
            V.Gain = 0.0f;
        }
        (void)bLog;
    }
}

static void Play( f32 DeltaTime )
{
    for( s32 i = 0; i < MAX_SPEAKERS; i++ )
    {
        voice& V = s_Voices[i];
        V.SinceRx += DeltaTime;
        V.Speaking = MAX( 0.0f, V.Speaking - DeltaTime );
        //  a voice that went silent without the end flag (lost packet): stop
        if( V.bPlaying && (V.SinceRx > 0.5f) && V.Ring.empty() )
        {
            V.bPlaying = FALSE;
            V.bSeq     = FALSE;
        }
    }
    if( !s_pPlayback )
        return;
    f32 Left[ FRAME ], Right[ FRAME ];
    for( s32 Chunk = 0; Chunk < 6; Chunk++ )
    {
        if( SDL_GetAudioStreamQueued( s_pPlayback ) >= PLAY_AHEAD * 4 )
            break;
        MixChunk( Left, Right, FALSE );
        s16 Out[ FRAME * 2 ];
        for( s32 i = 0; i < FRAME; i++ )
        {
            Out[i*2+0] = (s16)(MINMAX( -1.0f, Left [i], 1.0f ) * 30000.0f);
            Out[i*2+1] = (s16)(MINMAX( -1.0f, Right[i], 1.0f ) * 30000.0f);
        }
        SDL_PutAudioStreamData( s_pPlayback, Out, (int)sizeof(Out) );
        s_nPlayed++;
    }
}

//==============================================================================
//  Game hooks
//==============================================================================

static void Shutdown( void )
{
    Flush( FALSE );
    CloseCapture();
    if( s_pPlayback )
    {
        SDL_DestroyAudioStream( s_pPlayback );
        s_pPlayback = NULL;
    }
    if( s_pEncoder )
    {
        opus_encoder_destroy( s_pEncoder );
        s_pEncoder = NULL;
    }
    for( s32 i = 0; i < MAX_SPEAKERS; i++ )
        VoiceReset( s_Voices[i] );
    s_CapRing.clear();
    s_ClientOut.clear();
    s_HostOut.clear();
    s_Pending.clear();
    s_nPending = 0;
    s_bSending = FALSE;
    s_bWasActive = FALSE;
}

void Reset( void )
{
    for( s32 i = 0; i < MAX_SPEAKERS; i++ )
    {
        VoiceReset( s_Voices[i] );
        VoiceFilterInit( s_Voices[i] );
    }
    s_ClientOut.clear();
    for( std::map<conn_mgr*, std::deque<bytes> >::iterator it = s_HostOut.begin(); it != s_HostOut.end(); ++it )
        it->second.clear();
    s_Pending.clear();
    s_nPending = 0;
    s_bSending = FALSE;
}

void SetTalkHeld( xbool bHeld )
{
    if( bHeld )
        s_bTalkHeldNow = TRUE;
}

xbool IsSpeaking( s32 Slot )
{
    if( !IN_RANGE( 0, Slot, MAX_SPEAKERS - 1 ) )
        return FALSE;
    if( g_NetworkMgr.IsLocal( Slot ) && (Slot == MySlot()) )
        return s_bSending;
    return s_Voices[ Slot ].Speaking > 0.0f;
}

xbool IsMicOpen( void )
{
    return s_bSending;
}

void Advance( f32 DeltaTime )
{
    if( !OnlineCoop_IsActive() )
    {
        if( s_bWasActive )
            Shutdown();
        return;
    }
    if( !s_bWasActive )
    {
        s_bWasActive = TRUE;
        Load();
        s_bFakeMic = x_getenv( "A51_VOICE_FAKE_MIC" ) && x_getenv( "A51_VOICE_FAKE_MIC" )[0] == '1';
        for( s32 i = 0; i < MAX_SPEAKERS; i++ )
            VoiceFilterInit( s_Voices[i] );
    }
    s_bTalkHeld    = s_bTalkHeldNow;
    s_bTalkHeldNow = FALSE;
    DeltaTime      = MINMAX( 0.0f, DeltaTime, 0.25f );

    if( s_Set.Mode == MODE_OFF )
    {
        CloseCapture();
        return;
    }

    //  the host has nobody to talk to until a PC is connected
    const xbool bAnyone = !g_NetworkMgr.IsServer() || !s_HostOut.empty();

    if( !s_pEncoder )
    {
        int Err = 0;
        s_pEncoder = opus_encoder_create( RATE, 1, OPUS_APPLICATION_VOIP, &Err );
        if( s_pEncoder )
        {
            opus_encoder_ctl( s_pEncoder, OPUS_SET_BITRATE( 20000 ) );
            opus_encoder_ctl( s_pEncoder, OPUS_SET_COMPLEXITY( 5 ) );
            opus_encoder_ctl( s_pEncoder, OPUS_SET_PACKET_LOSS_PERC( 10 ) );
            opus_encoder_ctl( s_pEncoder, OPUS_SET_INBAND_FEC( 0 ) );
        }
    }
    if( s_pCapture && (s_CaptureName != s_Set.Mic) )
        CloseCapture();
    //  Push to talk: the microphone is only open while the button is held (and a moment after).
    s_IdleTime = s_bTalkHeld ? 0.0f : s_IdleTime + DeltaTime;
    const xbool bWantMic = (s_Set.Mode != MODE_PUSH_TO_TALK) || (s_IdleTime < 1.5f);
    if( s_pCapture && !bWantMic && !s_bSending )
    {
        CloseCapture();
        s_CapRing.clear();
    }
    s_RetryTime -= DeltaTime;
    if( !s_pCapture && bAnyone && bWantMic && !s_bFakeMic && (s_RetryTime <= 0.0f) )
    {
        s_RetryTime = 1.0f;
        OpenCapture();
    }
    if( s_pEncoder && bAnyone )
        Capture( DeltaTime );
    else
        s_CapRing.clear();
    OpenPlayback();
    Play( DeltaTime );
    UpdateSeen( DeltaTime );
#ifdef A51_LOCAL_COOP_QA
    QaLog();
#endif
}

void Tick( conn_mgr& Conn )
{
    if( !OnlineCoop_IsActive() || !s_bWasActive )
        return;
    std::deque<bytes>* pOut = NULL;
    if( Conn.IsServer() )
        pOut = &s_HostOut[ &Conn ];
    else
        pOut = &s_ClientOut;
    for( s32 n = 0; (n < 3) && !pOut->empty(); n++ )
    {
        const bytes& P = pOut->front();
        netstream Stream;
        Conn.OpenPacket( Stream, CONN_PACKET_COOP_VOICE );
        Stream.WriteU16( (u16)P.size() );
        Stream.WriteBits( &P[0], (s32)P.size() * 8 );
        Stream.Close();
        Conn.SendCoop( Stream );
        pOut->pop_front();
    }
}

void Receive( conn_mgr& Conn, netstream& Stream )
{
    u8  Data[ 512 ];
    u16 Length = 0;
    if( !OnlineCoop_IsActive() || !s_bWasActive || !Stream.CanRead( 16 ) )
        return;
    Stream.ReadU16( Length );
    if( (Length < 4) || (Length > sizeof(Data)) || !Stream.CanRead( Length * 8 ) )
        return;
    Stream.ReadBits( Data, Length * 8 );

    s32 Slot   = Data[0];
    u8  Flags  = Data[1];
    u8  Seq    = Data[2];
    s32 nFrame = Data[3];
    if( nFrame < 1 || nFrame > 8 )
        return;
    if( Conn.IsServer() )
    {
        //  from a joining PC: its own first player's place, whatever it says
        const s32 Real = g_NetworkMgr.GetClientPlayerSlot( Conn.GetClientIndex(), 0 );
        if( !IN_RANGE( 0, Real, MAX_SPEAKERS - 1 ) )
            return;
        Slot = Real;
        bytes Packet( Data, Data + Length );
        Packet[0] = (u8)Slot;
        Queue( Packet, &Conn );
    }
    PlayFrames( Slot, Flags, Seq, Data + 4, nFrame, (s32)Length - 4 );
}

//==============================================================================
//  Settings
//==============================================================================

s32 MicCount( void )
{
    ReadMics();
    return (s32)s_Mics.Name.size();
}

const char* MicName( s32 Index )
{
    ReadMics();
    return IN_RANGE( 0, Index, (s32)s_Mics.Name.size() - 1 ) ? s_Mics.Name[ Index ].c_str() : "Default microphone";
}

s32 Mic( void )
{
    Load();
    ReadMics();
    for( size_t i = 1; i < s_Mics.Name.size(); i++ )
        if( s_Mics.Name[i] == s_Set.Mic )
            return (s32)i;
    return 0;
}

void SetMic( s32 Index )
{
    Load();
    ReadMics();
    s_Set.Mic = ( Index > 0 && Index < (s32)s_Mics.Name.size() ) ? s_Mics.Name[ Index ] : std::string();
    LocalCoop_SetConfigText( "voice_mic", s_Set.Mic.c_str() );
}

static std::string SeenAt( s32 Index )
{
    Load();
    size_t Start = 0;
    for( s32 i = 0; ; i++ )
    {
        const size_t End = s_Seen.find( ';', Start );
        if( i == Index )
            return s_Seen.substr( Start, End == std::string::npos ? std::string::npos : End - Start );
        if( End == std::string::npos )
            return std::string();
        Start = End + 1;
    }
}

s32 SeenCount( void )
{
    Load();
    if( s_Seen.empty() )
        return 0;
    s32 n = 1;
    for( size_t i = 0; i < s_Seen.size(); i++ )
        n += (s_Seen[i] == ';') ? 1 : 0;
    return MIN( n, 3 );
}

const char* SeenName( s32 Index )
{
    static std::string s_Out[3];
    if( !IN_RANGE( 0, Index, 2 ) )
        return "";
    s_Out[Index] = SeenAt( Index );
    return s_Out[Index].c_str();
}

s32  MicVolume( void ) { Load(); return s_Set.MicVolume; }
s32  Volume   ( void ) { Load(); return s_Set.Volume; }
s32  Mode     ( void ) { Load(); return s_Set.Mode; }
s32  Range    ( void ) { Load(); return s_Set.Range; }
f32  MicLevel ( void ) { return MIN( s_MicLevel, 1.0f ); }

void SetMicVolume( s32 Percent ) { Load(); s_Set.MicVolume = MINMAX( 0, Percent, 200 ); SaveNumber( "voice_mic_volume", s_Set.MicVolume ); }
void SetVolume   ( s32 Percent ) { Load(); s_Set.Volume    = MINMAX( 0, Percent, 200 ); SaveNumber( "voice_volume",     s_Set.Volume ); }
void SetMode     ( s32 Mode )    { Load(); s_Set.Mode = MINMAX( 0, Mode, MODE_COUNT - 1 ); SaveNumber( "voice_mode", s_Set.Mode ); }

xbool IsMuted( const char* pName )
{
    Load();
    if( !pName || !pName[0] )
        return FALSE;
    const std::string Key = std::string( ";" ) + pName + ";";
    return (std::string( ";" ) + s_Set.Muted + ";").find( Key ) != std::string::npos;
}

void SetMuted( const char* pName, xbool bMuted )
{
    Load();
    if( !pName || !pName[0] || strchr( pName, ';' ) )
        return;
    const xbool bNow = IsMuted( pName );
    if( bNow == !!bMuted )
        return;
    if( bMuted )
    {
        if( !s_Set.Muted.empty() )
            s_Set.Muted += ";";
        s_Set.Muted += pName;
    }
    else
    {
        const std::string All = std::string( ";" ) + s_Set.Muted + ";";
        const std::string Key = std::string( ";" ) + pName + ";";
        std::string       Rest = All;
        const size_t      At = Rest.find( Key );
        Rest.erase( At, Key.size() - 1 );
        s_Set.Muted = Rest.substr( 1, Rest.size() >= 2 ? Rest.size() - 2 : 0 );
    }
    LocalCoop_SetConfigText( "voice_muted", s_Set.Muted.c_str() );
}

#ifdef A51_LOCAL_COOP_QA
void QaLog( void )
{
    static f32 s_Last = 0.0f;
    const f32  Now = (f32)x_GetTimeSec();
    if( !s_bWasActive || (Now - s_Last) < 5.0f )
        return;
    s_Last = Now;
    s32 Heard = 0;
    for( s32 i = 0; i < MAX_SPEAKERS; i++ )
        Heard += s_Voices[i].Frames;
    qa_bot_Log( "voice: mode=%d mic=%d sent=%d received=%d heard=%d lost=%d mixed=%d", (int)s_Set.Mode, s_pCapture ? 1 : 0,
                (int)s_nSent, (int)s_nReceived, (int)Heard, 0, (int)s_nPlayed );
    for( s32 i = 0; i < MAX_SPEAKERS; i++ )
        if( s_Voices[i].Frames > 0 )
            qa_bot_Log( "voice: slot %d frames=%d lost=%d gain=%.2f pan=%.2f mutant=%d", (int)i, (int)s_Voices[i].Frames, (int)s_Voices[i].Lost,
                        (double)s_Voices[i].LastGain, (double)s_Voices[i].LastPan, (int)s_Voices[i].bMutant );
}
#endif

}   // namespace coop_voice

#endif
