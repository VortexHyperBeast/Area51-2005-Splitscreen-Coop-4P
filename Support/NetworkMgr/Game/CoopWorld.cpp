//==============================================================================
//
//  CoopWorld.cpp
//
//  Online Co-op, stage 2: the host's world on the joining PC.  See CoopWorld.hpp.
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopWorld.hpp"

#ifdef A51_LOCAL_COOP
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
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
#include "NetworkMgr/Game/GameMgr.hpp"
#include "NetworkMgr/Replication/NetObjMgr.hpp"
#include "Objects/Player/Player.hpp"
#include "Objects/FocusObject.hpp"
#include "Objects/NewWeapon.hpp"
#include "Objects/Turret.hpp"
#include "Objects/AnimSurface.hpp"
#include "CollisionMgr/PolyCache.hpp"
#include "Objects/AlienShield.hpp"
#include "Objects/DestructibleObj.hpp"
#include "Objects/SuperDestructible.hpp"
#include "Characters/Character.hpp"
#include "Characters/ActorEffects.hpp"
#include "ConversationMgr/ConversationMgr.hpp"
#include "InputMgr/GamePad.hpp"
#include "PainMgr/Pain.hpp"
#include "TemplateMgr/TemplateMgr.hpp"
#include "TriggerEx/TriggerEx_Object.hpp"
#include "TriggerEx/TriggerEx_Actions.hpp"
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
    // client to host
    EV_DAMAGE = 100,
    EV_READY,               // he has caught up with the level
};

static const s32 PACKET_BYTES   = 780;      // netstream holds 896 with the headers
static const s32 EVENT_BYTES    = 520;      // of them for events while there are also enemy states to send
static const f32 SEND_INTERVAL  = 0.05f;
static const f32 RESEND_AFTER   = 0.25f;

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

    void Reset( u32 NewNonce )
    {
        Nonce         = NewNonce;
        OutBase       = 0;
        Next          = 0;
        SinceProgress = 0.0f;
        Expect        = 0;
        SendTimer     = 0.0f;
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
};

enum { ST_ACTIVE = 1, ST_AIMING = 2, ST_OTHER_GROUP = 4, ST_SHOOTING = 8 };

struct coop_enemy                       // host
{
    u16         ID;
    guid        Guid;
    std::string Template;               // empty: placed in the level, the client has him too
    xbool       bDead;
    vector3     DeathDir;
    f32         SinceSent;
    u8          Fire[2];
    xbool       bSeen;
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

static coop_link                        s_Link;
static conn_mgr*                        s_pLinkConn         = NULL; // host: the partner's connection
static u32                              s_NonceCounter      = 0;
static u32                              s_DeadNonce         = 0;    // host: the link of the previous level
static f32                              s_Clock             = 0.0f;

// host
static std::vector<coop_done_action>    s_History;
static std::vector<coop_enemy>          s_Enemies;
static std::vector<std::pair<guid, std::string> > s_Templates;      // who came from which template
static u16                              s_NextID            = 1;
static f32                              s_ScanTimer         = 0.0f;
static s32                              s_SendCursor        = 0;
static u64                              s_RemoteButtons     = 0;
static guid                             s_RemoteFocus       = 0;
static f32                              s_ButtonTime[64];           // s_Clock until which the button counts
static f32                              s_FocusTime         = -1.0f;
static xbool                            s_bApplyingDamage   = FALSE;
static f32                              s_NoPartner         = 0.0f;

// client
static std::vector<bytes>               s_StatePackets;             // received, applied in ClientAdvance
static std::vector<coop_puppet>         s_Puppets;
static std::vector<coop_pending_action> s_Pending;
static xbool                            s_bInLevel          = FALSE;
static xbool                            s_bSynced           = FALSE;
static xbool                            s_bReplay           = FALSE;
static xbool                            s_bCreating         = FALSE;    // the module itself creates an enemy
static f32                              s_CleanTimer        = 0.0f;
static f32                              s_ButtonLatch[64];
static guid                             s_FocusLatch        = 0;
static f32                              s_FocusLatchTime    = 0.0f;

// counters for the test log
static s32 s_nActions = 0, s_nActionsBad = 0, s_nShots = 0, s_nHits = 0, s_nNoTemplate = 0;

#ifdef A51_LOCAL_COOP_QA
#define COOP_LOG(...)   qa_bot_Log( __VA_ARGS__ )
#else
#define COOP_LOG(...)   do {} while( 0 )
#endif

//==============================================================================
//  WHO IS WHO
//==============================================================================

xbool coop_world::IsHost( void )
{
    return OnlineCoop_IsActive() && g_NetworkMgr.IsServer();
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

//  The other PC's player: the ghost here.
static actor* RemoteActor( void )
{
    const slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_NET_GHOST );
    return ( Slot == SLOT_NULL ) ? NULL : (actor*)g_ObjMgr.GetObjectBySlot( Slot );
}

static player* LocalPlayer( void )
{
    object* pObj = (object*)NetObjMgr.GetObjFromSlot( g_NetworkMgr.GetLocalPlayerSlot( 0 ) );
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

    static void Push( const coop_thing& T )
    {
        coop_writer W;
        W.G ( T.Guid );
        W.U8( T.Stage );
        W.F ( T.Health );
        s_Link.Push( EV_THING, W );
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
                    if( s_Link.Nonce )
                        Push( T );
                }
            }
        }
    }

    //  The partner is new in the level: everything that is not as the level began.
    static void PushAll( void )
    {
        for( size_t i = 0; i < s_Things.size(); i++ )
            if( s_Things[i].bChanged )
                Push( s_Things[i] );
    }
};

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
static xbool                        s_bPartnerReady = FALSE;

