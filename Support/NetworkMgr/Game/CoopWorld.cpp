//==============================================================================
//
//  CoopWorld.cpp
//
//  Online Co-op, stage 2: the host's world on the joining PC.  See CoopWorld.hpp.
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopWorld.hpp"
#include "CoopLog.hpp"
#include "CoopPerf.hpp"

#ifdef A51_LOCAL_COOP
#ifdef A51_LOCAL_COOP_QA
#include <algorithm>
#include <chrono>
#include "Input/backend/sdl/qa_bot.hpp"
#endif
#ifndef X_EDITOR
#include "Dialogs/CoopChat.hpp"
#endif

void CoopWriteRanged( bitstream& BS, const char* pName, s32 Value, s32 Min, s32 Max )
{
    (void)pName;
    if( OnlineCoop_IsActive() && !IN_RANGE( Min, Value, Max ) )
    {
#ifdef A51_LOCAL_COOP_QA
        static s32 s_nLogged = 0;
        if( s_nLogged++ < 20 )
            qa_bot_Log( "online: %s=%d is outside %d..%d", pName, (int)Value, (int)Min, (int)Max );
#endif
        Value = MINMAX( Min, Value, Max );
    }
    BS.WriteRangedS32( Value, Min, Max );
}
#endif

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Connection/ConnMgr.hpp"
#include "NetworkMgr/Connection/GameServer.hpp"
#include "NetworkMgr/Game/GameMgr.hpp"
#include "NetworkMgr/Voice/CoopVoice.hpp"
#include "NetworkMgr/Replication/NetObjMgr.hpp"
#include "Objects/HudObject.hpp"
#include "Objects/Player/Player.hpp"
#include "StateMgr/StateMgr.hpp"
#include "Objects/NetGhost.hpp"
#include "Objects/Render/PostEffectMgr.hpp"
#include "Objects/FocusObject.hpp"
#include "Objects/Cinema.hpp"
#include "Objects/NewWeapon.hpp"
#include "Objects/Turret.hpp"
#include "Objects/AnimSurface.hpp"
#include "CollisionMgr/PolyCache.hpp"
#include "CollisionMgr/CollisionMgr.hpp"
#include "Objects/AlienShield.hpp"
#include "Objects/AlienOrb.hpp"
#include "Objects/AlienSpawnTube.hpp"
#include "Objects/DestructibleObj.hpp"
#include "Objects/SuperDestructible.hpp"
#include "Characters/Character.hpp"
#include "Characters/MutantTank/Mutant_Tank.hpp"
#include "CoopLobby.hpp"
#include "Characters/ActorEffects.hpp"
#include "ConversationMgr/ConversationMgr.hpp"
#include "InputMgr/GamePad.hpp"
#include "PainMgr/Pain.hpp"
#include "TemplateMgr/TemplateMgr.hpp"
#include "StringMgr/StringMgr.hpp"
#include "NetworkMgr/Messages/MsgMgr.hpp"
#include "TriggerEx/TriggerEx_Object.hpp"
#include "TriggerEx/TriggerEx_Actions.hpp"
#include "TriggerEx/Actions/action_man_turret.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#include <time.h>
#endif

#include <deque>
#include <string>
#include <vector>

//==============================================================================
//  SMALL TOOLS
//==============================================================================

extern s32 g_Difficulty;

typedef std::vector<u8> bytes;

struct coop_writer
{
    bytes   B;
    void    Raw     ( const void* p, s32 n )    { const u8* c = (const u8*)p; B.insert( B.end(), c, c + n ); }
    void    U8      ( u8  v )                   { B.push_back( v ); }
    void    U16     ( u16 v )                   { Raw( &v, 2 ); }
    void    U32     ( u32 v )                   { Raw( &v, 4 ); }
    void    G       ( guid v )                  { u32 h = v.GetHigh(), l = v.GetLow(); U32( h ); U32( l ); }
    void    F       ( f32 v )                   { Raw( &v, 4 ); }
    void    V       ( const vector3& v )        { F( v.GetX() ); F( v.GetY() ); F( v.GetZ() ); }
    void    A       ( radian v )                { U16( (u16)(s16)( x_ModAngle2( v ) * (32767.0f / PI) ) ); }
    void    S       ( const char* p )
    {
        const s32 n = p ? MIN( (s32)x_strlen( p ), 250 ) : 0;
        U8( (u8)n );
        Raw( p, n );
    }
};

//  A short or damaged packet gives zeros and sets Bad.
struct coop_reader
{
    const u8*   p;
    s32         n;
    xbool       Bad;

    coop_reader( const u8* pData, s32 Length ) : p( pData ), n( Length ), Bad( FALSE ) {}
    void    Raw     ( void* pOut, s32 Count )
    {
        if( Count > n )
        {
            x_memset( pOut, 0, Count );
            Bad = TRUE;
            n   = 0;
            return;
        }
        x_memcpy( pOut, p, Count );
        p += Count;
        n -= Count;
    }
    u8      U8      ( void )    { u8  v; Raw( &v, 1 ); return v; }
    u16     U16     ( void )    { u16 v; Raw( &v, 2 ); return v; }
    u32     U32     ( void )    { u32 v; Raw( &v, 4 ); return v; }
    guid    G       ( void )    { u32 h = U32(), l = U32(); return guid( ((u64)h << 32) | (u64)l ); }
    f32     F       ( void )    { f32 v; Raw( &v, 4 ); if( !x_isvalid( v ) ) { Bad = TRUE; v = 0.0f; } return v; }
    vector3 V       ( void )    { const f32 x = F(), y = F(), z = F(); return vector3( x, y, z ); }
    radian  A       ( void )    { return (radian)(s16)U16() * (PI / 32767.0f); }
    std::string S   ( void )
    {
        char Text[256];
        const s32 c = U8();
        Raw( Text, c );
        return Bad ? std::string() : std::string( Text, c );
    }
};

//==============================================================================
//  THE LINK: ordered, reliable events
//==============================================================================

enum
{
    // host to client
    EV_ACTION = 1,          // a script action ran
    EV_ADD,                 // an enemy (or friend) exists
    EV_DEATH,
    EV_REMOVE,
    EV_SYNC_DONE,           // everything that happened before the client joined has been sent
    EV_SPEAK,
    EV_THING,               // both ways: a turret, shield or breakable object lost health
    EV_SURFACE,             // a lift, train or other animated surface: where it is in its animation
    EV_PLACE,               // the client's player stands here now
    EV_RULES,               // the host's co-op settings
    EV_GUNNER,              // both ways: a player got into a turret, or out of it
    EV_ORB,                 // an alien orb exists or does something else now
    EV_ORB_GONE,
    EV_RESTART,             // the attempt is over: fade out, the last checkpoint follows
    EV_CHAT,                // both ways: somebody wrote (CoopChat.cpp)
    EV_PACKAGE,             // a character's own set of animations (he threw his weapon away, or a script changed it)
    // client to host
    EV_DAMAGE = 100,
    EV_READY,               // he has caught up with the level
    EV_SCAN,                // both ways: a player's scanner is on something (the blue box), or on nothing any more
    EV_PRESS,               // both ways: a player used a console, lift call or scanned thing (focus or lore object)
};

static const s32 PACKET_BYTES   = 780;      // netstream holds 896 with the headers
static const s32 EVENT_BYTES    = 520;      // of them for events while there are also enemy states to send
static const f32 SEND_INTERVAL  = 0.05f;
static const f32 RESEND_AFTER   = 0.25f;
static const f32 PIN_DAMAGE     = 100000.0f;    // he is dead already on that PC

struct coop_event
{
    u8      Type;
    bytes   Data;
};

struct coop_link
{
    u32                     Nonce;          // one per level load of the client; 0 = no link
    // sending
    std::deque<coop_event>  Out;            // Out[0] has the number OutBase
    u32                     OutBase;
    u32                     Next;           // next to send
    f32                     SinceProgress;
    // receiving
    u32                     Expect;
    std::deque<coop_event>  In;
    f32                     SendTimer;
    s32                     Cursor;         // host: whose state comes next

    void Reset( u32 NewNonce )
    {
        Nonce         = NewNonce;
        OutBase       = 0;
        Next          = 0;
        SinceProgress = 0.0f;
        Expect        = 0;
        SendTimer     = 0.0f;
        Cursor        = 0;
        Out.clear();
        In.clear();
    }

    void Push( u8 Type, const coop_writer& W )
    {
        coop_event E;
        E.Type = Type;
        E.Data = W.B;
        Out.push_back( E );
    }

    void Acked( u32 Received )              // the other side has everything below this number
    {
        while( !Out.empty() && ((s32)(Received - OutBase) > 0) )
        {
            Out.pop_front();
            OutBase++;
            SinceProgress = 0.0f;
        }
        if( (s32)(Next - OutBase) < 0 )
            Next = OutBase;
    }

    void WriteEvents( coop_writer& W, s32 Limit )
    {
        if( Out.empty() )
            SinceProgress = 0.0f;
        else if( SinceProgress > RESEND_AFTER )
        {
            Next          = OutBase;
            SinceProgress = 0.0f;
        }

        const u32 First = Next;
        u8        Count = 0;
        coop_writer E;
        while( (Next - OutBase < (u32)Out.size()) && (Count < 255) )
        {
            const coop_event& Ev = Out[ Next - OutBase ];
            if( (s32)(W.B.size() + E.B.size() + Ev.Data.size()) + 8 > Limit )
                break;
            E.U8 ( Ev.Type );
            E.U16( (u16)Ev.Data.size() );
            if( !Ev.Data.empty() )
                E.Raw( &Ev.Data[0], (s32)Ev.Data.size() );
            Next++;
            Count++;
        }
        W.U32( First );
        W.U8 ( Count );
        if( !E.B.empty() )
            W.Raw( &E.B[0], (s32)E.B.size() );
    }

    xbool ReadEvents( coop_reader& R )
    {
        u32       Seq   = R.U32();
        const s32 Count = R.U8();
        for( s32 i = 0; i < Count; i++, Seq++ )
        {
            coop_event E;
            E.Type = R.U8();
            const s32 Length = R.U16();
            if( R.Bad || (Length > R.n) )
                return FALSE;
            E.Data.assign( R.p, R.p + Length );
            R.p += Length;
            R.n -= Length;
            if( Seq == Expect )
            {
                Expect++;
                In.push_back( E );
            }
        }
        return !R.Bad;
    }
};

//==============================================================================
//  STATE
//==============================================================================

//  One enemy's state as it goes over the wire.
struct coop_state
{
    u8          Flags;
    vector3     Pos;
    radian      Yaw, AimH, AimV;
    u8          MoveStyle;
    s16         Anim;
    f32         Frame, Rate;
    s16         ShootAnim, MaskAnim;
    u8          Fire[2];
    u8          Target;                 // 0 none, 1..32 a player's slot + 1, 33 another enemy
    u16         TargetID;
    f32         Health;
    s8          Weapon;
    u8          Zone[2];
    std::string Group;                  // the animation's package, when it is not his own
    u8          Motion;                 // how the animation moves him (MotionBits)
    vector3     ScenePos;               // ST_SCENE: the spot that the cutscene's movement starts from
    radian      SceneYaw;
};

enum { ST_ACTIVE = 1, ST_AIMING = 2, ST_OTHER_GROUP = 4, ST_SHOOTING = 8, ST_SCENE = 16 /* a cutscene moves him */ };

struct coop_enemy                       // host
{
    u16         ID;
    guid        Guid;
    std::string Template;               // empty: placed in the level, the client has him too
    xbool       bDead;
    vector3     DeathDir;
    f32         SentAt[3];              // s_Clock, for each partner
    u8          Fire[2];
    xbool       bSeen;
    std::string Package;                // his own animations, as last told
};

struct coop_puppet                      // client
{
    u16         ID;
    guid        Guid;                   // here
    xbool       bHasState;
    xbool       bFirst;
    xbool       bDying;
    f32         DyingTime;
    coop_state  State;
    u32         StateTime;              // the host's clock, ms
    f32         StateAge;
    vector3     Velocity;
    u8          FireSeen[2];
    s32         PendingShots[2];
    f32         ShotTimer;
    xbool       bFiring;                // inside a shot that the host ordered
    s16         MaskSeen;               // the host's upper-body animation already started here
    f32         SceneWait;              // seconds that the host's cutscene with him runs and this PC's doesn't
    std::string Package;                // EV_PACKAGE, not done here yet
    f32         OwnLine;                // seconds that a line spoken here leads, not the host's animation
};

struct coop_done_action                 // host: what the scripts did, for a partner who joins later
{
    guid        Trigger;
    u8          bElse;
    u8          Index;
};

struct coop_pending_action              // client
{
    coop_done_action    Action;
    f32                 Age;
};

//  Host: one of the other PCs.
struct coop_partner
{
    coop_link   Link;                   // Link.Nonce 0: nobody
    conn_mgr*   pConn;
    s32         Slots[4];               // his players (more than one: splitscreen on his PC)
    s32         nSlots;
    f32         ButtonTime[64];         // s_Clock until which the button counts
    guid        Focus[3];
    f32         FocusTime;
    f32         LastUse;                // his button set off a script
    f32         NoPlayer;               // seconds without his players
    f32         Silence;                // seconds since his last packet
    u32         ReadyMask;              // his players who have caught up, not yet reported
    xbool       bReady;                 // he has the level, with everything that happened

    void Reset( u32 Nonce, conn_mgr* pNewConn )
    {
        Link.Reset( Nonce );
        pConn     = pNewConn;
        nSlots    = 0;
        Focus[0]  = Focus[1] = Focus[2] = 0;
        FocusTime = LastUse = -100.0f;
        NoPlayer  = Silence = 0.0f;
        ReadyMask = 0;
        bReady    = FALSE;
        for( s32 i = 0; i < 64; i++ )
            ButtonTime[i] = -1.0f;
    }

    xbool Has( s32 Slot ) const
    {
        for( s32 i = 0; i < nSlots; i++ )
            if( Slots[i] == Slot )
                return TRUE;
        return FALSE;
    }
};

enum { MAX_PARTNERS = 3 };              // 4 players

static coop_partner                     s_Partners[ MAX_PARTNERS ]; // host
static coop_link                        s_Link;                     // client: to the host
static u32                              s_NonceCounter      = 0;
static std::vector<u32>                 s_DeadNonces;               // host: links of the previous level
static f32                              s_Clock             = 0.0f;

// host
static std::vector<coop_done_action>    s_History;
static std::vector<coop_enemy>          s_Enemies;
static std::vector<std::pair<guid, std::string> > s_Templates;      // who came from which template
static u16                              s_NextID            = 1;
static f32                              s_ScanTimer         = 0.0f;
static xbool                            s_bScanned          = FALSE;    // host: the level runs, the list of enemies is real
static xbool                            s_bApplyingDamage   = FALSE;
static xbool                            s_bHold             = FALSE;    // host: the level waits for the other PCs
static f64                              s_HoldFrom          = 0.0;
static s32                              s_nHoldFor          = 0;        // that many players; 0: whoever is connected
static s32                              s_nHoldReady        = 0;        // players in the level, and how many it waits for (all PCs)
static s32                              s_nHoldAll          = 0;        // 0: it runs

//  Who is down, and who is reviving whom: each PC tells about its own player, the host passes it on.
struct coop_member
{
    xbool   bDown;
    f32     Left;                       // seconds until he bleeds out
    f32     Progress;                   // of the revive, 0..1
    s32     Reviving;                   // the player he is reviving, or -1
    s32     Skin;                       // his body, or -1
    f32     Age;                        // seconds since it was told
};
static coop_member                      s_Team[32];
static f32                              s_MyReviveTime[4];          // for each player of this PC
static s32                              s_MyReviving[4];
static f32                              s_HostSilence       = 0.0f;     // client: seconds since the host's last packet
static xbool                            s_bHostCinema       = FALSE;    // client: the host watches a cutscene
//  The story turns the player into the mutant or back: that means everybody.  Afterwards each one
//  changes as he likes, unless the level forbids it (then all stay as the host is).
enum { STORY_SERIAL = 0x1F, STORY_FORM = 0x20, STORY_LOCKED = 0x40, STORY_NOW = 0x80 };
static u8                               s_Story             = 0;        // host: which change, and to what; client: the host's
static u8                               s_StoryDone[4];                 // client: the last one each player here has made
static xbool                            s_bStoryLocked      = FALSE;    // host: a mutant, and he can't change back
static xbool                            s_bSawCinema        = FALSE;    // client: a cutscene ran, for either
static f32                              s_CinemaOver        = 0.0f;     // client: seconds since it ended for the host
static xbool                            s_bFaded            = FALSE;    // client: dark until the next level is there
static xbool                            s_bGoingBack        = FALSE;    // client: the host goes back to the checkpoint, the same level comes again

// client
static std::vector<bytes>               s_StatePackets;             // received, applied in ClientAdvance
static std::vector<coop_puppet>         s_Puppets;
static std::vector<coop_pending_action> s_Pending;
static xbool                            s_bInLevel          = FALSE;
static xbool                            s_bSynced           = FALSE;
static xbool                            s_bReplay           = FALSE;
static u32                              s_ReadyAt           = 0;        // joining PC: tells the host it is ready at this picture of the level
static f64                              s_ReadyFrom         = 0.0;      // ... or 15 s after this
static xbool                            s_bCreating         = FALSE;    // the module itself creates an enemy
static f32                              s_CleanTimer        = 0.0f;
static f32                              s_ButtonLatch[64];
static guid                             s_FocusLatch[3];
static f32                              s_FocusLatchTime[3];
static f32                              s_CinemaMismatch[4];

// counters for the test log
static s32 s_nAnimSets = 0, s_nAnimNews = 0, s_nAnimJumps = 0, s_nAnimStray = 0, s_nAnimFrames = 0;    // joining PC: how well the characters follow
static s32 s_nActions = 0, s_nActionsBad = 0, s_nShots = 0, s_nHits = 0, s_nNoTemplate = 0;

#ifdef A51_LOCAL_COOP_QA
#define COOP_LOG(...)   do { qa_bot_Log( __VA_ARGS__ ); coop_log::Line( __VA_ARGS__ ); } while( 0 )
#else
#define COOP_LOG(...)   coop_log::Line( __VA_ARGS__ )
#endif

//==============================================================================
//  WHO IS WHO
//==============================================================================

xbool coop_world::IsHost( void )
{
    return OnlineCoop_IsActive() && g_NetworkMgr.IsServer();
}

xbool coop_world::InLevel( void )
{
    return s_bInLevel;
}

xbool coop_world::IsClient( void )
{
    return OnlineCoop_IsActive() && s_bInLevel && g_NetworkMgr.IsClient();
}

xbool coop_world::InReplay( void )
{
    return s_bReplay;
}

xbool coop_world::IsRemotePlayer( object* pObject )
{
    return pObject && (pObject->GetType() == object::TYPE_NET_GHOST) && IsHost();
}

//  Host: is there anybody to tell?
static xbool HasPartner( void )
{
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        if( s_Partners[i].Link.Nonce )
            return TRUE;
    return FALSE;
}

//  To every other PC (host) or to the host (client).
static void Tell( u8 Type, const coop_writer& W, coop_partner* pExcept = NULL )
{
    if( !coop_world::IsHost() )
    {
        if( s_Link.Nonce )
            s_Link.Push( Type, W );
        return;
    }
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        if( s_Partners[i].Link.Nonce && (&s_Partners[i] != pExcept) )
            s_Partners[i].Link.Push( Type, W );
}

static void ApplyScan( coop_reader& R );

static actor* ActorOfSlot( s32 Slot )
{
    object* p = IN_RANGE( 0, Slot, 31 ) ? (object*)NetObjMgr.GetObjFromSlot( Slot ) : NULL;
    return ( p && ((p->GetType() == object::TYPE_PLAYER) || (p->GetType() == object::TYPE_NET_GHOST)) ) ? (actor*)p : NULL;
}

//  Another PC's player: the first ghost here (on the client that is the host, as long as he is there).
static actor* RemoteActor( void )
{
    const slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_NET_GHOST );
    return ( Slot == SLOT_NULL ) ? NULL : (actor*)g_ObjMgr.GetObjectBySlot( Slot );
}

//  Client: the host's player.  Never local, and the first one in the game.
static actor* HostActor( void )
{
    for( s32 i = 0; i < 32; i++ )
    {
        actor* p = ActorOfSlot( i );
        if( p && (p->GetType() == object::TYPE_NET_GHOST) )
            return p;
    }
    return NULL;
}

//  This PC's players: one, or up to four in splitscreen.
static s32 LocalCount( void )
{
    return MINMAX( 1, g_NetworkMgr.GetLocalPlayerCount(), 4 );
}

static player* LocalPlayer( s32 Index = 0 )
{
    const s32 Slot = g_NetworkMgr.GetLocalPlayerSlot( Index );
    object*   pObj = IN_RANGE( 0, Slot, 31 ) ? (object*)NetObjMgr.GetObjFromSlot( Slot ) : NULL;
    return ( pObj && (pObj->GetType() == object::TYPE_PLAYER) ) ? (player*)pObj : NULL;
}

static character* FindCharacter( guid Guid )
{
    object* pObj = Guid ? g_ObjMgr.GetObjectByGuid( Guid ) : NULL;
    return ( pObj && pObj->IsKindOf( character::GetRTTI() ) ) ? (character*)pObj : NULL;
}

static void AllCharacters( std::vector<character*>& List )
{
    List.clear();
    for( s32 Type = 0; Type < object::TYPE_END_OF_LIST; Type++ )
    {
        slot_id Slot = g_ObjMgr.GetFirst( (object::type)Type );
        if( Slot == SLOT_NULL )
            continue;
        object* pFirst = g_ObjMgr.GetObjectBySlot( Slot );
        if( !pFirst || !pFirst->IsKindOf( character::GetRTTI() ) )
            continue;
        for( ; Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            if( pObj )
                List.push_back( (character*)pObj );
        }
    }
}

//------------------------------------------------------------------------------
//  Turrets, alien shields and breakable objects.  They stand in the level on both PCs and each PC
//  runs its own copy; what has to agree is how broken they are.  Each side reports a loss and
//  takes over the other's when that is worse, so the same shot never counts twice.
//------------------------------------------------------------------------------

struct coop_thing
{
    guid    Guid;
    u8      Type;
    u8      Stage;                  // THING_DEAD: destroyed
    f32     Health;
    xbool   bChanged;               // since the level began: for a partner who joins later
    xbool   bSeen;
};

enum { THING_DEAD = 255 };

static std::vector<coop_thing>  s_Things;
static f32                      s_ThingTimer = 0.0f;

class coop_things
{
public:
    static xbool Read( object& Obj, u8& Stage, f32& Health )
    {
        switch( Obj.GetType() )
        {
        case object::TYPE_TURRET:
        case object::TYPE_ALIEN_ORB_SPAWNER:
            {
                turret& T = (turret&)Obj;
                Health = MAX( T.m_Health, 0.0f );
                Stage  = (u8)( (Health <= 0.0f) ? THING_DEAD : 0 );
            }
            return TRUE;
        case object::TYPE_ALIEN_SHIELD:
            {
                alien_shield& T = (alien_shield&)Obj;
                Health = MAX( T.m_StageHealth, 0.0f );
                Stage  = (u8)( (T.m_iCurStage < 0) ? THING_DEAD : T.m_iCurStage );
            }
            break;
        case object::TYPE_DESTRUCTIBLE_OBJ:
            {
                destructible_obj& T = (destructible_obj&)Obj;
                Health = MAX( T.m_Health, 0.0f );
                Stage  = (u8)( (T.m_Destroyed || (Health <= 0.0f)) ? THING_DEAD : 0 );
            }
            break;
        case object::TYPE_SUPER_DESTRUCTIBLE_OBJ:
            {
                super_destructible_obj& T = (super_destructible_obj&)Obj;
                const xbool bStage = IN_RANGE( 0, T.m_CurrentStage, T.m_Stages.GetCount() - 1 );
                Health = bStage ? MAX( T.m_Stages[ T.m_CurrentStage ].m_Health, 0.0f ) : 0.0f;
                Stage  = (u8)( (T.m_Destroyed || !bStage) ? THING_DEAD : T.m_CurrentStage );
            }
            break;
        default:
            return FALSE;
        }
        if( Stage == THING_DEAD )
            Health = 0.0f;
        return TRUE;
    }

    static xbool Worse( u8 Stage, f32 Health, u8 ThanStage, f32 ThanHealth )
    {
        return (Stage > ThanStage) || ((Stage == ThanStage) && (Health < ThanHealth - 0.01f));
    }

    static void Hurt( object& Obj, guid Origin, f32 Damage )
    {
        pain Pain;
        Pain.SetupResolved( Origin, Obj.GetGuid(), Obj.GetBBox().GetCenter(), vector3( 0.0f, 0.0f, 1.0f ), Damage, 100.0f, 0 );
        if( Obj.GetType() == object::TYPE_TURRET )
            ((turret&)Obj).TakeDamage( Pain );      // no friend or foe check: it happened on the other PC
        else
            Obj.OnPain( Pain );
    }

    //  The normal damage, until this copy is as broken as the other one.
    static void Apply( guid Guid, u8 Stage, f32 Health, guid Origin )
    {
        u8  MyStage;
        f32 MyHealth;
        for( s32 i = 0; i < 16; i++ )
        {
            object* pObj = g_ObjMgr.GetObjectByGuid( Guid );
            if( !pObj || !Read( *pObj, MyStage, MyHealth ) || !Worse( Stage, Health, MyStage, MyHealth ) )
                break;
            Hurt( *pObj, Origin, (MyStage == Stage) ? (MyHealth - Health) : (MyHealth + 0.01f) );

            u8  NewStage;
            f32 NewHealth;
            pObj = g_ObjMgr.GetObjectByGuid( Guid );
            if( pObj && Read( *pObj, NewStage, NewHealth ) && !Worse( NewStage, NewHealth, MyStage, MyHealth ) )
                break;                              // it takes no damage here
        }
        COOP_LOG( "online thing %08X:%08X from the partner: stage=%d health=%.0f", Guid.GetHigh(), Guid.GetLow(), (int)Stage, Health );

        for( size_t i = 0; i < s_Things.size(); i++ )
        {
            coop_thing& T = s_Things[i];
            if( T.Guid != Guid )
                continue;
            //  what he told is no news for him
            if( Worse( Stage, Health, T.Stage, T.Health ) )
            {
                T.Stage  = Stage;
                T.Health = Health;
            }
            T.bChanged = TRUE;
        }
    }

    static void Push( const coop_thing& T, coop_link* pLink = NULL )
    {
        coop_writer W;
        W.G ( T.Guid );
        W.U8( T.Stage );
        W.F ( T.Health );
        if( pLink )
            pLink->Push( EV_THING, W );
        else
            Tell( EV_THING, W );
    }

