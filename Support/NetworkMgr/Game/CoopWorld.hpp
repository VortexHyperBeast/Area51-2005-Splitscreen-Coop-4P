//==============================================================================
//
//  CoopWorld.hpp
//
//  Online Co-op, stage 2: the host's world on the joining PC.
//
//  The host runs the level (enemies, scripts, doors, pickups) as in the campaign.  The
//  joining PC loads the same level, but its enemies are puppets that follow the host's,
//  and its trigger scripts only repeat the actions that the host's scripts really did.
//  What the joining player does to the world (damage, the use button, what he looks at)
//  goes to the host.
//
//  Transport: its own small packet type on the engine's connection: ordered, reliable
//  events first, then the newest enemy states (unreliable).
//
//==============================================================================

#ifndef COOP_WORLD_HPP
#define COOP_WORLD_HPP

#include "x_files.hpp"
#include "ZoneMgr/ZoneMgr.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "x_bitstream.hpp"

//  Writes a network value.  Campaign values can be outside of what the multiplayer code expects:
//  Online Co-op keeps them inside, so both PCs read the same bits.
#ifdef A51_LOCAL_COOP
void CoopWriteRanged( bitstream& BS, const char* pName, s32 Value, s32 Min, s32 Max );
#define COOP_WRITE_RANGED( Value, Min, Max )    CoopWriteRanged( BS, #Value, Value, Min, Max )
#else
#define COOP_WRITE_RANGED( Value, Min, Max )    BS.WriteRangedS32( Value, Min, Max )
#endif

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

class  conn_mgr;
class  netstream;
class  object;
class  actor;
class  character;
class  trigger_ex_object;
class  actions_ex_base;
class  pain;
struct coop_puppet;

class coop_world
{
public:
    // life
    static void     HostReset       ( void );                       // the host's level begins
    static void     ClientReset     ( void );                       // the client's level begins
    static void     HostAdvance     ( f32 DeltaTime );
    static void     ClientAdvance   ( f32 DeltaTime );

    // network (conn_mgr)
    static void     Send            ( conn_mgr& Conn, f32 DeltaTime );
    static void     Receive         ( conn_mgr& Conn, netstream& Stream );

    // the room he is in, by the floor below him: a wrong one shows an empty world
    static xbool    ZoneIsWrong     ( actor& Actor, s32& Zone1, s32& Zone2 );
    static xbool    FixZone         ( actor& Actor );               // TRUE: it was wrong
    static void     WatchZones      ( f32 DeltaTime );              // also in splitscreen
    // who is who
    static xbool    IsHost          ( void );
    static xbool    StillLoading    ( const class conn_mgr& Conn );         // host: that PC hasn't got the level yet
    static xbool    InLevel         ( void );                       // the joining PC has begun the level
    static void     PerfInfo        ( s32& Queue, s32& Silent );    // events waiting, ms without news (CoopPerf.cpp)
    static xbool    Resting         ( character& Char );            // joining PC: asleep on the host too
    static xbool    IsClient        ( void );                       // and in the level
    static xbool    IsRemotePlayer  ( object* pObject );            // the partner, on the host
    static void     TellGunner      ( class player& Me, const guid* pParts, xbool bEnter );  // pParts: the turret and its 2 extra parts
    static xbool    PartnerTurret   ( guid Trigger, guid Turret, xbool bEnter );
    static void     PlacePartner    ( s32 Slot, const vector3& Position, radian Yaw, s32 Zone1, s32 Zone2 );
    static s32      TakePartnerReady( void );                       // host: the player who has just caught up with the level, or -1
    static s32      PlayerCount     ( void );                       // in the game now
    static xbool    TellChat        ( const char* pName, const char* pText );   // to every other PC; FALSE: no connection yet