static f32                          s_CatchTime      = 0.0f;        // client: seconds left in which a fall past the partner is caught
static f32                          s_CatchCheck     = 0.0f;
static f32                          s_CatchY         = 0.0f;

static f32                          s_LastRemoteUse  = -100.0f;     // host: the partner's button set off a script
static xbool                        s_bPartnerTurret = FALSE;       // host: the partner sits in a turret
static xbool                        s_bShareThis     = FALSE;       // host: the action that runs now is for the partner

static void SendSurfaces( xbool bAll )
{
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
        s_Link.Push( EV_SURFACE, W );
        nSent++;
    }
}

static void ApplySurface( guid Guid, s32 iAnim, f32 Frame, f32 Rate, xbool bLooping )
{
    object* pObj = g_ObjMgr.GetObjectByGuid( Guid );
    if( !pObj || (pObj->GetType() != object::TYPE_ANIM_SURFACE) )
        return;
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

//==============================================================================
//  LIFE
//==============================================================================

static void ResetAll( void )
{
    s_History.clear();
    s_Enemies.clear();
    s_Things.clear();
    s_Surfaces.clear();
    s_SurfaceCursor = 0;
    s_SurfaceTimer  = 0.0f;
    s_bPartnerReady = FALSE;
    s_CatchTime      = 0.0f;
    s_LastRemoteUse  = -100.0f;
    s_bPartnerTurret = FALSE;
    s_bShareThis     = FALSE;
    s_ThingTimer    = 0.0f;
    s_Templates.clear();
    s_NextID        = 1;
    s_ScanTimer     = 0.0f;
    s_SendCursor    = 0;
    s_RemoteButtons = 0;
    s_RemoteFocus   = 0;
    s_FocusTime     = -1.0f;
    s_NoPartner     = 0.0f;
    s_StatePackets.clear();
    s_Puppets.clear();
    s_Pending.clear();
    s_bSynced       = FALSE;
    s_bReplay       = FALSE;
    s_bCreating     = FALSE;
    s_CleanTimer    = 0.0f;
    s_FocusLatch    = 0;
    s_FocusLatchTime = 0.0f;
    s_Clock         = 0.0f;
    s_nActions = s_nActionsBad = s_nShots = s_nHits = s_nNoTemplate = 0;
    for( s32 i = 0; i < 64; i++ )
    {
        s_ButtonTime[i]  = -1.0f;
        s_ButtonLatch[i] = 0.0f;
    }
}

void coop_world::HostReset( void )
{
    ResetAll();
    s_bInLevel  = FALSE;
    s_DeadNonce = s_Link.Nonce;
    s_Link.Reset( 0 );
}

void coop_world::ClientReset( void )
{
    ResetAll();
    s_bInLevel = TRUE;
    s_bReplay  = TRUE;
    COOP_LOG( "online: client level begins, level=%d", (int)g_ActiveConfig.GetLevelID() );
    s_NonceCounter++;
    s_Link.Reset( ((u32)x_GetTime() * 2654435761u + s_NonceCounter) | 1u );
}

//==============================================================================
//  NETWORK
//==============================================================================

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
        S.Anim      = (s16)Anim.GetAnimIndex();
        S.Frame     = Anim.GetFrame();
        S.Rate      = Anim.GetCurrAnim().GetRate();
        const char* pOwn  = pLoco->GetAnimGroupHandle().GetName();
        const char* pUsed = Anim.GetAnimGroupHandle().GetName();
        if( pOwn && pUsed && pUsed[0] && (x_strcmp( pOwn, pUsed ) != 0) )
        {
            S.Flags |= ST_OTHER_GROUP;
            S.Group  = pUsed;
        }
        loco_additive_controller& Shoot = pLoco->GetAdditiveController( actor::ANIM_FLAG_SHOOT_CONTROLLER );
        if( Shoot.GetWeight() > 0.01f )
        {
            S.ShootAnim = (s16)Shoot.GetAnimIndex();
            S.Flags    |= ST_SHOOTING;
        }
        loco_mask_controller& Mask = pLoco->GetMaskController();
        if( Mask.IsPlaying() && (Mask.GetWeight() > 0.01f) )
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
//  Every frame while connected.

void coop_world::Send( conn_mgr& Conn, f32 DeltaTime )
{
    if( !OnlineCoop_IsActive() || !s_Link.Nonce )
        return;

    const xbool bServer = Conn.IsServer();
    if( bServer ? (s_pLinkConn != &Conn) : !s_bInLevel )
        return;

    s_Link.SinceProgress += DeltaTime;
    s_Link.SendTimer     -= DeltaTime;
    if( s_Link.SendTimer > 0.0f )
        return;
    s_Link.SendTimer = SEND_INTERVAL;

    coop_writer W;
    W.U32( s_Link.Nonce );
    W.U32( s_Link.Expect );
    W.U32( (u32)( x_GetTimeSec() * 1000.0 ) );

    if( bServer )
    {
        const xbool bStates = !s_Enemies.empty() && GameMgr.GameInProgress();
        s_Link.WriteEvents( W, bStates ? EVENT_BYTES : PACKET_BYTES );

        //  Enemy states, taking turns: the ones that do something 10 times a second, the
        //  sleeping ones once a second.
        if( bStates )
        {
            const s32 n = (s32)s_Enemies.size();
            s32       i = 0;
            for( ; i < n; i++ )
            {
                coop_enemy& E = s_Enemies[ (s_SendCursor + i) % n ];
                if( E.bDead )
                    continue;
                character* pChar = FindCharacter( E.Guid );
                if( !pChar || (E.SinceSent < (pChar->IsActive() ? 0.09f : 1.0f)) )
                    continue;
                coop_writer One;
                WriteState( *pChar, E.ID, &One );
                if( (s32)(W.B.size() + One.B.size()) > PACKET_BYTES )
                    break;
                W.Raw( &One.B[0], (s32)One.B.size() );
                E.SinceSent = 0.0f;
            }
            s_SendCursor = (s_SendCursor + i) % n;
        }
    }
    else
    {
        s_Link.WriteEvents( W, PACKET_BYTES );
        u64 Buttons = 0;
        for( s32 i = 0; i < 64; i++ )
            if( s_ButtonLatch[i] > 0.0f )
                Buttons |= ((u64)1 << i);
        W.U32( (u32)(Buttons >> 32) );
        W.U32( (u32)Buttons );
        W.G  ( s_FocusLatchTime > 0.0f ? s_FocusLatch : guid( 0 ) );
    }

    netstream Stream;
    Conn.OpenPacket( Stream, CONN_PACKET_COOP );
    Stream.WriteU16( (u16)W.B.size() );
    Stream.WriteBits( &W.B[0], (s32)W.B.size() * 8 );
    Stream.Close();
    Conn.SendCoop( Stream );
}

//------------------------------------------------------------------------------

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

    if( bServer )
    {
        if( (Nonce == s_DeadNonce) || !GameMgr.GameInProgress() )
            return;
        if( Nonce != s_Link.Nonce )
        {
            //  The partner is in the level: first what the scripts did so far, then who is here.
            s_Link.Reset( Nonce );
            s_pLinkConn = &Conn;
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
                nAlive++;
            }
            coop_things::PushAll();
            SendSurfaces( TRUE );
            s_Link.Push( EV_SYNC_DONE, coop_writer() );
            COOP_LOG( "online world: partner in the level, %d past actions, %d characters", (int)s_History.size(), (int)nAlive );
            (void)nAlive;
        }
    }
    else if( !s_bInLevel || (Nonce != s_Link.Nonce) )
        return;

    s_Link.Acked( Ack );
    if( !s_Link.ReadEvents( R ) )
        return;

    if( bServer )
    {
        u64  Buttons = (u64)R.U32() << 32;
        Buttons     |= R.U32();
        const guid Focus = R.G();
        if( R.Bad )
            return;
        for( s32 i = 0; i < 64; i++ )
            if( (Buttons >> i) & 1 )
                s_ButtonTime[i] = s_Clock + 0.15f;
        if( Focus )
        {
            s_RemoteFocus = Focus;
            s_FocusTime   = s_Clock + 0.15f;
        }
    }
    else if( R.n > 0 )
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
            E.SinceSent = 0.0f;
            E.Fire[0]   = E.Fire[1] = 0;
            for( size_t t = 0; t < s_Templates.size(); t++ )
                if( s_Templates[t].first == E.Guid )
                    E.Template = s_Templates[t].second;
            s_Enemies.push_back( E );
            pEnemy = &s_Enemies.back();
            if( s_Link.Nonce )
            {
                coop_writer W;
                W.G ( E.Guid );
                W.S ( E.Template.c_str() );
                W.U8( (u8)Char.GetWeaponItem() );
                WriteState( Char, E.ID, &W );
                s_Link.Push( EV_ADD, W );
            }
        }
        pEnemy->bSeen = TRUE;

        if( !pEnemy->bDead && (Char.GetHealth() <= 0.0f) )
        {
            pEnemy->bDead = TRUE;
            if( s_Link.Nonce )
            {
                coop_writer W;
                W.U16( pEnemy->ID );
                W.V  ( Char.GetPosition() );
                W.V  ( pEnemy->DeathDir );
                s_Link.Push( EV_DEATH, W );
            }
        }
    }

    for( size_t i = 0; i < s_Enemies.size(); )
    {
        if( s_Enemies[i].bSeen )
        {
            i++;
            continue;
        }
        if( !s_Enemies[i].bDead && s_Link.Nonce )
        {
            coop_writer W;
            W.U16( s_Enemies[i].ID );
            s_Link.Push( EV_REMOVE, W );
        }
        s_Enemies.erase( s_Enemies.begin() + i );
    }
}