    static void Scan( void )
    {
        static const object::type Types[] = { object::TYPE_TURRET, object::TYPE_ALIEN_ORB_SPAWNER, object::TYPE_ALIEN_SHIELD,
                                              object::TYPE_DESTRUCTIBLE_OBJ, object::TYPE_SUPER_DESTRUCTIBLE_OBJ };
        for( size_t i = 0; i < s_Things.size(); i++ )
            s_Things[i].bSeen = FALSE;

        size_t Hint = 0;                            // the lists keep their order: usually the next one
        for( s32 t = 0; t < (s32)( sizeof(Types) / sizeof(Types[0]) ); t++ )
        {
            for( slot_id Slot = g_ObjMgr.GetFirst( Types[t] ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
            {
                object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                u8  Stage;
                f32 Health;
                if( !pObj || !Read( *pObj, Stage, Health ) )
                    continue;
                const guid Guid = pObj->GetGuid();
                size_t     k    = 0;
                for( ; k < s_Things.size(); k++, Hint++ )
                {
                    if( Hint >= s_Things.size() )
                        Hint = 0;
                    if( s_Things[Hint].Guid == Guid )
                        break;
                }
                if( k == s_Things.size() )
                {
                    coop_thing T;
                    T.Guid     = Guid;
                    T.Type     = (u8)Types[t];
                    T.Stage    = Stage;
                    T.Health   = Health;
                    T.bChanged = FALSE;
                    T.bSeen    = TRUE;
                    s_Things.push_back( T );
                    continue;
                }
                coop_thing& T = s_Things[Hint++];
                T.bSeen = TRUE;
                if( Worse( Stage, Health, T.Stage, T.Health ) )
                {
                    T.Stage    = Stage;
                    T.Health   = Health;
                    T.bChanged = TRUE;
                    Push( T );
                }
            }
        }
    }

    static void HostOrbs    ( coop_link* pLink );
    static void ReadOrb     ( coop_reader& R );
    static void ReadOrbGone ( coop_reader& R );

    //  The partner is new in the level: everything that is not as the level began.
    static void PushAll( coop_link& Link )
    {
        for( size_t i = 0; i < s_Things.size(); i++ )
            if( s_Things[i].bChanged )
                Push( s_Things[i], &Link );
    }
};

//------------------------------------------------------------------------------
//  Alien orbs.  The host decides where an orb goes and what
//  it powers; the client flies the same way with the engine's own movement.
//------------------------------------------------------------------------------

struct coop_orb
{
    guid        Guid;                                       // on the host
    guid        Local;                                      // client: his copy
    std::string Template;                                   // empty: placed in the level
    s32         State;
    xbool       bActive;                                    // FALSE: inside its target
    guid        Target;
    guid        Scripted;
    xbool       bSeen;
};

static std::vector<coop_orb>                            s_Orbs;
static std::vector<std::pair<guid,std::string> >        s_OrbTemplates;     // host: orbs made while playing

//  pLink: everything, to him.  NULL: what changed, to everyone.
void coop_things::HostOrbs( coop_link* pLink )
{
    for( size_t i = 0; i < s_Orbs.size(); i++ )
        s_Orbs[i].bSeen = FALSE;

    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_ALIEN_ORB ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        alien_orb* p = (alien_orb*)g_ObjMgr.GetObjectBySlot( Slot );
        if( !p || p->m_bDestroyed )
            continue;
        coop_orb* pOrb = NULL;
        for( size_t i = 0; (i < s_Orbs.size()) && !pOrb; i++ )
            if( s_Orbs[i].Guid == p->GetGuid() )
                pOrb = &s_Orbs[i];
        xbool bTell = (pLink != NULL);
        if( !pOrb )
        {
            coop_orb O;
            O.Guid    = p->GetGuid();
            O.State   = -1;
            O.bActive = TRUE;
            for( size_t i = 0; i < s_OrbTemplates.size(); i++ )
                if( s_OrbTemplates[i].first == O.Guid )
                    O.Template = s_OrbTemplates[i].second;
            s_Orbs.push_back( O );
            pOrb = &s_Orbs.back();
        }
        pOrb->bSeen = TRUE;
        const xbool bActive = p->m_bOrbActive ? TRUE : FALSE;
        guid        Target  = bActive ? p->m_TargetGuid : pOrb->Target;     // it forgets its target when it enters
        if( (pOrb->State != p->m_State) || (pOrb->bActive != bActive) || (pOrb->Target != Target) || (pOrb->Scripted != p->m_ScriptedPosition) )
            bTell = TRUE;
        pOrb->State    = p->m_State;
        pOrb->bActive  = bActive;
        pOrb->Target   = Target;
        pOrb->Scripted = p->m_ScriptedPosition;
        if( !bTell )
            continue;

        coop_writer W;
        W.G ( pOrb->Guid );
        W.S ( pOrb->Template.c_str() );
        W.V ( p->m_CurrentGeometryPosition );
        W.V ( p->m_TargetPos );
        W.G ( Target );
        W.G ( pOrb->Scripted );
        W.U8( (u8)pOrb->State );
        W.U8( (u8)(bActive ? 1 : 0) );
        if( pLink )
            pLink->Push( EV_ORB, W );
        else
        {
            Tell( EV_ORB, W );
            COOP_LOG( "online orb %08X:%08X state=%d active=%d target=%08X:%08X", pOrb->Guid.GetHigh(), pOrb->Guid.GetLow(),
                      (int)pOrb->State, (int)bActive, Target.GetHigh(), Target.GetLow() );
        }
    }

    for( size_t i = 0; i < s_Orbs.size(); i++ )
    {
        //  gone ones stay in the list: who joins later still has those that were placed in the level
        coop_orb& O = s_Orbs[i];
        if( O.bSeen || (!pLink && (O.State == -2)) || (pLink && !O.Template.empty()) )
            continue;
        coop_writer W;
        W.G( O.Guid );
        if( pLink )
            pLink->Push( EV_ORB_GONE, W );
        else
        {
            Tell( EV_ORB_GONE, W );
            COOP_LOG( "online orb %08X:%08X gone", O.Guid.GetHigh(), O.Guid.GetLow() );
            O.State = -2;
        }
    }
}

static alien_orb* LocalOrb( guid Guid )
{
    object* p = g_ObjMgr.GetObjectByGuid( Guid );
    return ( p && (p->GetType() == object::TYPE_ALIEN_ORB) ) ? (alien_orb*)p : NULL;
}

void coop_things::ReadOrb( coop_reader& R )
{
    guid              HostGuid  = R.G();
    const std::string Template  = R.S();
    const vector3     Pos       = R.V();
    const vector3     TargetPos = R.V();
    const guid        Target    = R.G();
    const guid        Scripted  = R.G();
    const s32         State     = R.U8();
    const xbool       bActive   = R.U8() != 0;
    if( R.Bad )
        return;

    coop_orb* pOrb = NULL;
    for( size_t i = 0; (i < s_Orbs.size()) && !pOrb; i++ )
        if( s_Orbs[i].Guid == HostGuid )
            pOrb = &s_Orbs[i];
    if( !pOrb )
    {
        coop_orb O;
        O.Guid  = HostGuid;
        O.Local = HostGuid;
        if( !Template.empty() )
        {
            s_bCreating = TRUE;
            O.Local = g_TemplateMgr.CreateSingleTemplate( Template.c_str(), Pos, radian3( 0, 0, 0 ), 0, 0 );
            s_bCreating = FALSE;
        }
        s_Orbs.push_back( O );
        pOrb = &s_Orbs.back();
        alien_orb* pNew = Template.empty() ? NULL : LocalOrb( O.Local );
        if( pNew )
        {
            pNew->Launch( Pos, Pos );
            object* pFrom = g_ObjMgr.GetObjectByGuid( Scripted );
            if( pFrom && (pFrom->GetType() == object::TYPE_ALIEN_SHIELD) )
            {
                //  the shield here lets it circle and go, and its gray does his gesture
                alien_shield& Shield = *(alien_shield*)pFrom;
                for( s32 i = 0; i < Shield.m_nDeployedOrbsMax; i++ )
                {
                    if( g_ObjMgr.GetObjectByGuid( Shield.m_Orb[i].m_gOrb ) )
                        continue;
                    Shield.m_Orb[i].m_gOrb        = O.Local;
                    Shield.m_Orb[i].m_OrbitRadius = 0;
                    pNew->SetOrbitRadius( 0 );
                    break;
                }
                if( !s_bReplay )
                    Shield.PlayGrayAnim( alien_shield::GRAY_ANIM_RELEASE_ORB );
            }
        }
        COOP_LOG( "online orb %08X:%08X %s here", HostGuid.GetHigh(), HostGuid.GetLow(), LocalOrb( O.Local ) ? "is" : "is NOT" );
    }
    alien_orb* p = LocalOrb( pOrb->Local );
    if( !p || p->m_bDestroyed )
        return;

    if( p->m_ScriptedPosition != Scripted )
        p->SetScriptedPosition( Scripted );
    if( !bActive )
    {
        object* pTarget = g_ObjMgr.GetObjectByGuid( Target );
        if( pTarget && (pTarget->GetType() == object::TYPE_TURRET) )
        {
            ((turret*)pTarget)->m_ReservedBy = pOrb->Local;
            ((turret*)pTarget)->m_bOrbInside = TRUE;
        }
        else if( pTarget && (pTarget->GetType() == object::TYPE_ALIEN_SPAWN_TUBE) && !s_bReplay )
        {
            ((alien_spawn_tube*)pTarget)->m_ReservedBy = pOrb->Local;
            ((alien_spawn_tube*)pTarget)->OrbEnter( pOrb->Local );
        }
        p->m_State = alien_orb::STATE_AT_TARGET;
        p->DeactivateOrb();
        p->HandleRenderableStates();
        return;
    }

    p->ActivateOrb();
    if( (p->m_CurrentGeometryPosition - Pos).LengthSquared() > SQR( 200.0f ) )
    {
        p->OnMove( Pos );
        p->m_LastGeometryPosition = p->m_CurrentGeometryPosition = Pos;
        p->MoveGeomAndParticles();
    }
    p->m_TargetGuid = Target;
    if( Scripted )
        return;
    switch( State )
    {
    case alien_orb::STATE_LAUNCH:
        p->Launch( Pos, TargetPos );
        break;
    case alien_orb::STATE_LOOK_FOR_TARGET:
    case alien_orb::STATE_MOVE_TO_TARGET:
        if( p->m_State != State )
            p->SwitchState( (alien_orb::state)State );
        break;
    default:
        break;
    }
}

void coop_things::ReadOrbGone( coop_reader& R )
{
    const guid HostGuid = R.G();
    guid       Local    = HostGuid;
    for( size_t i = 0; i < s_Orbs.size(); i++ )
    {
        if( s_Orbs[i].Guid == HostGuid )
        {
            Local = s_Orbs[i].Local;
            s_Orbs.erase( s_Orbs.begin() + i );
            break;
        }
    }
    alien_orb* p = R.Bad ? NULL : LocalOrb( Local );
    if( p && !p->m_bDestroyed )
    {
        if( p->m_bOrbActive )
            p->SetDeath();                                  // seen: with its effect
        else
            p->HandleCommonDeath();
    }
}

//------------------------------------------------------------------------------
//  Lifts, trains and other animated surfaces run on both PCs.  The host tells where they are, so
//  both players stand on the same floor.
//------------------------------------------------------------------------------

struct coop_surface
{
    guid    Guid;
    s32     Anim;
    f32     Frame;
};

static std::vector<coop_surface>    s_Surfaces;             // as last told
static size_t                       s_SurfaceCursor = 0;
static f32                          s_SurfaceTimer  = 0.0f;

static f32                          s_CatchTime      = 0.0f;        // client: seconds left in which a fall past the partner is caught
static f32                          s_CatchCheck     = 0.0f;
static f32                          s_SettleTime[4];                // client: seconds left in which he stays at the host's side until he walks
static f32                          s_CatchY[4];

static coop_partner*                s_pTurretPartner = NULL;        // host: the partner who sits in a turret
static coop_partner*                s_pShareWith     = NULL;        // host: the action that runs now is for him alone

//  pLink: everything, to him.  NULL: what moved, to everyone.
static void SendSurfaces( coop_link* pLink )
{
    const xbool bAll = (pLink != NULL);
    std::vector<guid> List;
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_ANIM_SURFACE ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        object* p = g_ObjMgr.GetObjectBySlot( Slot );
        if( p )
            List.push_back( p->GetGuid() );
    }

    s32 nSent = 0;
    for( size_t k = 0; (k < List.size()) && (bAll || (nSent < 4)); k++ )
    {
        const size_t  i    = bAll ? k : (s_SurfaceCursor++ % List.size());
        anim_surface* p    = (anim_surface*)g_ObjMgr.GetObjectByGuid( List[i] );
        if( !p || !p->GetAnimGroupHandlePtr()->IsLoaded() )
            continue;
        simple_anim_player& Anim = *p->GetSimpleAnimPlayer();
        if( (Anim.GetAnimIndex() < 0) || (Anim.GetNFrames() <= 2) )
            continue;

        coop_surface* pTold = NULL;
        for( size_t j = 0; (j < s_Surfaces.size()) && !pTold; j++ )
            if( s_Surfaces[j].Guid == List[i] )
                pTold = &s_Surfaces[j];
        if( !pTold )
        {
            coop_surface S;
            S.Guid  = List[i];
            S.Anim  = -1;
            S.Frame = -1.0f;
            s_Surfaces.push_back( S );
            pTold = &s_Surfaces.back();
        }
        if( !bAll && (pTold->Anim == Anim.GetAnimIndex()) && (pTold->Frame == Anim.GetFrame()) )
            continue;                               // it stands still
        pTold->Anim  = Anim.GetAnimIndex();
        pTold->Frame = Anim.GetFrame();

        coop_writer W;
        W.G  ( List[i] );
        W.U16( (u16)(s16)Anim.GetAnimIndex() );
        W.F  ( Anim.GetFrame() );
        W.F  ( Anim.GetRate() );
        W.U8 ( (u8)(Anim.IsLooping() ? 1 : 0) );
        if( pLink )
            pLink->Push( EV_SURFACE, W );
        else
            Tell( EV_SURFACE, W );
        nSent++;
    }
}

static void ApplySurface( guid Guid, s32 iAnim, f32 Frame, f32 Rate, xbool bLooping )
{
    object* pObj = g_ObjMgr.GetObjectByGuid( Guid );
    if( !pObj || (pObj->GetType() != object::TYPE_ANIM_SURFACE) )
        return;
    if( cinema_object::CoopPlays( Guid ) )
        return;                                     // the cutscene here moves it, by its own clock
    anim_surface* p = (anim_surface*)pObj;
    if( !p->GetAnimGroupHandlePtr()->IsLoaded() )
        return;
    simple_anim_player& Anim = *p->GetSimpleAnimPlayer();
    const s32 nAnims = p->GetAnimGroupHandlePtr()->GetPointer()->GetNAnims();
    if( !IN_RANGE( 0, iAnim, nAnims - 1 ) )
        return;

    if( Anim.GetAnimIndex() != iAnim )
        Anim.SetAnim( iAnim, bLooping );
    if( Anim.GetAnimIndex() != iAnim )
        return;                                     // one of several of the same name
    const f32 N = (f32)Anim.GetNFrames();
    f32       D = x_abs( Anim.GetFrame() - Frame );
    if( bLooping )
        D = MIN( D, x_abs( N - D ) );
    Anim.SetRate( Rate );
    if( (D > 15.0f) && (Frame >= 0.0f) && (Frame < N - 1.0f) )
    {
        COOP_LOG( "online surface %08X:%08X anim=%d frame %.0f -> %.0f", Guid.GetHigh(), Guid.GetLow(), (int)iAnim, Anim.GetFrame(), Frame );
        Anim.SetFrame( Frame );
        g_PolyCache.InvalidateCells( pObj->GetBBox(), Guid );
    }
}

#ifdef A51_LOCAL_COOP_QA
//  Test builds: each change of a character's animation, on both PCs, to compare them by kind.
static s16 s_QaAnim[2048];
static s32 s_nQaAnimLines = 0;

static void QaAnim( u16 ID, character& Char )
{
    loco* pLoco = Char.GetLocoPointer();
    if( (ID >= 2048) || !pLoco || !pLoco->IsAnimLoaded() || (s_nQaAnimLines > 9000) )
        return;
    s16 Now = (s16)( pLoco->m_Player.GetCurrAnim().GetAnimIndex() + 1 );
    for( const char* c = pLoco->m_Player.GetCurrAnim().GetAnimGroupHandle().GetName(); c && *c; c++ )
        Now = (s16)( Now * 31 + *c );
    if( s_QaAnim[ID] == Now )
        return;
    s_QaAnim[ID] = Now;
    s_nQaAnimLines++;
    const char* pOwn  = pLoco->GetAnimGroupHandle().GetName();
    const char* pUsed = pLoco->m_Player.GetCurrAnim().GetAnimGroupHandle().GetName();
    qa_bot_Log( "enemy anim %d %s %s alive=%d index=%d own=%s used=%s", (int)ID, Char.GetLogicalName(), pLoco->m_Player.GetCurrAnim().GetAnimName(), (int)(Char.GetHealth() > 0.0f),
                (int)pLoco->m_Player.GetCurrAnim().GetAnimIndex(), pOwn ? pOwn : "", pUsed ? pUsed : "" );
}
#endif

static coop_enemy* EnemyByGuid( guid Guid )
{
    for( size_t i = 0; i < s_Enemies.size(); i++ )
        if( s_Enemies[i].Guid == Guid )
            return &s_Enemies[i];
    return NULL;
}

static coop_puppet* PuppetByGuid( guid Guid )
{
    for( size_t i = 0; i < s_Puppets.size(); i++ )
        if( s_Puppets[i].Guid == Guid )
            return &s_Puppets[i];
    return NULL;
}

static coop_puppet* PuppetByID( u16 ID )
{
    for( size_t i = 0; i < s_Puppets.size(); i++ )
        if( s_Puppets[i].ID == ID )
            return &s_Puppets[i];
    return NULL;
}

static s32 OtherPlayers( void );
static const f32 SILENCE_NOTICE = 3.0f;

//==============================================================================
//  ROOMS
//
//  The level is drawn from the room (zone) a player is in, through its doorways.  The room follows
//  him while he walks.  Put somewhere else with the wrong one, he sees an empty world until he walks
//  through a doorway.  The floor below him knows better.
//==============================================================================

//  bAny: anything he stands on will do (a lift), for somebody who has no room at all.
static xbool GroundZones( guid Self, const vector3& Position, s32& Zone1, s32& Zone2, xbool bAny = FALSE )
{
    const vector3 Start = Position + vector3( 5.0f, 10.0f, 0.0f );      // as in actor::Teleport: not straight down, for seams
    g_CollisionMgr.RaySetup( Self, Start, Start + vector3( 10.0f, -500.0f, 11.0f ) );
    g_CollisionMgr.SetMaxCollisions( 5 );
    g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_COLLIDABLE,
                                    (object::object_attr)(object::ATTR_COLLISION_PERMEABLE | object::ATTR_LIVING) );
    for( s32 i = 0; i < g_CollisionMgr.m_nCollisions; i++ )
    {
        object* p = g_ObjMgr.GetObjectByGuid( g_CollisionMgr.m_Collisions[i].ObjectHitGuid );
        if( !p || (p->GetType() == object::TYPE_INVISIBLE_WALL_OBJ) )
            continue;
        if( bAny && (p->GetZone1() == 0) )
            continue;
        if( !bAny && (p->GetType() != object::TYPE_PLAY_SURFACE) )      // a lift or a crate can be anywhere
            return FALSE;
        Zone1 = p->GetZone1();
        Zone2 = p->GetZone2();
        return TRUE;
    }
    return FALSE;
}

//  Only when the floor all around him agrees: in a doorway both rooms are right.
xbool coop_world::ZoneIsWrong( actor& Actor, s32& Zone1, s32& Zone2 )
{
    const s32 Mine1 = Actor.GetZone1();
    const s32 Mine2 = Actor.GetZone2();
    //  In no room at all: nothing is hidden behind walls and the whole level is drawn, every picture.
    if( Mine1 == 0 )
        return GroundZones( Actor.GetGuid(), Actor.GetPosition(), Zone1, Zone2, TRUE );
    if( !GroundZones( Actor.GetGuid(), Actor.GetPosition(), Zone1, Zone2 ) || (Zone1 == 0) )
        return FALSE;
    for( s32 i = 0; i < 5; i++ )
    {
        static const f32 X[5] = { 0.0f, 150.0f, -150.0f, 0.0f, 0.0f };
        static const f32 Z[5] = { 0.0f, 0.0f, 0.0f, 150.0f, -150.0f };
        s32 A = 0, B = 0;
        if( !GroundZones( Actor.GetGuid(), Actor.GetPosition() + vector3( X[i], 20.0f, Z[i] ), A, B ) )
            continue;
        if( (A == Mine1) || (B == Mine1) || (Mine2 && ((A == Mine2) || (B == Mine2))) )
            return FALSE;
    }
    return TRUE;
}

xbool coop_world::FixZone( actor& Actor )
{
    s32 Zone1 = 0, Zone2 = 0;
    if( !ZoneIsWrong( Actor, Zone1, Zone2 ) )
        return FALSE;
    LocalCoop_Probe( "zone: player %d was in %d/%d, the floor says %d/%d", (int)Actor.net_GetSlot(), (int)Actor.GetZone1(), (int)Actor.GetZone2(),
                     (int)Zone1, (int)Zone2 );
    COOP_LOG( "zone: player %d was in %d/%d, the floor says %d/%d", (int)Actor.net_GetSlot(), (int)Actor.GetZone1(), (int)Actor.GetZone2(),
              (int)Zone1, (int)Zone2 );
    Actor.SetZone1( (u8)Zone1 );
    Actor.SetZone2( (u8)Zone2 );
    Actor.InitZoneTracking();
    return TRUE;
}

//  Everyone in the level, the other PCs' players too (their room is used to put somebody beside them).
void coop_world::WatchZones( f32 DeltaTime )
{
    static f32 s_Timer = 0.0f;
    static s32 s_Wrong[32];
    s_Timer -= DeltaTime;
    if( s_Timer > 0.0f )
        return;
    s_Timer = 0.25f;
    for( s32 i = 0; i < 32; i++ )
    {
        actor*  p     = ActorOfSlot( i );
        player* pMe   = ( p && (p->GetType() == object::TYPE_PLAYER) ) ? (player*)p : NULL;
        s32     Zone1 = 0, Zone2 = 0;
        if( !p || p->IsDead() || (pMe && (p->GetZone1() != 0) && (pMe->IsCinemaRunning() || pMe->InTurret())) || !ZoneIsWrong( *p, Zone1, Zone2 ) )
        {
            s_Wrong[i] = 0;
            continue;
        }
        if( ++s_Wrong[i] >= 2 )
        {
            FixZone( *p );
            s_Wrong[i] = 0;
        }
    }
}

//==============================================================================
//  LIFE
//==============================================================================

//  Who sits in which turret.  His own PC does it all (player::ManTurret); the others show the turret
//  as splitscreen does: its arm lifted, turned to where he looks, its guns flashing.
struct coop_gunner
{
    s32     Slot;
    guid    Part[3];                    // the turret, its glass, its arm
    xbool   bMine;                      // of this PC
    u32     Bits[3];                    // their collision before
    s32     ArmAnim;
    f32     ArmFrame;
    xbool   bArmLoop;
};
static std::vector<coop_gunner>         s_Gunners;

static const u32 GUNNER_COLLISION = object::ATTR_COLLIDABLE | object::ATTR_BLOCKS_PLAYER |
    object::ATTR_BLOCKS_CHARACTER | object::ATTR_BLOCKS_RAGDOLL | object::ATTR_BLOCKS_SMALL_PROJECTILES |
    object::ATTR_BLOCKS_LARGE_PROJECTILES | object::ATTR_BLOCKS_CHARACTER_LOS;

static turret* TurretByGuid( guid Guid )
{
    object* p = g_ObjMgr.GetObjectByGuid( Guid );
    return (p && p->IsKindOf( turret::GetRTTI() )) ? (turret*)p : NULL;
}

static void GunnerEvent( coop_writer& W, const coop_gunner& G, xbool bEnter )
{
    W.U8( (u8)G.Slot );
    W.U8( (u8)(bEnter ? 1 : 0) );
    for( s32 i = 0; i < 3; i++ )
        W.G( G.Part[i] );
}

static void GunnerOut( size_t Index )
{
    coop_gunner G = s_Gunners[ Index ];
    s_Gunners.erase( s_Gunners.begin() + Index );
    if( G.bMine )
        return;
    actor* pWho = ActorOfSlot( G.Slot );
    if( pWho && (pWho->GetType() == object::TYPE_NET_GHOST) )
        ((net_ghost*)pWho)->CoopSetTurret( guid( 0 ), FALSE );
    if( turret* pTurret = TurretByGuid( G.Part[0] ) )
    {
        pTurret->Unhide();
        pTurret->SetCoopGunner( guid( 0 ) );
    }
    for( s32 i = 0; i < 3; i++ )
        if( object* p = g_ObjMgr.GetObjectByGuid( G.Part[i] ) )
            p->SetAttrBits( p->GetAttrBits() | G.Bits[i] );
    object*             pArm = g_ObjMgr.GetObjectByGuid( G.Part[2] );
    simple_anim_player* pAP  = pArm ? pArm->GetSimpleAnimPlayer() : NULL;
    if( pAP && pAP->GetAnimGroup() && (G.ArmAnim >= 0) )
    {
        pAP->SetAnim( G.ArmAnim, G.bArmLoop );
        pAP->SetFrame( G.ArmFrame );
    }
    COOP_LOG( "online turret: player %d is out of %08X", (int)G.Slot, (unsigned)G.Part[0].GetLow() );
}