    static xbool    HoldStart       ( void );                                   // not every PC has loaded the level: the world stands still on all of them
    static void     HoldCount       ( s32& nReady, s32& nAll );                 // players in the level, and how many it waits for
    // downed and revive (each PC decides about its own player)
    static xbool    IsDown          ( object* pObject );            // a player on any PC
    static xbool    AnyoneElseUp    ( class player& Me );
    static xbool    IsBeingRevived  ( s32 Slot );
    static void     Revive          ( class player& Me, s32 Slot );             // every frame while he does it
    static actor*   NearestOther    ( class player& Me, xbool bDown );          // on any PC
    static void     DownState       ( s32 Slot, f32& Left, f32& Progress );
    static void     TellRestart     ( void );
    static xbool    GoingBack       ( void );                       // client: the host reloads the checkpoint of this level
    static xbool    SilentPartner   ( s32& Slot );                  // nothing heard for some seconds: whose PC (-1: the host's)
    static xbool    InReplay        ( void );                       // the client catches up on what happened before he joined

    // hooks: scripts
    static void     OnHostAction    ( trigger_ex_object& Trigger, actions_ex_base& Action, s32 Index );
    static void     OnStoryForm     ( xbool bMutant );                  // a script made the host's player a mutant or human
    static xbool    RemoteButton    ( s32 LogicalID );
    static xbool    RemoteFocus     ( guid FocusObject );
    static void     OnScan          ( s32 Scanner, guid Target );       // a player here scans that (NULL: stops)
    static guid     ScannedBy       ( s32 Scanner );                    // what a player on another PC scans now
    static xbool    OnPress         ( guid Object, guid Trigger, xbool bOnce );     // TRUE: the host sets off its script
    static s32      MusicAwareness  ( s32 Mine );                                   // how alarmed the enemies are, for the music
    static xbool    PartnerSees     ( const vector3& Position, guid Ignore );

    // hooks: enemies
    static xbool    PuppetAdvance   ( character& Char, f32 DeltaTime );     // TRUE: done, skip the enemy's own logic
    static xbool    IsPuppet        ( character& Char );                    // no own thinking (client, alive)
    static xbool    BlockShot       ( character& Char );                    // client: only the host decides when he fires
    static void     OnHostShot      ( character& Char, xbool bPrimary );
    static void     OnHostDeath     ( character& Char );                    // host: he dies now, even if his body is there at once
    static void     OnPinned        ( character& Char, guid Killer );       // killed without his own death (tendrils, meson cannon)
    static xbool    FilterDamage    ( character& Char, const pain& Pain );  // TRUE: do not apply it here
    static xbool    BlockSpawn      ( u32 AttrBits, s32 ObjectType );       // client: enemies and pickups come from the host
    static void     OnHostSpawn     ( guid Guid, const char* pTemplate );
    static void     OnHostSpeak     ( guid Guid, const char* pName, const char* pAction, u8 Flags );

#ifdef A51_LOCAL_COOP_QA
    static xbool    QaMeet          ( void );                                   // all copies take the same picture now
    static xbool    QaCamera        ( s32 LocalView, view& View, zone_mgr::tracker& Zone );     // the test's camera beside somebody
    static xbool    QaWatching      ( void );
    static void     QaLog           ( void );
    static void     QaStory         ( void );
    static xbool    QaCommand       ( const char* pName );
    static xbool    QaHoldsUse      ( class player& Me );
    static xbool    QaShield        ( class player& Me );
    static xbool    QaKill          ( class player& Me );
#endif

private:
    static void     ApplyEvent      ( u8 Type, const u8* pData, s32 Length );
    static void     ApplySnapshots  ( void );
    static void     RunActions      ( f32 DeltaTime );
    static void     HostScan        ( void );
    static void     ScanThings      ( f32 DeltaTime );
    static void     HostTriggers    ( void );
    static void     HostTriggersFor ( actor* pGhost );
    static void     HostEvents      ( s32 iPartner );
    static void     HostDamage      ( character& Char, f32 Damage, f32 Force, const vector3& Dir, s32 HitType, guid Origin );
    static void     WriteState      ( character& Char, u16 ID, void* pOut );
    static void     Bind            ( coop_puppet& Puppet, character& Char );
    static void     Kill            ( coop_puppet& Puppet );
};

#endif

//==============================================================================
#endif // COOP_WORLD_HPP
//==============================================================================