//  The partner has no collision body here, so the level's volumes are tested for him.
void coop_world::HostTriggers( void )
{
    actor* pGhost = RemoteActor();
    if( !pGhost || pGhost->IsDead() || !s_Link.Nonce )
        return;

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
        object* p = g_ObjMgr.GetObjectByGuid( Hit[i] );
        if( p )
            p->OnColNotify( *pGhost );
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
    if( (!Char.m_pActiveState || Char.m_pActiveState->OnPain( Pain )) && !Char.IgnorePain( Pain ) &&
        Char.m_bCanDie && (Char.m_SpawnNeutralTime <= 0.0f) )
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
        COOP_LOG( "online world: partner's hit ignored by %08X:%08X", Char.GetGuid().GetHigh(), Char.GetGuid().GetLow() );
    s_bApplyingDamage = FALSE;
}

void coop_world::HostAdvance( f32 DeltaTime )
{
    s_Clock += DeltaTime;
    for( size_t i = 0; i < s_Enemies.size(); i++ )
        s_Enemies[i].SinceSent += DeltaTime;

    //  He left: stop collecting events for him.
    if( RemoteActor() )
        s_NoPartner = 0.0f;
    else if( s_Link.Nonce && ((s_NoPartner += DeltaTime) > 20.0f) )
    {
        s_NoPartner = 0.0f;
        s_DeadNonce = s_Link.Nonce;
        s_Link.Reset( 0 );
    }

    while( !s_Link.In.empty() )
    {
        const coop_event E = s_Link.In.front();
        s_Link.In.pop_front();
        if( E.Type == EV_READY )
        {
            s_bPartnerReady = TRUE;
            continue;
        }
        if( E.Data.empty() || ((E.Type != EV_DAMAGE) && (E.Type != EV_THING)) )
            continue;
        if( E.Type == EV_THING )
        {
            ApplyEvent( E.Type, &E.Data[0], (s32)E.Data.size() );
            continue;
        }
        coop_reader R( &E.Data[0], (s32)E.Data.size() );
        const u16     ID      = R.U16();
        const f32     Damage  = R.F();
        const f32     Force   = R.F();
        const vector3 Dir     = R.V();
        const s32     HitType = (s8)R.U8();
        actor*        pGhost  = RemoteActor();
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

    s_ScanTimer -= DeltaTime;
    if( s_ScanTimer <= 0.0f )
    {
        s_ScanTimer = 0.1f;
        HostScan();
        HostTriggers();
    }
    ScanThings( DeltaTime );

    s_SurfaceTimer -= DeltaTime;
    if( s_Link.Nonce && (s_SurfaceTimer <= 0.0f) && (s_Link.Out.size() < 40) )
    {
        s_SurfaceTimer = 0.25f;
        SendSurfaces( FALSE );
    }
}

xbool coop_world::TakePartnerReady( void )
{
    const xbool b   = s_bPartnerReady;
    s_bPartnerReady = FALSE;
    return b;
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
    if( IsHost() && Guid && pTemplate )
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
    if( !IsHost() || !s_Link.Nonce || !pName || !pName[0] )
        return;
    coop_enemy* pEnemy = EnemyByGuid( Guid );
    if( !pEnemy )
        return;
    coop_writer W;
    W.U16( pEnemy->ID );
    W.U8 ( Flags );
    W.S  ( pName );
    W.S  ( pAction );
    s_Link.Push( EV_SPEAK, W );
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
    case actions_ex_base::TYPE_ACTION_CHECKPOINT:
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
    const xbool bForPartner = s_bShareThis;
    s_bShareThis = FALSE;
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

    if( s_Link.Nonce )
    {
        coop_writer W;
        W.G ( A.Trigger );
        W.U8( A.bElse );
        W.U8( A.Index );
        s_Link.Push( EV_ACTION, W );
    }
}

//  A script puts "the player" into a turret or takes him out.  TRUE: it means the partner, whose
//  PC does it (the action is sent to him), not the host.
xbool coop_world::PartnerTurret( guid Trigger, guid Turret, xbool bEnter )
{
    if( !IsHost() )
        return FALSE;
    actor* pGhost = RemoteActor();
    if( !pGhost || !s_Link.Nonce )
    {
        s_bPartnerTurret = FALSE;
        return FALSE;
    }

    if( bEnter )
    {
        xbool   bPartner = !pGhost->IsDead() && (s_Clock - s_LastRemoteUse < 1.0f);
        player* pMe      = LocalPlayer();
        object* pAt      = g_ObjMgr.GetObjectByGuid( Trigger );
        if( !pAt )
            pAt = g_ObjMgr.GetObjectByGuid( Turret );
        if( !bPartner && !pGhost->IsDead() && pAt && pMe )
            bPartner = pMe->IsDead() || ( (pGhost->GetPosition() - pAt->GetPosition()).LengthSquared() * 1.5f <
                                          (pMe->GetPosition()    - pAt->GetPosition()).LengthSquared() );
        s_bPartnerTurret = bPartner;
        s_bShareThis     = bPartner;
        COOP_LOG( "online turret: %s gets in", bPartner ? "the partner" : "the host" );
        return bPartner;
    }

    const xbool bPartner = s_bPartnerTurret;
    s_bPartnerTurret = FALSE;
    s_bShareThis     = bPartner;
    return bPartner;
}

//  Puts the living partner somewhere else (he fell out of the level, or was not there yet).
void coop_world::PlacePartner( const vector3& Position, radian Yaw, s32 Zone1, s32 Zone2 )
{
    if( !s_Link.Nonce )
        return;
    coop_writer W;
    W.V ( Position );
    W.A ( Yaw );
    W.U8( (u8)Zone1 );
    W.U8( (u8)Zone2 );
    s_Link.Push( EV_PLACE, W );
}

xbool coop_world::RemoteButton( s32 LogicalID )
{
    const xbool b = IN_RANGE( 0, LogicalID, 63 ) && IsHost() && (s_ButtonTime[LogicalID] > s_Clock);
    if( b )
        s_LastRemoteUse = s_Clock;
    return b;
}

xbool coop_world::RemoteFocus( guid FocusObject )
{
    return IsHost() && FocusObject && (FocusObject == s_RemoteFocus) && (s_FocusTime > s_Clock);
}

//==============================================================================
//  CLIENT
//==============================================================================

xbool coop_world::BlockSpawn( u32 AttrBits, s32 ObjectType )
{
    if( !IsClient() || s_bCreating )
        return FALSE;
    return (ObjectType == object::TYPE_PICKUP) || (AttrBits & object::ATTR_CHARACTER_OBJECT);
}

xbool coop_world::IsPuppet( character& Char )
{
    if( !IsClient() )
        return FALSE;
    coop_puppet* p = PuppetByGuid( Char.GetGuid() );
    return !p || !p->bDying;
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
    player*      pMe = LocalPlayer();
    coop_puppet* p   = PuppetByGuid( Char.GetGuid() );
    if( pMe && p && !p->bDying && (Pain.GetOriginGuid() == pMe->GetGuid()) && (Pain.GetDamage() > 0.0f) )
    {
        coop_writer W;
        W.U16( p->ID );
        W.F  ( Pain.GetDamage() );
        W.F  ( Pain.GetForce() );
        W.V  ( Pain.GetForceDirection() );
        W.U8 ( (u8)(s8)Pain.GetHitType() );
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
                if( character* pChar = FindCharacter( p->Guid ) )
                {
                    actor* pGhost = RemoteActor();
                    pChar->m_PainThatKilledUs.SetupResolved( pGhost ? pGhost->GetGuid() : guid( 0 ), p->Guid, Pos, Dir, 100.0f, 300.0f, 0 );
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
            player*       pMe   = LocalPlayer();
            if( R.Bad || !pMe || pMe->IsDead() || pMe->IsCinemaRunning() || pMe->InTurret() )
                break;
            s_CatchTime = 20.0f;
            COOP_LOG( "online: placed at (%.0f, %.0f, %.0f) by the host", Pos.GetX(), Pos.GetY(), Pos.GetZ() );
            pMe->Teleport( Pos, R_0, Yaw, static_cast<zone_mgr::zone_id>( Zone1 ), static_cast<zone_mgr::zone_id>( Zone2 ),
                           PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
        }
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

    case EV_SYNC_DONE:
        s_bSynced = TRUE;
        s_Link.Push( EV_READY, coop_writer() );
        s_CatchTime = 20.0f;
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
            p->State     = S;
            p->StateTime = Time;
            p->StateAge  = 0.0f;
            p->bHasState = TRUE;
        }
    }
}

//------------------------------------------------------------------------------
//  One enemy on the joining PC, instead of his own logic.

xbool coop_world::PuppetAdvance( character& Char, f32 DeltaTime )
{
    if( !IsClient() )
        return FALSE;

    coop_puppet* p = PuppetByGuid( Char.GetGuid() );
    if( !p )
        return TRUE;                    // not known yet: he waits
    if( p->bDying )
        return FALSE;

    const coop_state& S     = p->State;
    loco*             pLoco = Char.GetLocoPointer();
    p->StateAge += DeltaTime;

    if( Char.IsActive() != ((S.Flags & ST_ACTIVE) != 0) )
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

    if( pLoco && pLoco->IsAnimLoaded() )
    {
        loco_char_anim_player& Anim = pLoco->m_Player;

        if( (S.MoveStyle != (u8)pLoco->GetMoveStyle()) && (S.MoveStyle < loco::MOVE_STYLE_COUNT) )
            pLoco->SetMoveStyle( (loco::move_style)S.MoveStyle );

        // the animation
        if( S.Anim >= 0 )
        {
            anim_group::handle hGroup = pLoco->GetAnimGroupHandle();
            if( S.Flags & ST_OTHER_GROUP )
                hGroup.SetName( S.Group.c_str() );
            const anim_group* pGroup = hGroup.GetPointer();
            const char*       pNow   = Anim.GetAnimGroupHandle().GetName();
            if( pGroup && (S.Anim < pGroup->GetNAnims()) )
            {
                if( (Anim.GetAnimIndex() != S.Anim) || !pNow || (x_strcmp( pNow, hGroup.GetName() ) != 0) )
                {
                    Anim.SetAnim( hGroup, S.Anim, p->bFirst ? 0.0f : 0.15f, S.Rate,
                                  loco::ANIM_FLAG_TURN_OFF_RANDOM_SELECTION | loco::ANIM_FLAG_INTERRUPT_BLEND | loco::ANIM_FLAG_RESTART_IF_SAME_ANIM );
                    Anim.SetCurrAnimFrame( MINMAX( 0.0f, S.Frame, (f32)MAX( 0, Anim.GetAnimInfo().GetNFrames() - 2 ) ) );
                }
                else if( p->StateAge <= DeltaTime * 1.5f )
                {
                    // same animation: correct the frame only when it is far off (or it was started again)
                    const anim_info& Info   = Anim.GetAnimInfo();
                    const f32        nFrames = (f32)Info.GetNFrames();
                    f32              Off    = x_abs( Anim.GetFrame() - S.Frame );
                    if( Info.DoesLoop() )
                        Off = MIN( Off, x_abs( nFrames - Off ) );
                    if( Off > 9.0f )
                        Anim.SetCurrAnimFrame( MINMAX( 0.0f, S.Frame, MAX( 0.0f, nFrames - 2.0f ) ) );
                    Anim.GetCurrAnim().SetRate( S.Rate );
                }
            }
        }

        // aim and upper-body animations
        const xbool bAim = (S.Flags & ST_AIMING) != 0;
        if( bAim != (pLoco->GetAimController().GetWeight() > 0.5f) )
            pLoco->SetAimerWeight( bAim ? 1.0f : 0.0f, 0.2f );
        const f32 AimBlend = MIN( 1.0f, DeltaTime * 12.0f );
        const radian H = pLoco->GetAimController().GetHorizAim();
        const radian V = pLoco->GetAimController().GetVertAim();
        pLoco->GetAimController().SetBlendFactor( H + (S.AimH - H) * AimBlend, V + (S.AimV - V) * AimBlend, 0.0f );
        if( S.MaskAnim >= 0 )
        {
            if( !pLoco->GetMaskController().IsPlaying() || (pLoco->GetMaskController().GetAnimIndex() != S.MaskAnim) )
                pLoco->PlayMaskedAnim( (s32)S.MaskAnim, loco::BONE_MASKS_TYPE_RELOAD_SHOOT, 0.1f, loco::ANIM_FLAG_TURN_OFF_RANDOM_SELECTION );
        }

        vector3 Ignored( 0.0f, 0.0f, 0.0f );
        Anim.Advance( DeltaTime, Ignored );

        // where he is: a little ahead of the last state, and smooth
        const vector3 Want = S.Pos + p->Velocity * MIN( p->StateAge, 0.25f );
        vector3       Pos  = pLoco->GetPosition();
        const vector3 Gap  = Want - Pos;
        const xbool   bJump = p->bFirst || (Gap.LengthSquared() > (300.0f * 300.0f));
        if( bJump )
            Pos = Want;
        else
            Pos += Gap * MIN( 1.0f, DeltaTime * 12.0f );
        pLoco->SetPosition( Pos );
        const radian Yaw = p->bFirst ? S.Yaw : pLoco->GetYaw() + x_MinAngleDiff( S.Yaw, pLoco->GetYaw() ) * MIN( 1.0f, DeltaTime * 14.0f );
        pLoco->SetYaw( Yaw );

        matrix4 L2W;
        L2W.Identity();
        L2W.SetTranslation( Pos );
        L2W.SetRotation( radian3( 0, Yaw + R_180, 0 ) );
        Char.m_bIgnoreLocoInTransform = TRUE;
        Char.OnTransform( L2W );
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
    const player* pBefore = LocalPlayer();
    const vector3 Before  = pBefore ? ((player*)pBefore)->GetPosition() : vector3( 0, 0, 0 );
    const s32     Zone1   = pBefore ? (s32)((player*)pBefore)->GetZone1() : 0;
    const s32     Zone2   = pBefore ? (s32)((player*)pBefore)->GetZone2() : 0;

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
    player* pAfter = LocalPlayer();
    if( s_bReplay && pBefore && (pAfter == pBefore) && ((pAfter->GetPosition() - Before).LengthSquared() > (50.0f * 50.0f)) )
        pAfter->Teleport( Before, static_cast<zone_mgr::zone_id>( Zone1 ), static_cast<zone_mgr::zone_id>( Zone2 ),
                          PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
}

void coop_world::ClientAdvance( f32 DeltaTime )
{
    if( !s_bInLevel )
        return;
    s_Clock += DeltaTime;

    // what the player does, for the host's scripts
    for( s32 i = 0; i < 64; i++ )
        s_ButtonLatch[i] = MAX( 0.0f, s_ButtonLatch[i] - DeltaTime );
    s_FocusLatchTime = MAX( 0.0f, s_FocusLatchTime - DeltaTime );
    player* pMe = LocalPlayer();
    if( pMe && !pMe->IsDead() )
    {
        const s32 Pad = pMe->GetActivePlayerPad();
        if( IN_RANGE( 0, Pad, MAX_LOCAL_PLAYERS - 1 ) )
        {
            for( s32 i = ingame_pad::GAMEPLAY_ACTION_FIRST; (i < ingame_pad::GAMEPLAY_ACTION_END) && (i < 64); i++ )
                if( g_GameInput[ Pad ].GetFrameLogical( i ).GetIsValue() > 0.25f )
                    s_ButtonLatch[i] = 0.15f;
        }
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_FOCUS_OBJECT ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            focus_object* pFocus = (focus_object*)g_ObjMgr.GetObjectBySlot( Slot );
            if( pFocus && pFocus->HasFocus() )
            {
                s_FocusLatch     = pFocus->GetGuid();
                s_FocusLatchTime = 0.15f;
            }
        }
    }

    // the host's events, in order.  Scripts run before the next enemy event, as on the host.
    while( !s_Link.In.empty() )
    {
        const coop_event E = s_Link.In.front();
        s_Link.In.pop_front();
        if( (E.Type != EV_ACTION) && !s_Pending.empty() )
            RunActions( 0.0f );
        ApplyEvent( E.Type, E.Data.empty() ? NULL : &E.Data[0], (s32)E.Data.size() );
        if( E.Type == EV_SYNC_DONE )
            s_bReplay = FALSE;
    }
    if( !s_Pending.empty() )
        RunActions( DeltaTime );
    ApplySnapshots();
    ScanThings( DeltaTime );

    // New in the level on a moving lift: this PC's lift can still be above him.  He goes back up to
    // his partner until the lift carries him.
    if( s_CatchTime > 0.0f )
    {
        s_CatchTime  -= DeltaTime;
        s_CatchCheck -= DeltaTime;
        actor* pGhost = RemoteActor();
        if( (s_CatchCheck <= 0.0f) && pMe && pGhost && !pMe->IsDead() && !pGhost->IsDead() && !pMe->IsCinemaRunning() && !pMe->InTurret() )
        {
            s_CatchCheck = 0.25f;
            const vector3 Mine  = pMe->GetPosition();
            const vector3 His   = pGhost->GetPosition();
            const f32     dX    = Mine.GetX() - His.GetX();
            const f32     dZ    = Mine.GetZ() - His.GetZ();
            const xbool   bFall = Mine.GetY() < s_CatchY - 10.0f;
            s_CatchY = Mine.GetY();
            if( bFall && (Mine.GetY() < His.GetY() - 120.0f) && (dX*dX + dZ*dZ < 600.0f * 600.0f) )
            {
                COOP_LOG( "online: caught at %.0f, back to %.0f", Mine.GetY(), His.GetY() + 40.0f );
                pMe->Teleport( vector3( His.GetX(), His.GetY() + 40.0f, His.GetZ() ), R_0, pGhost->GetYaw(),
                               static_cast<zone_mgr::zone_id>( pGhost->GetZone1() ), static_cast<zone_mgr::zone_id>( pGhost->GetZone2() ),
                               PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
                s_CatchY = His.GetY() + 40.0f;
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
        if( pChar && P.bDying && (P.DyingTime > 10.0f) && (pChar->GetActiveState() != character_state::STATE_DEATH) )
        {
            g_ObjMgr.DestroyObject( P.Guid );
            pChar = NULL;
        }
        if( !pChar )
        {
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

//  Every half second: who is here and where, by the shared number.
void coop_world::QaLog( void )
{
    const xbool bHost = IsHost();
    if( !bHost && !IsClient() )
        return;

    timespec Now;
    clock_gettime( CLOCK_REALTIME, &Now );
    const s32 Ms = (s32)( (Now.tv_sec % 100000) * 1000 + Now.tv_nsec / 1000000 );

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
                   (int)( pChar->GetLocoPointer() ? pChar->GetLocoPointer()->m_Player.GetAnimIndex() : -1 ) );
        Line += Text;
    }
    qa_bot_Log( "online world t=%d role=%s link=%d synced=%d alive=%d actions=%d bad=%d shots=%d hits=%d missing=%d list%s", (int)Ms,
                bHost ? "host" : "client", s_Link.Nonce ? 1 : 0, (int)s_bSynced, (int)nAlive, (int)s_nActions, (int)s_nActionsBad,
                (int)s_nShots, (int)s_nHits, (int)s_nNoTemplate, Line.c_str() );
}

//  wake: the host's nearest sleeping enemies start to act.   killenemy: the joining player's
//  hits kill the nearest awake enemy, through the same path as his bullets.
xbool coop_world::QaCommand( const char* pName )
{
    if( x_strcmp( pName, "endlevel" ) == 0 )
    {
        qa_bot_Log( "online qa endlevel: level=%d", (int)g_ActiveConfig.GetLevelID() );
        if( IsHost() && GameMgr.GameInProgress() )
            GameMgr.EndGame();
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