static void GunnerIn( coop_gunner G )
{
    for( size_t i = 0; i < s_Gunners.size(); i++ )
        if( s_Gunners[i].Slot == G.Slot )
        {
            GunnerOut( i );
            break;
        }
    G.ArmAnim = -1;
    G.Bits[0] = G.Bits[1] = G.Bits[2] = 0;
    if( !G.bMine )
    {
        actor*  pWho    = ActorOfSlot( G.Slot );
        turret* pTurret = TurretByGuid( G.Part[0] );
        if( !pTurret || !pWho || (pWho->GetType() != object::TYPE_NET_GHOST) )
        {
            COOP_LOG( "online turret: player %d is in %08X, not shown", (int)G.Slot, (unsigned)G.Part[0].GetLow() );
            return;
        }
        object*             pArm = g_ObjMgr.GetObjectByGuid( G.Part[2] );
        simple_anim_player* pAP  = pArm ? pArm->GetSimpleAnimPlayer() : NULL;
        const s32           Lift = (pAP && pAP->GetAnimGroup()) ? pAP->GetAnimIndex( "ACTIVATE" ) : -1;
        if( Lift >= 0 )
        {
            G.ArmAnim  = pAP->GetAnimIndex();
            G.ArmFrame = pAP->GetFrame();
            G.bArmLoop = pAP->IsLooping();
            pAP->SetAnim( Lift, FALSE );
            pAP->SetFrame( (f32)( pAP->GetNFrames() - 1 ) );
        }
        for( s32 i = 0; i < 3; i++ )
            if( object* p = g_ObjMgr.GetObjectByGuid( G.Part[i] ) )
            {
                G.Bits[i] = p->GetAttrBits() & GUNNER_COLLISION;
                p->SetAttrBits( p->GetAttrBits() & ~GUNNER_COLLISION );
            }
        pTurret->Hide();
        pTurret->SetCoopGunner( pWho->GetGuid() );
        ((net_ghost*)pWho)->CoopSetTurret( G.Part[0], Lift >= 0 );
        COOP_LOG( "online turret: player %d is in %08X, arm lifted=%d", (int)G.Slot, (unsigned)G.Part[0].GetLow(), (int)(Lift >= 0) );
    }
    s_Gunners.push_back( G );
}

static void ReadGunner( coop_reader& R )
{
    coop_gunner G;
    G.Slot = R.U8();
    const xbool bEnter = R.U8() != 0;
    for( s32 i = 0; i < 3; i++ )
        G.Part[i] = R.G();
    G.bMine    = FALSE;
    G.ArmAnim  = -1;
    G.ArmFrame = 0.0f;
    G.bArmLoop = FALSE;
    if( R.Bad || !IN_RANGE( 0, G.Slot, 31 ) || g_NetworkMgr.IsLocal( G.Slot ) )
        return;
    if( bEnter )
    {
        GunnerIn( G );
        return;
    }
    for( size_t i = 0; i < s_Gunners.size(); i++ )
        if( s_Gunners[i].Slot == G.Slot )
        {
            GunnerOut( i );
            break;
        }
}

//  He left the game, or died in there.
static void UpdateGunners( void )
{
    for( size_t i = 0; i < s_Gunners.size(); i++ )
    {
        actor* p = ActorOfSlot( s_Gunners[i].Slot );
        if( !p || p->IsDead() )
        {
            GunnerOut( i );
            break;
        }
    }
}

void coop_world::TellGunner( player& Me, const guid* pParts, xbool bEnter )
{
    if( !OnlineCoop_IsActive() )
        return;
    coop_gunner G;
    G.Slot     = Me.net_GetSlot();
    G.bMine    = TRUE;
    G.ArmFrame = 0.0f;
    G.bArmLoop = FALSE;
    for( s32 i = 0; i < 3; i++ )
        G.Part[i] = pParts[i];
    if( bEnter )
        GunnerIn( G );
    else
        for( size_t i = 0; i < s_Gunners.size(); i++ )
            if( s_Gunners[i].Slot == G.Slot )
            {
                GunnerOut( i );
                break;
            }
    coop_writer W;
    GunnerEvent( W, G, bEnter );
    Tell( EV_GUNNER, W );
    COOP_LOG( "online turret: my player %d %s %08X", (int)G.Slot, bEnter ? "gets into" : "leaves", (unsigned)G.Part[0].GetLow() );
}

static void ApplyPress( coop_reader& R );
static std::vector<guid> s_PressedOnce;             // scanned things whose script has run
#ifdef A51_LOCAL_COOP_QA
static std::vector<guid> s_QaPressed;
#endif

static void ResetAll( void )
{
    s_PressedOnce.clear();
#ifdef A51_LOCAL_COOP_QA
    s_QaPressed.clear();
#endif
    s_History.clear();
    s_Story        = 0;
    s_bStoryLocked = FALSE;
    x_memset( s_StoryDone, 0, sizeof(s_StoryDone) );
    s_Enemies.clear();
    s_Things.clear();
    s_Surfaces.clear();
    s_Orbs.clear();
    s_OrbTemplates.clear();
    s_SurfaceCursor = 0;
    s_SurfaceTimer  = 0.0f;
    s_CatchTime      = 0.0f;
    for( s32 i = 0; i < 4; i++ )
        s_SettleTime[i] = 0.0f;
    s_pTurretPartner = NULL;
    s_pShareWith     = NULL;
    s_Gunners.clear();
    for( s32 i = 0; i < 4; i++ )
    {
        s_MyReviveTime[i]   = 0.0f;
        s_MyReviving[i]     = -1;
        s_CinemaMismatch[i] = 0.0f;
    }
    s_HostSilence    = 0.0f;
    s_bHostCinema    = FALSE;
    s_nHoldReady     = s_nHoldAll = 0;
    s_bSawCinema     = FALSE;
    s_CinemaOver     = 0.0f;
    for( s32 i = 0; i < 32; i++ )
    {
        s_Team[i].bDown    = FALSE;
        s_Team[i].Left     = s_Team[i].Progress = 0.0f;
        s_Team[i].Reviving = -1;
        s_Team[i].Skin     = -1;
        s_Team[i].Age      = 0.0f;
    }
    s_ThingTimer    = 0.0f;
    s_Templates.clear();
    s_NextID        = 1;
    s_ScanTimer     = 0.0f;
    s_bScanned      = FALSE;
    s_StatePackets.clear();
    s_Puppets.clear();
    s_Pending.clear();
    s_bSynced       = FALSE;
    s_bReplay       = FALSE;
    s_ReadyAt       = 0;
    s_bCreating     = FALSE;
    s_CleanTimer    = 0.0f;
    for( s32 i = 0; i < 3; i++ )
    {
        s_FocusLatch[i]     = 0;
        s_FocusLatchTime[i] = 0.0f;
    }
    s_Clock         = 0.0f;
#ifdef A51_LOCAL_COOP_QA
    x_memset( s_QaAnim, 0, sizeof(s_QaAnim) );
    qa_bot_Log( "enemy anims: new level unix=%lld", (long long)std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::system_clock::now().time_since_epoch() ).count() );
#endif
    s_nActions = s_nActionsBad = s_nShots = s_nHits = s_nNoTemplate = 0;
    for( s32 i = 0; i < 64; i++ )
        s_ButtonLatch[i] = 0.0f;
}

void coop_world::HostReset( void )
{
    ResetAll();
    s_bInLevel  = FALSE;
    s_Link.Reset( 0 );
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
    {
        if( s_Partners[i].Link.Nonce )
            s_DeadNonces.push_back( s_Partners[i].Link.Nonce );
        s_Partners[i].Reset( 0, NULL );
    }
    while( s_DeadNonces.size() > 16 )
        s_DeadNonces.erase( s_DeadNonces.begin() );

    const s32 nOthers = OtherPlayers();
    s_bHold    = (nOthers > 0);
    s_nHoldFor = nOthers;
    s_HoldFrom = x_GetTimeSec();
    COOP_LOG( "online: level begins, %d players on other PCs", (int)nOthers );
}

//------------------------------------------------------------------------------
//  The level's start and its cutscenes, together

//  Their players: connected, or still on the way in from the lobby.
static s32 ConnectedPlayers( void )
{
    s32 n = 0;
    if( g_NetworkMgr.IsServer() )
    {
        game_server& Server = g_NetworkMgr.GetServerObject();
        for( s32 i = 0; i < Server.GetMaxClients(); i++ )
            if( Server.IsClientConnected( i ) )
                n += MAX( 0, Server.GetClientPlayerCount( i ) );
    }
    return n;
}

static s32 OtherPlayers( void )
{
    const s32 n      = ConnectedPlayers();
    s32       nLobby = 0;
    for( s32 i = 0; (coop_lobby::Link() == coop_lobby::LINK_HOST) && (i < coop_lobby::PlayerCount()); i++ )
        nLobby += coop_lobby::Player( i ).bMine ? 0 : 1;
    return MAX( n, nLobby );
}

//  The PCs load at different speeds.  The host's world stands still until they are all in it.
//  Host: this PC hasn't got the level yet.  Its first picture can take the better part of a minute
//  (shaders), and it says nothing meanwhile (run 180: thrown out after 40 s).
xbool coop_world::StillLoading( const conn_mgr& Conn )
{
    if( !IsHost() )
        return FALSE;
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        if( s_Partners[i].Link.Nonce && (s_Partners[i].pConn == &Conn) )
            return !s_Partners[i].bReady;
    return TRUE;
}

xbool coop_world::HoldStart( void )
{
    if( !s_bHold )
        return FALSE;
    if( !IsHost() )
    {
        //  Here with everything that happened: this PC stands still too until the host begins.
        if( IsClient() && s_bInLevel && (s_bReplay || (s_nHoldAll > 0)) && (x_GetTimeSec() - s_HoldFrom < 100.0) )
            return !s_bReplay;
        COOP_LOG( "online: the host begins, waited %.1f s", x_GetTimeSec() - s_HoldFrom );
        s_bHold = FALSE;
        return FALSE;
    }
    //  From the lobby they connect only now: count them until they are there (or stay away for 45 s).
    s32 nOthers = ConnectedPlayers();
    if( nOthers >= s_nHoldFor )
        s_nHoldFor = 0;
    else if( x_GetTimeSec() - s_HoldFrom < 45.0 )
        nOthers = s_nHoldFor;
    s32 nReady = 0;
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        nReady += (s_Partners[i].Link.Nonce && s_Partners[i].bReady) ? s_Partners[i].nSlots : 0;
    const f64 Waited = x_GetTimeSec() - s_HoldFrom;
    if( (nReady < nOthers) && (Waited < 90.0) )
    {
        s_nHoldReady = nReady + LocalCount();
        s_nHoldAll   = nOthers + LocalCount();
        return TRUE;
    }
    s_bHold    = FALSE;
    s_nHoldAll = 0;
    COOP_LOG( "online: all in, %d of %d after %.1f s", (int)nReady, (int)nOthers, Waited );
    return FALSE;
}

void coop_world::HoldCount( s32& nReady, s32& nAll )
{
    nReady = s_nHoldReady;
    nAll   = s_nHoldAll;
}

void coop_world::ClientReset( void )
{
    ResetAll();
    s_bInLevel = TRUE;
    s_bReplay  = TRUE;
    s_bHold    = TRUE;
    s_HoldFrom = x_GetTimeSec();
    COOP_LOG( "online: client level begins, level=%d", (int)g_ActiveConfig.GetLevelID() );
    s_NonceCounter++;
    s_Link.Reset( ((u32)x_GetTime() * 2654435761u + s_NonceCounter) | 1u );
}

//==============================================================================
//  NETWORK
//==============================================================================

//  A character's own logic changes these for the animation it has just started (standing and looking
//  somewhere: no turning, no steps, no repeat).  Without them the same animation ran differently here.
static u8 MotionBits( const loco_motion_controller& A )
{
    return (u8)( (A.GetAccumYawMotion()    ? 1  : 0) | (A.GetRemoveYawMotion()   ? 2  : 0) |
                 (A.GetAccumHorizMotion()  ? 4  : 0) | (A.GetRemoveHorizMotion() ? 8  : 0) |
                 (A.GetAccumVertMotion()   ? 16 : 0) | (A.GetRemoveVertMotion()  ? 32 : 0) | (A.IsLooping() ? 64 : 0) );
}

static void SetMotionBits( loco_motion_controller& A, u8 Bits )
{
    A.SetAccumYawMotion   ( (Bits & 1)  != 0 );
    A.SetRemoveYawMotion  ( (Bits & 2)  != 0 );
    A.SetAccumHorizMotion ( (Bits & 4)  != 0 );
    A.SetRemoveHorizMotion( (Bits & 8)  != 0 );
    A.SetAccumVertMotion  ( (Bits & 16) != 0 );
    A.SetRemoveVertMotion ( (Bits & 32) != 0 );
    A.SetLooping          ( (Bits & 64) != 0 );
}

//  A cutscene on this PC moves his whole body now.
static xbool InScene( loco* pLoco )
{
    if( !pLoco || !pLoco->IsAnimLoaded() )
        return FALSE;
    loco_lip_sync_controller& Line = pLoco->GetLipSyncController();
    return Line.IsPlaying() && Line.IsFullBody() && (Line.GetAnimFlags() & loco::ANIM_FLAG_CINEMA);
}

static void WriteStateBytes( coop_writer& W, u16 ID, const coop_state& S )
{
    W.U16( ID );
    W.U8 ( S.Flags );
    W.V  ( S.Pos );
    W.A  ( S.Yaw );
    W.A  ( S.AimH );
    W.A  ( S.AimV );
    W.U8 ( S.MoveStyle );
    W.U16( (u16)S.Anim );
    W.U16( (u16)MINMAX( 0.0f, S.Frame * 16.0f, 65535.0f ) );
    W.U8 ( (u8)MINMAX( 0.0f, S.Rate * 32.0f, 255.0f ) );
    W.U8 ( S.Motion );
    W.U16( (u16)S.ShootAnim );
    W.U16( (u16)S.MaskAnim );
    W.U8 ( S.Fire[0] );
    W.U8 ( S.Fire[1] );
    W.U8 ( S.Target );
    W.U16( S.TargetID );
    W.F  ( S.Health );
    W.U8 ( (u8)S.Weapon );
    W.U8 ( S.Zone[0] );
    W.U8 ( S.Zone[1] );
    if( S.Flags & ST_OTHER_GROUP )
        W.S( S.Group.c_str() );
    if( S.Flags & ST_SCENE )
    {
        W.V( S.ScenePos );
        W.A( S.SceneYaw );
    }
}

static u16 ReadStateBytes( coop_reader& R, coop_state& S )
{
    const u16 ID = R.U16();
    S.Flags     = R.U8();
    S.Pos       = R.V();
    S.Yaw       = R.A();
    S.AimH      = R.A();
    S.AimV      = R.A();
    S.MoveStyle = R.U8();
    S.Anim      = (s16)R.U16();
    S.Frame     = R.U16() / 16.0f;
    S.Rate      = R.U8() / 32.0f;
    S.Motion    = R.U8();
    S.ShootAnim = (s16)R.U16();
    S.MaskAnim  = (s16)R.U16();
    S.Fire[0]   = R.U8();
    S.Fire[1]   = R.U8();
    S.Target    = R.U8();
    S.TargetID  = R.U16();
    S.Health    = R.F();
    S.Weapon    = (s8)R.U8();
    S.Zone[0]   = R.U8();
    S.Zone[1]   = R.U8();
    S.Group     = ( S.Flags & ST_OTHER_GROUP ) ? R.S() : std::string();
    S.ScenePos.Zero();
    S.SceneYaw  = 0.0f;
    if( S.Flags & ST_SCENE )
    {
        S.ScenePos = R.V();
        S.SceneYaw = R.A();
    }
    return ID;
}

void coop_world::WriteState( character& Char, u16 ID, void* pOut )
{
    coop_enemy* pEnemy = EnemyByGuid( Char.GetGuid() );
    loco*       pLoco  = Char.GetLocoPointer();
    coop_state  S;

    S.Flags     = Char.IsActive() ? ST_ACTIVE : 0;
    S.Pos       = Char.GetPosition();
    S.Yaw       = Char.GetYaw();
    S.AimH      = S.AimV = 0.0f;
    S.MoveStyle = 0;
    S.Anim      = S.ShootAnim = S.MaskAnim = -1;
    S.Frame     = S.Rate = 0.0f;
    S.Motion    = 0;
    S.Fire[0]   = pEnemy ? pEnemy->Fire[0] : 0;
    S.Fire[1]   = pEnemy ? pEnemy->Fire[1] : 0;
    S.Target    = 0;
    S.TargetID  = 0;
    S.Health    = Char.GetHealth();
    S.Weapon    = (s8)Char.m_CurrentWeaponItem;
    S.Zone[0]   = (u8)Char.GetZone1();
    S.Zone[1]   = (u8)Char.GetZone2();

    if( pLoco && pLoco->IsAnimLoaded() )
    {
        loco_char_anim_player& Anim = pLoco->m_Player;
        S.Pos       = pLoco->GetPosition();
        S.AimH      = pLoco->GetAimController().GetHorizAim();
        S.AimV      = pLoco->GetAimController().GetVertAim();
        if( pLoco->GetAimController().GetWeight() > 0.5f )
            S.Flags |= ST_AIMING;
        S.MoveStyle = (u8)pLoco->GetMoveStyle();
        S.Anim      = (s16)Anim.GetCurrAnim().GetAnimIndex();
        S.Frame     = Anim.GetFrame();
        S.Rate      = Anim.GetCurrAnim().GetRate();
        S.Motion    = MotionBits( Anim.GetCurrAnim() );
        const char* pOwn  = pLoco->GetAnimGroupHandle().GetName();
        const char* pUsed = Anim.GetCurrAnim().GetAnimGroupHandle().GetName();       // not the player's own: cover, lifts and scripts bring their animations along
        // Also while it is new, his own or not: the own one of the character over there can be another.
        if( pOwn && pUsed && pUsed[0] && ((S.Frame < 20.0f) || (x_strcmp( pOwn, pUsed ) != 0)) )
        {
            S.Flags |= ST_OTHER_GROUP;
            S.Group  = pUsed;
        }
        if( InScene( pLoco ) )
        {
            S.Flags   |= ST_SCENE;
            S.ScenePos = pLoco->GetCinemaRelativePos();
            S.SceneYaw = pLoco->GetCinemaRelativeYaw();
        }
        loco_additive_controller& Shoot = pLoco->GetAdditiveController( actor::ANIM_FLAG_SHOOT_CONTROLLER );
        if( Shoot.GetWeight() > 0.01f )
        {
            S.ShootAnim = (s16)Shoot.GetAnimIndex();
            S.Flags    |= ST_SHOOTING;
        }
        loco_mask_controller& Mask = pLoco->GetMaskController();
        if( Mask.IsPlaying() && (Mask.GetWeight() > 0.01f) && pOwn && Mask.GetAnimGroupHandle().GetName() && (x_strcmp( pOwn, Mask.GetAnimGroupHandle().GetName() ) == 0) )
            S.MaskAnim = (s16)Mask.GetAnimIndex();
    }

    object* pTarget = g_ObjMgr.GetObjectByGuid( Char.GetTargetGuid() );
    if( pTarget )
    {
        if( (pTarget->GetType() == object::TYPE_PLAYER) || (pTarget->GetType() == object::TYPE_NET_GHOST) )
            S.Target = (u8)( ((actor*)pTarget)->net_GetSlot() + 1 );
        else if( coop_enemy* pOther = EnemyByGuid( pTarget->GetGuid() ) )
        {
            S.Target   = 33;
            S.TargetID = pOther->ID;
        }
    }

    WriteStateBytes( *(coop_writer*)pOut, ID, S );
}

//------------------------------------------------------------------------------
//  Who is down.

enum { TEAM_BYTES = 35, CLIENT_BYTES = 56 };

static void MyState( coop_member& M, s32 Index )
{
    player* pMe = LocalPlayer( Index );
    M.bDown     = pMe && !pMe->IsDead() && pMe->CoopIsDowned();
    M.Left      = M.bDown ? pMe->CoopBleedoutLeft()   : 0.0f;
    M.Progress  = M.bDown ? pMe->CoopReviveProgress() : 0.0f;
    M.Reviving  = (s_MyReviveTime[Index] > 0.0f) ? s_MyReviving[Index] : -1;
    M.Skin      = pMe ? pMe->net_GetSkin() : -1;
    M.Age       = 0.0f;
}

static void WriteMember( coop_writer& W, const coop_member& M )
{
    W.U8( (u8)(M.bDown ? 1 : 0) );
    W.U8( (u8)MINMAX( 0.0f, M.Left + 0.5f, 255.0f ) );
    W.U8( (u8)MINMAX( 0.0f, M.Progress * 250.0f, 250.0f ) );
    W.U8( (u8)(M.Reviving + 1) );
    W.U8( (u8)(M.Skin + 1) );
}

static coop_member ReadMember( coop_reader& R )
{
    coop_member M;
    M.bDown    = R.U8() != 0;
    M.Left     = R.U8();
    M.Progress = R.U8() / 250.0f;
    M.Reviving = (s32)R.U8() - 1;
    M.Skin     = (s32)R.U8() - 1;
    M.Age      = 0.0f;
    return M;
}

//  Host: everyone's state, and what his player may do as a mutant (the others follow it, as in
//  splitscreen).
static s32 s_Awareness = 0;             // the host's enemies: they choose the music, on every PC

s32 coop_world::MusicAwareness( s32 Mine )
{
    if( IsHost() )
        s_Awareness = Mine;
    return IsClient() ? s_Awareness : Mine;
}

static void WriteTeam( coop_writer& W )
{
    W.U8( (u8)MINMAX( 0, s_Awareness, 255 ) );
    std::vector<s32> Slots;
    for( s32 i = 0; (i < 32) && (Slots.size() < 5); i++ )
        if( ActorOfSlot( i ) )
            Slots.push_back( i );
    player* pMe = LocalPlayer();
    W.U8( (u8)(pMe ? (pMe->CoopMutationBits() | (pMe->IsCinemaRunning() ? 0x80 : 0)) : 0) );
    W.U8( (u8)((s_nHoldReady << 4) | s_nHoldAll) );
    W.U8( (u8)((s_Story & (STORY_SERIAL | STORY_FORM)) | (s_bStoryLocked ? STORY_LOCKED : 0) | ((pMe && pMe->IsMutated()) ? STORY_NOW : 0)) );
    W.U8( (u8)Slots.size() );
    for( size_t i = 0; i < Slots.size(); i++ )
    {
        W.U8( (u8)Slots[i] );
        WriteMember( W, s_Team[ Slots[i] ] );
    }
}

static void ReadTeam( coop_reader& R )
{
    const s32 Awareness = R.U8();
    if( !R.Bad )
        s_Awareness = Awareness;
    const u8  Bits = R.U8();
    const u8  Hold  = R.U8();
    const u8  Story = R.U8();
    const s32 n     = R.U8();
    if( !R.Bad )
    {
        s_Story      = Story;
        s_nHoldReady = Hold >> 4;
        s_nHoldAll   = Hold & 15;
    }
    for( s32 i = 0; (i < n) && !R.Bad; i++ )
    {
        const s32         Slot = R.U8();
        const coop_member M    = ReadMember( R );
        if( !R.Bad && IN_RANGE( 0, Slot, 31 ) && !g_NetworkMgr.IsLocal( Slot ) )
            s_Team[ Slot ] = M;
    }
    for( s32 i = 0; !R.Bad && (i < LocalCount()); i++ )
        if( player* pMe = LocalPlayer( i ) )
            pMe->CoopSetMutationBits( Bits );
    if( !R.Bad )
        s_bHostCinema = (Bits & 0x80) != 0;
}

static s32 LinkIndex( const coop_link& Link )
{
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        if( &s_Partners[i].Link == &Link )
            return i;
    return 0;
}

static xbool StateDue( const coop_enemy& E, const coop_link& Link, f32 Interval )
{
    return s_Clock - E.SentAt[ LinkIndex( Link ) ] >= Interval;
}

void coop_world::OnStoryForm( xbool bMutant )
{
    if( !IsHost() )
        return;
    const s32 Serial = ((s_Story & STORY_SERIAL) % STORY_SERIAL) + 1;       // 1 to 31
    s_Story = (u8)( Serial | (bMutant ? STORY_FORM : 0) );
    if( !bMutant )
        s_bStoryLocked = FALSE;
    COOP_LOG( "online story: change %d, everybody %s", (int)Serial, bMutant ? "mutant" : "human" );
}

static void UpdateStory( void )
{
    const xbool bHost = coop_world::IsHost();
    if( bHost )
    {
        player* pMe = LocalPlayer();
        if( pMe && (pMe->CoopMutationBits() & 8) )
            s_bStoryLocked = FALSE;
        else if( pMe && !pMe->IsDead() && pMe->IsMutated() && (s_Story & STORY_FORM) )
            s_bStoryLocked = TRUE;
    }
    for( s32 i = 0; i < MIN( LocalCount(), 4 ); i++ )
    {
        player* p = LocalPlayer( i );
        if( !p || p->IsDead() || p->CoopIsDowned() || p->IsCinemaRunning() || p->InTurret() )
            continue;                                   // as soon as he can
        xbool bMutant = p->IsMutated();
        if( bHost )
            bMutant |= s_bStoryLocked;
        else
        {
            const u8 Serial = s_Story & STORY_SERIAL;
            if( Serial != s_StoryDone[i] )
            {
                s_StoryDone[i] = Serial;
                if( !(s_Story & STORY_FORM) )
                    bMutant = FALSE;
                else if( s_Story & STORY_NOW )          // else he joined later and the host has changed back
                    bMutant = TRUE;
            }
            if( s_Story & STORY_LOCKED )
                bMutant = TRUE;
        }
        if( bMutant != p->IsMutated() )
        {
            p->CoopBecome( bMutant );
            COOP_LOG( "online story: player %d of this PC becomes %s, now mutant=%d", (int)i, bMutant ? "mutant" : "human", (int)p->IsMutated() );
        }
    }
}

//  The bodies of the others who are down, and the host's record of their health.
static void UpdateTeam( f32 DeltaTime )
{
    DeltaTime       = MIN( DeltaTime, 0.1f );       // on a slow PC a frame is longer than these waits
    for( s32 i = 0; i < LocalCount(); i++ )
    {
        s_MyReviveTime[i] -= DeltaTime;
        const s32 Slot = g_NetworkMgr.GetLocalPlayerSlot( i );
        if( IN_RANGE( 0, Slot, 31 ) )
        {
            MyState( s_Team[ Slot ], i );
            if( coop_world::IsClient() && IN_RANGE( 0, s_Team[ Slot ].Skin, 15 ) )
                GameMgr.CoopSkin( Slot ) = s_Team[ Slot ].Skin;     // the host chose it: another player's change must not reset it
        }
    }
    for( s32 i = 0; i < 32; i++ )
    {
        coop_member& M = s_Team[i];
        M.Age += DeltaTime;
        actor* p = ActorOfSlot( i );
        if( !p || (p->GetType() != object::TYPE_NET_GHOST) )
            continue;
        net_ghost&  Ghost = *(net_ghost*)p;
        if( (M.Age < 0.6f) && IN_RANGE( 0, M.Skin, 15 ) && (M.Skin != Ghost.net_GetSkin()) )
        {
            // he chose another body in the pause menu
            COOP_LOG( "online team: player %d body %d, was %d", (int)i, (int)M.Skin, (int)Ghost.net_GetSkin() );
            GameMgr.CoopSkin( i ) = M.Skin;
            Ghost.net_SetSkin( M.Skin );
        }
        const xbool bDown = M.bDown && !Ghost.IsDead();
        if( bDown == Ghost.CoopIsDown() )
            continue;
        Ghost.CoopSetDown( bDown );
        COOP_LOG( "online team: player %d %s", (int)i, bDown ? "is down" : "is up" );
        if( coop_world::IsHost() && !Ghost.IsDead() )
            Ghost.CoopSetHealth( bDown ? 1.0f : MAX( 1.0f, Ghost.GetMaxHealth() * LocalCoop_ReviveRules().ReviveHealthPct / 100.0f ) );
    }
}

xbool coop_world::IsDown( object* pObject )
{
    if( !OnlineCoop_IsActive() || !pObject )
        return FALSE;
    if( pObject->GetType() == object::TYPE_NET_GHOST )
        return ((net_ghost*)pObject)->CoopIsDown();
    return (pObject->GetType() == object::TYPE_PLAYER) && ((player*)pObject)->CoopIsDowned();
}

//  Somebody else is on his feet and can come to revive.
xbool coop_world::AnyoneElseUp( player& Me )
{
    for( s32 i = 0; i < LocalCount(); i++ )
    {
        player* p = LocalPlayer( i );
        if( p && (p != &Me) && !p->IsDead() && !p->CoopIsDowned() )
            return TRUE;
    }
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_NET_GHOST ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        net_ghost* p = (net_ghost*)g_ObjMgr.GetObjectBySlot( Slot );
        if( p && !p->IsDead() && !p->CoopIsDown() && !(IN_RANGE( 0, p->GetNetSlot(), 31 ) && s_Team[ p->GetNetSlot() ].bDown) )
            return TRUE;
    }
    return FALSE;
}

xbool coop_world::IsBeingRevived( s32 Slot )
{
    for( s32 i = 0; i < 32; i++ )
        if( (i != Slot) && (s_Team[i].Reviving == Slot) && (s_Team[i].Age < 0.6f) && ActorOfSlot( i ) )
            return TRUE;
    return FALSE;
}

void coop_world::Revive( player& Me, s32 Slot )
{
    const s32 i = Me.GetLocalSlot();
    if( !IN_RANGE( 0, i, 3 ) )
        return;
    s_MyReviving[i]   = Slot;
    s_MyReviveTime[i] = 0.2f;
}

//  The nearest other player who is down, or else on his feet.
actor* coop_world::NearestOther( player& Me, xbool bDown )
{
    const vector3 Position = Me.GetPosition();
    actor* pBest = NULL;
    f32    Best  = 0.0f;
    for( s32 i = 0; i < LocalCount(); i++ )         // beside him on the same PC
    {
        player* p = LocalPlayer( i );
        if( !p || (p == &Me) || p->IsDead() || (p->CoopIsDowned() != bDown) )
            continue;
        const f32 D = (p->GetPosition() - Position).LengthSquared();
        if( !pBest || (D < Best) )
        {
            pBest = p;
            Best  = D;
        }
    }
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_NET_GHOST ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        net_ghost* p = (net_ghost*)g_ObjMgr.GetObjectBySlot( Slot );
        if( !p || p->IsDead() || (p->CoopIsDown() != bDown) )
            continue;
        const f32 D = (p->GetPosition() - Position).LengthSquared();
        if( !pBest || (D < Best) )
        {
            pBest = p;
            Best  = D;
        }
    }
    return pBest;
}

void coop_world::DownState( s32 Slot, f32& Left, f32& Progress )
{
    Left     = IN_RANGE( 0, Slot, 31 ) ? s_Team[Slot].Left     : 0.0f;
    Progress = IN_RANGE( 0, Slot, 31 ) ? s_Team[Slot].Progress : 0.0f;
}

s32 coop_world::PlayerCount( void )
{
    s32 n = 0;
    for( s32 i = 0; i < 32; i++ )
        n += ActorOfSlot( i ) ? 1 : 0;
    return MAX( n, 1 );
}

//  Host: the attempt is over.  Everyone sees the fade; the reload ends the level for them.
xbool coop_world::GoingBack( void )
{
    return IsClient() && s_bGoingBack;
}

void coop_world::TellRestart( void )
{
    if( IsHost() )
        Tell( EV_RESTART, coop_writer() );
}

//------------------------------------------------------------------------------
//  Every frame while connected.

void coop_world::Send( conn_mgr& Conn, f32 DeltaTime )
{
    if( !OnlineCoop_IsActive() )
        return;

    const xbool bServer = Conn.IsServer();
    coop_link*  pLink   = bServer ? NULL : &s_Link;
    if( bServer )
    {
        for( s32 i = 0; (i < MAX_PARTNERS) && !pLink; i++ )
            if( s_Partners[i].Link.Nonce && (s_Partners[i].pConn == &Conn) )
                pLink = &s_Partners[i].Link;
    }
    else if( !s_bInLevel )
        return;
    if( !pLink || !pLink->Nonce )
        return;

    coop_link& Link = *pLink;
    Link.SinceProgress += DeltaTime;
    Link.SendTimer     -= DeltaTime;
    if( Link.SendTimer > 0.0f )
        return;
    Link.SendTimer = SEND_INTERVAL;

    coop_writer W;
    W.U32( Link.Nonce );
    W.U32( Link.Expect );
    W.U32( (u32)( x_GetTimeSec() * 1000.0 ) );

    if( bServer )
    {
        const xbool bStates = !s_Enemies.empty() && GameMgr.GameInProgress();
        Link.WriteEvents( W, bStates ? EVENT_BYTES : (PACKET_BYTES - TEAM_BYTES) );
        WriteTeam( W );

        //  Enemy states, taking turns: the ones that do something 10 times a second, the
        //  sleeping ones once a second.
        if( bStates )
        {
            const s32 n = (s32)s_Enemies.size();
            s32       i = 0;
            for( ; i < n; i++ )
            {
                coop_enemy& E = s_Enemies[ (Link.Cursor + i) % n ];
                if( E.bDead )
                    continue;
                character* pChar = FindCharacter( E.Guid );
                if( !pChar || !StateDue( E, Link, pChar->IsActive() ? 0.09f : 1.0f ) )
                    continue;
                coop_writer One;
                WriteState( *pChar, E.ID, &One );
                if( (s32)(W.B.size() + One.B.size()) > PACKET_BYTES )
                    break;
                W.Raw( &One.B[0], (s32)One.B.size() );
                E.SentAt[ LinkIndex( Link ) ] = s_Clock;
            }
            Link.Cursor = (Link.Cursor + i) % n;
        }
    }
    else
    {
        Link.WriteEvents( W, PACKET_BYTES - CLIENT_BYTES );
        u64 Buttons = 0;
        for( s32 i = 0; i < 64; i++ )
            if( s_ButtonLatch[i] > 0.0f )
                Buttons |= ((u64)1 << i);
        W.U32( (u32)(Buttons >> 32) );
        W.U32( (u32)Buttons );
        for( s32 i = 0; i < 3; i++ )
            W.G( (s_FocusLatchTime[i] > 0.0f) ? s_FocusLatch[i] : guid( 0 ) );
        const s32 n = MIN( LocalCount(), 3 );
        W.U8( (u8)n );
        for( s32 i = 0; i < n; i++ )
        {
            const s32 Slot = g_NetworkMgr.GetLocalPlayerSlot( i );
            coop_member Me;
            MyState( Me, i );
            W.U8( (u8)Slot );
            WriteMember( W, Me );
        }
    }

    netstream Stream;
    Conn.OpenPacket( Stream, CONN_PACKET_COOP );
    Stream.WriteU16( (u16)W.B.size() );
    Stream.WriteBits( &W.B[0], (s32)W.B.size() * 8 );
    Stream.Close();
    Conn.SendCoop( Stream );
}

//------------------------------------------------------------------------------

static void Heard( s32 i );
static void PackageEvent( coop_writer& W, const coop_enemy& E );

void coop_world::Receive( conn_mgr& Conn, netstream& Stream )
{
    const xbool bServer = Conn.IsServer();
    u8  Data[1024];
    u16 Length = 0;
    if( !OnlineCoop_IsActive() || !Stream.CanRead( 16 ) )
        return;
    Stream.ReadU16( Length );
    if( (Length < 12) || (Length > sizeof(Data)) || !Stream.CanRead( Length * 8 ) )
        return;
    Stream.ReadBits( Data, Length * 8 );

    coop_reader R( Data, Length );
    const u32 Nonce = R.U32();
    const u32 Ack   = R.U32();
    const u32 Time  = R.U32();
    coop_partner* pPartner = NULL;

    if( bServer )
    {
        if( !Nonce || !GameMgr.GameInProgress() )
            return;
        for( size_t i = 0; i < s_DeadNonces.size(); i++ )
            if( s_DeadNonces[i] == Nonce )
                return;
        coop_partner* pFree = NULL;
        for( s32 i = 0; i < MAX_PARTNERS; i++ )
        {
            if( s_Partners[i].Link.Nonce == Nonce )
                pPartner = &s_Partners[i];
            if( (s_Partners[i].pConn == &Conn) || (!pFree && !s_Partners[i].Link.Nonce) )
                pFree = &s_Partners[i];
        }
        if( !pPartner )
        {
            //  A partner is in the level: first what the scripts did so far, then who is here.
            //  (Not before this PC's own level runs, e.g. during its movie: he would be told that
            //  there are no enemies and clear his.  He asks again with every packet.)
            if( !pFree || !s_bScanned )
                return;
            pPartner = pFree;
            if( pPartner->Link.Nonce )
                s_DeadNonces.push_back( pPartner->Link.Nonce );
            pPartner->Reset( Nonce, &Conn );
            pPartner->nSlots = MINMAX( 1, g_NetworkMgr.GetClientPlayerCount( Conn.GetClientIndex() ), 4 );
            for( s32 i = 0; i < pPartner->nSlots; i++ )
                pPartner->Slots[i] = g_NetworkMgr.GetClientPlayerSlot( Conn.GetClientIndex(), i );
            coop_link& s_Link = pPartner->Link;
            {
                const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
                coop_writer W;
                W.U8( (u8)(Rules.bEnabled ? 1 : 0) );
                W.F ( Rules.BleedoutSec );
                W.F ( Rules.ReviveSec );
                W.F ( Rules.ReviveHealthPct );
                W.F ( Rules.ReviveRange );
                W.F ( Rules.MutantDamagePct );
                W.F ( Rules.EnemyHealthPct );
                W.F ( Rules.BossHealthPct );
                W.F ( Rules.BossDamagePct );
                W.U8( (u8)g_Difficulty );
                s_Link.Push( EV_RULES, W );
            }
            for( size_t i = 0; i < s_History.size(); i++ )
            {
                coop_writer W;
                W.G ( s_History[i].Trigger );
                W.U8( s_History[i].bElse );
                W.U8( s_History[i].Index );
                s_Link.Push( EV_ACTION, W );
            }
            s32 nAlive = 0;
            for( size_t i = 0; i < s_Enemies.size(); i++ )
            {
                coop_enemy& E = s_Enemies[i];
                character*  pChar = E.bDead ? NULL : FindCharacter( E.Guid );
                if( !pChar )
                    continue;
                coop_writer W;
                W.G( E.Guid );
                W.S( E.Template.c_str() );
                W.U8( (u8)pChar->GetWeaponItem() );
                WriteState( *pChar, E.ID, &W );
                s_Link.Push( EV_ADD, W );
                if( !E.Package.empty() )
                {
                    coop_writer Own;
                    PackageEvent( Own, E );
                    s_Link.Push( EV_PACKAGE, Own );
                }
                nAlive++;
            }
            coop_things::PushAll( s_Link );
            for( size_t i = 0; i < s_Gunners.size(); i++ )
            {
                coop_writer W;
                GunnerEvent( W, s_Gunners[i], TRUE );
                s_Link.Push( EV_GUNNER, W );
            }
            SendSurfaces( &s_Link );
            coop_things::HostOrbs    ( &s_Link );
            s_Link.Push( EV_SYNC_DONE, coop_writer() );
            COOP_LOG( "online world: partner in the level, %d past actions, %d characters, player %d, %d on his PC", (int)s_History.size(), (int)nAlive,
                      (int)pPartner->Slots[0], (int)pPartner->nSlots );
            (void)nAlive;
        }
    }
    else if( !s_bInLevel || (Nonce != s_Link.Nonce) )
        return;

    (pPartner ? pPartner->Silence : s_HostSilence) = 0.0f;
    Heard( pPartner ? (s32)(pPartner - s_Partners) : 0 );
    coop_link& Link = pPartner ? pPartner->Link : s_Link;
    Link.Acked( Ack );
    if( !Link.ReadEvents( R ) )
        return;

    if( pPartner )
    {
        u64  Buttons = (u64)R.U32() << 32;
        Buttons     |= R.U32();
        guid Focus[3];
        for( s32 i = 0; i < 3; i++ )
            Focus[i] = R.G();
        s32 nMembers = R.U8();              // not inside MIN: the macro would read twice
        nMembers     = MIN( nMembers, 4 );
        for( s32 i = 0; i < nMembers; i++ )
        {
            const s32         Slot = R.U8();
            const coop_member M    = ReadMember( R );
            if( !R.Bad && IN_RANGE( 0, Slot, 31 ) && pPartner->Has( Slot ) )
                s_Team[ Slot ] = M;
        }
        if( R.Bad )
            return;
        for( s32 i = 0; i < 64; i++ )
            if( (Buttons >> i) & 1 )
                pPartner->ButtonTime[i] = s_Clock + 0.15f;
        if( Focus[0] || Focus[1] || Focus[2] )
        {
            for( s32 i = 0; i < 3; i++ )
                pPartner->Focus[i] = Focus[i];
            pPartner->FocusTime = s_Clock + 0.15f;
        }
        return;
    }

    ReadTeam( R );
    if( !R.Bad && (R.n > 0) )
    {
        coop_writer W;
        W.U32( Time );
        W.Raw( R.p, R.n );
        if( s_StatePackets.size() < 200 )
            s_StatePackets.push_back( W.B );
    }
}

//==============================================================================
//  HOST
//==============================================================================

//  He can be gone in the same frame: some deaths make the body at once and take the enemy away.
//  Without this the scan below would only find him missing, and the other PCs show no body.
void coop_world::OnHostDeath( character& Char )
{
    coop_enemy* pEnemy = IsHost() ? EnemyByGuid( Char.GetGuid() ) : NULL;
    if( !pEnemy || pEnemy->bDead )
        return;
    pEnemy->bDead = TRUE;

    const pain& Pain  = Char.GetPainThatKilledUs();
    vector3     Dir   = Pain.GetForceDirection();
    const f32   Len2  = Dir.LengthSquared();
    const f32   Force = Pain.ComputeDamageAndForceCalled() ? Pain.GetForce() : 0.0f;
    const xbool bPain = x_isvalid( Len2 ) && (Len2 > 0.25f) && (Len2 < 4.0f);
    coop_writer W;
    W.U16( pEnemy->ID );
    W.V  ( Char.GetPosition() );
    W.V  ( bPain ? Dir : pEnemy->DeathDir );
    W.F  ( (bPain && x_isvalid( Force ) && (Force > 0.0f)) ? MIN( Force, 5000.0f ) : 300.0f );
    W.U8 ( (u8)(s8)(bPain ? Pain.GetHitType() : 0) );
    Tell( EV_DEATH, W );
}

//  Tendrils and the meson cannon take the enemy away themselves and leave their own body.
void coop_world::OnPinned( character& Char, guid Killer )
{
    if( IsHost() )
    {
        OnHostDeath( Char );
        return;
    }
    coop_puppet* p = IsClient() ? PuppetByGuid( Char.GetGuid() ) : NULL;
    for( s32 i = 0; p && !p->bDying && (i < LocalCount()); i++ )
    {
        player* pMe = LocalPlayer( i );
        if( !pMe || (pMe->GetGuid() != Killer) )
            continue;
        coop_writer W;
        W.U16( p->ID );
        W.F  ( PIN_DAMAGE );
        W.F  ( 300.0f );
        W.V  ( vector3( 0.0f, 0.0f, 1.0f ) );
        W.U8 ( 0 );
        W.U8 ( (u8)g_NetworkMgr.GetLocalPlayerSlot( i ) );
        s_Link.Push( EV_DAMAGE, W );
        s_nHits++;
        return;
    }
}

static void PackageEvent( coop_writer& W, const coop_enemy& E )
{
    W.U16( E.ID );
    W.S  ( E.Package.c_str() );
}

void coop_world::HostScan( void )
{
    std::vector<character*> List;
    AllCharacters( List );

    for( size_t i = 0; i < s_Enemies.size(); i++ )
        s_Enemies[i].bSeen = FALSE;

    for( size_t i = 0; i < List.size(); i++ )
    {
        character&  Char   = *List[i];
        coop_enemy* pEnemy = EnemyByGuid( Char.GetGuid() );
        if( !pEnemy )
        {
            if( Char.GetHealth() <= 0.0f )
                continue;
            coop_enemy E;
            E.ID        = s_NextID++;
            E.Guid      = Char.GetGuid();
            E.bDead     = FALSE;
            E.DeathDir.Set( 0.0f, 0.0f, 1.0f );
            E.SentAt[0] = E.SentAt[1] = E.SentAt[2] = s_Clock;
            E.Fire[0]   = E.Fire[1] = 0;
            for( size_t t = 0; t < s_Templates.size(); t++ )
                if( s_Templates[t].first == E.Guid )
                    E.Template = s_Templates[t].second;
            s_Enemies.push_back( E );
            pEnemy = &s_Enemies.back();
            if( HasPartner() )
            {
                coop_writer W;
                W.G ( E.Guid );
                W.S ( E.Template.c_str() );
                W.U8( (u8)Char.GetWeaponItem() );
                WriteState( Char, E.ID, &W );
                Tell( EV_ADD, W );
            }
        }
        pEnemy->bSeen = TRUE;
        loco*       pLoco = Char.GetLocoPointer();
        const char* pOwn  = (pLoco && pLoco->IsAnimLoaded()) ? pLoco->GetAnimGroupHandle().GetName() : NULL;
        if( pOwn && (x_strcmp( pOwn, pEnemy->Package.c_str() ) != 0) )
        {
            const xbool bNew = pEnemy->Package.empty();
            pEnemy->Package  = pOwn;
            if( !bNew )
                COOP_LOG( "online world: enemy %d has other animations now: %s", (int)pEnemy->ID, pOwn );
            if( HasPartner() )
            {
                coop_writer W;
                PackageEvent( W, *pEnemy );
                Tell( EV_PACKAGE, W );
            }
        }

        if( !pEnemy->bDead && (Char.GetHealth() <= 0.0f) )
            OnHostDeath( Char );
    }

    for( size_t i = 0; i < s_Enemies.size(); )
    {
        if( s_Enemies[i].bSeen )
        {
            i++;
            continue;
        }
        if( !s_Enemies[i].bDead )
        {
            coop_writer W;
            W.U16( s_Enemies[i].ID );
            Tell( EV_REMOVE, W );
        }
        s_Enemies.erase( s_Enemies.begin() + i );
    }
}

//  The partners have no collision body here, so the level's volumes are tested for them.
void coop_world::HostTriggers( void )
{
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        for( s32 k = 0; s_Partners[i].Link.Nonce && (k < s_Partners[i].nSlots); k++ )
            HostTriggersFor( ActorOfSlot( s_Partners[i].Slots[k] ) );
}

void coop_world::HostTriggersFor( actor* pGhost )
{
    if( !pGhost || pGhost->IsDead() )
        return;

    const guid Ghost = pGhost->GetGuid();
    std::vector<guid> Hit;
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_TRIGGER_EX ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        trigger_ex_object* p = (trigger_ex_object*)g_ObjMgr.GetObjectBySlot( Slot );
        if( p && p->m_OnActivate && !p->m_IsSpatialActivated &&
            (p->m_TriggerType == trigger_ex_object::TRIGGER_TYPE_SPATIAL) &&
            ( (p->m_ActivationType == trigger_ex_object::SPATIAL_ACTIVATE_ON_PLAYER) ||
              (p->m_ActivationType == trigger_ex_object::SPATIAL_ACTIVATE_ON_NPC_OR_PLAYER) ) &&
            p->QueryObjectInVolume( pGhost ) )
        {
            Hit.push_back( p->GetGuid() );
        }
    }
    for( size_t i = 0; i < Hit.size(); i++ )
    {
        object* p  = g_ObjMgr.GetObjectByGuid( Hit[i] );
        object* pG = g_ObjMgr.GetObjectByGuid( Ghost );
        if( p && pG )
            p->OnColNotify( *pG );
    }
}

//  The joining player hit an enemy on his PC.
void coop_world::HostDamage( character& Char, f32 Damage, f32 Force, const vector3& Dir, s32 HitType, guid Origin )
{
    if( Char.m_bDead || (Char.GetHealth() <= 0.0f) )
    {
        COOP_LOG( "online world: partner's hit too late for %08X:%08X dead=%d health=%.1f", Char.GetGuid().GetHigh(), Char.GetGuid().GetLow(),
                  (int)Char.m_bDead, Char.GetHealth() );
        return;
    }

    pain Pain;
    Pain.SetupResolved( Origin, Char.GetGuid(), Char.GetBBox().GetCenter(), Dir, Damage, Force, HitType );

    s_bApplyingDamage = TRUE;
    if( (Damage >= PIN_DAMAGE) ||
        ((!Char.m_pActiveState || Char.m_pActiveState->OnPain( Pain )) && !Char.IgnorePain( Pain ) &&
         Char.m_bCanDie && (Char.m_SpawnNeutralTime <= 0.0f)) )
    {
        if( coop_enemy* pEnemy = EnemyByGuid( Char.GetGuid() ) )
            pEnemy->DeathDir = Dir;
        const f32 Before = Char.GetHealth();
        Char.TakeDamage( Pain );
        s_nHits++;
        COOP_LOG( "online world: partner hit %08X:%08X damage=%.1f health=%.1f -> %.1f", Char.GetGuid().GetHigh(), Char.GetGuid().GetLow(),
                  Damage, Before, Char.GetHealth() );
        (void)Before;
        if( (Char.GetHealth() > 0.0f) && !Char.m_bIgnoreFlinches )
        {
            Char.PlayFlinch( Pain );
            Char.PlayDialog( (HitType == 4) ? actor::DIALOG_HIT_MELEE : actor::DIALOG_HIT );
        }
    }
    else
        COOP_LOG( "online world: partner's hit ignored by %08X:%08X (state=%d, ignores=%d, candie=%d, neutral=%.1f)", Char.GetGuid().GetHigh(),
                  Char.GetGuid().GetLow(), (int)Char.GetActiveState(), (int)Char.IgnorePain( Pain ), (int)Char.m_bCanDie, Char.m_SpawnNeutralTime );
    s_bApplyingDamage = FALSE;
}

//  A long frame here is not the other PC's fault: it counts little.

//  The connection of the last seconds, per other PC (on a joining PC the host is the first).
struct coop_heard
{
    s32     nPackets;
    f64     Last;
    f64     Longest;            // without one
};
static coop_heard s_Heard[ MAX_PARTNERS ];

static void Heard( s32 i )
{
    coop_heard& H   = s_Heard[i];
    const f64   Now = x_GetTimeSec();
    if( H.Last > 0.0 )
        H.Longest = MAX( H.Longest, Now - H.Last );
    H.Last = Now;
    H.nPackets++;
}

#ifdef A51_LOCAL_COOP_QA
//  TEST ONLY, for comparing pictures of several copies on one PC: A51_QA_MEET=<seconds>.  Every so
//  many seconds by the PC's clock, for 4 s, each joining player sees exactly what the host sees and
//  no player is drawn.  What is near him then goes into the log.
static s64 MeetPhase( s64& Number )
{
    static const s64 s_Every = getenv( "A51_QA_MEET" ) ? 1000 * (s64)atoi( getenv( "A51_QA_MEET" ) ) : 0;
    if( s_Every < 8000 )
        return -1;
    const s64 Now = std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::system_clock::now().time_since_epoch() ).count();
    Number = Now / s_Every;
    return Now % s_Every;
}

xbool coop_world::QaMeet( void )
{
    s64       n;
    const s64 Phase = s_bInLevel || IsHost() ? MeetPhase( n ) : -1;
    return (Phase >= 0) && (Phase < 4000);
}

static void TickMeet( void )
{
    static s64 s_Done = 0;
    s64        n      = 0;
    const s64  Phase  = MeetPhase( n );
    player*    pMe    = LocalPlayer();
    if( !pMe || (Phase < 0) || (Phase >= 4000) )
        return;
    actor* pHost = g_NetworkMgr.IsServer() ? NULL : HostActor();
    if( pHost && !pHost->IsDead() && !pMe->IsDead() && !pMe->IsCinemaRunning() && !pMe->InTurret() && (Phase < 3500) )
        pMe->Teleport( pHost->GetPosition(), pHost->GetPitch(), pHost->GetYaw(), static_cast<zone_mgr::zone_id>( pHost->GetZone1() ),
                       static_cast<zone_mgr::zone_id>( pHost->GetZone2() ), PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
    if( (Phase < 1200) || (n == s_Done) )
        return;
    s_Done = n;
    const vector3 P = pMe->GetPosition();
    qa_bot_Log( "picture %lld: level=%d at %.0f,%.0f,%.0f yaw=%.0f pitch=%.0f eyes=%.0f crouch=%d", (long long)n, (int)g_ActiveConfig.GetLevelID(), P.GetX(), P.GetY(), P.GetZ(),
                RAD_TO_DEG( pMe->GetYaw() ), RAD_TO_DEG( pMe->GetPitch() ), pMe->GetEyesPosition().GetY() - P.GetY(), (int)pMe->IsCrouching() );
    const size_t nAll = g_NetworkMgr.IsServer() ? s_Enemies.size() : s_Puppets.size();
    for( size_t i = 0; i < nAll; i++ )
    {
        const u16  ID    = g_NetworkMgr.IsServer() ? s_Enemies[i].ID : s_Puppets[i].ID;
        character* pChar = FindCharacter( g_NetworkMgr.IsServer() ? s_Enemies[i].Guid : s_Puppets[i].Guid );
        loco*      pLoco = pChar ? pChar->GetLocoPointer() : NULL;
        if( !pLoco || !pLoco->IsAnimLoaded() || ((pChar->GetPosition() - P).LengthSquared() > (3000.0f * 3000.0f)) )
            continue;
        const vector3 E = pChar->GetPosition();
        qa_bot_Log( "picture %lld: %s %d at %.0f,%.0f,%.0f yaw=%.0f health=%.0f %s frame %.0f", (long long)n, pChar->GetLogicalName(), (int)ID, E.GetX(), E.GetY(), E.GetZ(),
                    RAD_TO_DEG( pChar->GetYaw() ), pChar->GetHealth(), pLoco->m_Player.GetCurrAnim().GetAnimName(), pLoco->m_Player.GetFrame() );
    }
}
#endif

#ifdef A51_LOCAL_COOP_QA
//  TEST ONLY, a camera beside somebody, the same on all PCs, in each copy's first view: watch0 to
//  watch3 (that player), watchnpc (the characters around the host one after the other, 10 s each by
//  the clock, enemies first), watchoff.  A51_QA_WATCH=<seconds>: how often pictures are taken of it;
//  the characters around him go into the log then, 1.3 s after each full step.
static s32     s_Watch = -1;                // -1 off, 0 to 3 a player, 4 characters
static guid    s_WatchGuid = 0;
static s32     s_WatchID = -1;
static s64     s_WatchTurn = -1;
static s32     s_WatchSide = 0;
static vector3 s_WatchAt( 0.0f, 0.0f, 0.0f );
static zone_mgr::tracker s_WatchZone;

static s64 ClockMs( void )
{
    return std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::system_clock::now().time_since_epoch() ).count();
}

static xbool  QaHost( void )                              { return g_NetworkMgr.IsServer(); }
static size_t QaCharacters( void )                        { return QaHost() ? s_Enemies.size() : s_Puppets.size(); }
static character* QaCharacter( size_t i, u16& ID )
{
    ID = QaHost() ? s_Enemies[i].ID : s_Puppets[i].ID;
    return FindCharacter( QaHost() ? s_Enemies[i].Guid : s_Puppets[i].Guid );
}

static vector3 WatchSpot( s32 Side, guid Who, f32& Room )
{
    const vector3 Chest = s_WatchAt + vector3( 0.0f, 120.0f, 0.0f );
    vector3 Away( 0.0f, 0.15f, 1.0f );
    Away.RotateY( R_45 * (f32)Side );
    Away.Normalize();
    g_CollisionMgr.RaySetup( Who, Chest, Chest + Away * 330.0f );
    g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER, object::ATTR_LIVING );
    Room = (g_CollisionMgr.m_nCollisions > 0) ? g_CollisionMgr.m_Collisions[0].T * 330.0f : 330.0f;
    return Chest + Away * MAX( Room - 30.0f, 20.0f );
}

static void WatchPick( void )
{
    const s64 Turn = (s_Watch == 4) ? ClockMs() / 10000 : (s64)s_Watch;
    const xbool bNew = (Turn != s_WatchTurn);
    if( bNew )
    {
        s_WatchTurn = Turn;
        s_WatchGuid = NULL_GUID;
        s_WatchID   = -1;
        if( s_Watch == 4 )
        {
            actor* pHost = QaHost() ? (actor*)LocalPlayer() : HostActor();
            std::vector< std::pair<s32,guid> > List;
            for( size_t i = 0; pHost && (i < QaCharacters()); i++ )
            {
                u16        ID;
                character* p = QaCharacter( i, ID );
                if( p && (p->GetHealth() > 0.0f) && ((p->GetPosition() - pHost->GetPosition()).LengthSquared() < (2500.0f * 2500.0f)) )
                    List.push_back( std::make_pair( (s32)ID + (pHost->IsEnemyFaction( p->GetFaction() ) ? 0 : 100000), p->GetGuid() ) );
            }
            std::sort( List.begin(), List.end() );
            size_t nFoes = 0;
            while( (nFoes < List.size()) && (List[nFoes].first < 100000) )
                nFoes++;
            if( !List.empty() )
            {
                const std::pair<s32,guid>& Him = List[ (size_t)Turn % (nFoes ? nFoes : List.size()) ];
                s_WatchGuid = Him.second;
                s_WatchID   = Him.first % 100000;
            }
        }
        else if( actor* p = ActorOfSlot( s_Watch ) )
            s_WatchGuid = p->GetGuid();
        else
            s_WatchTurn = -1;
    }
    object* pObj = s_WatchGuid ? g_ObjMgr.GetObjectByGuid( s_WatchGuid ) : NULL;
    if( !pObj )
        return;                             // dead and gone: the camera stays where it was
    s_WatchAt = pObj->GetPosition();
    f32 Room;
    WatchSpot( s_WatchSide, s_WatchGuid, Room );
    if( bNew || (Room < 180.0f) )
    {
        f32 Best = 0.0f;
        for( s32 k = 0; k < 8; k++ )
        {
            WatchSpot( k, s_WatchGuid, Room );
            if( Room > Best + 20.0f )
            {
                Best        = Room;
                s_WatchSide = k;
            }
        }
        const vector3 C = WatchSpot( s_WatchSide, s_WatchGuid, Room );
        qa_bot_Log( "watch: %s %d from %.0f,%.0f,%.0f unix=%lld", (s_Watch == 4) ? "character" : "player", (int)((s_Watch == 4) ? s_WatchID : s_Watch), C.GetX(), C.GetY(), C.GetZ(), (long long)ClockMs() );
    }
}

xbool coop_world::QaCamera( s32 LocalView, view& View, zone_mgr::tracker& Zone )
{
    if( (LocalView != 0) || (s_Watch < 0) || (!IsHost() && !IsClient()) )
        return FALSE;
    WatchPick();
    if( s_WatchTurn < 0 )
        return FALSE;
    f32 Room;
    const vector3 C = WatchSpot( s_WatchSide, s_WatchGuid, Room );
    View.SetPosition( C );
    radian Pitch, Yaw;
    (s_WatchAt + vector3( 0.0f, 100.0f, 0.0f ) - C).GetPitchYaw( Pitch, Yaw );
    View.SetRotation( radian3( Pitch, Yaw, R_0 ) );
    if( object* pObj = s_WatchGuid ? g_ObjMgr.GetObjectByGuid( s_WatchGuid ) : NULL )
        g_ZoneMgr.RebaseZoneTracking( s_WatchZone, s_WatchAt + vector3( 0.0f, 120.0f, 0.0f ), (zone_mgr::zone_id)pObj->GetZone1(), (zone_mgr::zone_id)pObj->GetZone2() );
    g_ZoneMgr.AdvanceZoneTracking( s_WatchZone, C );
    Zone = s_WatchZone;
    return TRUE;
}

xbool coop_world::QaWatching( void )
{
    return s_Watch >= 0;
}

static f64 s_QaEndAt = 0.0;         // endlevel was asked for: not before everybody is in this level (run 198: 1090 was over while the other PC still loaded it)

static void TickWatch( void )
{
    if( (s_QaEndAt > 0.0) && s_bHold )
        s_QaEndAt = x_GetTimeSec() + 5.0;
    else if( (s_QaEndAt > 0.0) && (x_GetTimeSec() >= s_QaEndAt) )
    {
        s_QaEndAt = 0.0;
        if( QaHost() && GameMgr.GameInProgress() )
            GameMgr.EndGame();
    }

    // each change of a player's animation, legs and upper body
    static char s_Anim[32][96];
    static s32  s_nLines = 0;
    for( s32 i = 0; i < 32; i++ )
    {
        actor* p     = ActorOfSlot( i );
        loco*  pLoco = p ? p->GetLocoPointer() : NULL;
        if( !pLoco || !pLoco->IsAnimLoaded() || (s_nLines > 20000) )
            continue;
        loco_mask_controller& Mask = pLoco->GetMaskController();
        const xbool bMask = (Mask.GetAnimIndex() >= 0) && (Mask.GetWeight() > 0.3f);
        char Now[96];
        x_sprintf( Now, "%.40s%s%.40s", pLoco->m_Player.GetCurrAnim().GetAnimName(), bMask ? "+" : "", bMask ? Mask.GetAnimName() : "" );
        if( x_strcmp( Now, s_Anim[i] ) == 0 )
            continue;
        x_strcpy( s_Anim[i], Now );
        s_nLines++;
        qa_bot_Log( "player anim %d %s %s alive=%d here=%d", (int)i, p->CoopIsMutant() ? "mutant" : "human", Now, (int)!p->IsDead(), (int)(p->GetType() == object::TYPE_PLAYER) );
    }

    static const s64 s_Every = getenv( "A51_QA_WATCH" ) ? 1000 * (s64)atoi( getenv( "A51_QA_WATCH" ) ) : 0;
    static s64       s_Done  = 0;
    const s64        Ms      = ClockMs();
    if( (s_Watch < 0) || (s_Every < 2000) || (Ms % s_Every < 1300) || (Ms / s_Every == s_Done) )
        return;
    s_Done = Ms / s_Every;
    const vector3 P = s_WatchAt;
    qa_bot_Log( "picture %lld: level=%d watches %s %d at %.0f,%.0f,%.0f", (long long)s_Done, (int)g_ActiveConfig.GetLevelID(), (s_Watch == 4) ? "character" : "player",
                (int)((s_Watch == 4) ? s_WatchID : s_Watch), P.GetX(), P.GetY(), P.GetZ() );
    for( size_t i = 0; i < QaCharacters(); i++ )
    {
        u16        ID;
        character* pChar = QaCharacter( i, ID );
        loco*      pLoco = pChar ? pChar->GetLocoPointer() : NULL;
        if( !pLoco || !pLoco->IsAnimLoaded() || ((pChar->GetPosition() - P).LengthSquared() > (1500.0f * 1500.0f)) )
            continue;
        const vector3 E = pChar->GetPosition();
        qa_bot_Log( "picture %lld: %s %d at %.0f,%.0f,%.0f yaw=%.0f health=%.0f %s frame %.0f", (long long)s_Done, pChar->GetLogicalName(), (int)ID, E.GetX(), E.GetY(), E.GetZ(),
                    RAD_TO_DEG( pChar->GetYaw() ), pChar->GetHealth(), pLoco->m_Player.GetCurrAnim().GetAnimName(), pLoco->m_Player.GetFrame() );
    }
    for( s32 i = 0; i < 32; i++ )
    {
        actor* p     = ActorOfSlot( i );
        loco*  pLoco = p ? p->GetLocoPointer() : NULL;
        if( !pLoco || !pLoco->IsAnimLoaded() )
            continue;
        const vector3 E = p->GetPosition();
        qa_bot_Log( "picture %lld: player %d at %.0f,%.0f,%.0f yaw=%.0f health=%.0f %s frame %.0f", (long long)s_Done, (int)(900 + i), E.GetX(), E.GetY(), E.GetZ(),
                    RAD_TO_DEG( p->GetYaw() ), p->GetHealth(), s_Anim[i][0] ? s_Anim[i] : "-", pLoco->m_Player.GetFrame() );
    }
}
#endif

//  A line every 5 seconds, and this PC's cutscenes: for a51_online.log.
static void LogState( f32 DeltaTime )
{
    static f32   s_Timer = 0.0f;
    static xbool s_bScene = FALSE;
#ifdef A51_LOCAL_COOP_QA
    TickMeet();
    TickWatch();
#endif
    player* pMe = LocalPlayer();
    const xbool bScene = pMe && pMe->IsCinemaRunning();
    if( bScene != s_bScene )
    {
        s_bScene = bScene;
        coop_log::Line( "cutscene %s here", bScene ? "begins" : "ends" );
    }
    s_Timer -= DeltaTime;
    if( s_Timer > 0.0f )
        return;
    s_Timer = 5.0f;

    std::string Text;
    char        Part[128];
    for( s32 i = 0; i < 32; i++ )
    {
        actor* p = ActorOfSlot( i );
        if( !p )
            continue;
        const vector3 P = p->GetPosition();
        snprintf( Part, sizeof(Part), " | player %d%s at %.0f,%.0f,%.0f room %d health %.0f%s", (int)i, g_NetworkMgr.IsLocal( i ) ? " (here)" : "", P.GetX(), P.GetY(), P.GetZ(),
                  (int)p->GetZone1(), p->GetHealth(), coop_world::IsDown( p ) ? " down" : "" );
        Text += Part;
    }
    const f64 Now = x_GetTimeSec();
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
    {
        coop_heard& H = s_Heard[i];
        if( H.Last > 0.0 )
        {
            snprintf( Part, sizeof(Part), " | PC %d: %d packets, longest gap %.0f ms", (int)i, (int)H.nPackets, 1000.0 * MAX( H.Longest, Now - H.Last ) );
            Text += Part;
        }
        H.nPackets = 0;
        H.Longest  = 0.0;
        if( Now - H.Last > 30.0 )
            H.Last = 0.0;
    }
    coop_log::Line( "level %d, %d characters%s", (int)g_ActiveConfig.GetLevelID(), (int)(g_NetworkMgr.IsServer() ? s_Enemies.size() : s_Puppets.size()), Text.c_str() );
}

static void TickSilence( f32& Silence, f32 DeltaTime, s32 Slot )
{
    const f32 Before = Silence;
    Silence += MIN( DeltaTime, 0.1f );
    (void)Before; (void)Slot;
    if( (Before < SILENCE_NOTICE) && (Silence >= SILENCE_NOTICE) )
        COOP_LOG( "online: nothing heard from %s for %.0f s", (Slot < 0) ? "the host" : (const char*)xfs( "player %d", (int)Slot ), SILENCE_NOTICE );
}

xbool coop_world::SilentPartner( s32& Slot )
{
    Slot = -1;
    if( IsClient() )
        return s_HostSilence >= SILENCE_NOTICE;
    for( s32 i = 0; IsHost() && (i < MAX_PARTNERS); i++ )
    {
        const coop_partner& P = s_Partners[i];
        if( P.Link.Nonce && (P.Silence >= SILENCE_NOTICE) && (P.NoPlayer == 0.0f) )
        {
            Slot = P.Slots[0];
            return TRUE;
        }
    }
    return FALSE;
}

void coop_world::HostAdvance( f32 DeltaTime )
{
    coop_voice::Advance( DeltaTime );
    s_Clock += DeltaTime;

    for( s32 i = 0; i < MAX_PARTNERS; i++ )
    {
        coop_partner& P = s_Partners[i];
        if( !P.Link.Nonce )
            continue;
        //  He left: stop collecting events for him.
        xbool bHere = FALSE;
        for( s32 k = 0; k < P.nSlots; k++ )
            bHere |= (ActorOfSlot( P.Slots[k] ) != NULL);
        if( bHere )
            P.NoPlayer = 0.0f;
        else if( (P.NoPlayer += DeltaTime) > 20.0f )
        {
            if( s_pTurretPartner == &P )
                s_pTurretPartner = NULL;
            for( s32 k = 0; k < P.nSlots; k++ )
                if( IN_RANGE( 0, P.Slots[k], 31 ) )
                    s_Team[ P.Slots[k] ].bDown = FALSE;
            s_DeadNonces.push_back( P.Link.Nonce );
            P.Reset( 0, NULL );
            continue;
        }
        if( P.NoPlayer == 0.0f )                // (he said goodbye: nobody waits to hear from him)
            TickSilence( P.Silence, DeltaTime, P.Slots[0] );
        HostEvents( i );
    }
    UpdateTeam( DeltaTime );
    UpdateStory();
    UpdateGunners();
    LogState( DeltaTime );
#ifdef A51_LOCAL_COOP_QA
    for( size_t i = 0; HasPartner() && (i < s_Enemies.size()); i++ )
        if( character* pChar = s_Enemies[i].bDead ? NULL : FindCharacter( s_Enemies[i].Guid ) )
            if( pChar->IsActive() && (pChar->GetHealth() > 0.0f) )
                QaAnim( s_Enemies[i].ID, *pChar );
#endif

    s_ScanTimer -= DeltaTime;
    if( s_ScanTimer <= 0.0f )
    {
        s_ScanTimer = 0.1f;
        HostScan();
        HostTriggers();
        s_bScanned = TRUE;
    }
    coop_things::HostOrbs( NULL );
    ScanThings( DeltaTime );

    size_t Waiting = 0;
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        Waiting = MAX( Waiting, s_Partners[i].Link.Out.size() );
    s_SurfaceTimer -= DeltaTime;
    if( HasPartner() && (s_SurfaceTimer <= 0.0f) && (Waiting < 40) )
    {
        s_SurfaceTimer = 0.25f;
        SendSurfaces( NULL );
    }
}

//  What one of the partners did.
xbool coop_world::TellChat( const char* pName, const char* pText )
{
    if( !IsHost() && !s_Link.Nonce )
        return FALSE;
    coop_writer W;
    W.S( pName );
    W.S( pText );
    Tell( EV_CHAT, W );
    return TRUE;
}

void coop_world::HostEvents( s32 iPartner )
{
    coop_partner& P = s_Partners[ iPartner ];
    while( !P.Link.In.empty() )
    {
        const coop_event E = P.Link.In.front();
        P.Link.In.pop_front();
        if( E.Type == EV_READY )
        {
            P.bReady = TRUE;
            for( s32 k = 0; k < P.nSlots; k++ )
                P.ReadyMask |= IN_RANGE( 0, P.Slots[k], 31 ) ? (1u << P.Slots[k]) : 0u;
            continue;
        }
        if( (E.Type == EV_CHAT) && !E.Data.empty() )
        {
            ApplyEvent( E.Type, &E.Data[0], (s32)E.Data.size() );
            coop_writer W;
            W.B = E.Data;
            Tell( E.Type, W, &P );
            continue;
        }
        if( (E.Type == EV_SCAN) && !E.Data.empty() )
        {
            coop_reader Scan( &E.Data[0], (s32)E.Data.size() );
            ApplyScan( Scan );
            coop_writer W;
            W.B = E.Data;
            Tell( E.Type, W, &P );
            continue;
        }
        if( (E.Type == EV_PRESS) && !E.Data.empty() )
        {
            P.LastUse = s_Clock;                    // a turret's script puts him in, not the host
            coop_reader Press( &E.Data[0], (s32)E.Data.size() );
            ApplyPress( Press );
            coop_writer W;
            W.B = E.Data;
            Tell( E.Type, W, &P );
            continue;
        }
        if( E.Data.empty() || ((E.Type != EV_DAMAGE) && (E.Type != EV_THING) && (E.Type != EV_GUNNER)) )
            continue;
        if( (E.Type == EV_THING) || (E.Type == EV_GUNNER) )
        {
            ApplyEvent( E.Type, &E.Data[0], (s32)E.Data.size() );
            coop_writer W;                          // the other partners have not seen it
            W.B = E.Data;
            Tell( E.Type, W, &P );
            continue;
        }
        coop_reader R( &E.Data[0], (s32)E.Data.size() );
        const u16     ID      = R.U16();
        const f32     Damage  = R.F();
        const f32     Force   = R.F();
        const vector3 Dir     = R.V();
        const s32     HitType = (s8)R.U8();
        const s32     Slot    = R.U8();
        actor*        pGhost  = P.Has( Slot ) ? ActorOfSlot( Slot ) : NULL;
        if( R.Bad || !pGhost )
        {
            COOP_LOG( "online world: partner's hit lost, bad=%d ghost=%d", (int)R.Bad, pGhost ? 1 : 0 );
            continue;
        }
        xbool bFound = FALSE;
        for( size_t i = 0; i < s_Enemies.size(); i++ )
        {
            if( s_Enemies[i].ID != ID )
                continue;
            character* pChar = FindCharacter( s_Enemies[i].Guid );
            if( pChar )
                HostDamage( *pChar, Damage, Force, Dir, HitType, pGhost->GetGuid() );
            bFound = pChar != NULL;
            break;
        }
        if( !bFound )
            COOP_LOG( "online world: partner's hit on %d, not here", (int)ID );
        (void)bFound;
    }
}

s32 coop_world::TakePartnerReady( void )
{
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
    {
        for( s32 Slot = 0; s_Partners[i].Link.Nonce && s_Partners[i].ReadyMask && (Slot < 32); Slot++ )
        {
            if( s_Partners[i].ReadyMask & (1u << Slot) )
            {
                s_Partners[i].ReadyMask &= ~(1u << Slot);
                return Slot;
            }
        }
    }
    return -1;
}

void coop_world::ScanThings( f32 DeltaTime )
{
    s_ThingTimer -= DeltaTime;
    if( s_ThingTimer > 0.0f )
        return;
    s_ThingTimer = 0.2f;
    coop_things::Scan();
}

void coop_world::OnHostSpawn( guid Guid, const char* pTemplate )
{
    object* pObj = g_ObjMgr.GetObjectByGuid( Guid );
    if( IsHost() && pObj && pTemplate && (pObj->GetType() == object::TYPE_ALIEN_ORB) )
        s_OrbTemplates.push_back( std::make_pair( Guid, std::string( pTemplate ) ) );
    else if( IsHost() && Guid && pTemplate )
        s_Templates.push_back( std::make_pair( Guid, std::string( pTemplate ) ) );
}

void coop_world::OnHostShot( character& Char, xbool bPrimary )
{
    if( !IsHost() )
        return;
    if( coop_enemy* pEnemy = EnemyByGuid( Char.GetGuid() ) )
    {
        pEnemy->Fire[ bPrimary ? 0 : 1 ]++;
        s_nShots++;
    }
}

void coop_world::OnHostSpeak( guid Guid, const char* pName, const char* pAction, u8 Flags )
{
    if( !IsHost() || !HasPartner() || !pName || !pName[0] )
        return;
    coop_enemy* pEnemy = EnemyByGuid( Guid );
    if( !pEnemy )
        return;
    coop_writer W;
    W.U16( pEnemy->ID );
    W.U8 ( Flags );
    W.S  ( pName );
    W.S  ( pAction );
    Tell( EV_SPEAK, W );
}

//------------------------------------------------------------------------------
//  Scripts

//  Which actions the joining PC repeats: what changes the world, the screen and the sound.  Not
//  the script's own flow, the enemies' orders (their result is sent), or the campaign's progress.
static xbool ActionIsShared( s32 Type )
{
    switch( Type )
    {
    case actions_ex_base::TYPE_ACTION_SAVE_GAME:
    case actions_ex_base::TYPE_ACTION_MAN_TURRET:
    case actions_ex_base::TYPE_ACTION_EXIT_TURRET:
    case actions_ex_base::TYPE_ACTION_MISSION_FAILED:
    case actions_ex_base::TYPE_ACTION_LOAD_LEVEL:
        return FALSE;
    }
    if( (Type >= actions_ex_base::TYPE_ACTION_AI_ATTACK_GUID) && (Type <= actions_ex_base::TYPE_ACTION_AI_DEATH) )
        return FALSE;
    if( (Type >= actions_ex_base::TYPE_META_LABEL) && (Type <= actions_ex_base::TYPE_META_CINEMA_BLOCK) )
        return FALSE;
    return TRUE;
}

//  Of those, the ones that only make sense at the moment they happen.
static xbool ActionIsMomentary( s32 Type )
{
    switch( Type )
    {
    case actions_ex_base::TYPE_ACTION_PLAYER_CAMERA_SHAKE:
    case actions_ex_base::TYPE_ACTION_DISPLAY_TEXT:
    case actions_ex_base::TYPE_ACTION_CHECKPOINT:           // here only its message
    case actions_ex_base::TYPE_ACTION_SCREEN_FADE:
    case actions_ex_base::TYPE_ACTION_PLAY_2D_SOUND:
    case actions_ex_base::TYPE_ACTION_DAMAGE_OBJECT:
    case actions_ex_base::TYPE_ACTION_PLAYER_INVENTORY:
        return TRUE;
    }
    return FALSE;
}

void coop_world::OnHostAction( trigger_ex_object& Trigger, actions_ex_base& Action, s32 Index )
{
    coop_partner* pFor        = s_pShareWith;
    const xbool   bForPartner = (pFor != NULL);
    s_pShareWith = NULL;
#ifdef A51_LOCAL_COOP_QA
    for( size_t i = 0; i < s_QaPressed.size(); i++ )
        if( s_QaPressed[i] == Trigger.GetGuid() )
        {
            qa_bot_Log( "online world: partner's script %08X:%08X runs: %s", Trigger.GetGuid().GetHigh(), Trigger.GetGuid().GetLow(), Action.GetTypeInfo() );
            s_QaPressed.erase( s_QaPressed.begin() + i );
            break;
        }
#endif
    if( !IsHost() || !(bForPartner || ActionIsShared( Action.GetType() )) || !IN_RANGE( 0, Index, 255 ) )
        return;

    coop_done_action A;
    A.Trigger = Trigger.GetGuid();
    A.bElse   = Action.GetElse() ? 1 : 0;
    A.Index   = (u8)Index;
    s_nActions++;
    COOP_LOG( "online world action %08X:%08X %s %d: %s", A.Trigger.GetHigh(), A.Trigger.GetLow(), A.bElse ? "else" : "if", (int)Index, Action.GetTypeInfo() );

    if( !bForPartner && !ActionIsMomentary( Action.GetType() ) )
    {
        for( size_t i = 0; i < s_History.size(); i++ )
        {
            if( (s_History[i].Trigger == A.Trigger) && (s_History[i].bElse == A.bElse) && (s_History[i].Index == A.Index) )
            {
                s_History.erase( s_History.begin() + i );
                break;
            }
        }
        s_History.push_back( A );
    }

    coop_writer W;
    W.G ( A.Trigger );
    W.U8( A.bElse );
    W.U8( A.Index );
    if( !pFor )
        Tell( EV_ACTION, W );
    else if( pFor->Link.Nonce )
        pFor->Link.Push( EV_ACTION, W );
}

//  A script puts "the player" into a turret or takes him out.  TRUE: it means the partner, whose
//  PC does it (the action is sent to him), not the host.
xbool coop_world::PartnerTurret( guid Trigger, guid Turret, xbool bEnter )
{
    if( !IsHost() )
        return FALSE;

    if( bEnter )
    {
        object* pAt = g_ObjMgr.GetObjectByGuid( Trigger );
        if( !pAt )
            pAt = g_ObjMgr.GetObjectByGuid( Turret );

        //  Whose button it was a moment ago, else the nearest partner who is clearly nearer than the host.
        coop_partner* pWho  = NULL;
        xbool         bUsed = FALSE;
        f32           Best  = F32_MAX;
        for( s32 i = 0; pAt && (i < LocalCount()); i++ )
        {
            player* pMe = LocalPlayer( i );
            if( pMe && !pMe->IsDead() && !pMe->CoopIsDowned() )
                Best = MIN( Best, (pMe->GetPosition() - pAt->GetPosition()).LengthSquared() );
        }
        for( s32 k = 0; k < MAX_PARTNERS * 4; k++ )
        {
            coop_partner& P = s_Partners[k / 4];
            actor*        p = ( P.Link.Nonce && ((k & 3) < P.nSlots) ) ? ActorOfSlot( P.Slots[k & 3] ) : NULL;
            if( !p || p->IsDead() || IsDown( p ) )
                continue;
            const xbool bUse = (s_Clock - P.LastUse < 1.0f);
            const f32   D    = pAt ? (p->GetPosition() - pAt->GetPosition()).LengthSquared() * 1.5f : F32_MAX;
            if( (bUse && !bUsed) || ((bUse == bUsed) && (D < Best)) )
            {
                pWho  = &P;
                bUsed = bUse;
                Best  = D;
            }
        }
        s_pTurretPartner = pWho;
        s_pShareWith     = pWho;
        COOP_LOG( "online turret: %s gets in", pWho ? "a partner" : "the host" );
        return pWho != NULL;
    }

    s_pShareWith     = s_pTurretPartner;
    s_pTurretPartner = NULL;
    return s_pShareWith != NULL;
}

//  Puts a living partner somewhere else (he fell out of the level, or was not there yet).
void coop_world::PlacePartner( s32 Slot, const vector3& Position, radian Yaw, s32 Zone1, s32 Zone2 )
{
    coop_writer W;
    W.V ( Position );
    W.A ( Yaw );
    W.U8( (u8)Zone1 );
    W.U8( (u8)Zone2 );
    W.U8( (u8)Slot );
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        if( s_Partners[i].Link.Nonce && s_Partners[i].Has( Slot ) )
            s_Partners[i].Link.Push( EV_PLACE, W );
}

xbool coop_world::RemoteButton( s32 LogicalID )
{
    xbool b = FALSE;
    if( IN_RANGE( 0, LogicalID, 63 ) && IsHost() )
    {
        for( s32 i = 0; i < MAX_PARTNERS; i++ )
        {
            coop_partner& P = s_Partners[i];
            if( P.Link.Nonce && (P.ButtonTime[LogicalID] > s_Clock) )
            {
                P.LastUse = s_Clock;
                b         = TRUE;
            }
        }
    }
    return b;
}

//  A player used a console, a lift's panel or a scanned thing that sets off a script by itself.
//  Scripts run on the host only, so a joining PC tells the host.  bOnce: only the first one counts.
static xbool PressedBefore( guid Trigger )
{
    for( size_t i = 0; i < s_PressedOnce.size(); i++ )
        if( s_PressedOnce[i] == Trigger )
            return TRUE;
    s_PressedOnce.push_back( Trigger );
    return FALSE;
}

//  The scanner's blue box of the players on the other PCs: what each of them scans.
static guid s_ScanGuid  [32];
static s32  s_ScanPlayer[32];           // that player, or -1: the thing above
static f32  s_ScanUntil [32];

//  A player here starts to scan something, or stops (NULL).
void coop_world::OnScan( s32 Scanner, guid Target )
{
    if( !IsHost() && !IsClient() )
        return;
    object*   pTarget = g_ObjMgr.GetObjectByGuid( Target );
    const s32 Player  = (pTarget && (pTarget->IsKindOf( player::GetRTTI() ) || pTarget->IsKindOf( net_ghost::GetRTTI() ))) ? (s32)((actor*)pTarget)->net_GetSlot() : 255;
    coop_writer W;
    W.U8( (u8)Scanner );
    W.U8( (u8)Player );
    W.G ( Target );
    Tell( EV_SCAN, W );
}

static void ApplyScan( coop_reader& R )
{
    const s32  Scanner = R.U8();
    const s32  Player  = R.U8();
    guid       Target  = R.G();
    if( R.Bad || !IN_RANGE( 0, Scanner, 31 ) )
        return;
    s_ScanGuid  [Scanner] = Target;
    s_ScanPlayer[Scanner] = IN_RANGE( 0, Player, 31 ) ? Player : -1;
    s_ScanUntil [Scanner] = s_Clock + 15.0f;    // (his PC may be gone)
    COOP_LOG( "online scan: player %d scans player %d / %08X", (int)Scanner, (int)s_ScanPlayer[Scanner], (unsigned)Target.GetLow() );
}

guid coop_world::ScannedBy( s32 Scanner )
{
    if( (!IsHost() && !IsClient()) || !IN_RANGE( 0, Scanner, 31 ) || (s_ScanGuid[Scanner] == NULL_GUID) ||
        (s_Clock > s_ScanUntil[Scanner]) || (s_Clock < s_ScanUntil[Scanner] - 20.0f) )
        return NULL_GUID;
    if( s_ScanPlayer[Scanner] < 0 )
        return s_ScanGuid[Scanner];
    actor* p = ActorOfSlot( s_ScanPlayer[Scanner] );      // players have another guid on each PC
    return p ? p->GetGuid() : NULL_GUID;
}

xbool coop_world::OnPress( guid Object, guid Trigger, xbool bOnce )
{
    if( !IsHost() && !IsClient() )
        return FALSE;
    coop_writer W;
    W.G ( Object );
    W.G ( Trigger );
    W.U8( (u8)(bOnce ? 1 : 0) );
    Tell( EV_PRESS, W );
    COOP_LOG( "online world: used %08X:%08X, script %08X:%08X", Object.GetHigh(), Object.GetLow(), Trigger.GetHigh(), Trigger.GetLow() );
    if( IsHost() )
        return bOnce && Trigger && PressedBefore( Trigger );
    return TRUE;
}

static void ApplyPress( coop_reader& R )
{
    guid        Object  = R.G();
    guid        Trigger = R.G();
    const xbool bOnce   = (R.U8() != 0);
    if( R.Bad )
        return;
    object*       pObject = g_ObjMgr.GetObjectByGuid( Object );
    focus_object* pFocus  = (pObject && pObject->IsKindOf( focus_object::GetRTTI() )) ? (focus_object*)pObject : NULL;
    if( !coop_world::IsHost() )
    {
        if( pFocus )
            pFocus->CoopPressedElsewhere( FALSE );
        return;
    }
    xbool bDone = FALSE;
    if( pFocus )
        bDone = pFocus->CoopPressedElsewhere( TRUE );
    else if( !(bOnce && PressedBefore( Trigger )) )
    {
        object* pTrigger = g_ObjMgr.GetObjectByGuid( Trigger );
        if( pTrigger && pTrigger->IsKindOf( trigger_ex_object::GetRTTI() ) )
        {
            pTrigger->OnActivate( TRUE );
            bDone = TRUE;
        }
    }
    COOP_LOG( "online world: a partner used %08X:%08X, script %08X:%08X %s", Object.GetHigh(), Object.GetLow(), Trigger.GetHigh(), Trigger.GetLow(),
              bDone ? "starts" : "not now" );
#ifdef A51_LOCAL_COOP_QA
    if( bDone && Trigger )
        s_QaPressed.push_back( Trigger );
#endif
}

//  Some scripts wait until a player can see their spot: any partner's eyes count as well.
xbool coop_world::PartnerSees( const vector3& Position, guid Ignore )
{
    if( !IsHost() )
        return FALSE;
    for( s32 k = 0; k < MAX_PARTNERS * 4; k++ )
    {
        coop_partner& P = s_Partners[k / 4];
        actor*        p = ( P.Link.Nonce && ((k & 3) < P.nSlots) ) ? ActorOfSlot( P.Slots[k & 3] ) : NULL;
        if( !p || p->IsDead() )
            continue;
        g_CollisionMgr.LineOfSightSetup( Ignore, p->GetPosition() + vector3( 0.0f, 155.0f, 0.0f ), Position );
        g_CollisionMgr.AddToIgnoreList( p->GetGuid() );
        g_CollisionMgr.SetMaxCollisions( 1 );
        g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER_LOS, (object::object_attr)(object::ATTR_COLLISION_PERMEABLE | object::ATTR_LIVING) );
        if( g_CollisionMgr.m_nCollisions == 0 )
            return TRUE;
    }
    return FALSE;
}

xbool coop_world::RemoteFocus( guid FocusObject )
{
    if( !IsHost() || !FocusObject )
        return FALSE;
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        for( s32 k = 0; k < 3; k++ )
            if( s_Partners[i].Link.Nonce && (s_Partners[i].Focus[k] == FocusObject) && (s_Partners[i].FocusTime > s_Clock) )
                return TRUE;
    return FALSE;
}

//==============================================================================
//  CLIENT
//==============================================================================

xbool coop_world::BlockSpawn( u32 AttrBits, s32 ObjectType )
{
    if( !IsClient() || s_bCreating )
        return FALSE;
    return (ObjectType == object::TYPE_PICKUP) || (ObjectType == object::TYPE_ALIEN_ORB) || (AttrBits & object::ATTR_CHARACTER_OBJECT);
}

xbool coop_world::IsPuppet( character& Char )
{
    if( !IsClient() )
        return FALSE;
    coop_puppet* p = PuppetByGuid( Char.GetGuid() );
    return !p || !p->bDying;
}

//  Asleep for the host: no search for players near him here either.
xbool coop_world::Resting( character& Char )
{
    coop_puppet* p = IsClient() ? PuppetByGuid( Char.GetGuid() ) : NULL;
    return p && !p->bDying && !(p->State.Flags & ST_ACTIVE) && !InScene( Char.GetLocoPointer() );
}

void coop_world::PerfInfo( s32& Queue, s32& Silent )
{
    Queue  = (s32)(s_Link.Out.size() + s_Link.In.size());
    Silent = IsClient() ? (s32)(s_HostSilence * 1000.0f) : 0;
    for( s32 i = 0; i < MAX_PARTNERS; i++ )
        if( s_Partners[i].Link.Nonce )
        {
            Queue += (s32)(s_Partners[i].Link.Out.size() + s_Partners[i].Link.In.size());
            Silent = MAX( Silent, (s32)(s_Partners[i].Silence * 1000.0f) );
        }
}

xbool coop_world::BlockShot( character& Char )
{
    if( !IsClient() )
        return FALSE;
    coop_puppet* p = PuppetByGuid( Char.GetGuid() );
    return !p || !p->bFiring;
}

//  Both PCs: called where an enemy is about to lose health.
xbool coop_world::FilterDamage( character& Char, const pain& Pain )
{
    if( !OnlineCoop_IsActive() )
        return FALSE;

    if( IsHost() )
    {
        //  The partner's shots seen here are only a picture; his real hits come as messages.
        return !s_bApplyingDamage && IsRemotePlayer( g_ObjMgr.GetObjectByGuid( Pain.GetOriginGuid() ) );
    }

    if( !IsClient() )
        return FALSE;
    player*      pMe = NULL;
    s32          Slot = 0;
    for( s32 i = 0; (i < LocalCount()) && !pMe; i++ )
    {
        pMe  = LocalPlayer( i );
        Slot = g_NetworkMgr.GetLocalPlayerSlot( i );
        if( pMe && (Pain.GetOriginGuid() != pMe->GetGuid()) )
            pMe = NULL;
    }
    coop_puppet* p   = PuppetByGuid( Char.GetGuid() );
    if( pMe && p && !p->bDying && (Pain.GetOriginGuid() == pMe->GetGuid()) && (Pain.GetDamage() > 0.0f) )
    {
        coop_writer W;
        W.U16( p->ID );
        W.F  ( Pain.GetDamage() );
        W.F  ( Pain.GetForce() );
        W.V  ( Pain.GetForceDirection() );
        W.U8 ( (u8)(s8)Pain.GetHitType() );
        W.U8 ( (u8)Slot );
        s_Link.Push( EV_DAMAGE, W );
        s_nHits++;
    }
    return TRUE;
}

//------------------------------------------------------------------------------

void coop_world::Bind( coop_puppet& Puppet, character& Char )
{
    const coop_state& S = Puppet.State;

    if( !Char.m_WeaponsCreated )
        Char.InitInventory();
    if( !Char.m_MeleeInited )
        Char.InitMeleeValues();
    Char.SetAttrBits( Char.GetAttrBits() | object::ATTR_NEEDS_LOGIC_TIME );

    loco* pLoco = Char.GetLocoPointer();
    if( pLoco && pLoco->IsAnimLoaded() )
    {
        pLoco->SetPosition( S.Pos );
        pLoco->SetYaw( S.Yaw );
    }
    matrix4 L2W;
    L2W.Identity();
    L2W.SetTranslation( S.Pos );
    L2W.SetRotation( radian3( 0, S.Yaw + R_180, 0 ) );
    Char.OnTransform( L2W );
    Char.SetZone1( S.Zone[0] );
    Char.SetZone2( S.Zone[1] );
    Char.InitZoneTracking();
}

//  He died on the host: the normal death from here on (animation, corpse).
void coop_world::Kill( coop_puppet& Puppet )
{
    character* pChar = FindCharacter( Puppet.Guid );
    if( !pChar || Puppet.bDying )
        return;
    COOP_LOG( "online world: enemy %d dies here", (int)Puppet.ID );
    Puppet.bDying    = TRUE;
    Puppet.DyingTime = 0.0f;
    pChar->OnActivate( TRUE );
    pChar->SetIsActive( TRUE );
    pChar->m_bDoRunLogic = TRUE;
    pChar->m_Health.Dead();
}

void coop_world::ApplyEvent( u8 Type, const u8* pData, s32 Length )
{
    coop_reader R( pData, Length );

    switch( Type )
    {
    case EV_ACTION:
        {
            coop_pending_action P;
            P.Action.Trigger = R.G();
            P.Action.bElse   = R.U8();
            P.Action.Index   = R.U8();
            P.Age            = 0.0f;
            if( !R.Bad )
                s_Pending.push_back( P );
        }
        break;

    case EV_ADD:
        {
            coop_puppet P;
            guid              HostGuid = R.G();
            const std::string Template = R.S();
            const s32         Weapon   = (s8)R.U8();
            P.ID = ReadStateBytes( R, P.State );
            if( R.Bad || PuppetByID( P.ID ) )
                break;

            character* pChar = Template.empty() ? FindCharacter( HostGuid ) : NULL;
            if( !Template.empty() )
            {
                s_bCreating = TRUE;
                const guid Guid = g_TemplateMgr.CreateSingleTemplate( Template.c_str(), P.State.Pos,
                                                                      radian3( 0, P.State.Yaw + R_180, 0 ),
                                                                      P.State.Zone[0], P.State.Zone[1] );
                s_bCreating = FALSE;
                pChar = FindCharacter( Guid );
            }
            if( !pChar )
            {
                s_nNoTemplate++;
                COOP_LOG( "online world: no character here for %08X:%08X '%s'", HostGuid.GetHigh(), HostGuid.GetLow(), Template.c_str() );
                break;
            }
            if( !pChar->m_WeaponsCreated )
                pChar->m_WeaponItem = (inven_item)Weapon;

            P.Guid            = pChar->GetGuid();
            P.bHasState       = TRUE;
            P.bFirst          = TRUE;
            P.MaskSeen        = -1;
            P.OwnLine         = 0.0f;
            P.SceneWait       = 0.0f;
            P.bDying          = FALSE;
            P.DyingTime       = 0.0f;
            P.StateTime       = 0;
            P.StateAge        = 0.0f;
            P.Velocity.Zero();
            P.FireSeen[0]     = P.State.Fire[0];
            P.FireSeen[1]     = P.State.Fire[1];
            P.PendingShots[0] = P.PendingShots[1] = 0;
            P.ShotTimer       = 0.0f;
            P.bFiring         = FALSE;
            s_Puppets.push_back( P );
            Bind( s_Puppets.back(), *pChar );
        }
        break;

    case EV_DEATH:
        {
            coop_puppet* p = PuppetByID( R.U16() );
            if( p )
            {
                const vector3 Pos = R.V();
                const vector3 Dir = R.V();
                const f32     Force   = R.F();
                const s32     HitType = (s8)R.U8();
                if( character* pChar = FindCharacter( p->Guid ) )
                {
                    actor* pGhost = RemoteActor();
                    pChar->m_PainThatKilledUs.SetupResolved( pGhost ? pGhost->GetGuid() : guid( 0 ), p->Guid, Pos, Dir, 100.0f, Force, HitType );
                }
                Kill( *p );
            }
        }
        break;

    case EV_REMOVE:
        {
            coop_puppet* p = PuppetByID( R.U16() );
            if( p )
            {
                const guid Guid = p->Guid;
                COOP_LOG( "online world: enemy %d taken away, alive for the host", (int)p->ID );
                s_Puppets.erase( s_Puppets.begin() + (p - &s_Puppets[0]) );
                if( FindCharacter( Guid ) )
                    g_ObjMgr.DestroyObject( Guid );
            }
        }
        break;

    case EV_SURFACE:
        {
            const guid  Guid  = R.G();
            const s32   iAnim = (s16)R.U16();
            const f32   Frame = R.F();
            const f32   Rate  = R.F();
            const xbool bLoop = R.U8() != 0;
            if( !R.Bad )
                ApplySurface( Guid, iAnim, Frame, Rate, bLoop );
        }
        break;

    case EV_PLACE:
        {
            const vector3 Pos   = R.V();
            const radian  Yaw   = R.A();
            const u8      Zone1 = R.U8();
            const u8      Zone2 = R.U8();
            actor*        pWho  = ActorOfSlot( R.U8() );
            player*       pMe   = ( pWho && (pWho->GetType() == object::TYPE_PLAYER) ) ? (player*)pWho : NULL;
            if( R.Bad || !pMe || pMe->IsDead() || pMe->IsCinemaRunning() || pMe->InTurret() )
                break;
            s_CatchTime = 20.0f;
            for( s32 i = 0; i < MIN( LocalCount(), 4 ); i++ )
                if( LocalPlayer( i ) == pMe )
                    s_SettleTime[i] = 4.0f;
            COOP_LOG( "online: placed at (%.0f, %.0f, %.0f) by the host", Pos.GetX(), Pos.GetY(), Pos.GetZ() );
            pMe->Teleport( Pos, R_0, Yaw, static_cast<zone_mgr::zone_id>( Zone1 ), static_cast<zone_mgr::zone_id>( Zone2 ),
                           PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
            FixZone( *pMe );
        }
        break;

    case EV_RULES:
        {
            //  The host's co-op settings count for everyone (until this PC is back at its main menu).
            local_coop_revive_rules Rules = LocalCoop_ReviveRules();
            Rules.bEnabled        = R.U8() != 0;
            Rules.BleedoutSec     = R.F();
            Rules.ReviveSec       = R.F();
            Rules.ReviveHealthPct = R.F();
            Rules.ReviveRange     = R.F();
            Rules.MutantDamagePct = R.F();
            Rules.EnemyHealthPct  = R.F();
            Rules.BossHealthPct   = R.F();
            Rules.BossDamagePct   = R.F();
            const s32 Difficulty  = R.U8();
            if( !R.Bad )
            {
                const_cast<local_coop_revive_rules&>( LocalCoop_ReviveRules() ) = Rules;
                g_Difficulty = MINMAX( 0, Difficulty, 2 );
                COOP_LOG( "online rules: downed=%d bleedout=%.0f revive=%.0f health=%.0f enemies=%.0f difficulty=%d boss=%.0f/%.0f", (int)Rules.bEnabled,
                          Rules.BleedoutSec, Rules.ReviveSec, Rules.ReviveHealthPct, Rules.EnemyHealthPct, (int)g_Difficulty, Rules.BossHealthPct, Rules.BossDamagePct );
            }
        }
        break;

    case EV_CHAT:
        {
            const std::string Name = R.S();
            const std::string Text = R.S();
            if( !R.Bad && !Text.empty() )
                coop_chat::Add( Name.c_str(), Text.c_str() );
        }
        break;

    case EV_PACKAGE:
        {
            const u16         ID   = R.U16();
            const std::string Name = R.S();
            coop_puppet*      p    = R.Bad ? NULL : PuppetByID( ID );
            if( p )
                p->Package = Name;
        }
        break;

    case EV_SCAN:
        ApplyScan( R );
        break;

    case EV_PRESS:
        ApplyPress( R );
        break;

    case EV_RESTART:
        COOP_LOG( "online: back to the last checkpoint" );
        g_PostEffectMgr.StartScreenFade( xcolor(0,0,0,255), 3.5f );
        s_bFaded     = TRUE;
        s_bGoingBack = TRUE;
        break;

    case EV_THING:
        {
            const guid Guid   = R.G();
            const u8   Stage  = R.U8();
            const f32  Health = R.F();
            actor*     pGhost = RemoteActor();
            if( !R.Bad )
                coop_things::Apply( Guid, Stage, Health, pGhost ? pGhost->GetGuid() : guid( 0 ) );
        }
        break;

    case EV_GUNNER:
        ReadGunner( R );
        break;

    case EV_ORB:
        coop_things::ReadOrb( R );
        break;

    case EV_ORB_GONE:
        coop_things::ReadOrbGone( R );
        break;

    case EV_SYNC_DONE:
        s_bSynced    = TRUE;
        s_bGoingBack = FALSE;
        s_ReadyAt    = coop_perf::g_nPictures + 3;
        s_ReadyFrom  = x_GetTimeSec();
        s_CatchTime = 20.0f;
        for( s32 i = 0; i < 4; i++ )
            s_SettleTime[i] = 4.0f;
        if( s_bFaded )
        {
            s_bFaded = FALSE;
            g_PostEffectMgr.StartScreenFade( xcolor(0,0,0,0), 1.5f );
        }
        COOP_LOG( "online world: in step with the host, %d past actions, %d characters (%d missing)",
                  (int)s_nActions, (int)s_Puppets.size(), (int)s_nNoTemplate );
        break;

    case EV_SPEAK:
        {
            coop_puppet*      p      = PuppetByID( R.U16() );
            const u8          Flags  = R.U8();
            const std::string Name   = R.S();
            const std::string Action = R.S();
            character*        pChar  = p ? FindCharacter( p->Guid ) : NULL;
            if( R.Bad || !pChar || s_bReplay )
                break;
            if( g_ConverseMgr.IsActive( pChar->GetVoiceID() ) && ((Action == "HIT") || (Action == "HITMELEE")) )
                break;                              // he cries out already: the hit was seen here first
            if( g_ConverseMgr.IsActive( pChar->GetVoiceID() ) )
                g_ConverseMgr.Stop( pChar->GetVoiceID() );
            if( Action.empty() )
                pChar->SetVoiceID( g_ConverseMgr.PlayStream( Name.c_str(), pChar->GetPosition(), pChar->GetGuid(), pChar->GetZone1(),
                                                             IMMEDIATE_PLAY, TRUE, Flags ) );
            else
                pChar->SetVoiceID( g_ConverseMgr.PlayStream( Name.c_str(), Action.c_str(), pChar->GetGuid(), pChar->GetZone1(),
                                                             pChar->GetPosition(), IMMEDIATE_PLAY, TRUE, Flags ) );
        }
        break;
    }
}

//------------------------------------------------------------------------------

void coop_world::ApplySnapshots( void )
{
    std::vector<bytes> Packets;
    Packets.swap( s_StatePackets );

    for( size_t k = 0; k < Packets.size(); k++ )
    {
        coop_reader R( &Packets[k][0], (s32)Packets[k].size() );
        const u32 Time = R.U32();
        while( (R.n > 0) && !R.Bad )
        {
            coop_state S;
            const u16  ID = ReadStateBytes( R, S );
            if( R.Bad )
                break;
            coop_puppet* p = PuppetByID( ID );
            if( !p || p->bDying )
                continue;
            const s32 Delta = (s32)(Time - p->StateTime);
            if( p->StateTime && (Delta <= 0) )
                continue;               // arrived late

            p->Velocity.Zero();
            if( p->StateTime && (Delta < 400) )
            {
                const vector3 Move = S.Pos - p->State.Pos;
                if( Move.LengthSquared() < (200.0f * 200.0f) )
                    p->Velocity = Move * (1000.0f / (f32)Delta);
            }
            for( s32 i = 0; i < 2; i++ )
            {
                const s32 New = (u8)(S.Fire[i] - p->FireSeen[i]);
                p->FireSeen[i]     = S.Fire[i];
                p->PendingShots[i] = MIN( p->PendingShots[i] + New, 4 );
            }
            s_nAnimNews += (S.Anim != p->State.Anim) ? 1 : 0;
            if( !(S.Flags & ST_OTHER_GROUP) && p->bHasState && (S.Anim == p->State.Anim) && (p->State.Flags & ST_OTHER_GROUP) )
            {
                S.Flags |= ST_OTHER_GROUP;          // said when it began
                S.Group  = p->State.Group;
            }
            p->State     = S;
            p->StateTime = Time;
            p->StateAge  = 0.0f;
            p->bHasState = TRUE;
        }
    }
}

//------------------------------------------------------------------------------
//  One enemy on the joining PC, instead of his own logic.

static void PuppetTransform( character& Char, loco* pLoco )
{
    matrix4 L2W;
    L2W.Identity();
    L2W.SetTranslation( pLoco->GetPosition() );
    L2W.SetRotation( radian3( 0, pLoco->GetYaw() + R_180, 0 ) );
    Char.OnTransform( L2W );
}

xbool coop_world::PuppetAdvance( character& Char, f32 DeltaTime )
{
    if( !IsClient() )
        return FALSE;

    //  In a cutscene this PC's own scene moves him, as in splitscreen: animation, place and turn belong
    //  to the voice and the camera here.  The host's came too early or too late for them, and pulled
    //  him out of the scene (owner 2027-01-02).
    const xbool  bScene = InScene( Char.GetLocoPointer() );
    coop_puppet* p      = PuppetByGuid( Char.GetGuid() );
    if( !p )                            // not known yet: he waits
    {
        if( bScene )
        {
            Char.GetLocoPointer()->OnAdvance( DeltaTime );
            Char.m_bIgnoreLocoInTransform = TRUE;
            PuppetTransform( Char, Char.GetLocoPointer() );
            Char.m_bIgnoreLocoInTransform = FALSE;
            Char.m_BBox = Char.GetLocoPointer()->m_Player.ComputeBBox();
            Char.SendAnimEvents();
            Char.actor::OnAdvanceSimulation( DeltaTime );
        }
        return TRUE;
    }
    if( p->bDying )
        return FALSE;

    Char.m_TimeSinceLastDialog += DeltaTime;
    const coop_state& S     = p->State;
    loco*             pLoco = Char.GetLocoPointer();
    p->StateAge += DeltaTime;

    //  The same scene starts here a moment after the host's, and ends after his: he waits for it.
    p->SceneWait = ((S.Flags & ST_SCENE) && !bScene && !p->bFirst) ? (p->SceneWait + DeltaTime) : 0.0f;
    const xbool bWait = (p->SceneWait > 0.0f) && (p->SceneWait < 2.0f);

    if( !bScene && (Char.IsActive() != ((S.Flags & ST_ACTIVE) != 0)) )
        Char.SetIsActive( (S.Flags & ST_ACTIVE) != 0 );
    if( S.Health > 0.0f )
        Char.m_Health.Reset( S.Health );

    // whom he looks at
    guid Target = 0;
    if( (S.Target >= 1) && (S.Target <= 32) )
    {
        object* pObj = (object*)NetObjMgr.GetObjFromSlot( S.Target - 1 );
        Target = pObj ? pObj->GetGuid() : guid( 0 );
    }
    else if( S.Target == 33 )
    {
        coop_puppet* pOther = PuppetByID( S.TargetID );
        Target = pOther ? pOther->Guid : guid( 0 );
    }
    Char.m_TargetGuid   = Target;
    Char.m_CanSeeTarget = (Target != 0);
    Char.m_CanShootAtTarget = (Target != 0);

    // his weapon
    if( S.Weapon != (s8)Char.m_CurrentWeaponItem )
    {
        const inven_item Item = (inven_item)S.Weapon;
        if( (Item != INVEN_NULL) && (Item != Char.m_WeaponItem) && IN_RANGE( INVEN_WEAPON_FIRST, Item, INVEN_WEAPON_LAST ) )
        {
            Char.m_WeaponItem = Item;
            if( !Char.m_WeaponGuids[ inventory2::ItemToWeaponIndex( Item ) ] )
                Char.CreateWeaponObject();
        }
        Char.m_CurrentWeaponItem = Item;
    }

    //  Asleep on the host, out of sight here and already as he is there: nothing to do.  The joining PC moved every
    //  character of the level in every frame, the host only those near a player.
    if( !bScene && !(S.Flags & (ST_ACTIVE | ST_SCENE)) && (Char.TimeSinceVisible() > 1.0f) && !p->bFirst && pLoco && pLoco->IsAnimLoaded() && !p->PendingShots[0] && !p->PendingShots[1] &&
        (p->StateAge > DeltaTime * 1.5f) && (pLoco->m_Player.GetCurrAnim().GetAnimIndex() == S.Anim) &&
        (!(S.Flags & ST_OTHER_GROUP) || (x_strcmp( S.Group.c_str(), pLoco->m_Player.GetCurrAnim().GetAnimGroupHandle().GetName() ) == 0)) &&
        ((pLoco->GetPosition() - S.Pos).LengthSquared() < 4.0f) && (x_abs( x_MinAngleDiff( S.Yaw, pLoco->GetYaw() ) ) < DEG_TO_RAD( 2.0f )) )
        return TRUE;

    if( !p->Package.empty() && pLoco && pLoco->IsAnimLoaded() && !bScene && !bWait )
    {
        if( !pLoco->GetAnimGroupHandle().GetName() || (x_strcmp( pLoco->GetAnimGroupHandle().GetName(), p->Package.c_str() ) != 0) )
        {
            COOP_LOG( "online world: enemy %d gets other animations: %s", (int)p->ID, p->Package.c_str() );
            Char.CoopSetAnimPackage( p->Package.c_str() );
        }
        p->Package.clear();
    }

    if( pLoco && pLoco->IsAnimLoaded() )
    {
        loco_char_anim_player& Anim = pLoco->m_Player;

        if( !bScene && !bWait && (S.MoveStyle != (u8)pLoco->GetMoveStyle()) && (S.MoveStyle < loco::MOVE_STYLE_COUNT) )
            pLoco->SetMoveStyle( (loco::move_style)S.MoveStyle );

        // the animation
        if( bScene && (S.Flags & ST_SCENE) && (S.Anim == Anim.GetCurrAnim().GetAnimIndex()) )
            pLoco->SetCinemaRelativeInfo( S.ScenePos, S.SceneYaw );
        if( !bScene && !bWait && (S.Anim >= 0) )
        {
            anim_group::handle hGroup = pLoco->GetAnimGroupHandle();
            if( S.Flags & ST_OTHER_GROUP )
                hGroup.SetName( S.Group.c_str() );
            const anim_group* pGroup = hGroup.GetPointer();
            const char*       pNow   = Anim.GetCurrAnim().GetAnimGroupHandle().GetName();
            // A line spoken with the whole body runs by the voice heard here.  It leads while the host
            // plays the same, and for a moment before he does or after he is through.
            loco_lip_sync_controller& Line = pLoco->GetLipSyncController( loco::ANIM_FLAG_MASK_TYPE_FULL_BODY );
            const xbool bLine    = Line.IsPlaying() && (Line.GetWeight() > 0.0f) && Line.IsFullBody() && (!Line.GetStartedOnMainTrack() || (Line.GetAnimIndex() == Anim.GetCurrAnim().GetAnimIndex()));
            const xbool bSame    = (Anim.GetCurrAnim().GetAnimIndex() == S.Anim) && pNow && (x_strcmp( pNow, hGroup.GetName() ) == 0);
            p->OwnLine = (bLine && !bSame) ? (p->OwnLine + DeltaTime) : 0.0f;
            if( bLine && (p->OwnLine < 1.0f) )
            {
            }
            else if( pGroup && (S.Anim < pGroup->GetNAnims()) )
            {
                const xbool bFresh = (p->StateAge <= DeltaTime * 1.5f);
                //  the same one again (a second blow, another hit): from its start, blended, not a jump back
                const xbool bAgain = bFresh && !(S.Motion & 64) && (S.Rate >= 0.05f) && (S.Frame < 12.0f) && (Anim.GetFrame() > S.Frame + 9.0f);
                if( bAgain || (Anim.GetCurrAnim().GetAnimIndex() != S.Anim) || !pNow || (x_strcmp( pNow, hGroup.GetName() ) != 0) )
                {
                    Anim.SetAnim( hGroup, S.Anim, p->bFirst ? 0.0f : 0.15f, S.Rate,
                                  loco::ANIM_FLAG_TURN_OFF_RANDOM_SELECTION | loco::ANIM_FLAG_INTERRUPT_BLEND | loco::ANIM_FLAG_RESTART_IF_SAME_ANIM );
                    Anim.SetCurrAnimFrame( MINMAX( 0.0f, S.Frame, (f32)MAX( 0, Anim.GetAnimInfo().GetNFrames() - 2 ) ) );
                    SetMotionBits( Anim.GetCurrAnim(), S.Motion );
                    s_nAnimSets++;
                }
                else if( S.Rate < 0.05f )
                {
                    // the host's voice drives it: follow his frame softly
                    const f32 nFrames = (f32)Anim.GetAnimInfo().GetNFrames();
                    const f32 Want    = MINMAX( 0.0f, S.Frame, MAX( 0.0f, nFrames - 2.0f ) );
                    const f32 Off     = Want - Anim.GetFrame();
                    Anim.GetCurrAnim().SetRate( S.Rate );
                    if( x_abs( Off ) > 30.0f )
                        Anim.SetCurrAnimFrame( Want );
                    else if( x_abs( Off ) > 0.01f )
                        Anim.SetCurrAnimFrame( Anim.GetFrame() + Off * MIN( 1.0f, DeltaTime * 12.0f ) );
                }
                else if( bFresh && (S.Flags & ST_ACTIVE) )      // asleep there, but seen here: he goes on by himself
                {
                    // same animation: correct the frame only when it is far off (or it was started again)
                    const anim_info& Info   = Anim.GetAnimInfo();
                    const f32        nFrames = (f32)Info.GetNFrames();
                    f32              Behind = S.Frame - Anim.GetFrame();
                    SetMotionBits( Anim.GetCurrAnim(), S.Motion );
                    if( (S.Motion & 64) && (x_abs( Behind ) > nFrames * 0.5f) )
                        Behind += (Behind > 0.0f) ? -nFrames : nFrames;
                    const f32 Off = x_abs( Behind );
                    s_nAnimJumps += (Off > 20.0f) ? 1 : 0;
                    if( Off > 20.0f )
                        Anim.SetCurrAnimFrame( MINMAX( 0.0f, S.Frame, MAX( 0.0f, nFrames - 2.0f ) ) );
                    // less than that is caught up by running a little faster or slower: a jump is seen
                    Anim.GetCurrAnim().SetRate( (Off > 20.0f) || (Off < 2.0f) ? S.Rate : S.Rate * (1.0f + MINMAX( -0.3f, Behind * 0.04f, 0.3f )) );
                }
            }
        }

        if( bScene )
            pLoco->OnAdvance( DeltaTime );

        // aim and upper-body animations
        const xbool bAim = (S.Flags & ST_AIMING) != 0;
        if( bAim != (pLoco->GetAimController().GetWeight() > 0.5f) )
            pLoco->SetAimerWeight( bAim ? 1.0f : 0.0f, 0.2f );
        const f32 AimBlend = MIN( 1.0f, DeltaTime * 12.0f );
        const radian H = pLoco->GetAimController().GetHorizAim();
        const radian V = pLoco->GetAimController().GetVertAim();
        pLoco->GetAimController().SetBlendFactor( H + (S.AimH - H) * AimBlend, V + (S.AimV - V) * AimBlend, 0.0f );
        if( S.MaskAnim != p->MaskSeen )         // once: the host's may still run when this one is through
        {
            p->MaskSeen = S.MaskAnim;
            if( S.MaskAnim >= 0 )
                pLoco->PlayMaskedAnim( (s32)S.MaskAnim, loco::BONE_MASKS_TYPE_RELOAD_SHOOT, 0.1f, loco::ANIM_FLAG_TURN_OFF_RANDOM_SELECTION );
        }

        // Without this each character here picked his next animation himself, at random, and the host's
        // came back a frame later: over and over (owner 2027-01-02).
        if( !bScene )
            Anim.StopChain();
#ifdef A51_LOCAL_COOP_QA
        const s32 Before = Anim.GetCurrAnim().GetAnimIndex();
#endif
        vector3 Ignored( 0.0f, 0.0f, 0.0f );
        if( !bScene )
            Anim.Advance( DeltaTime, Ignored );
#ifdef A51_LOCAL_COOP_QA
        s_nAnimFrames++;
        QaAnim( p->ID, Char );
        s_nAnimStray += ((Anim.GetCurrAnim().GetAnimIndex() != Before) && !pLoco->GetLipSyncController().IsPlaying()) ? 1 : 0;
#endif

        // where he is: a little ahead of the last state, and smooth
        const vector3 Want = S.Pos + p->Velocity * MIN( p->StateAge, 0.25f );
        vector3       Pos  = pLoco->GetPosition();
        const vector3 Gap  = Want - Pos;
        xbool         bJump = p->bFirst || (Gap.LengthSquared() > (300.0f * 300.0f));
        if( bScene || bWait )
            bJump = FALSE;
        else if( bJump )
            Pos = Want;
        else
            Pos += Gap * MIN( 1.0f, DeltaTime * 12.0f );
        if( !bScene && !bWait )
        {
            pLoco->SetPosition( Pos );
            pLoco->SetYaw( p->bFirst ? S.Yaw : pLoco->GetYaw() + x_MinAngleDiff( S.Yaw, pLoco->GetYaw() ) * MIN( 1.0f, DeltaTime * 14.0f ) );
        }
        Char.m_bIgnoreLocoInTransform = TRUE;
        PuppetTransform( Char, pLoco );
        Char.m_bIgnoreLocoInTransform = FALSE;
        if( bJump )
        {
            Char.SetZone1( S.Zone[0] );
            Char.SetZone2( S.Zone[1] );
            Char.InitZoneTracking();
        }
        Char.m_BBox = Anim.ComputeBBox();
        p->bFirst   = FALSE;
    }
    else
    {
        Char.OnMove( S.Pos );
    }

    const guid Me = Char.GetGuid();
    Char.UpdateCloak( DeltaTime );
    Char.SendAnimEvents();

    // his shots
    p = PuppetByGuid( Me );
    if( !p )
        return TRUE;
    p->ShotTimer -= DeltaTime;
    if( (p->ShotTimer <= 0.0f) && (p->PendingShots[0] || p->PendingShots[1]) )
    {
        const s32 Mode = p->PendingShots[0] ? 0 : 1;
        p->PendingShots[Mode]--;
        p->ShotTimer = 0.06f;
        p->bFiring   = TRUE;
        s_nShots++;
        if( pLoco && (p->State.ShootAnim >= 0) )
            pLoco->PlayAdditiveAnim( (s32)p->State.ShootAnim, 0.1f, 0.1f, actor::ANIM_FLAG_SHOOT_CONTROLLER |
                                     loco::ANIM_FLAG_TURN_OFF_RANDOM_SELECTION | loco::ANIM_FLAG_RESTART_IF_SAME_ANIM );
        Char.m_bForceWeaponFire = TRUE;
        new_weapon* pWeapon = Char.GetCurrentWeaponPtr();
        if( pWeapon && (pWeapon->GetAmmoCount() <= 0) )
            pWeapon->Reload( new_weapon::AMMO_PRIMARY );
        if( Char.m_TargetGuid )
            Char.FireWeapon( Mode == 0 );
        else
            Char.CinemaFireWeapon();
        Char.m_bForceWeaponFire = FALSE;
        p = PuppetByGuid( Me );
        if( p )
            p->bFiring = FALSE;
    }

    Char.actor::OnAdvanceSimulation( DeltaTime );
    if( Char.m_pEffects )
        Char.m_pEffects->Update( &Char, DeltaTime );
    return TRUE;
}

//------------------------------------------------------------------------------

void coop_world::RunActions( f32 DeltaTime )
{
    player* pBefore[4];
    vector3 Before [4];
    s32     Zone1  [4], Zone2[4];
    for( s32 i = 0; i < 4; i++ )
    {
        pBefore[i] = (i < LocalCount()) ? LocalPlayer( i ) : NULL;
        Before [i] = pBefore[i] ? pBefore[i]->GetPosition()   : vector3( 0, 0, 0 );
        Zone1  [i] = pBefore[i] ? (s32)pBefore[i]->GetZone1() : 0;
        Zone2  [i] = pBefore[i] ? (s32)pBefore[i]->GetZone2() : 0;
    }

    std::vector<coop_pending_action> Work;
    Work.swap( s_Pending );
    for( size_t i = 0; i < Work.size(); i++ )
    {
        coop_pending_action& P    = Work[i];
        object*              pObj = g_ObjMgr.GetObjectByGuid( P.Action.Trigger );
        actions_ex_base*     pAct = NULL;
        if( pObj && pObj->IsKindOf( trigger_ex_object::GetRTTI() ) && (P.Action.Index < trigger_ex_object::MAX_ACTION_ARRAY_SIZE) )
        {
            trigger_ex_object* pTrigger = (trigger_ex_object*)pObj;
            pAct = P.Action.bElse ? pTrigger->m_ElseActions[P.Action.Index] : pTrigger->m_IfActions[P.Action.Index];
        }
        if( P.Age == 0.0f )
        {
            s_nActions++;
            COOP_LOG( "online world action %08X:%08X %s %d: %s%s", P.Action.Trigger.GetHigh(), P.Action.Trigger.GetLow(),
                      P.Action.bElse ? "else" : "if", (int)P.Action.Index, pAct ? pAct->GetTypeInfo() : "NOT HERE", s_bReplay ? " (past)" : "" );
        }
        if( !pAct )
        {
            s_nActionsBad++;
            continue;
        }

        pAct->ResetErrorRegister();
        coop_perf::step_scope Step( pAct->GetTypeInfo(), (s32)P.Action.Index );
        const xbool bDone = pAct->Execute( DeltaTime );
        P.Age += MAX( DeltaTime, 0.001f );
        if( bDone || (P.Age > 60.0f) )
            continue;

        // the trigger may be gone now, so ask for the action again
        pObj = g_ObjMgr.GetObjectByGuid( P.Action.Trigger );
        if( pObj && !pAct->WasExecuteAnError() )
            s_Pending.push_back( P );
    }

    //  Catching up must not move the player to where a script once put him.
    for( s32 i = 0; s_bReplay && (i < LocalCount()); i++ )
    {
        player* pAfter = LocalPlayer( i );
        if( pBefore[i] && (pAfter == pBefore[i]) && ((pAfter->GetPosition() - Before[i]).LengthSquared() > (50.0f * 50.0f)) )
            pAfter->Teleport( Before[i], static_cast<zone_mgr::zone_id>( Zone1[i] ), static_cast<zone_mgr::zone_id>( Zone2[i] ),
                              PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
    }
}

void coop_world::ClientAdvance( f32 DeltaTime )
{
    coop_voice::Advance( DeltaTime );
    if( !s_bInLevel )
        return;
    s_Clock += DeltaTime;
    TickSilence( s_HostSilence, DeltaTime, -1 );
    LogState( DeltaTime );

    // what the player does, for the host's scripts
    for( s32 i = 0; i < 64; i++ )
        s_ButtonLatch[i] = MAX( 0.0f, s_ButtonLatch[i] - DeltaTime );
    for( s32 i = 0; i < 3; i++ )
        s_FocusLatchTime[i] = MAX( 0.0f, s_FocusLatchTime[i] - DeltaTime );
    player* pMe    = LocalPlayer();
    xbool   bAlive = FALSE;
    for( s32 k = 0; k < LocalCount(); k++ )
    {
        player* p = LocalPlayer( k );
        if( !p || p->IsDead() || p->CoopIsDowned() )
            continue;
        bAlive = TRUE;
        const s32 Pad = p->GetActivePlayerPad();
        if( IN_RANGE( 0, Pad, MAX_LOCAL_PLAYERS - 1 ) )
        {
            for( s32 i = ingame_pad::GAMEPLAY_ACTION_FIRST; (i < ingame_pad::GAMEPLAY_ACTION_END) && (i < 64); i++ )
                if( g_GameInput[ Pad ].GetFrameLogical( i ).GetIsValue() > 0.25f )
                    s_ButtonLatch[i] = 0.15f;
        }
    }
    if( bAlive )
    {
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_FOCUS_OBJECT ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            focus_object* pFocus = (focus_object*)g_ObjMgr.GetObjectBySlot( Slot );
            if( !pFocus || !pFocus->HasFocus() )
                continue;
            s32 k = 0;                              // his place, or else the oldest
            for( s32 i = 1; i < 3; i++ )
                if( (s_FocusLatch[k] != pFocus->GetGuid()) &&
                    ((s_FocusLatch[i] == pFocus->GetGuid()) || (s_FocusLatchTime[i] < s_FocusLatchTime[k])) )
                    k = i;
            s_FocusLatch[k]     = pFocus->GetGuid();
            s_FocusLatchTime[k] = 0.15f;
        }
    }

    // the host's events, in order.  Scripts run before the next enemy event, as on the host.
    // Many at once (a room full of enemies wakes up) are spread over a few frames, or the picture jerks.
    const xtick Begin = x_GetTime();
    const f32   Most  = MAX( 6.0f, 500.0f * DeltaTime );        // ms; a slow PC must still keep up
    while( !s_Link.In.empty() && (s_bReplay || !s_bSynced || (x_TicksToMs( x_GetTime() - Begin ) < Most)) )
    {
        const coop_event E = s_Link.In.front();
        s_Link.In.pop_front();
        if( (E.Type != EV_ACTION) && !s_Pending.empty() )
            RunActions( 0.0f );
        coop_perf::step_scope Step( "event", (s32)E.Type );
        ApplyEvent( E.Type, E.Data.empty() ? NULL : &E.Data[0], (s32)E.Data.size() );
        if( E.Type == EV_SYNC_DONE )
            s_bReplay = FALSE;
    }
    if( !s_Pending.empty() )
        RunActions( DeltaTime );
    //  Ready only when the first pictures are through: they can take seconds (run 184: one PC began 4.6 s late).
    if( s_ReadyAt && ((coop_perf::g_nPictures >= s_ReadyAt) || (x_GetTimeSec() - s_ReadyFrom > 15.0)) )
    {
        s_ReadyAt = 0;
        s_Link.Push( EV_READY, coop_writer() );
    }
    ApplySnapshots();
    ScanThings( DeltaTime );
    UpdateTeam( DeltaTime );
    UpdateStory();
    UpdateGunners();

    // Splitscreen on this PC: everyone here watches the same scene as player 1 (as SyncCoopCinema).
    for( s32 i = 1; pMe && !pMe->IsDead() && (i < LocalCount()); i++ )
    {
        player* p = LocalPlayer( i );
        const xbool bDiffers = p && !p->IsDead() && (p->IsCinemaRunning() != pMe->IsCinemaRunning());
        s_CinemaMismatch[i]  = bDiffers ? (s_CinemaMismatch[i] + DeltaTime) : 0.0f;
        if( s_CinemaMismatch[i] > 0.5f )
        {
            s_CinemaMismatch[i] = 0.0f;
            p->CoopFollowCinema( *pMe );
        }
    }

    // A cutscene ends for both at about the same time, and afterwards nobody is left behind (as in
    // splitscreen).
    if( pMe && !pMe->IsDead() )
    {
        const xbool bMine = pMe->IsCinemaRunning();
        if( s_bHostCinema || (bMine && !s_bSawCinema) )
        {
            s_bSawCinema = TRUE;
            s_CinemaOver = 0.0f;
        }
        else if( s_bSawCinema )
        {
            s_CinemaOver += MIN( DeltaTime, 0.25f );
            if( bMine && (s_CinemaOver > 10.0f) )
            {
                COOP_LOG( "online cinema: still running here, ended" );
                for( s32 i = 0; i < LocalCount(); i++ )
                    if( player* p = LocalPlayer( i ) )
                        if( p->IsCinemaRunning() )
                            p->CoopEndCinema();
            }
            else if( !bMine && (s_CinemaOver > 1.5f) )
            {
                s_bSawCinema = FALSE;
                actor* pHost = HostActor();
                for( s32 i = 0; i < LocalCount(); i++ )
                {
                    player* p = LocalPlayer( i );
                    if( p && pHost && !p->IsDead() && !pHost->IsDead() && !p->InTurret() && !p->CoopIsDowned() &&
                        ((pHost->GetPosition() - p->GetPosition()).LengthSquared() > 1000.0f * 1000.0f) )
                    {
                        COOP_LOG( "online cinema: over, back to the host" );
                        p->CoopJoinActor( *pHost );
                    }
                }
            }
        }
    }

    // New in the level on a moving lift: this PC's lift can still be above him.  He goes back up to
    // his partner until the lift carries him.  On a platform that drives off (1115, over acid) the
    // spot he was given is already empty: for the first seconds he stays at the host's side until he
    // walks himself.
    if( s_CatchTime > 0.0f )
    {
        s_CatchTime  -= DeltaTime;
        s_CatchCheck -= DeltaTime;
        actor* pGhost = HostActor();
        const xbool bCheck = (s_CatchCheck <= 0.0f);
        if( bCheck )
            s_CatchCheck = 0.25f;
        for( s32 i = 0; bCheck && (i < LocalCount()); i++ )
        {
            player* pMe = LocalPlayer( i );
            if( !pMe || !pGhost || pMe->IsDead() || pGhost->IsDead() || pMe->IsCinemaRunning() || pMe->InTurret() )
                continue;
            const vector3 Mine  = pMe->GetPosition();
            const vector3 His   = pGhost->GetPosition();
            const f32     dX    = Mine.GetX() - His.GetX();
            const f32     dZ    = Mine.GetZ() - His.GetZ();
            const xbool   bFall = (Mine.GetY() < s_CatchY[i] - 10.0f) && pMe->CoopIsFalling();       // not on stairs
            const f32     Dist2 = dX*dX + dZ*dZ;
            s_CatchY[i] = Mine.GetY();
            if( pMe->CoopIsWalking() || pMe->CoopIsDowned() )
                s_SettleTime[i] = 0.0f;
            const xbool   bLeft = (i < 4) && (s_SettleTime[i] > 0.0f) && ((Mine.GetY() < His.GetY() - 60.0f) || (Dist2 > 300.0f * 300.0f));
            if( i < 4 )
                s_SettleTime[i] -= 0.25f;
            if( bLeft || (bFall && (Mine.GetY() < His.GetY() - 120.0f) && (Dist2 < 1000.0f * 1000.0f)) )
            {
                COOP_LOG( "online: caught at %.0f, back to %.0f", Mine.GetY(), His.GetY() + 40.0f );
                pMe->Teleport( vector3( His.GetX(), His.GetY() + 40.0f, His.GetZ() ), R_0, pGhost->GetYaw(),
                               static_cast<zone_mgr::zone_id>( pGhost->GetZone1() ), static_cast<zone_mgr::zone_id>( pGhost->GetZone2() ),
                               PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
                FixZone( *pMe );
                s_CatchY[i] = His.GetY() + 40.0f;
            }
        }
    }

    // the dead: the normal death makes the corpse; one that cannot is taken away
    for( size_t i = 0; i < s_Puppets.size(); )
    {
        coop_puppet& P     = s_Puppets[i];
        character*   pChar = FindCharacter( P.Guid );
        if( P.bDying )
            P.DyingTime += DeltaTime;
        if( pChar && P.bDying && (P.DyingTime > 1.0f) && (P.DyingTime < 2.0f) && (pChar->GetActiveState() != character_state::STATE_DEATH) &&
            pChar->HasState( character_state::STATE_DEATH ) )
        {
            COOP_LOG( "online world: dead enemy %d still in state %d, put into death", (int)P.ID, (int)pChar->GetActiveState() );
            pChar->m_InitialState = character_state::STATE_NULL;
            pChar->m_Health.Dead();
            pChar->SetupState( character_state::STATE_DEATH );
            pChar->ChangeState();
            P.DyingTime = 2.0f;
        }
        if( pChar && P.bDying && (P.DyingTime > 10.0f) && (pChar->GetActiveState() != character_state::STATE_DEATH) )
        {
            COOP_LOG( "online world: dead enemy %d taken away without a body, state %d", (int)P.ID, (int)pChar->GetActiveState() );
            g_ObjMgr.DestroyObject( P.Guid );
            pChar = NULL;
        }
        if( !pChar )
        {
#ifdef A51_LOCAL_COOP_QA
            if( P.bDying )
            {
                s32 nNear = 0;
                for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_CORPSE ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
                    nNear += ((g_ObjMgr.GetObjectBySlot( ID )->GetPosition() - P.State.Pos).LengthSquared() < 800.0f * 800.0f) ? 1 : 0;
                qa_bot_Log( "online world: enemy %d gone after %.1f s, bodies near: %d", (int)P.ID, P.DyingTime, (int)nNear );
            }
#endif
            s_Puppets.erase( s_Puppets.begin() + i );
            continue;
        }
        i++;
    }

    // enemies of this PC's own level load that the host no longer has
    s_CleanTimer -= DeltaTime;
    if( s_bSynced && (s_CleanTimer <= 0.0f) )
    {
        s_CleanTimer = 1.0f;
        std::vector<character*> List;
        AllCharacters( List );
        for( size_t i = 0; i < List.size(); i++ )
            if( !PuppetByGuid( List[i]->GetGuid() ) )
                g_ObjMgr.DestroyObject( List[i]->GetGuid() );
    }
}

//==============================================================================
//  TEST ONLY
//==============================================================================

#ifdef A51_LOCAL_COOP_QA

//  Each {Input:...} tag of all loaded texts: is there a key and a button name for it?
static s32 s_nTags = 0;
static void QaCheckText( const char* pTable, const char* pID, const xwstring& Text )
{
    const xwstring Open( "{Input:" );
    for( s32 Start = Text.Find( Open ); Start != -1; Start = Text.Find( Open, Start + 1 ) )
    {
        const s32 From = Start + Open.GetLength();
        const s32 End  = Text.Find( (xwchar)'}', From );
        s_nTags++;
        const xwstring Token = (End == -1) ? xwstring( "?" ) : Text.Mid( From, End - From );
        if( (End == -1) || !input_QaPromptKnown( Token, FALSE ) || !input_QaPromptKnown( Token, TRUE ) )
            qa_bot_Log( "online tag unknown: %s in %s %s", (const char*)xstring( Token ), pTable, pID );
    }
}

//  Every two seconds, on all PCs at the same moments: each player of this PC as the story has made
//  him, and how the others look here.  Plain splitscreen too.
void coop_world::QaStory( void )
{
    timespec Now;
    timespec_get( &Now, TIME_UTC );
    static s32 s_Last = -1;
    const s32  Tick   = (s32)( (Now.tv_sec % 100000) / 2 );
    if( Tick == s_Last )
        return;
    s_Last = Tick;
    for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
    {
        player* p = (player*)g_ObjMgr.GetObjectBySlot( ID );
        if( !p || (p->GetLocalSlot() < 0) )
            continue;
        char Line[320];
        p->QaStory( Line );
        qa_bot_Log( "story t=%d level=%d player=%d %s", (int)Tick, (int)g_ActiveConfig.GetLevelID(),
                    OnlineCoop_IsActive() ? (int)p->net_GetSlot() : (int)p->GetLocalSlot(), Line );
    }
    for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_NET_GHOST ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        if( actor* p = (actor*)g_ObjMgr.GetObjectBySlot( ID ) )
            qa_bot_Log( "story seen t=%d level=%d player=%d mutant=%d body=%x held=%d", (int)Tick, (int)g_ActiveConfig.GetLevelID(), (int)p->net_GetSlot(),
                        (int)p->CoopIsMutant(), (unsigned)p->CoopBodyMeshMask(), p->GetCurrentWeaponPtr() ? (int)p->GetCurrentWeaponPtr()->GetInvenItem() : -1 );
}

//  Every half second: who is here and where, by the shared number.
void coop_world::QaLog( void )
{
    const xbool bHost = IsHost();
    if( !bHost && !IsClient() )
        return;

    timespec Now;
    timespec_get( &Now, TIME_UTC );
    const s32 Ms = (s32)( (Now.tv_sec % 100000) * 1000 + Now.tv_nsec / 1000000 );

    // how the others look here, on a change
    static s32 s_Look[32];
    for( s32 i = 0; i < 32; i++ )
    {
        actor* p = ActorOfSlot( i );
        if( !p || (p->GetType() != object::TYPE_NET_GHOST) )
            continue;
        const s32 Weapon = p->GetCurrentWeaponPtr() ? (s32)p->GetCurrentWeaponPtr()->GetInvenItem() : -1;
        const s32 Look = 1000 + Weapon * 4 + (p->CoopIsMutant() ? 1 : 0) + (p->IsFlashlightOn() ? 2 : 0);
        if( Look != s_Look[i] )
            qa_bot_Log( "online look: player %d weapon=%d mutant=%d light=%d", (int)i, (int)Weapon, (int)p->CoopIsMutant(), (int)p->IsFlashlightOn() );
        s_Look[i] = Look;
    }

    // which kinds of things this level has, once per level (to see what the two PCs have to share)
    static s32 s_KindsLevel = -1;
    const slot_id HudSlot = g_ObjMgr.GetFirst( object::TYPE_HUD_OBJECT );       // not ready while the level waits for the others
    if( (g_ActiveConfig.GetLevelID() != s_KindsLevel) && (s_Clock > 20.0f) &&
        (HudSlot != SLOT_NULL) && ((hud_object*)g_ObjMgr.GetObjectBySlot( HudSlot ))->m_Initialized )
    {
        s_KindsLevel = g_ActiveConfig.GetLevelID();
        char Line[900];
        s32  Used = 0;
        for( s32 t = object::TYPE_NULL + 1; t < object::TYPE_END_OF_LIST; t++ )
        {
            const slot_id ID = g_ObjMgr.GetFirst( (object::type)t );
            object* pObj = (ID != SLOT_NULL) ? g_ObjMgr.GetObjectBySlot( ID ) : NULL;
            if( !pObj || (Used > (s32)sizeof(Line) - 64) )
                continue;
            Used += x_sprintf( Line + Used, " %.40s=%d", pObj->GetTypeDesc().GetTypeName(), (int)g_ObjMgr.GetNumInstances( (object::type)t ) );
        }
        qa_bot_Log( "online kinds: level=%d%s", (int)s_KindsLevel, Used ? Line : "" );
        s_nTags = 0;
        g_StringTableMgr.QaEachText( QaCheckText );
        qa_bot_Log( "online tags: %d checked", (int)s_nTags );
        // the same way as a level's hint
        MsgMgr.Message( MSG_GOAL_STRING, 0, (saddr)(const xwchar*)xwstring( "TEST: {Input:PARASITE} while mutated" ) );
    }

    // who is whose friend: no ally may take a player for an enemy, and no reticle is red on one
    static f32 s_NextFriends = 0.0f;
    if( s_Clock >= s_NextFriends || s_NextFriends > s_Clock + 10.0f )
    {
        s_NextFriends = s_Clock + 3.0f;
        std::vector<character*> List;
        AllCharacters( List );
        for( s32 i = 0; i < 32; i++ )
        {
            actor* p = ActorOfSlot( i );
            if( !p )
                continue;
            s32 nAllies = 0, nHostile = 0, nRed = 0;
            for( size_t k = 0; k < List.size(); k++ )
            {
                if( !(List[k]->GetFriendFlags() & FACTION_PLAYER_NORMAL) || !(List[k]->GetFaction() & (FACTION_MILITARY | FACTION_WORKERS)) )
                    continue;
                nAllies++;
                nHostile += List[k]->IsEnemyFaction( p->GetFaction() ) ? 1 : 0;
                nRed     += p->IsEnemyFaction( List[k]->GetFaction() ) ? 1 : 0;
            }
            s32 nPlayers = 0;
            for( s32 k = 0; k < 32; k++ )
                if( actor* q = ActorOfSlot( k ) )
                    nPlayers += ((q != p) && q->IsEnemyFaction( p->GetFaction() )) ? 1 : 0;
            qa_bot_Log( "online friends: player %d faction=%X mutant=%d allies=%d hostile=%d red=%d playersagainst=%d body=%x", (int)i, (unsigned)p->GetFaction(),
                        (int)p->CoopIsMutant(), (int)nAllies, (int)nHostile, (int)nRed, (int)nPlayers, (unsigned)p->CoopBodyMeshMask() );
        }
        static xbool s_bHint = FALSE;
        if( !s_bHint )
        {
            s_bHint = TRUE;
            xwstring Hint( "Press {Input:RELOAD} to reload, {Input:LEAN} to lean, {Input:FIRE} to fire" );
            input_ExpandPrompts( Hint, 0 );
            char Text[200];
            s32  n = 0;
            for( ; (n < Hint.GetLength()) && (n < 199); n++ )
                Text[n] = (char)Hint.GetAt( n );
            Text[n] = 0;
            qa_bot_Log( "online hint: %s", Text );
        }
    }

    std::string Line;
    s32         nAlive = 0;
    const size_t n = bHost ? s_Enemies.size() : s_Puppets.size();
    for( size_t i = 0; i < n; i++ )
    {
        const u16  ID    = bHost ? s_Enemies[i].ID : s_Puppets[i].ID;
        character* pChar = FindCharacter( bHost ? s_Enemies[i].Guid : s_Puppets[i].Guid );
        if( !pChar || (bHost ? s_Enemies[i].bDead : s_Puppets[i].bDying) )
            continue;
        nAlive++;
        if( Line.size() > 900 )
            continue;
        const vector3 P = pChar->GetPosition();
        char Text[96];
        x_sprintf( Text, " %d:%d:%.0f,%.0f,%.0f:%.0f:%d", (int)ID, (int)pChar->IsActive(), P.GetX(), P.GetY(), P.GetZ(), pChar->GetHealth(),
                   (int)( pChar->GetLocoPointer() ? pChar->GetLocoPointer()->m_Player.GetCurrAnim().GetAnimIndex() : -1 ) );
        Line += Text;
    }
    qa_bot_Log( "online world t=%d role=%s link=%d synced=%d alive=%d actions=%d bad=%d shots=%d hits=%d missing=%d list%s", (int)Ms,
                bHost ? "host" : "client", (bHost ? HasPartner() : (s_Link.Nonce != 0)) ? 1 : 0, (int)s_bSynced, (int)nAlive, (int)s_nActions, (int)s_nActionsBad,
                (int)s_nShots, (int)s_nHits, (int)s_nNoTemplate, Line.c_str() );
    if( !bHost )
        qa_bot_Log( "online anims: %d frames, the host changed %d, set here %d, jumps %d, own ideas %d", (int)s_nAnimFrames, (int)s_nAnimNews, (int)s_nAnimSets,
                    (int)s_nAnimJumps, (int)s_nAnimStray );
}

//  medic: from now on this PC's player goes to whoever is down and holds Use beside him.
//  He takes no fatal hit while somebody else is down, else the two dying together restarts the
//  level in the middle of the test.   tough: he never takes one.
static xbool s_bQaMedic = FALSE;
static xbool s_bQaTough = FALSE;
static xbool s_bQaKill  = FALSE;

xbool coop_world::QaShield( player& Me )
{
    return !s_bQaKill && (s_bQaTough || (s_bQaMedic && NearestOther( Me, TRUE )));
}

//  kill0: waits until nobody else is down.
xbool coop_world::QaKill( player& Me )
{
    if( s_bQaMedic && NearestOther( Me, TRUE ) )
        return FALSE;
    s_bQaKill = TRUE;
    Me.DebugSuicide();
    s_bQaKill = FALSE;
    return TRUE;
}

xbool coop_world::QaHoldsUse( player& Me )
{
    actor* pDown = (s_bQaMedic && !Me.InTurret()) ? NearestOther( Me, TRUE ) : NULL;
    if( pDown && ((pDown->GetPosition() - Me.GetPosition()).LengthSquared() > 150.0f * 150.0f) )
        Me.CoopJoinActor( *pDown );
    return pDown != NULL;
}

//  wake: the host's nearest sleeping enemies start to act.   killenemy: the joining player's
//  hits kill the nearest awake enemy, through the same path as his bullets.
void sdleng_QaCloseWindow( void );              // sdleng_window.cpp
extern xbool g_bQaCloseInFrame;                 // sdleng_core.cpp

xbool coop_world::QaCommand( const char* pName )
{
    if( x_strcmp( pName, "down" ) == 0 )        // needs somebody to revive him
    {
        player* pMe = LocalPlayer();
        if( pMe && !pMe->IsDead() && !pMe->CoopIsDowned() && QaKill( *pMe ) )
            qa_bot_Log( "online qa down: player %d", (int)pMe->net_GetSlot() );
        return TRUE;
    }
    if( x_strcmp( pName, "closewindow" ) == 0 )
    {
        qa_bot_Log( "online qa closewindow" );
        sdleng_QaCloseWindow();
        return TRUE;
    }
    if( x_strcmp( pName, "closeframe" ) == 0 )
    {
        qa_bot_Log( "online qa closeframe" );
        g_bQaCloseInFrame = TRUE;
        return TRUE;
    }
    if( x_strcmp( pName, "chat" ) == 0 )
    {
        coop_chat::QaType( IsHost() ? "All here? GO, 100%!" : "Hello from the LEVEL, a longer line that needs two rows here" );
        return TRUE;
    }
    //  The level's boss: wakes up, and some seconds later dies (the scripts after it follow).
    if( (x_strcmp( pName, "wakeboss" ) == 0) || (x_strcmp( pName, "killboss" ) == 0) )
    {
        std::vector<character*> List;
        AllCharacters( List );
        player* pMe = LocalPlayer();
        s32     n   = 0;
        for( size_t i = 0; i < List.size(); i++ )
        {
            character& Boss = *List[i];
            if( !Boss.IsKindOf( mutant_tank::GetRTTI() ) || !pMe )
                continue;
            n++;
            qa_bot_Log( "online qa %s: %08X:%08X active=%d state=%d health=%.0f", pName, Boss.GetGuid().GetHigh(), Boss.GetGuid().GetLow(),
                        (int)Boss.IsActive(), (int)Boss.GetActiveState(), Boss.GetHealth() );
            Boss.OnActivate( TRUE );
            Boss.SetIsActive( TRUE );
            Boss.m_bDoRunLogic = TRUE;
            if( (pName[0] == 'w') && (x_getenv( "A51_QA_BOSS" ) != NULL) )
            {
                Boss.SetTargetGuid( pMe->GetGuid() );
                Boss.SetupState( character_state::STATE_ATTACK );
                Boss.ChangeState();
            }
            if( pName[0] == 'k' )
            {
                pain Pain;
                Pain.SetupResolved( pMe->GetGuid(), Boss.GetGuid(), Boss.GetBBox().GetCenter(), vector3( 0.0f, 0.0f, 1.0f ), PIN_DAMAGE, 300.0f, 1 );
                Boss.character::TakeDamage( Pain );
            }
        }
        if( n == 0 )
        {
            qa_bot_Log( "online qa %s: no boss", pName );
            for( s32 i = 0; pMe && (pName[0] == 'w') && (i < g_TemplateStringMgr.GetCount()); i++ )
            {
                std::string Name = g_TemplateStringMgr.GetString( i );
                for( size_t c = 0; c < Name.size(); c++ )
                    Name[c] = (char)x_toupper( Name[c] );
                if( (Name.find( "THETA" ) == std::string::npos) && (Name.find( "TANK" ) == std::string::npos) && (Name.find( "BOSS" ) == std::string::npos) )
                    continue;
                const guid Made = (n == 0) ? g_TemplateMgr.CreateSingleTemplate( g_TemplateStringMgr.GetString( i ), pMe->GetPosition() + vector3( 0.0f, 10.0f, 300.0f ),
                                                                                 radian3( R_0, R_0, R_0 ), pMe->GetZone1(), pMe->GetZone2() ) : guid( 0 );
                object* pMade = g_ObjMgr.GetObjectByGuid( Made );
                const xbool bBoss = pMade && pMade->IsKindOf( mutant_tank::GetRTTI() );
                n += bBoss ? 1 : 0;
                qa_bot_Log( "online qa boss template: %s%s", Name.c_str(), bBoss ? ", made one" : "" );
            }
        }
        else if( (pName[0] == 'w') && (x_getenv( "A51_QA_BOSS" ) != NULL) )
        {
            // everybody to him: a real fight until killboss
            for( size_t i = 0; i < List.size(); i++ )
            {
                if( !List[i]->IsKindOf( mutant_tank::GetRTTI() ) )
                    continue;
                const vector3 At = List[i]->GetPosition() + vector3( 0.0f, 10.0f, 500.0f );
                pMe->Teleport( At, R_0, R_0, static_cast<zone_mgr::zone_id>( List[i]->GetZone1() ), static_cast<zone_mgr::zone_id>( List[i]->GetZone2() ),
                               PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
                for( s32 s = 0; s < 32; s++ )
                    if( IsRemotePlayer( ActorOfSlot( s ) ) )
                        PlacePartner( s, At + vector3( 150.0f, 0.0f, 0.0f ), R_0, List[i]->GetZone1(), List[i]->GetZone2() );
                break;
            }
        }
        return TRUE;
    }
    //  Uses up to four consoles and panels of the level, as a press of the button beside them does.
    if( x_strcmp( pName, "press" ) == 0 )
    {
        s32 n = 0, nWired = 0, nPressed = 0;
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_FOCUS_OBJECT ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            focus_object* pFocus = (focus_object*)g_ObjMgr.GetObjectBySlot( Slot );
            if( !pFocus )
                continue;
            n++;
            nWired   += pFocus->QaPress( FALSE ) ? 1 : 0;
            nPressed += ((nPressed < 4) && pFocus->QaPress( TRUE )) ? 1 : 0;
        }
        qa_bot_Log( "online qa press: %d consoles, %d with a script of their own that are on, %d used", (int)n, (int)nWired, (int)nPressed );
        return TRUE;
    }
    //  hit: three real hits, as a bullet does them, on the nearest living enemy (not straight to his health).
    if( x_strcmp( pName, "hit" ) == 0 )
    {
        std::vector<character*> List;
        AllCharacters( List );
        player*    pMe   = LocalPlayer();
        character* pBest = NULL;
        f32        Best  = F32_MAX;
        for( size_t i = 0; pMe && (i < List.size()); i++ )
        {
            const f32 D = (List[i]->GetPosition() - pMe->GetPosition()).LengthSquared() * (List[i]->IsActive() ? 0.0001f : 1.0f);
            if( (List[i]->GetHealth() > 0.0f) && pMe->IsEnemyFaction( List[i]->GetFaction() ) && (D < Best) )
            {
                pBest = List[i];
                Best  = D;
            }
        }
        qa_bot_Log( "online qa hit: %s %08X:%08X", pBest ? "on" : "nobody", pBest ? pBest->GetGuid().GetHigh() : 0, pBest ? pBest->GetGuid().GetLow() : 0 );
        for( s32 k = 0; pBest && (k < 3); k++ )
        {
            pain Pain;
            Pain.Setup( "GENERIC_1", pMe->GetGuid(), pBest->GetPosition() );
            Pain.SetDirectHitGuid( pBest->GetGuid() );
            Pain.ApplyToObject( pBest );
        }
        return TRUE;
    }
    if( x_strncmp( pName, "watch", 5 ) == 0 )
    {
        s_Watch     = (x_strcmp( pName, "watchnpc" ) == 0) ? 4 : ((pName[5] >= '0') && (pName[5] <= '3')) ? pName[5] - '0' : -1;
        s_WatchTurn = -1;
        return TRUE;
    }
    if( x_strcmp( pName, "medic" ) == 0 )
    {
        qa_bot_Log( "online qa medic: revives whoever goes down" );
        s_bQaMedic = TRUE;
        return TRUE;
    }
    if( x_strcmp( pName, "tough" ) == 0 )
    {
        qa_bot_Log( "online qa tough: takes no fatal hit" );
        s_bQaTough = TRUE;
        return TRUE;
    }
    if( (x_strcmp( pName, "mutate" ) == 0) || (x_strcmp( pName, "unmutate" ) == 0) )
    {
        if( player* pMe = LocalPlayer() )
        {
            if( pName[0] == 'm' )
            {
                pMe->AddNewWeapon2( INVEN_WEAPON_MUTATION );
                pMe->SetMutagen( 100.0f );
            }
            pMe->CoopForceMutation( pName[0] == 'm' );
            qa_bot_Log( "online qa %s: mutant=%d", pName, (int)pMe->IsMutated() );
        }
        return TRUE;
    }
    if( x_strcmp( pName, "light" ) == 0 )
    {
        if( player* pMe = LocalPlayer() )
        {
            pMe->SetFlashlightActive( !pMe->IsFlashlightActive() );
            qa_bot_Log( "online qa light: on=%d", (int)pMe->IsFlashlightOn() );
        }
        return TRUE;
    }
    if( x_strcmp( pName, "menu" ) == 0 )
    {
        // this player's pause menu for 15 s: the others play on
        extern unsigned g_QaUnpauseAtWall;
        g_StateMgr.SetPaused( TRUE, 0 );
        g_QaUnpauseAtWall = qa_bot_WallMs() + 15000;
        qa_bot_Log( "online qa menu: paused=%d", (int)g_StateMgr.IsPaused() );
        return TRUE;
    }
    if( x_strcmp( pName, "leaveturret" ) == 0 )
    {
        if( player* pMe = LocalPlayer() )
            pMe->ExitTurret();
        return TRUE;
    }
    if( x_strcmp( pName, "manturret" ) == 0 )
    {
        // this PC's player gets into the level's first turret, as its trigger does it
        player* pMe = LocalPlayer();
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_TRIGGER_EX ); pMe && (Slot != SLOT_NULL); Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            if( !pObj || !pObj->IsKindOf( trigger_ex_object::GetRTTI() ) )
                continue;
            trigger_ex_object& T = trigger_ex_object::GetSafeType( *pObj );
            for( s32 a = 0; a < T.GetActionCount(); a++ )
            {
                actions_ex_base* pA = T.GetAction( a );
                if( !pA || (pA->GetType() != action_man_turret::GetTypeStatic()) )
                    continue;
                guid G[4], B[4];
                for( s32 k = 0; k < 4; k++ )
                    B[k] = guid( 0 );
                ((action_man_turret*)pA)->CoopGetGuids( G[0], G[1], G[2], G[3] );
                if( turret* pTurret = TurretByGuid( G[0] ) )
                    pTurret->GetMannedBoundaryGuids( B[0], B[1], B[2], B[3] );
                pMe->ManTurret( G[0], G[1], G[2], G[3], B[0], B[1], B[2], B[3] );
                qa_bot_Log( "manturret: in turret=%d", (int)pMe->InTurret() );
                return TRUE;
            }
        }
        qa_bot_Log( "manturret: no turret" );
        return TRUE;
    }
    if( x_strcmp( pName, "nextbody" ) == 0 )
    {
        player* pMe = LocalPlayer();
        if( pMe && IN_RANGE( 0, pMe->net_GetSlot(), 31 ) )
        {
            s32& Skin = GameMgr.CoopSkin( pMe->net_GetSlot() );
            Skin = (pMe->net_GetSkin() + 4) % 12;
            pMe->CoopApplySkin();
            qa_bot_Log( "online qa nextbody: player %d body %d", (int)pMe->net_GetSlot(), (int)pMe->net_GetSkin() );
        }
        return TRUE;
    }
    if( x_strcmp( pName, "endlevel" ) == 0 )
    {
        qa_bot_Log( "online qa endlevel: level=%d", (int)g_ActiveConfig.GetLevelID() );
        s_QaEndAt = x_GetTimeSec();
        return TRUE;
    }
    if( x_strcmp( pName, "quitgame" ) == 0 )
    {
        qa_bot_Log( "online qa quitgame" );             // as Quit in the pause menu
        g_ActiveConfig.SetExitReason( GAME_EXIT_PLAYER_QUIT );
        return TRUE;
    }
    if( x_strcmp( pName, "breakthing" ) == 0 )
    {
        // the nearest one that can break, far enough that an explosion does not kill the tester
        player*           pMe = LocalPlayer();
        std::vector<guid> Tried;
        for( s32 Try = 0; pMe && (Try < 60); Try++ )
        {
            object* pBest = NULL;
            f32     Best  = 0.0f;
            for( size_t i = 0; i < s_Things.size(); i++ )
            {
                object* p = g_ObjMgr.GetObjectByGuid( s_Things[i].Guid );
                if( !p || (s_Things[i].Stage == THING_DEAD) || (s_Things[i].Health <= 0.0f) )
                    continue;
                xbool bTried = FALSE;
                for( size_t k = 0; k < Tried.size(); k++ )
                    bTried |= (Tried[k] == s_Things[i].Guid);
                const f32 D = (p->GetPosition() - pMe->GetPosition()).Length();
                if( !bTried && (D > 1200.0f) && (!pBest || (D < Best)) )
                {
                    pBest = p;
                    Best  = D;
                }
            }
            if( !pBest )
                break;
            guid      Guid = pBest->GetGuid();
            const s32 Type = pBest->GetType();
            Tried.push_back( Guid );
            u8  Stage  = 0;
            f32 Health = 0.0f;
            for( s32 i = 0; i < 12; i++ )
            {
                object* p = g_ObjMgr.GetObjectByGuid( Guid );
                if( !p || !coop_things::Read( *p, Stage, Health ) )
                    Stage = THING_DEAD;
                if( Stage == THING_DEAD )
                    break;
                coop_things::Hurt( *p, pMe->GetGuid(), Health + 0.01f );
            }
            if( Stage == THING_DEAD )
            {
                qa_bot_Log( "online qa breakthing: %08X:%08X type=%d distance=%.0f broken=1 of %d things", Guid.GetHigh(), Guid.GetLow(),
                            (int)Type, Best, (int)s_Things.size() );
                return TRUE;
            }
        }
        qa_bot_Log( "online qa breakthing: nothing breaks here (%d things, %d tried)", (int)s_Things.size(), (int)Tried.size() );
        return TRUE;
    }

    const xbool bWake = (x_strcmp( pName, "wake" ) == 0);
    if( !bWake && (x_strcmp( pName, "killenemy" ) != 0) )
        return FALSE;

    player* pMe = LocalPlayer();
    if( !pMe )
        return TRUE;
    std::vector<character*> List;
    AllCharacters( List );
    for( s32 k = 0; k < (bWake ? 2 : 1); k++ )
    {
        character* pBest = NULL;
        f32        Best  = 0.0f;
        for( size_t i = 0; i < List.size(); i++ )
        {
            character* p = List[i];
            if( !p || (p->GetHealth() <= 0.0f) || !pMe->IsEnemyFaction( p->GetFaction() ) )
                continue;
            if( bWake ? (p->GetActiveState() != character_state::STATE_HOLD) : !p->m_bCanDie )
                continue;
            // the awake ones first
            const f32 D = (p->GetPosition() - pMe->GetPosition()).LengthSquared() * (p->IsActive() ? 0.0001f : 1.0f);
            if( !pBest || (D < Best) )
            {
                pBest = p;
                Best  = D;
            }
        }
        if( !pBest )
        {
            qa_bot_Log( "online world qa %s: nobody", pName );
            return TRUE;
        }
        for( size_t i = 0; i < List.size(); i++ )
            if( List[i] == pBest )
                List[i] = NULL;
        coop_puppet* pPuppet = PuppetByGuid( pBest->GetGuid() );
        coop_enemy*  pEnemy  = EnemyByGuid( pBest->GetGuid() );
        const s32    ID      = pPuppet ? pPuppet->ID : pEnemy ? pEnemy->ID : 0;
        if( bWake )
        {
            pBest->OnActivate( TRUE );
            qa_bot_Log( "online world qa wake: id=%d", (int)ID );
        }
        else
        {
            qa_bot_Log( "online world qa killenemy: id=%d health=%.0f", (int)ID, pBest->GetHealth() );
            pain Pain;
            Pain.SetupResolved( pMe->GetGuid(), pBest->GetGuid(), pBest->GetBBox().GetCenter(), vector3( 0.0f, 0.0f, 1.0f ),
                                MAX( pBest->GetMaxHealth(), 100.0f ) * 4.0f, 300.0f, 0 );
            pBest->TakeDamage( Pain );
        }
    }
    return TRUE;
}

#endif // A51_LOCAL_COOP_QA

//==============================================================================
#endif // A51_LOCAL_COOP && !X_EDITOR
//==============================================================================
