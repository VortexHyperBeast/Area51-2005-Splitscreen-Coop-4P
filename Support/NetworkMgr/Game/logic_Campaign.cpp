//==============================================================================
//
//  logic_Campaign.cpp
//
//==============================================================================

//==============================================================================
//    INCLUDES
//==============================================================================

#include "Entropy.hpp"
#include "logic_Campaign.hpp"
#include "PerceptionMgr/PerceptionMgr.hpp"
#include "Objects/Actor/Actor.hpp"
#include "Animation/AnimData.hpp"
#include "CollisionMgr/CollisionMgr.hpp"  // For actor class
#include "Objects/Render/PostEffectMgr.hpp"
#include "StateMgr/StateMgr.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"
#ifdef A51_LOCAL_COOP
#include "InputMgr/GamePad.hpp"
#endif
#ifdef A51_LOCAL_COOP_QA
#include "Objects/NewWeapon.hpp"
#include "Characters/Character.hpp"
#include "Input/backend/sdl/qa_bot.hpp"
#include <time.h>
#endif

//==============================================================================
//    FUNCTIONS
//==============================================================================

logic_campaign::logic_campaign( void ) :
    m_Alive                 ( TRUE              ),
    m_bSpawnInfoSet         ( FALSE             ),
    m_PlayerSpawnPosition   ( 0.0f, 0.0f, 0.0f  ),
    m_PlayerSpawnPitch      ( 0.0f              ),
    m_PlayerSpawnYaw        ( 0.0f              ),
    m_PlayerSpawnZone       ( -1                ),
    m_LevelSelectLoadoutTimer( 0.0f             ),
    m_LevelSelectLoadoutCheck( 0.0f             )
{
#ifdef A51_LOCAL_COOP
    m_bCoopSession = FALSE;
    m_CoopJoinWait = 3.0f;
    for( s32 i = 0; i < 32; i++ )
        m_OnlineRespawn[i] = 0.0f;
    m_OnlineRestart = 0.0f;
#endif
}

//==============================================================================

#ifdef A51_LOCAL_COOP
static logic_campaign* s_pCoopCampaign = NULL;     // the running campaign (drop-in / drop-out)
#endif

logic_campaign::~logic_campaign( void )
{
#ifdef A51_LOCAL_COOP
    if( s_pCoopCampaign == this )
        s_pCoopCampaign = NULL;
#endif
}

//==============================================================================

void logic_campaign::Activate( void )
{
    // Do nothing.  This function prevents the base class function (which does 
    // do stuff which is possibly campaign unfriendly) from getting called.
}

//==============================================================================

void logic_campaign::PlayerDied( s32 Victim, s32 Killer, s32 PainType )
{
    (void)Killer;
    (void)PainType;

#ifdef A51_LOCAL_COOP
    if( OnlineCoop_IsActive() )
    {
        // As in splitscreen: when somebody dies (bled out, or nobody left to revive him), the attempt
        // is over for everyone and the last checkpoint follows.
        if( m_OnlineRestart > 0.0f )
            return;
        if( (g_CheckPointMgr.GetCheckPointIndex() >= 0) && IN_RANGE( 0, Victim, 31 ) && GameMgr.m_Score.Player[Victim].IsInGame )
        {
            m_OnlineRestart = 5.0f;
            g_PostEffectMgr.StartScreenFade( xcolor(0,0,0,255), 4.0f );
            coop_world::TellRestart();
#ifdef A51_LOCAL_COOP_QA
            qa_bot_Log( "online: player %d died, back to checkpoint %d", (int)Victim, (int)g_CheckPointMgr.GetCheckPointIndex() );
#endif
            return;
        }
        if( IN_RANGE( 0, Victim, 31 ) && (m_OnlineRespawn[Victim] <= 0.0f) )
            m_OnlineRespawn[Victim] = 4.0f;
        return;
    }
#endif

    // Kill the player and reset the respawn timer.
#ifdef A51_LOCAL_COOP
    // Co-op prototype (shared fate): the death of any local player ends the attempt.
    // (any of the 2 to 4 local players: players 3 and 4 bleeding out ended nothing before)
    // (Victim is the game's player index: the local player number after a drop-in or drop-out)
    const s32 VictimLocal = g_NetworkMgr.GetLocalSlot( Victim );
    if( ((Victim == 0) || (LocalCoop_IsActive() && (VictimLocal >= 0) && (VictimLocal < LocalCoop_PlayerCount()))) && m_Alive )
#else
    if( (Victim == 0) && m_Alive )
#endif
    {
        m_Alive         = FALSE;
        m_RespawnDelay  = 4.0f;
        g_PostEffectMgr.StartScreenFade( xcolor(0,0,0,255), m_RespawnDelay );
    #ifdef A51_LOCAL_COOP
        // Co-op: 1 s of full black after the fade, before the reload.
        if( LocalCoop_IsActive() )
            m_RespawnDelay += 1.0f;
    #endif
    }
}

//==============================================================================

void logic_campaign::RequestSpawn( s32 PlayerIndex, xbool /*Immediate*/ )
{
    (void)PlayerIndex;
#ifdef A51_LOCAL_COOP
    if( OnlineCoop_IsActive() )
    {
        if( IN_RANGE( 0, PlayerIndex, 31 ) && (m_OnlineRespawn[PlayerIndex] <= 0.0f) && (m_OnlineRestart <= 0.0f) )
        {
            actor* pActor = (actor*)NetObjMgr.GetObjFromSlot( PlayerIndex );
            if( pActor && pActor->IsDead() )
                OnlineSpawn( PlayerIndex );
        }
        return;
    }
#endif
    if( !m_Alive && (m_RespawnDelay == 0.0f) )
    {
        g_ActiveConfig.SetExitReason( GAME_EXIT_RELOAD_CHECKPOINT );
/* rmb - old way
        player* pPlayer = (player*)NetObjMgr.GetObjFromSlot( PlayerIndex );
        ASSERT( pPlayer );

        m_Alive = TRUE;
        pPlayer->OnSpawn();

        // restore the player to the last saved position
        g_SaveMgr.RestoreGame( TRUE );

        // Setup the weapon objects when spawning from a game restore
        pPlayer->CreateAllWeaponObjects();
        pPlayer->SetNextWeapon2( pPlayer->GetCurrentWeapon2() );

        g_PostEffectMgr.StartScreenFade( xcolor(0,0,0,0), 3.0f );
*/
    }
}

//==============================================================================

//  Level Select starts a level without the weapons the earlier levels would
//  have given (the owner had no scanner).  The level's own start-up scripts
//  set the inventory too, so a few seconds after the start, every local player
//  who still holds no weapon gets the level's starting weapons.
//  Returns TRUE when every player holds a weapon (nothing left to do).
static xbool GiveLevelSelectLoadout( const guid* pGuids, s32 nPlayers )
{
    xbool bAllArmed = TRUE;
    for( s32 i = 0; i < nPlayers; i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( pGuids[i] );
        if( !pPlayer || pPlayer->IsDead() || pPlayer->IsCinemaRunning() )
        {
            bAllArmed = FALSE;          // not ready yet: try again later
            continue;
        }
        inventory2& Inv = pPlayer->GetInventory2();
        const xbool bArmed = (Inv.GetAmount( INVEN_WEAPON_SCANNER ) > 0) || (Inv.GetAmount( INVEN_WEAPON_DESERT_EAGLE ) > 0) ||
                             (Inv.GetAmount( INVEN_WEAPON_SMP ) > 0);
        if( !bArmed )
        {
            pPlayer->CoopGiveLevelLoadout( g_ActiveConfig.GetLevelPath() );
#ifdef A51_LOCAL_COOP_QA
            qa_bot_Log( "loadout player %d: scanner=%d smp=%d pistol=%d given=1", (int)i,
                        (int)Inv.GetAmount( INVEN_WEAPON_SCANNER ), (int)Inv.GetAmount( INVEN_WEAPON_SMP ),
                        (int)Inv.GetAmount( INVEN_WEAPON_DESERT_EAGLE ) );
#endif
            if( (Inv.GetAmount( INVEN_WEAPON_SCANNER ) <= 0) && (Inv.GetAmount( INVEN_WEAPON_DESERT_EAGLE ) <= 0) )
                bAllArmed = FALSE;      // the game did not take it yet
        }
    }
    return bAllArmed;
}

static void UpdateStartSurfaceHold( const guid* pGuids, s32 nPlayers, f32 DeltaTime );   // below BeginGame
#ifdef A51_LOCAL_COOP
#endif

#ifdef A51_LOCAL_COOP
#include "TemplateMgr/TemplateMgr.hpp"
#include "Dictionary/Global_Dictionary.hpp"
#include "Characters/MutantTank/Mutant_Tank.hpp"
#include "Objects/Player/Player.hpp"
#include "NetworkMgr/Game/GameMgr.hpp"

//==============================================================================
//  Realistic Co-op: extra enemies at the levels' own spawn spots (owner 2026-12-04).
//
//  Every enemy of the level is remembered with the spot where it first appeared: its place in
//  the map for the enemies placed there, or the marker or spawner for the ones the level makes
//  later.  When it first comes within 35 m of a player (awake, not in a scripted action, no
//  cutscene running), copies of it come out of that same spot, one by one, 1.5 s apart:
//  realistic_extra_percent (100) per player beyond the first, so 2 players get 1 copy, 4 get 3.
//  No spawn point is added: if the spot itself is taken, the copy stands up to 2 m beside it
//  where nothing is in the way and there is floor.
//
//  The copies are not part of the level's scripts: they are never in a group, a script
//  variable or a spawner's count, have no "activate on death" / "notify on death" link, no
//  turret and no name.  Kill counts, doors that open on deaths and every other scripted moment
//  see only the level's own enemies, as in single player.  Bosses, friendly characters and the
//  copies themselves get no copies.  At most realistic_max_extra_alive (8) copies per extra
//  player are alive at once.  Everything is forgotten on each level start and checkpoint reload.
//==============================================================================

struct realistic_seen
{
    guid    Guid;
    vector3 Spot;
    radian3 Rot;
    u16     Zone1;
    u16     Zone2;
    s32     TemplateIdx;    // blueprint when a spawn made it, else -1 (copied from the enemy itself)
    xbool   bDone;          // copies queued (or never: a copy, a boss, a friend)
};

struct realistic_extra
{
    guid    Source;         // the enemy it copies
    s32     TemplateIdx;
    vector3 Spot;
    radian3 Rot;
    u16     Zone1;
    u16     Zone2;
    f32     Wait;           // seconds until it may come out
    f32     Age;            // seconds since it was queued
};

static const s32        REALISTIC_SEEN_MAX  = 1024;
static const s32        REALISTIC_QUEUE_MAX = 64;
static const s32        REALISTIC_ALIVE_MAX = 64;
static realistic_seen   s_RealisticSeen[REALISTIC_SEEN_MAX];
static s32              s_nRealisticSeen    = 0;
static realistic_extra  s_RealisticQueue[REALISTIC_QUEUE_MAX];
static s32              s_nRealisticQueue   = 0;
static guid             s_RealisticAlive[REALISTIC_ALIVE_MAX];
static s32              s_nRealisticAlive   = 0;
static f32              s_RealisticFraction = 0.0f;    // part of a copy carried to the next enemy
static f32              s_RealisticScan     = 0.0f;
static s32              s_nRealisticMade    = 0;       // copies made this level (tests)
static s32              s_nRealisticWoken   = 0;       // enemies that got copies this level (tests)

static void RealisticReset( void )
{
    s_nRealisticSeen    = 0;
    s_nRealisticQueue   = 0;
    s_nRealisticAlive   = 0;
    s_RealisticFraction = 0.0f;
    s_RealisticScan     = 0.0f;
    s_nRealisticMade    = 0;
    s_nRealisticWoken   = 0;
}

static xbool RealisticAnyCinema( void )
{
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        object* pObject = g_ObjMgr.GetObjectBySlot( Slot );
        if( pObject && pObject->IsKindOf( player::GetRTTI() ) && ((player*)pObject)->IsCinemaRunning() )
            return TRUE;
    }
    return FALSE;
}

//  A living enemy of the players that is not a boss.
static xbool RealisticIsPlainEnemy( object* pObject )
{
    if( !pObject || !pObject->IsKindOf( character::GetRTTI() ) || pObject->IsKindOf( mutant_tank::GetRTTI() ) )
        return FALSE;
    character& Char = character::GetSafeType( *pObject );
    if( !Char.IsAlive() || ( Char.GetHealth() <= 0.0f ) )
        return FALSE;
    slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_PLAYER );
    object* pPlayer = (Slot != SLOT_NULL) ? g_ObjMgr.GetObjectBySlot( Slot ) : NULL;
    if( !pPlayer )
        return FALSE;
    return Char.IsEnemyFaction( Char.GetFactionForGuid( pPlayer->GetGuid() ) );
}

static realistic_seen* RealisticFind( guid Guid )
{
    for( s32 i = 0; i < s_nRealisticSeen; i++ )
        if( s_RealisticSeen[i].Guid == Guid )
            return &s_RealisticSeen[i];
    return NULL;
}

static realistic_seen* RealisticRemember( object* pObject, const vector3& Spot, const radian3& Rot, u16 Zone1, u16 Zone2, s32 TemplateIdx, xbool bDone )
{
    if( s_nRealisticSeen >= REALISTIC_SEEN_MAX )
        return NULL;
    realistic_seen& S = s_RealisticSeen[s_nRealisticSeen++];
    S.Guid        = pObject->GetGuid();
    S.Spot        = Spot;
    S.Rot         = Rot;
    S.Zone1       = Zone1;
    S.Zone2       = Zone2;
    S.TemplateIdx = TemplateIdx;
    S.bDone       = bDone;
    return &S;
}

static s32 RealisticCountAlive( void )
{
    s32 n = 0;
    for( s32 i = 0; i < s_nRealisticAlive; i++ )
    {
        object* pObject = g_ObjMgr.GetObjectByGuid( s_RealisticAlive[i] );
        if( pObject && pObject->IsKindOf( actor::GetRTTI() ) && ((actor*)pObject)->IsAlive() )
            s_RealisticAlive[n++] = s_RealisticAlive[i];
    }
    s_nRealisticAlive = n;
    return n;
}

static s32 RealisticAliveCap( void )
{
    const s32 Extra = LocalCoop_PlayerCount() - 1;
    return MIN( REALISTIC_ALIVE_MAX, (s32)( LocalCoop_ReviveRules().RealisticMaxExtras * (f32)Extra + 0.5f ) );
}

//  A spawn of the level (Object Spawner, trigger Create Template) made Created: remember the spot.
void LocalCoop_RealisticOnSpawn( guid Created, s32 TemplateIdx, const vector3& Pos, const radian3& Rot, u16 Zone1, u16 Zone2 )
{
    if( !LocalCoop_IsActive() || !LocalCoop_IsRealistic() || (Created == NULL_GUID) )
        return;
    object* pObject = g_ObjMgr.GetObjectByGuid( Created );
    if( !pObject || RealisticFind( Created ) || !pObject->IsKindOf( character::GetRTTI() ) )
        return;
    RealisticRemember( pObject, Pos, Rot, Zone1, Zone2, TemplateIdx, !RealisticIsPlainEnemy( pObject ) );
}

//  Is a living character standing on the spot?
static xbool RealisticSpotTaken( const vector3& Pos )
{
    xbool bTaken = FALSE;
    g_ObjMgr.SelectBBox( object::ATTR_LIVING, bbox( Pos + vector3( 0.0f, 90.0f, 0.0f ), 60.0f ), object::TYPE_ALL_TYPES );
    for( slot_id Slot = g_ObjMgr.StartLoop(); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNextResult( Slot ) )
    {
        object* pObject = g_ObjMgr.GetObjectBySlot( Slot );
        if( pObject && pObject->IsKindOf( actor::GetRTTI() ) && ((actor*)pObject)->IsAlive() )
            bTaken = TRUE;
    }
    g_ObjMgr.EndLoop();
    return bTaken;
}

//  A free place at the spot, or right beside it (nothing in the way from the spot, floor under it).
static xbool RealisticFreePlace( const vector3& Spot, vector3& Place )
{
    if( !RealisticSpotTaken( Spot ) )
    {
        Place = Spot;
        return TRUE;
    }
    static const f32 s_Dist[2] = { 110.0f, 190.0f };
    for( s32 d = 0; d < 2; d++ )
    {
        for( s32 k = 0; k < 8; k++ )
        {
            const radian  Yaw  = R_45 * (f32)k;
            const vector3 Cand = Spot + vector3( x_sin( Yaw ) * s_Dist[d], 0.0f, x_cos( Yaw ) * s_Dist[d] );
            // nothing between the spot and the place, at waist height
            g_CollisionMgr.SphereSetup( 0, Spot + vector3( 0.0f, 90.0f, 0.0f ), Cand + vector3( 0.0f, 90.0f, 0.0f ), 40.0f );
            g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_CHARACTER, object::ATTR_COLLISION_PERMEABLE );
            if( g_CollisionMgr.m_nCollisions != 0 )
                continue;
            // floor under it, no more than 60 cm below the spot
            g_CollisionMgr.RaySetup( 0, Cand + vector3( 0.0f, 60.0f, 0.0f ), Cand - vector3( 0.0f, 60.0f, 0.0f ) );
            g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_CHARACTER, object::ATTR_COLLISION_PERMEABLE );
            if( g_CollisionMgr.m_nCollisions == 0 )
                continue;
            const vector3 Floor = g_CollisionMgr.m_Collisions[0].Point;
            if( RealisticSpotTaken( Floor ) )
                continue;
            Place = Floor;
            return TRUE;
        }
    }
    return FALSE;
}

//  A copy of Source made from its own settings, without its links to the level's scripts.
static guid RealisticCopyOf( object* pSource, const vector3& Place, const radian3& Rot, u16 Zone1, u16 Zone2 )
{
    if( !pSource || !pSource->IsKindOf( character::GetRTTI() ) || !pSource->GetTypeDesc().IsDynamic() )
        return NULL_GUID;
    character& Source = character::GetSafeType( *pSource );
    xarray<prop_container> Props;
    pSource->OnCopy( Props );
    for( s32 i = 0; i < Props.GetCount(); i++ )
    {
        prop_container& P = Props[i];
        const char* pName = P.GetName();
        if(      x_stricmp( pName, "Base\\Position" ) == 0 )               P.InitVector3( pName, Place );
        else if( x_stricmp( pName, "Base\\Rotation" ) == 0 )               P.InitRotation( pName, Rot );
        else if( x_stricmp( pName, "Base\\Name" ) == 0 )                   P.InitString( pName, "" );
        else if( x_stricmp( pName, "Character\\Health" ) == 0 )           P.InitFloat( pName, Source.GetMaxHealth() );
        else if( x_stricmp( pName, "Character\\Activate On Death" ) == 0 ) P.InitGUID( pName, NULL_GUID );
        else if( x_stricmp( pName, "Character\\Sticky Turret" ) == 0 )     P.InitGUID( pName, NULL_GUID );
        else if( x_stricmp( pName, "Character\\Start Active" ) == 0 )      P.InitBool( pName, TRUE );     // its source is awake
    }
    const guid New = g_ObjMgr.CreateObject( pSource->GetTypeDesc() );
    object* pNew = g_ObjMgr.GetObjectByGuid( New );
    if( !pNew )
        return NULL_GUID;
    pNew->OnPaste( Props );
    pNew->SetZone1( Zone1 );
    pNew->SetZone2( Zone2 );
    if( pNew->IsKindOf( character::GetRTTI() ) )
        character::GetSafeType( *pNew ).SetNotifyOnDeathGuid( NULL_GUID );
    if( pNew->IsKindOf( actor::GetRTTI() ) )
        ((actor*)pNew)->InitZoneTracking();
    return New;
}

//  Remember enemies not seen yet (their spot), and queue copies of those that came near a player.
static void RealisticScan( void )
{
    const s32 nPlayers = LocalCoop_PlayerCount();
    object*   pPlayers[LOCAL_COOP_MAX_PLAYERS];
    s32       nFound = 0;
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); (Slot != SLOT_NULL) && (nFound < LOCAL_COOP_MAX_PLAYERS); Slot = g_ObjMgr.GetNext( Slot ) )
    {
        object* p = g_ObjMgr.GetObjectBySlot( Slot );
        if( p ) pPlayers[nFound++] = p;
    }
    if( nFound == 0 )
        return;
    const xbool bCinema = RealisticAnyCinema();

    for( s32 t = 0; t < object::TYPE_END_OF_LIST; t++ )
    {
        if( t == object::TYPE_PLAYER )
            continue;
        for( slot_id Slot = g_ObjMgr.GetFirst( (object::type)t ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            if( !pObj || !pObj->IsKindOf( character::GetRTTI() ) )
                break;              // one type per list: not a character type
            realistic_seen* pSeen = RealisticFind( pObj->GetGuid() );
            if( !pSeen )
            {
                pSeen = RealisticRemember( pObj, pObj->GetPosition(), pObj->GetL2W().GetRotation(), pObj->GetZone1(), pObj->GetZone2(),
                                           -1, !RealisticIsPlainEnemy( pObj ) );
                if( !pSeen )
                    continue;
            }
            if( pSeen->bDone || bCinema )
                continue;
            character& C = character::GetSafeType( *pObj );
            if( !RealisticIsPlainEnemy( pObj ) )
                continue;
            const character_state::states State = C.GetActiveState();
            if( ( State == character_state::STATE_HOLD ) || ( State == character_state::STATE_TRIGGER ) )
                continue;           // asleep, or doing what a script asked
            xbool bNear = FALSE;
            for( s32 i = 0; i < nFound; i++ )
                bNear |= ( pObj->GetPosition() - pPlayers[i]->GetPosition() ).LengthSquared() < x_sqr( 3500.0f );
            if( !bNear )
                continue;

            pSeen->bDone = TRUE;
            s_nRealisticWoken++;
            s_RealisticFraction += LocalCoop_ReviveRules().RealisticExtraPct / 100.0f * (f32)( nPlayers - 1 );
            const s32 nExtra = (s32)s_RealisticFraction;
            s_RealisticFraction -= (f32)nExtra;
            for( s32 k = 0; ( k < nExtra ) && ( s_nRealisticQueue < REALISTIC_QUEUE_MAX ); k++ )
            {
                realistic_extra& E = s_RealisticQueue[s_nRealisticQueue++];
                E.Source      = pObj->GetGuid();
                E.TemplateIdx = pSeen->TemplateIdx;
                E.Spot        = pSeen->Spot;
                E.Rot         = pSeen->Rot;
                E.Zone1       = pSeen->Zone1;
                E.Zone2       = pSeen->Zone2;
                E.Wait        = 1.5f * (f32)( k + 1 );
                E.Age         = 0.0f;
            }
        }
    }
}

static void RealisticAdvance( f32 DeltaTime )
{
    if( !LocalCoop_IsActive() || !LocalCoop_IsRealistic() || ( GameMgr.GetGameType() != GAME_CAMPAIGN ) )
    {
        s_nRealisticQueue = 0;
        return;
    }
    if( g_StateMgr.IsPaused() )
        return;

    s_RealisticScan -= DeltaTime;
    if( s_RealisticScan <= 0.0f )
    {
        s_RealisticScan = 0.5f;
        RealisticScan();
    }
    if( ( s_nRealisticQueue == 0 ) || RealisticAnyCinema() )
        return;                         // copies wait while a scene runs

    s32 n = 0;
    xbool bMadeOne = FALSE;             // at most one per frame
    for( s32 i = 0; i < s_nRealisticQueue; i++ )
    {
        realistic_extra E = s_RealisticQueue[i];
        E.Wait -= DeltaTime;
        E.Age  += DeltaTime;
        xbool bDone = FALSE;
        vector3 Place;
        if( E.Age > 45.0f )
            bDone = TRUE;               // no room for 45 s: dropped
        else if( !bMadeOne && ( E.Wait <= 0.0f ) )
        {
            object* pSource = g_ObjMgr.GetObjectByGuid( E.Source );
            if( RealisticCountAlive() >= RealisticAliveCap() )
                bDone = TRUE;           // enough copies alive: dropped, not saved up
            else if( ( E.TemplateIdx < 0 ) && !pSource )
                bDone = TRUE;           // nothing left to copy from
            else if( !RealisticFreePlace( E.Spot, Place ) )
                E.Wait = 0.5f;
            else
            {
                guid New = NULL_GUID;
                if( E.TemplateIdx >= 0 )
                    New = g_TemplateMgr.CreateSingleTemplate( g_TemplateStringMgr.GetString( E.TemplateIdx ), Place, E.Rot, E.Zone1, E.Zone2 );
                else
                    New = RealisticCopyOf( pSource, Place, E.Rot, E.Zone1, E.Zone2 );
                object* pNew = g_ObjMgr.GetObjectByGuid( New );
                if( pNew )
                {
                    RealisticRemember( pNew, Place, E.Rot, E.Zone1, E.Zone2, -1, TRUE );   // a copy: never copied
                    if( s_nRealisticAlive < REALISTIC_ALIVE_MAX )
                        s_RealisticAlive[s_nRealisticAlive++] = New;
                    if( pNew->IsKindOf( character::GetRTTI() ) )
                        character::GetSafeType( *pNew ).SetNotifyOnDeathGuid( NULL_GUID );
                    s_nRealisticMade++;
#ifdef A51_LOCAL_COOP_QA
                    qa_bot_Log( "realistic: extra %d (%s, %s) at (%.0f %.0f %.0f)%s, %d extras alive, %d enemies woke",
                                (int)s_nRealisticMade, pNew->GetTypeDesc().GetTypeName(), (E.TemplateIdx >= 0) ? "blueprint" : "copy",
                                Place.GetX(), Place.GetY(), Place.GetZ(), ( (Place - E.Spot).LengthSquared() > 1.0f ) ? " beside its spot" : "",
                                (int)s_nRealisticAlive, (int)s_nRealisticWoken );
#endif
                }
                bMadeOne = TRUE;
                bDone    = TRUE;
            }
        }
        if( !bDone )
            s_RealisticQueue[n++] = E;
    }
    s_nRealisticQueue = n;
}
#endif // A51_LOCAL_COOP

void logic_campaign::AdvanceTime( f32 DeltaTime )
{
    // Level Select: every 2 s for the first minute, any player without a
    // weapon gets the level's starting weapons (the level's own start-up, the
    // spawn and checkpoints can empty the inventory after the start).
    if( m_LevelSelectLoadoutTimer > 0.0f )
    {
        m_LevelSelectLoadoutTimer -= DeltaTime;
        m_LevelSelectLoadoutCheck -= DeltaTime;
        if( m_LevelSelectLoadoutCheck <= 0.0f )
        {
            m_LevelSelectLoadoutCheck = 2.0f;
            if( GiveLevelSelectLoadout( m_PlayerGuid, LocalCoop_PlayerCount() ) && (m_LevelSelectLoadoutTimer < 50.0f) )
                m_LevelSelectLoadoutTimer = 0.0f;
        }
        if( m_LevelSelectLoadoutTimer < 0.0f )
            m_LevelSelectLoadoutTimer = 0.0f;
    }

    UpdateStartSurfaceHold( m_PlayerGuid, LocalCoop_PlayerCount(), DeltaTime );

#ifdef A51_LOCAL_COOP
    WriteProbe( DeltaTime );
    SyncCoopCinema( DeltaTime );
    CoopScanDropIn( DeltaTime );
    RealisticAdvance( DeltaTime );
#endif
#ifdef A51_LOCAL_COOP_QA
    ArmQaBot( DeltaTime );
    qa_bot_Tick( DeltaTime );
    WriteQaProbe( DeltaTime );
#endif

#ifdef A51_LOCAL_COOP
    if( OnlineCoop_IsActive() )
    {
        OnlineAdvance( DeltaTime );
        return;
    }
#endif

    if( m_RespawnDelay > 0.0f )
    {
        m_RespawnDelay -= DeltaTime;
    }

    if( m_RespawnDelay <= 0.0f )
    {
        m_RespawnDelay = 0.0f;

        if ( !g_StateMgr.IsPaused() )
        {
            RequestSpawn( 0 );  // Force respawn!
        }
    }
}

//==============================================================================

void logic_campaign::SetPlayerSpawnInfo( const vector3& Position, 
                                               radian   Pitch, 
                                               radian   Yaw, 
                                               s32      Zone, 
                                         const guid&    Guid )
{
    m_bSpawnInfoSet         = TRUE;
    m_PlayerSpawnPosition   = Position;
    m_PlayerSpawnPitch      = Pitch;
    m_PlayerSpawnYaw        = Yaw;
    m_PlayerSpawnZone       = Zone;
    m_PlayerSpawnGuid       = Guid;
}

//==============================================================================

//==============================================================================
//  The Last Exit started from Level Select: the players appear on the train, but it is
//  already moving and leaves before they land on it (same in single player).  For the first
//  seconds of a level, a rideable animated surface right under a player who is not standing
//  on anything is held still until every player stands on something (or 8 s pass).

extern guid g_HoldAnimSurfaceGuid;
extern guid g_HoldStartMovers[4];
#include "Objects/Coupler.hpp"
#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Connection/GameServer.hpp"
#include "NetworkMgr/Game/GameMgr.hpp"
#include "Configuration/GameConfig.hpp"
#include "Objects/Turret.hpp"
#include "TweakMgr/TweakMgr.hpp"
#include "TriggerEx/TriggerEx_Object.hpp"
#include "TriggerEx/Actions/action_man_turret.hpp"

static f32  s_StartHoldTime = 0.0f;         // seconds left to look for / hold a start surface
static f32  s_StartHoldSettled = 0.0f;      // how long every player has stood on something

static void UpdateStartSurfaceHold( const guid* pGuids, s32 nPlayers, f32 DeltaTime )
{
    if( s_StartHoldTime <= 0.0f )
        return;
    s_StartHoldTime -= DeltaTime;

    xbool AllSupported = TRUE;
    for( s32 i = 0; i < nPlayers; i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( pGuids[i] );
        if( !pPlayer || !pPlayer->GetLocoPointer() )
            continue;
        const character_physics& Phys = pPlayer->GetLocoPointer()->m_Physics;
        // Standing: the physics says so, or the player has stopped dropping (the bot showed a
        // player resting on the held train while the support state still read "none").
        static f32 s_LastY[4] = { 0, 0, 0, 0 };
        const f32  Y          = pPlayer->GetPosition().GetY();
        const xbool NotFalling = ( i < 4 ) && ( x_abs( Y - s_LastY[i] ) < 0.5f );
        if( i < 4 ) s_LastY[i] = Y;
        const xbool Supported = ( Phys.GetSupportState() == CharacterSupportState::Walkable ) ||
                                ( Phys.GetMovingPlatformGuid() != 0 ) || NotFalling;
        if( Supported )
            continue;
        AllSupported = FALSE;

        // Not standing on anything: a rideable surface within 3 m?  Hold it.
        if( g_HoldAnimSurfaceGuid == 0 )
        {
            const vector3 Pos = pPlayer->GetPosition();
            for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_ANIM_SURFACE ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
            {
                object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                if( pObj && ( pObj->GetAttrBits() & object::ATTR_ACTOR_RIDEABLE ) &&
                    ( ( pObj->GetPosition() - Pos ).LengthSquared() < 300.0f * 300.0f ) )
                {
                    g_HoldAnimSurfaceGuid = pObj->GetGuid();
                    // what moves it: the parents of the couplers it hangs on, up to 4 levels
                    {
                        guid Child = g_HoldAnimSurfaceGuid;
                        for( s32 k = 0; k < 4; k++ )
                        {
                            guid Parent = coupler::FindParentOf( Child );
                            g_HoldStartMovers[k] = Parent;
                            if( Parent == 0 ) break;
#ifdef A51_LOCAL_COOP
                            object* pParent = g_ObjMgr.GetObjectByGuid( Parent );
                            LocalCoop_Probe( "start: it is moved by %08X (%s)", (unsigned)Parent.GetLow(),
                                             pParent ? pParent->GetTypeDesc().GetTypeName() : "?" );
#endif
                            Child = Parent;
                        }
                    }
#ifdef A51_LOCAL_COOP
                    LocalCoop_Probe( "start: holding moving surface %08X under player %d until everyone stands on it",
                                     (unsigned)g_HoldAnimSurfaceGuid.GetLow(), (int)i );
#endif
                    break;
                }
            }
        }
    }

    s_StartHoldSettled = AllSupported ? ( s_StartHoldSettled + DeltaTime ) : 0.0f;
    if( ( g_HoldAnimSurfaceGuid != 0 ) && ( ( s_StartHoldSettled > 1.0f ) || ( s_StartHoldTime <= 0.0f ) ) )
    {
#ifdef A51_LOCAL_COOP
        for( s32 k = 0; k < 4; k++ )
        {
            object* pMover = g_ObjMgr.GetObjectByGuid( g_HoldStartMovers[k] );
            if( pMover )
                LocalCoop_Probe( "start: also held %08X (%s)", (unsigned)g_HoldStartMovers[k].GetLow(),
                                 pMover->GetTypeDesc().GetTypeName() );
        }
        LocalCoop_Probe( "start: released surface %08X (%s)", (unsigned)g_HoldAnimSurfaceGuid.GetLow(),
                         ( s_StartHoldSettled > 1.0f ) ? "everyone is standing" : "time is up" );
#endif
        g_HoldAnimSurfaceGuid = 0;
        for( s32 k = 0; k < 4; k++ ) g_HoldStartMovers[k] = 0;
        s_StartHoldTime = 0.0f;
    }
    else if( ( g_HoldAnimSurfaceGuid == 0 ) && ( s_StartHoldSettled > 1.0f ) )
    {
        s_StartHoldTime = 0.0f;             // everyone stands: nothing to hold this level
    }
}

void logic_campaign::BeginGame( void )
{
#ifdef A51_LOCAL_COOP
    for( s32 i = 0; i < 32; i++ )
        m_OnlineRespawn[i] = 0.0f;
    m_OnlineRestart = 0.0f;
    RealisticReset();
    if( OnlineCoop_IsActive() )
        coop_world::HostReset();
#endif
    g_HoldAnimSurfaceGuid = 0;
    for( s32 k = 0; k < 4; k++ ) g_HoldStartMovers[k] = 0;
    s_StartHoldTime       = 8.0f;
    s_StartHoldSettled    = 0.0f;

    // Level Select: the level's starting weapons a few seconds in (see GiveLevelSelectLoadout).
    if( g_StateMgr.LevelSelectLoadoutPending() )
    {
        m_LevelSelectLoadoutTimer = 60.0f;
        m_LevelSelectLoadoutCheck = 3.0f;
    }

    player* pPlayer = NULL;
#ifdef A51_LOCAL_COOP
    vector3 CoopPosition = m_PlayerSpawnPosition;
    radian  CoopPitch    = m_PlayerSpawnPitch;
    radian  CoopYaw      = m_PlayerSpawnYaw;
    s32     CoopZone1    = m_PlayerSpawnZone;
    s32     CoopZone2    = 0;
#endif

    logic_base::BeginGame();

    GameMgr.SetScoreDisplay( SCORE_DISPLAY_NONE );

    //
    // Create the player
    //
    if( m_bSpawnInfoSet )
    {
        g_ObjMgr.CreateObject( "Player", m_PlayerSpawnGuid );
        pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerSpawnGuid );

        ASSERTS( pPlayer, "Unable to create player in logic_campaign::BeginGame()" );

        if( pPlayer )
        {
            // Set this player up.
            pPlayer->Teleport( m_PlayerSpawnPosition,
                               m_PlayerSpawnPitch,
                               m_PlayerSpawnYaw,
                               static_cast<zone_mgr::zone_id>( m_PlayerSpawnZone ),
                               0,
                               PlayerTeleportVelocityPolicy::Clear,
                               FALSE,
                               FALSE );
        }
    }
    else
    {
        // Should always have spawn info setup by here.
        LOG_ERROR( "logic_campagin::BeginGame", "Spawn info not set." );
        LOG_ERROR( "logic_campagin::BeginGame", "Attempting to use a spawn point." );

        // Let's try some trickery to get a player anyway.
        spawn_point* pSpawnPoint = GameMgr.SelectSpawnPoint(1);
        if( pSpawnPoint )
        {
            m_PlayerSpawnGuid = guid_New();
            g_ObjMgr.CreateObject( "Player", m_PlayerSpawnGuid );
            pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerSpawnGuid );

            ASSERTS( pPlayer, "Unable to create player in logic_campaign::BeginGame()" );

            if( pPlayer )
            {
                //  Lookup spawn point info
                vector3 Position;
                radian3 Rotation;
                u16     Zone1;
                u16     Zone2;
                pSpawnPoint->GetSpawnInfo( pPlayer->GetGuid(), Position, Rotation, Zone1, Zone2 );
#ifdef A51_LOCAL_COOP
                CoopPosition = Position;
                CoopPitch    = Rotation.Pitch;
                CoopYaw      = Rotation.Yaw;
                CoopZone1    = Zone1;
                CoopZone2    = Zone2;
#endif

                // Set this player up.
                pPlayer->Teleport( Position,
                                   Rotation.Pitch,
                                   Rotation.Yaw,
                                   static_cast<zone_mgr::zone_id>( Zone1 ),
                                   static_cast<zone_mgr::zone_id>( Zone2 ),
                                   PlayerTeleportVelocityPolicy::Clear,
                                   FALSE,
                                   FALSE );
            }
        }
    }

    pPlayer->OnSpawn();

    // turn off shadows for the player--they're only needed for split-screen
#ifdef A51_LOCAL_COOP
    if( !LocalCoop_IsActive() )
    {
        pPlayer->SetAttrBits( pPlayer->GetAttrBits() & ~object::ATTR_CAST_SHADOWS );
    }

    // Co-op prototype: create the other local player(s) beside the first one.
    m_PlayerGuid[0] = m_PlayerSpawnGuid;
    for( s32 i = 1; i < LOCAL_COOP_MAX_PLAYERS; i++ )
    {
        m_PlayerGuid[i] = NULL_GUID;
    }
    m_ProbeTimer = 0.0f;
    for( s32 i = 0; i < LOCAL_COOP_MAX_PLAYERS; i++ )
    {
        m_CoopCinemaMismatch[i] = 0.0f;
    }

    for( s32 i = 1; i < LocalCoop_PlayerCount(); i++ )
    {
        CreateExtraPlayer( i, CoopPosition, CoopPitch, CoopYaw, CoopZone1, CoopZone2 );
    }
    m_bCoopSession = LocalCoop_IsActive();
    m_CoopJoinWait = 3.0f;      // no joining in the first seconds of a level
    s_pCoopCampaign = this;
#else
    pPlayer->SetAttrBits( pPlayer->GetAttrBits() & ~object::ATTR_CAST_SHADOWS );
#endif

    m_Alive = TRUE;

#ifdef A51_LOCAL_COOP_QA
    m_QaProbeTimer = 0.0f;
    m_QaSinceBegin = 0.0f;
    m_QaFreeTime   = 0.0f;
    m_QaArmed      = FALSE;
    qa_bot_Log( "campaign BeginGame done: players=%d level=%d", (int)LocalCoop_PlayerCount(), (int)g_ActiveConfig.GetLevelID() );
#endif
}

#ifdef A51_LOCAL_COOP

//==============================================================================

//  Online Co-op (stage 1, host side).
//==============================================================================

void logic_campaign::Connect( s32 PlayerIndex )
{
    if( !OnlineCoop_IsActive() || g_NetworkMgr.IsClient() || !IN_RANGE( 0, PlayerIndex, 31 ) )
        return;

    GameMgr.m_Score.Player[PlayerIndex].Team = PlayerIndex;
    GameMgr.m_PlayerBits |= (1 << PlayerIndex);
    m_OnlineRespawn[PlayerIndex] = 0.0f;

    GameMgr.CoopSetPlayerName( PlayerIndex, xfs( "Player %d", (int)PlayerIndex + 1 ) );

    // Two fresh profiles have the same body: give the later player the next free colour.
    s32& Skin = GameMgr.m_Options[PlayerIndex].Skin;
    if( !IN_RANGE( 0, Skin, 15 ) )
        Skin = 0;
    for( s32 Try = 0; Try < 4; Try++ )
    {
        xbool bTaken = FALSE;
        for( s32 i = 0; i < 32; i++ )
            bTaken |= (i != PlayerIndex) && GameMgr.m_Score.Player[i].IsConnected && (GameMgr.m_Options[i].Skin == Skin);
        if( !bTaken )
            break;
        Skin = (Skin & ~3) | ((Skin + 1) & 3);
    }
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online: player %d connects with body %d", (int)PlayerIndex, (int)Skin );
#endif
}

//  A free spot about a metre from the leader with floor under it, or his own spot.
static vector3 OnlineFreeSpotNear( const vector3& Base, radian Yaw, guid Mover )
{
    const vector3 Chest( 0.0f, 90.0f, 0.0f );
    static const f32 s_Offsets[4][2] = { { 0.0f, -90.0f }, { 90.0f, 0.0f }, { -90.0f, 0.0f }, { 0.0f, 90.0f } };

    for( s32 i = 0; i < 4; i++ )
    {
        vector3 Offset( s_Offsets[i][0], 0.0f, s_Offsets[i][1] );
        Offset.RotateY( Yaw );
        const vector3 Spot = Base + Offset;

        g_CollisionMgr.RaySetup( Mover, Base + Chest, Spot + Chest );
        g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER, object::ATTR_LIVING );
        if( g_CollisionMgr.m_nCollisions > 0 )
            continue;

        g_CollisionMgr.RaySetup( Mover, Spot + vector3( 0.0f, 50.0f, 0.0f ), Spot - vector3( 0.0f, 150.0f, 0.0f ) );
        g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER, object::ATTR_LIVING );
        if( g_CollisionMgr.m_nCollisions == 0 )
            continue;

        return Spot;
    }

    return Base;
}

//  Who fell out of the world (a lift that was somewhere else on his PC): half seconds in a row
//  with more than 5 m of drop.
static s32  s_OnlineFall    [32];
static f32  s_OnlineFallY   [32];
static f32  s_OnlineFallTimer = 0.0f;

inven_item OnlineCoop_GiveLevelWeapons( const char* pLevelName, actor& Actor );     // PlayerWeapon.cpp

//  bAlive: he lives and keeps what he has, he only gets another place.
void logic_campaign::OnlineSpawn( s32 PlayerIndex, xbool bAlive )
{
    actor* pActor = (actor*)NetObjMgr.GetObjFromSlot( PlayerIndex );
    if( !pActor )
        return;

    // Next to the first living partner (the host for a joining player), else where he is, else
    // the level's start.
    actor* pLeader = NULL;
    for( s32 i = 0; (i < 32) && !pLeader; i++ )
    {
        if( (i == PlayerIndex) || !GameMgr.m_Score.Player[i].IsInGame )
            continue;
        actor* p = (actor*)NetObjMgr.GetObjFromSlot( i );
        if( p && !p->IsDead() && (s_OnlineFall[i] < 2) )
            pLeader = p;
    }

    const xbool bLocal   = g_NetworkMgr.IsLocal( PlayerIndex );
    const xbool bHere    = bLocal && (s_OnlineFall[PlayerIndex] < 2);     // the host with nobody to go to
    s_OnlineFall[PlayerIndex] = 0;
    vector3     Position = pLeader ? OnlineFreeSpotNear( pLeader->GetPosition(), pLeader->GetYaw(), pActor->GetGuid() )
                                   : (bHere ? pActor->GetPosition() : m_PlayerSpawnPosition);
    const radian Yaw     = pLeader ? pLeader->GetYaw() : (bHere ? pActor->GetYaw() : m_PlayerSpawnYaw);
    const s32    Zone1   = pLeader ? (s32)pLeader->GetZone1() : (bHere ? (s32)pActor->GetZone1() : m_PlayerSpawnZone);
    const s32    Zone2   = pLeader ? (s32)pLeader->GetZone2() : (bHere ? (s32)pActor->GetZone2() : 0);

    if( bLocal )
    {
        // the host's own player: he keeps his weapons
        player* pPlayer = (player*)pActor;
        pPlayer->Teleport( Position, R_0, Yaw,
                           static_cast<zone_mgr::zone_id>( Zone1 ),
                           static_cast<zone_mgr::zone_id>( Zone2 ),
                           PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
        if( bAlive )
            return;
        const inven_item Weapon = pPlayer->GetCurrentWeapon2();
        pPlayer->OnSpawn();
        pPlayer->CreateAllWeaponObjects();
        if( Weapon != INVEN_NULL )
            pPlayer->SetNextWeapon2( Weapon, TRUE );
    }
    else
    {
        pActor->Teleport( Position, R_0, Yaw, FALSE, FALSE );
        pActor->SetZone1( (u8)Zone1 );
        pActor->SetZone2( (u8)Zone2 );
        if( bAlive )
        {
            coop_world::PlacePartner( PlayerIndex, Position, Yaw, Zone1, Zone2 );
            return;
        }
        pActor->OnSpawn();

        // the level's starting weapons, as when the host starts it from Level Select
        pActor->ClearInventory2();
        inven_item Equip = OnlineCoop_GiveLevelWeapons( g_ActiveConfig.GetLevelPath(), *pActor );
        // and what the host carries (from the levels before, or from the checkpoint), as in splitscreen
        player* pHost = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[0] );
        if( pHost )
        {
            static const struct { inven_item Weapon, Ammo; f32 Amount; } s_Ammo[] =
            {
                { INVEN_WEAPON_DUAL_EAGLE,   INVEN_AMMO_DESERT_EAGLE, 40.0f  }, { INVEN_WEAPON_DESERT_EAGLE, INVEN_AMMO_DESERT_EAGLE, 40.0f },
                { INVEN_WEAPON_DUAL_SMP,     INVEN_AMMO_SMP,          240.0f }, { INVEN_WEAPON_SMP,          INVEN_AMMO_SMP,          240.0f },
                { INVEN_WEAPON_DUAL_SHT,     INVEN_AMMO_SHOTGUN,      24.0f  }, { INVEN_WEAPON_SHOTGUN,      INVEN_AMMO_SHOTGUN,      24.0f },
                { INVEN_WEAPON_SNIPER_RIFLE, INVEN_AMMO_SNIPER_RIFLE, 15.0f  }, { INVEN_WEAPON_MESON_CANNON, INVEN_AMMO_MESON,        2.0f },
                { INVEN_WEAPON_BBG,          INVEN_NULL,              0.0f   }, { INVEN_WEAPON_MUTATION,     INVEN_NULL,              0.0f },
                { INVEN_WEAPON_SCANNER,      INVEN_NULL,              0.0f   },
            };
            inventory2& His = pActor->GetInventory2();
            inventory2& Own = pHost->GetInventory2();
            for( s32 i = 0; i < (s32)( sizeof(s_Ammo) / sizeof(s_Ammo[0]) ); i++ )
            {
                if( Own.GetAmount( s_Ammo[i].Weapon ) <= 0 )
                    continue;
                His.SetAmount( s_Ammo[i].Weapon, 1.0f );
                if( (s_Ammo[i].Ammo != INVEN_NULL) && (His.GetAmount( s_Ammo[i].Ammo ) < s_Ammo[i].Amount) )
                    His.SetAmount( s_Ammo[i].Ammo, s_Ammo[i].Amount );
            }
            for( s32 i = INVEN_GRENADE_FIRST; i <= INVEN_GRENADE_LAST; i++ )
                if( Own.GetAmount( (inven_item)i ) > His.GetAmount( (inven_item)i ) )
                    His.SetAmount( (inven_item)i, (f32)Own.GetAmount( (inven_item)i ) );
            const inven_item Held = pHost->GetCurrentWeapon2();
            if( IN_RANGE( INVEN_WEAPON_FIRST, Held, INVEN_WEAPON_LAST ) && (Held != INVEN_WEAPON_MUTATION) && (Held != INVEN_WEAPON_SCANNER) )
                Equip = Held;
        }
        pActor->ReloadAllWeapons();
        if( (Equip != INVEN_NULL) && (pActor->GetInventory2().GetAmount( Equip ) > 0) )
            pActor->net_EquipWeapon2( Equip );
    }

    LocalCoop_Probe( "online: player %d in at (%.0f, %.0f, %.0f) local=%d leader=%d", (int)PlayerIndex,
                     Position.GetX(), Position.GetY(), Position.GetZ(), (int)bLocal, pLeader ? 1 : 0 );
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online: player %d in at (%.0f, %.0f, %.0f) local=%d leader=%d", (int)PlayerIndex,
                Position.GetX(), Position.GetY(), Position.GetZ(), (int)bLocal, pLeader ? 1 : 0 );
#endif
}

void logic_campaign::OnlineAdvance( f32 DeltaTime )
{
    coop_world::HostAdvance( DeltaTime );

    if( m_OnlineRestart > 0.0f )
    {
        m_OnlineRestart -= DeltaTime;
        if( m_OnlineRestart <= 0.0f )
        {
            m_OnlineRestart = 0.001f;       // nobody comes back while the level ends
            g_ActiveConfig.SetExitReason( GAME_EXIT_RELOAD_CHECKPOINT );
        }
        return;
    }

    // A partner has caught up with the level; until then its floors were elsewhere for him.
    for( s32 iGone = coop_world::TakePartnerReady(); iGone >= 0; iGone = coop_world::TakePartnerReady() )
    {
        actor* pHost = (actor*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[0] );
        actor* pGone = (actor*)NetObjMgr.GetObjFromSlot( iGone );
        if( pHost && pGone && !pHost->IsDead() && !pGone->IsDead() &&
            ((pHost->GetPosition() - pGone->GetPosition()).LengthSquared() > 300.0f * 300.0f) )
            OnlineSpawn( iGone, TRUE );
    }

    s_OnlineFallTimer += DeltaTime;
    if( s_OnlineFallTimer >= 0.5f )
    {
        const f32 Limit   = 1000.0f * s_OnlineFallTimer;
        s_OnlineFallTimer = 0.0f;
        for( s32 i = 0; i < 32; i++ )
        {
            actor* p = GameMgr.m_Score.Player[i].IsInGame ? (actor*)NetObjMgr.GetObjFromSlot( i ) : NULL;
            if( !p || p->IsDead() )
            {
                s_OnlineFall[i] = 0;
                continue;
            }
            const f32 Y     = p->GetPosition().GetY();
            s_OnlineFall[i] = (s_OnlineFallY[i] - Y > Limit) ? (s_OnlineFall[i] + 1) : 0;
            s_OnlineFallY[i] = Y;
            if( s_OnlineFall[i] >= 5 )
            {
                LocalCoop_Probe( "online: player %d fell out of the level", (int)i );
#ifdef A51_LOCAL_COOP_QA
                qa_bot_Log( "online: player %d fell out of the level", (int)i );
#endif
                OnlineSpawn( i, TRUE );
            }
        }
    }

    for( s32 i = 0; i < 32; i++ )
    {
        if( !GameMgr.m_Score.Player[i].IsInGame )
        {
            m_OnlineRespawn[i] = 0.0f;
            continue;
        }

        actor* pActor = (actor*)NetObjMgr.GetObjFromSlot( i );
        if( m_OnlineRespawn[i] > 0.0f )
        {
            m_OnlineRespawn[i] -= DeltaTime;
            if( m_OnlineRespawn[i] > 0.0f )
                continue;
            m_OnlineRespawn[i] = 0.0f;
            OnlineSpawn( i );
        }
        else if( pActor && pActor->IsDead() )
        {
            OnlineSpawn( i );
        }
    }
}

//  The client side, every frame (GameMgr): the level's start-up scripts run on his PC too and can
//  empty his inventory, so he gets the level's weapons back as the host does.
static f32 s_OnlineClientTime  = 0.0f;
static f32 s_OnlineClientCheck = 3.0f;

void OnlineCoop_ClientBegin( void )
{
    s_OnlineClientTime  = 0.0f;
    s_OnlineClientCheck = 3.0f;
    coop_world::ClientReset();
}

void OnlineCoop_ClientAdvance( f32 DeltaTime )
{
    coop_world::ClientAdvance( DeltaTime );
    s_OnlineClientTime  += DeltaTime;
    s_OnlineClientCheck -= DeltaTime;
    if( (s_OnlineClientTime < 60.0f) && (s_OnlineClientCheck <= 0.0f) )
    {
        s_OnlineClientCheck = 2.0f;
        object* pPlayer = (object*)NetObjMgr.GetObjFromSlot( g_NetworkMgr.GetLocalPlayerSlot( 0 ) );
        if( pPlayer && (pPlayer->GetType() == object::TYPE_PLAYER) )
        {
            const guid Guid = pPlayer->GetGuid();
            GiveLevelSelectLoadout( &Guid, 1 );
        }
    }
}

#ifdef A51_LOCAL_COOP_QA
//------------------------------------------------------------------------------
//  TEST ONLY.  How many players the test waits for (A51_QA_ONLINE_PLAYERS, default 2).
static xbool OnlineCoop_QaAllIn( void )
{
    const char* p    = getenv( "A51_QA_ONLINE_PLAYERS" );
    const s32   Want = p ? atoi( p ) : 2;
    s32         nIn  = 0;
    for( s32 i = 0; i < 32; i++ )
        if( GameMgr.GetScore().Player[i].IsInGame && NetObjMgr.GetObjFromSlot( i ) )
            nIn++;
    return nIn >= Want;
}

//  TEST ONLY.  Both PCs, every frame: once a second where this PC's player is and where he sees
//  his partner, with the machine's clock, so the two logs can be compared.  The client has no
//  campaign logic, so its input script is started here too.
static xbool s_bOnlineQaKill = FALSE;

static void OnlineCoop_QaKill( void )
{
    object* pObj = (object*)NetObjMgr.GetObjFromSlot( g_NetworkMgr.GetLocalPlayerSlot( 0 ) );
    if( !pObj || (pObj->GetType() != object::TYPE_PLAYER) || ((player*)pObj)->IsDead() || ((player*)pObj)->CoopIsDowned() )
        return;
    if( coop_world::QaKill( *(player*)pObj ) )
    {
        s_bOnlineQaKill = FALSE;
        qa_bot_Log( "kill player 0: dying" );
    }
}

static void OnlineCoop_QaClientCommand( const char* pName )
{
    if( pName && coop_world::QaCommand( pName ) )
        return;
    if( pName && (x_strcmp( pName, "kill0" ) == 0) )
    {
        s_bOnlineQaKill = TRUE;     // done as soon as nobody else is down
    }
}

void OnlineCoop_QaAdvance( f32 DeltaTime )
{
    static f32   s_Log   = 0.0f;
    static f32   s_Free  = 0.0f;
    static xbool s_Armed = FALSE;

    const xbool bClient = g_NetworkMgr.IsClient();
    const s32   Me      = g_NetworkMgr.GetLocalPlayerSlot( 0 );
    actor*      pMe     = (actor*)NetObjMgr.GetObjFromSlot( Me );
    s32         Other   = -1;
    actor*      pOther  = NULL;
    for( s32 i = 0; (i < 32) && !pOther; i++ )
    {
        if( g_NetworkMgr.IsLocal( i ) || !GameMgr.GetScore().Player[i].IsInGame )
            continue;
        pOther = (actor*)NetObjMgr.GetObjFromSlot( i );
        Other  = i;
    }

    // The host's script lasts until the client has done his: the two PCs do not run equally fast.
    if( !bClient )
    {
        static xbool s_bHadPartner = FALSE;
        static f32   s_Alone       = 0.0f;
        s_Alone = pOther ? 0.0f : (s_Alone + DeltaTime);
        s_bHadPartner |= (pOther != NULL);
        // A51_QA_ONLINE_ALONE=<seconds>: he waits that long for the partner to come back
        static const char* pAlone = getenv( "A51_QA_ONLINE_ALONE" );
        if( pAlone && s_bHadPartner && (s_Alone > 0.0f) && (s_Alone <= DeltaTime) )
            qa_bot_Log( "online qa: alone" );
        if( s_bHadPartner && (s_Alone > (pAlone ? (f32)atoi( pAlone ) : 5.0f)) )
        {
            s_bHadPartner = FALSE;
            qa_bot_Quit( "the partner has left" );
        }
    }

    // Both scripts start 5 s after both players are in.
    if( bClient )
    {
        const xbool bCinema = pMe && (pMe->GetType() == object::TYPE_PLAYER) && ((player*)pMe)->IsCinemaRunning();
        s_Free = (pMe && pOther && !bCinema && (s_Armed || OnlineCoop_QaAllIn())) ? (s_Free + DeltaTime) : 0.0f;
        if( (!s_Armed || (qa_bot_ScriptMs() < 0)) && (s_Free >= 5.0f) )      // again after a visit to the menus
        {
            s_Armed = TRUE;
            qa_bot_SetCommandHook( OnlineCoop_QaClientCommand );
            qa_bot_Arm( "online client in the level" );
        }
        qa_bot_Tick( DeltaTime );
        if( s_bOnlineQaKill )
            OnlineCoop_QaKill();
    }

    s_Log -= DeltaTime;
    if( s_Log > 0.0f )
        return;
    s_Log = 0.25f;
    static xbool s_bWorld = FALSE;
    s_bWorld = !s_bWorld;
    if( s_bWorld )
        coop_world::QaLog();

    timespec Now;
    timespec_get( &Now, TIME_UTC );
    const s32 Ms = (s32)( (Now.tv_sec % 100000) * 1000 + Now.tv_nsec / 1000000 );
    const vector3 A = pMe    ? pMe->GetPosition()    : vector3( 0, 0, 0 );
    const vector3 B = pOther ? pOther->GetPosition() : vector3( 0, 0, 0 );
    char All[400];
    All[0] = 0;
    for( s32 i = 0; i < 32; i++ )
    {
        actor* p = GameMgr.GetScore().Player[i].IsInGame ? (actor*)NetObjMgr.GetObjFromSlot( i ) : NULL;
        if( !p || (x_strlen( All ) > 330) )
            continue;
        const vector3 P = p->GetPosition();
        x_strcat( All, xfs( " %d:%.0f,%.0f,%.0f:%d:%d", (int)i, P.GetX(), P.GetY(), P.GetZ(), (int)p->IsDead(), (int)coop_world::IsDown( p ) ) );
    }
    char Mine[24];
    Mine[0] = 0;
    for( s32 i = 0; i < MIN( g_NetworkMgr.GetLocalPlayerCount(), 4 ); i++ )
        x_strcat( Mine, xfs( "%s%d", i ? "," : "", (int)g_NetworkMgr.GetLocalPlayerSlot( i ) ) );
    qa_bot_Log( "online probe t=%d role=%s me=%d dead=%d hp=%d weapon=%d pos=%.0f,%.0f,%.0f other=%d dead=%d weapon=%d pos=%.0f,%.0f,%.0f mine=%s all%s",
                (int)Ms, bClient ? "client" : "host",
                pMe ? (int)Me : -1, pMe ? (int)pMe->IsDead() : -1, pMe ? (int)pMe->GetHealth() : -1,
                pMe ? (pMe->GetCurrentWeaponPtr() ? (int)pMe->GetCurrentWeaponPtr()->GetInvenItem() : -1) : -1, A.GetX(), A.GetY(), A.GetZ(),
                pOther ? (int)Other : -1, pOther ? (int)pOther->IsDead() : -1,
                pOther ? (pOther->GetCurrentWeaponPtr() ? (int)pOther->GetCurrentWeaponPtr()->GetInvenItem() : -1) : -1, B.GetX(), B.GetY(), B.GetZ(), Mine, All );
}
#endif

//==============================================================================

guid logic_campaign::GetCampaignPlayerGuid( s32 PlayerIndex ) const
{
    // PlayerIndex is the game's player index; after a drop-out or drop-in it can differ from
    // the local player number, which m_PlayerGuid uses
    const s32 Local = g_NetworkMgr.GetLocalSlot( PlayerIndex );
    if( (Local >= 0) && (Local < LOCAL_COOP_MAX_PLAYERS) && (m_PlayerGuid[Local] != 0) )
    {
        return m_PlayerGuid[Local];
    }
    if( (PlayerIndex >= 0) && (PlayerIndex < LOCAL_COOP_MAX_PLAYERS) )
    {
        return m_PlayerGuid[PlayerIndex];
    }

    return NULL_GUID;
}

//==============================================================================
//  Creates local player number Index (1 or more) next to the first player.
//  World units are centimetres (derived: gravity is 980 and eye height 172.5),
//  so the offsets are one metre.

void logic_campaign::CreateExtraPlayer( s32 Index, const vector3& Position,
                                        radian Pitch, radian Yaw,
                                        s32 Zone1, s32 Zone2 )
{
    ASSERT( (Index > 0) && (Index < LOCAL_COOP_MAX_PLAYERS) );

    guid Guid = guid_New();
    g_ObjMgr.CreateObject( "Player", Guid );
    player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( Guid );

    ASSERTS( pPlayer, "Unable to create extra local player in logic_campaign::CreateExtraPlayer()" );

    if( !pPlayer )
    {
        return;
    }

    m_PlayerGuid[Index] = Guid;

    // One metre from player 1: player 2 to the side (as in the 2-player mod), player 3 to the
    // other side, player 4 behind.
    static const f32 s_Offsets[LOCAL_COOP_MAX_PLAYERS][2] = { { 0.0f, 0.0f }, { 100.0f, 0.0f }, { -100.0f, 0.0f }, { 0.0f, -100.0f } };
    vector3 Offset( s_Offsets[Index][0], 0.0f, s_Offsets[Index][1] );
    Offset.RotateY( Yaw );

    pPlayer->Teleport( Position + Offset,
                       Pitch,
                       Yaw,
                       static_cast<zone_mgr::zone_id>( Zone1 ),
                       static_cast<zone_mgr::zone_id>( Zone2 ),
                       PlayerTeleportVelocityPolicy::Clear,
                       FALSE,
                       FALSE );

    pPlayer->OnSpawn();
}

//==============================================================================
//  Drop-in / drop-out (owner 2026-12-01).  The engine already lets players enter and leave a
//  running game (its online multiplayer): GameMgr.Connect / EnterGame make a player object a
//  local player, ExitGame / Disconnect remove it.  Here the local co-op bookkeeping goes with
//  it: the server's local players, the network manager's and the game config's player count,
//  the co-op count and input map (a51_coop.cfg, so a checkpoint reload or the next level keeps
//  them), the profile slots, and this logic's player list.  Player 1 never leaves.

logic_campaign* logic_campaign::CoopActive( void )
{
    if( OnlineCoop_IsActive() )
        return NULL;                // the players of an online game are chosen in the menu
    return ( s_pCoopCampaign && s_pCoopCampaign->m_bCoopSession ) ? s_pCoopCampaign : NULL;
}

//  The co-op count and each player's input, into a51_coop.cfg and the running game.
static void CoopSaveInputs( s32 Count, const s32* pDevice )
{
    static const char* const s_Keys[LOCAL_COOP_MAX_PLAYERS] = { "input_p1", "input_p2", "input_p3", "input_p4" };
    LocalCoop_SetConfigValue( "players", Count );
    for( s32 i = 0; i < LOCAL_COOP_MAX_PLAYERS; i++ )
        LocalCoop_SetConfigValue( s_Keys[i], (i < Count) ? pDevice[i] : -1 );
    LocalCoop_SetPlayerCount( Count );          // reads the inputs back from the file
    g_ActiveConfig.SetPlayerCount( Count );
}

xbool logic_campaign::CoopDropIn( s32 Device )
{
    const s32 n = LocalCoop_PlayerCount();
    if( !m_bCoopSession || (n < 2) || (n >= LOCAL_COOP_MAX_PLAYERS) || !g_NetworkMgr.IsServer() )
    {
        LocalCoop_Probe( "drop-in refused: session=%d players=%d server=%d", (int)m_bCoopSession, (int)n, (int)g_NetworkMgr.IsServer() );
#ifdef A51_LOCAL_COOP_QA
        qa_bot_Log( "drop-in refused: session=%d players=%d server=%d", (int)m_bCoopSession, (int)n, (int)g_NetworkMgr.IsServer() );
#endif
        return FALSE;
    }

    // next to a living teammate (player 1 first)
    player* pLeader = NULL;
    for( s32 i = 0; (i < n) && !pLeader; i++ )
    {
        player* p = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( p && !p->IsDead() && !p->CoopIsDowned() && !p->InTurret() )
            pLeader = p;
    }
    if( !pLeader )
    {
        LocalCoop_Probe( "drop-in refused: no living teammate to join" );
#ifdef A51_LOCAL_COOP_QA
        qa_bot_Log( "drop-in refused: no living teammate to join" );
#endif
        return FALSE;
    }

    s32 Dev[LOCAL_COOP_MAX_PLAYERS];
    for( s32 i = 0; i < n; i++ )
        Dev[i] = LocalCoop_DeviceForSlot( i );
    Dev[n] = Device;

    // Pad N is player N (owner 2026-12-02): his screen goes where his pad number fits among the
    // others (players 2-4 in pad order; player 1 stays first), not always last.
    s32 At = n;
    for( s32 i = 1; i < n; i++ )
    {
        if( Dev[i] > Device )
        {
            At = i;
            break;
        }
    }
    s32 Final[LOCAL_COOP_MAX_PLAYERS];
    for( s32 i = 0, j = 0; i <= n; i++ )
        Final[i] = (i == At) ? Device : Dev[j++];
    const s32 Number = (Device >= 1) ? (Device + 1) : (LocalCoop_DeviceForSlot( 0 ) + 1);   // his pad's player number

    // the game's player limit is the starting count in a campaign: room for him
    if( GameMgr.GetMaxPlayers() < n + 1 )
        GameMgr.SetMaxPlayers( n + 1 );

    // a game player for him (as an online player joining), then a local one
    const s32 ProfileIndex = g_StateMgr.GetProfileListIndex( 0 );
    const s32 Skin = g_StateMgr.GetActiveProfile( (ProfileIndex >= 0) ? ProfileIndex : 0 ).GetAvatarID();
    s32 Net = -1;
    GameMgr.Connect( Net, -1, (u64)( n + 1 ), xwstring( (const char*)xfs( "Player %d", (int)Number ) ), Skin, FALSE );
    if( Net < 0 )
    {
        LocalCoop_Probe( "drop-in refused: the game had no room (max %d)", (int)GameMgr.GetMaxPlayers() );
#ifdef A51_LOCAL_COOP_QA
        qa_bot_Log( "drop-in refused: the game had no room (max %d)", (int)GameMgr.GetMaxPlayers() );
#endif
        return FALSE;
    }
    if( !g_NetworkMgr.GetServerObject().CoopAddLocalPlayer( Net ) )
    {
        GameMgr.Disconnect( Net );
        LocalCoop_Probe( "drop-in refused: the server has no local player room" );
#ifdef A51_LOCAL_COOP_QA
        qa_bot_Log( "drop-in refused: the server has no local player room" );
#endif
        return FALSE;
    }
    g_NetworkMgr.SetLocalPlayerCount( n + 1 );
    CoopSaveInputs( n + 1, Dev );
    g_StateMgr.CoopProfileSlotAdded( n );

    vector3 Pos = pLeader->GetPosition();
    radian  Pitch, Yaw;
    pLeader->GetEyesPitchYaw( Pitch, Yaw );
    CreateExtraPlayer( n, Pos, Pitch, Yaw, pLeader->GetZone1(), pLeader->GetZone2() );
    m_CoopCinemaMismatch[n] = 0.0f;
    GameMgr.EnterGame( Net );                   // the object becomes local player n

    player* pNew = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[n] );
    if( pNew )
    {
        // the engine gives a joining player an empty inventory: the leader's weapons and ammo
        pNew->GetInventory2() = pLeader->GetInventory2();
        pNew->CreateAllWeaponObjects();
        pNew->SetNextWeapon2( pLeader->GetCurrentWeapon2(), TRUE );
        pNew->CoopMoveNextTo( *pLeader );
    }

    // his screen moves to its place: the players from there on move down one
    if( At < n )
    {
        g_NetworkMgr.GetServerObject().CoopMoveLocalPlayer( n, At );
        const guid Moving = m_PlayerGuid[n];
        for( s32 i = n; i > At; i-- )
        {
            m_PlayerGuid[i]         = m_PlayerGuid[i - 1];
            m_CoopCinemaMismatch[i] = m_CoopCinemaMismatch[i - 1];
        }
        m_PlayerGuid[At]         = Moving;
        m_CoopCinemaMismatch[At] = 0.0f;
        CoopSaveInputs( n + 1, Final );
        for( s32 i = n; i >= At; i-- )
        {
            player* p = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
            if( p )
                p->CoopReslot( i );
        }
    }
    g_StateMgr.CoopApplyInputMap();             // inputs, and each player's profile from his pad
    for( s32 i = 0; i <= n; i++ )
    {
        player* p = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( p )
            p->CoopApplySkin();                 // the body of his own profile
        const s32 NetI = g_NetworkMgr.GetServerObject().GetLocalPlayerSlot( i );
        if( NetI >= 0 )
            GameMgr.CoopSetPlayerName( NetI, xfs( "Player %d", (int)g_StateMgr.CoopPlayerNumber( i ) ) );
    }
    LocalCoop_Probe( "drop-in: player %d joined on device %d (game player %d), now %d players, slot=%d",
                     (int)Number, (int)Device, (int)Net, (int)LocalCoop_PlayerCount(), pNew ? (int)pNew->GetLocalSlot() : -9 );
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "drop-in: player %d joined on device %d (game player %d), now %d players, slot=%d",
                (int)Number, (int)Device, (int)Net, (int)LocalCoop_PlayerCount(), pNew ? (int)pNew->GetLocalSlot() : -9 );
#endif
    return pNew != NULL;
}

xbool logic_campaign::CoopDropOut( s32 Slot )
{
    const s32 n = LocalCoop_PlayerCount();
    // player 1 stays; and at least 2 players (a co-op game does not turn single player)
    if( !m_bCoopSession || (Slot <= 0) || (Slot >= n) || (n <= 2) || !g_NetworkMgr.IsServer() )
        return FALSE;

    player* pGone = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[Slot] );
    if( pGone && pGone->InTurret() )
        pGone->ExitTurret();

    s32 Dev[LOCAL_COOP_MAX_PLAYERS];
    for( s32 i = 0; i < n; i++ )
        Dev[i] = LocalCoop_DeviceForSlot( i );
    for( s32 i = Slot; i < n - 1; i++ )
        Dev[i] = Dev[i + 1];

    const s32 Number = g_StateMgr.CoopPlayerNumber( Slot );
    const s32 Net = g_NetworkMgr.GetServerObject().GetLocalPlayerSlot( Slot );
    GameMgr.ExitGame( Net );                    // destroys his player object
    GameMgr.Disconnect( Net );
    g_NetworkMgr.GetServerObject().CoopRemoveLocalPlayer( Slot );
    g_NetworkMgr.SetLocalPlayerCount( n - 1 );

    for( s32 i = Slot; i < n - 1; i++ )
    {
        m_PlayerGuid[i]         = m_PlayerGuid[i + 1];
        m_CoopCinemaMismatch[i] = m_CoopCinemaMismatch[i + 1];
    }
    m_PlayerGuid[n - 1]         = NULL_GUID;
    m_CoopCinemaMismatch[n - 1] = 0.0f;

    g_StateMgr.CoopProfileSlotRemoved( Slot );
    CoopSaveInputs( n - 1, Dev );
    // the players after him move up one number (their input, skin and controls follow)
    for( s32 i = Slot; i < n - 1; i++ )
    {
        player* p = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( p )
            p->CoopReslot( i );
    }
    g_StateMgr.CoopApplyInputMap();
    for( s32 i = 0; i < n - 1; i++ )
    {
        player* p = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( p )
            p->CoopApplySkin();
    }
    LocalCoop_Probe( "drop-out: player %d left, now %d players", (int)Number, (int)LocalCoop_PlayerCount() );
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "drop-out: player %d left (game player %d), now %d players", (int)Number, (int)Net, (int)LocalCoop_PlayerCount() );
#endif
    return TRUE;
}

//  A controller that plays no one presses START: its player joins (not during a scene, a
//  team death or the first seconds of a level).
void logic_campaign::CoopScanDropIn( f32 DeltaTime )
{
    if( !m_bCoopSession || !m_Alive || OnlineCoop_IsActive() )
        return;
    if( m_CoopJoinWait > 0.0f )
    {
        m_CoopJoinWait -= DeltaTime;
        return;
    }
    const s32 n = LocalCoop_PlayerCount();
    if( (n < 2) || (n >= LOCAL_COOP_MAX_PLAYERS) || g_StateMgr.IsPaused() )
        return;
    for( s32 i = 0; i < n; i++ )
    {
        player* p = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( !p || p->IsCinemaRunning() )
            return;
    }
    const input_snapshot& Snap = g_Input.GetFrameSnapshot();
    const s32 First = LocalCoop_KbmSeparate() ? 1 : 0;      // device 0 is the keyboard then
    for( s32 Device = First; Device < LOCAL_COOP_MAX_PLAYERS; Device++ )
    {
        xbool bUsed = FALSE;
        for( s32 i = 0; i < n; i++ )
            bUsed |= ( LocalCoop_DeviceForSlot( i ) == Device );
        if( bUsed || !g_Input.IsDevicePresent( INPUT_DEVICE_GAMEPAD, Device ) )
            continue;
        if( Snap.WasPressed( INPUT_XBOX_BTN_START, Device ) )
        {
            m_CoopJoinWait = 2.0f;
            CoopDropIn( Device );
            return;
        }
    }
}

//==============================================================================
//  Scripted scenes are copied from player to player when they start or end
//  (player::OnProperty).  A scene that started before player 2 existed (the
//  start of a level) is caught here: if a player's scene state differs from
//  player 1's for half a second, it follows player 1.

void logic_campaign::SyncCoopCinema( f32 DeltaTime )
{
    if( !LocalCoop_IsActive() )
    {
        return;
    }

    player* pLeader = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[0] );
    if( !pLeader || pLeader->IsDead() )
    {
        return;
    }

    for( s32 i = 1; i < LocalCoop_PlayerCount(); i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( !pPlayer || pPlayer->IsDead() )
        {
            m_CoopCinemaMismatch[i] = 0.0f;
            continue;
        }

        if( pPlayer->IsCinemaRunning() != pLeader->IsCinemaRunning() )
        {
            m_CoopCinemaMismatch[i] += DeltaTime;
        }
        else
        {
            m_CoopCinemaMismatch[i] = 0.0f;
        }

        if( m_CoopCinemaMismatch[i] > 0.5f )
        {
            pPlayer->CoopFollowCinema( *pLeader );
            m_CoopCinemaMismatch[i] = 0.0f;
        }
    }
}

//==============================================================================
//  Every two seconds, appends one line per local player to the probe file:
//  which pad it is bound to, where it is and how healthy it is.  Two players
//  moving independently show two position columns changing on their own.

void logic_campaign::WriteProbe( f32 DeltaTime )
{
    if( !LocalCoop_IsActive() )
    {
        return;
    }

    // Once per level start: how full the shared animation-data pool is.  It is only emptied when
    // every anim group is unloaded; the owner's game crashed filling it after many level loads in
    // one session (Now Boarding, Dr. Cray), and levels there also lost their floors.
    {
        static guid s_LastP2 = 0;
        if( ( LocalCoop_PlayerCount() > 1 ) && ( m_PlayerGuid[1] != s_LastP2 ) && ( m_PlayerGuid[1] != 0 ) )
        {
            s_LastP2 = m_PlayerGuid[1];
            s32 nGroups = 0, nPools = 0, nBytes = 0;
            anim_group::DebugPoolStats( nGroups, nPools, nBytes );
#ifdef A51_LOCAL_COOP_QA
            qa_bot_Log( "level %d start: anim groups %d, anim pool %d of 256 blocks, %d KB", (int)g_ActiveConfig.GetLevelID(),
                        (int)nGroups, (int)nPools, (int)( nBytes / 1024 ) );
#endif
            LocalCoop_Probe( "level %d start: anim groups %d, anim pool %d of 256 blocks, %d KB", (int)g_ActiveConfig.GetLevelID(),
                             (int)nGroups, (int)nPools, (int)( nBytes / 1024 ) );

            // Is there a floor under each player?  (The owner fell through every floor after
            // a long session; this shows whether the level's collision is there at all.)
            for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
            {
                player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
                if( !pPlayer )
                    continue;
                const vector3 Top    = pPlayer->GetPosition() + vector3( 0.0f, 100.0f, 0.0f );
                const vector3 Bottom = Top - vector3( 0.0f, 3000.0f, 0.0f );
                g_CollisionMgr.RaySetup( pPlayer->GetGuid(), Top, Bottom );
                g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_COLLIDABLE,
                                                object::ATTR_LIVING | object::ATTR_COLLISION_PERMEABLE );
                if( g_CollisionMgr.m_nCollisions > 0 )
                {
                    const collision_mgr::collision& C = g_CollisionMgr.m_Collisions[0];
                    object* pHit = g_ObjMgr.GetObjectByGuid( C.ObjectHitGuid );
                    LocalCoop_Probe( "level %d start: player %d floor %d cm below (%s)", (int)g_ActiveConfig.GetLevelID(), (int)i,
                                     (int)( C.T * 3000.0f - 100.0f ), pHit ? pHit->GetTypeDesc().GetTypeName() : "static" );
                }
                else
                {
                    LocalCoop_Probe( "level %d start: player %d NO FLOOR within 29 m below", (int)g_ActiveConfig.GetLevelID(), (int)i );
                }
            }
        }
    }

    m_ProbeTimer -= DeltaTime;
    if( m_ProbeTimer > 0.0f )
    {
        return;
    }
    m_ProbeTimer = 2.0f;

    for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );

        if( !pPlayer )
        {
            LocalCoop_Probe( "player %d: not created", i );
            continue;
        }

        const vector3 Pos       = pPlayer->GetPosition();
        const s32     LocalSlot = pPlayer->GetLocalSlot();
        const s32     Pad       = (LocalSlot >= 0) ? g_GameInput.GetPlayerDevice( LocalSlot ) : -1;

        LocalCoop_Probe( "player %d: guid=%08X localslot=%d netslot=%d pad=%d pos=(%d,%d,%d) health=%d",
                         i,
                         (unsigned)m_PlayerGuid[i].GetLow(),
                         (int)LocalSlot,
                         (int)pPlayer->net_GetSlot(),
                         (int)Pad,
                         (int)Pos.GetX(), (int)Pos.GetY(), (int)Pos.GetZ(),
                         (int)pPlayer->GetHealth() );
    }
}

#endif // A51_LOCAL_COOP

#ifdef A51_LOCAL_COOP_QA

//==============================================================================
//  TEST ONLY.  Twice a second of game time, one line per local player goes to
//  a51_qa_bot.log: who it is, which pad drives it, where it stands and looks,
//  what it holds.  The scorer in tools/coop-qa reads these lines, and nothing
//  else of the game, to decide whether the players really act independently.
//  Yaw and pitch are in tenths of a degree.

//  TEST ONLY.  Script commands ("cmd <ms> <name>" in the bot script).
//    scanner   give the scanner the way the first level's script does (the
//              "player inventory" action: AddItemToInventory2 on the first
//              player) and switch every local player to it; the script then
//              fires it with each pad.  The owner's game crashed there (R1
//              with the scanner, 2026-11-24).

static logic_campaign* s_pQaCampaign = NULL;

unsigned g_QaWarpUntilWall = 0;
guid     g_QaWarpPlayer    = 0;

namespace render
{
    extern s32 g_QaFlashSelfSkipped;    // Render/ShadowMapAtlas.cpp: flashlight self-shadow test
    extern s32 g_QaFlashOtherKept;
}

void logic_campaign::QaCommand( const char* pName )
{
    if( !s_pQaCampaign || !pName )
        return;

    if( x_strcmp( pName, "swaptest" ) == 0 )
    {
        // The pause menu's "Controllers" row, twice: swap, then back.
        const xbool Was = LocalCoop_SwapPads();
        g_StateMgr.CoopSetSwapPads( !Was );
        qa_bot_Log( "swaptest flipped: player 0 pad=%d player 1 pad=%d",
                    (int)g_GameInput.GetPlayerDevice( 0 ), (int)g_GameInput.GetPlayerDevice( 1 ) );
        g_StateMgr.CoopSetSwapPads( Was );
        qa_bot_Log( "swaptest restored: player 0 pad=%d player 1 pad=%d",
                    (int)g_GameInput.GetPlayerDevice( 0 ), (int)g_GameInput.GetPlayerDevice( 1 ) );
        return;
    }

    if( (x_strncmp( pName, "down", 4 ) == 0) && (pName[4] >= '1') && (pName[4] <= '3') && (pName[5] == 0) )
    {
        // Player N+1 (down1 = player 2 ... down3 = player 4) takes lethal damage: with another
        // player up, he goes down (revivable) instead of dying.
        const s32 Slot = pName[4] - '0';
        player* pP = (Slot < LOCAL_COOP_MAX_PLAYERS) ? (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[Slot] ) : NULL;
        qa_bot_Log( "down player %d: %s", (int)Slot, pP ? "lethal damage" : "no player" );
        if( pP )
            pP->DebugSuicide();
        return;
    }

    if( (x_strcmp( pName, "mutate1" ) == 0) || (x_strcmp( pName, "unmutate1" ) == 0) )
    {
        // Player 2 alone turns into the mutant (and back): player 1 must stay as
        // he is, nothing global (time, vision) may follow player 2.
        const xbool bMutate = ( pName[0] == 'm' );
        player* p1 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[1] );
        qa_bot_Log( "%s player 1: %s", pName, p1 ? "changing" : "no player" );
        if( p1 )
        {
            if( bMutate )
            {
                p1->AddNewWeapon2( INVEN_WEAPON_MUTATION );
                p1->SetMutagen( 100.0f );
            }
            p1->CoopForceMutation( bMutate );
        }
        return;
    }

    if( x_strcmp( pName, "mutstat" ) == 0 )
    {
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        player* p1 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[1] );
        qa_bot_Log( "mutstat p0=%d p1=%d speed=%d abil0=%d abil1=%d body1=%x",
                    p0 ? (int)p0->IsMutated() : -1, p1 ? (int)p1->IsMutated() : -1,
                    (int)( g_PerceptionMgr.GetGlobalTimeDialation() * 100.0f ),
                    p0 ? (int)p0->CoopMutationAbilities() : -1, p1 ? (int)p1->CoopMutationAbilities() : -1,
                    p1 ? (unsigned)p1->CoopBodyMeshMask() : 0u );
        return;
    }

    if( x_strcmp( pName, "pause" ) == 0 )
    {
        // The pause menu, as a player's Start press opens it; the game resumes
        // by itself after 15 s of wall-clock time (main.cpp).  Screenshots in
        // that time show what both views look like while paused.
        extern unsigned g_QaUnpauseAtWall;
        g_StateMgr.SetPaused( TRUE, 0 );
        g_QaUnpauseAtWall = qa_bot_WallMs() + 15000;
        qa_bot_Log( "pause: on paused=%d", (int)g_StateMgr.IsPaused() );
        return;
    }

    if( ( x_strcmp( pName, "warpfeet" ) == 0 ) || ( x_strcmp( pName, "warpraw" ) == 0 ) )
    {
        // A grav-charge screen warp at player 1's feet for 6 s, drawn in both views.  "warpraw"
        // draws it the old way (camera inside the sphere not skipped) to show the stall.
        extern unsigned g_QaWarpUntilWall;
        extern guid     g_QaWarpPlayer;
        extern xbool    g_RenderWarpKeepInside;
        g_QaWarpPlayer    = s_pQaCampaign->m_PlayerGuid[0];
        g_RenderWarpKeepInside = ( x_strcmp( pName, "warpraw" ) == 0 );
        g_QaWarpUntilWall = qa_bot_WallMs() + 6000;
        qa_bot_Log( "warp feet: on raw=%d", (int)g_RenderWarpKeepInside );
        return;
    }

    // Difficulty test (owner 2026-12-02): "gamediff0/1/2" sets the game's Campaign Difficulty
    // (Easy/Medium/Hard) the way the pause menu's Profile Options does and logs its values;
    // "hurttest" has the nearest enemy hit player 1 with a small generic pain (health restored);
    // "coopdiff0/1/2" sets our Splitscreen Co-op difficulty (Easy/Normal/Hard) like its menu.
    if( (x_strncmp( pName, "gamediff", 8 ) == 0) && (pName[8] >= '0') && (pName[8] <= '2') )
    {
        extern s32 g_Difficulty;
        extern const char* DifficultyText[];
        const s32 d = pName[8] - '0';
        const s32 Idx = g_StateMgr.GetProfileListIndex( 0 );
        g_StateMgr.InitPendingProfile( Idx );
        g_StateMgr.GetPendingProfile().SetDifficultyLevel( (u8)d );
        g_StateMgr.ActivatePendingProfile();
        const char* T = DifficultyText[g_Difficulty];
        f32 v[7];
        const char* const Names[7] = { "GENERIC_Damage", "AmmoAmount", "Weapon_Drop", "Ammo_Drop", "Grenade_Drop", "Inventory_Drop", "PLAYER_Damage" };
        for( s32 i = 0; i < 7; i++ )
        {
            tweak_handle H( xfs( "%s_%s", Names[i], T ) );
            v[i] = H.Exists() ? H.GetF32() : -999.0f;
        }
        qa_bot_Log( "gamediff: set %d now g_Difficulty=%d (%s) profile=%d | GENERIC_Damage=%.1f AmmoAmount=%.1f Weapon_Drop=%.1f Ammo_Drop=%.1f Grenade_Drop=%.1f Inventory_Drop=%.1f PLAYER_Damage=%.1f",
                    (int)d, (int)g_Difficulty, T, (int)g_StateMgr.GetActiveProfile( Idx ).GetDifficultyLevel(),
                    v[0], v[1], v[2], v[3], v[4], v[5], v[6] );
        return;
    }
    if( x_strcmp( pName, "hurttest" ) == 0 )
    {
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        character* pBest = NULL;
        f32 Best = F32_MAX;
        for( s32 t = 0; p0 && ( t < object::TYPE_END_OF_LIST ); t++ )
        {
            for( slot_id Slot = g_ObjMgr.GetFirst( (object::type)t ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
            {
                object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                if( !pObj || !pObj->IsKindOf( character::GetRTTI() ) ) continue;
                character& C = character::GetSafeType( *pObj );
                if( C.GetHealth() <= 0.0f ) continue;
                if( !C.IsEnemyFaction( C.GetFactionForGuid( p0->GetGuid() ) ) ) continue;
                const f32 D = ( pObj->GetPosition() - p0->GetPosition() ).LengthSquared();
                if( D < Best ) { Best = D; pBest = &C; }
            }
        }
        if( !p0 || !pBest ) { qa_bot_Log( "hurttest: no living enemy in this level" ); return; }
        const f32 Before = p0->GetHealth();
        pain Pain;
        Pain.Setup( "GENERIC_1", pBest->GetGuid(), p0->GetPosition() );
        Pain.SetDirectHitGuid( p0->GetGuid() );
        Pain.ApplyToObject( p0 );
        const f32 After = p0->GetHealth();
        p0->ResetHealth( Before );
        qa_bot_Log( "hurttest: %s hit player 1: health %.2f -> %.2f (lost %.2f), restored", pBest->GetTypeDesc().GetTypeName(), Before, After, Before - After );
        return;
    }
    if( (x_strncmp( pName, "coopdiff", 8 ) == 0) && (pName[8] >= '0') && (pName[8] <= '2') )
    {
        const s32 l = pName[8] - '0';
        LocalCoop_SetConfigValue( "enemy_health_percent", LocalCoop_DifficultyPercent( l ) );
        LocalCoop_ReloadRules();
        qa_bot_Log( "coopdiff: %s enemy_health_percent=%.0f for %d players -> %.0f",
                    LocalCoop_DifficultyName( l ), LocalCoop_ReviveRules().EnemyHealthPct, (int)LocalCoop_PlayerCount(),
                    LocalCoop_EnemyHealthPctForPlayers( LocalCoop_PlayerCount() ) );
        return;
    }

    if( x_strcmp( pName, "dmgtest" ) == 0 )
    {
        // Enemy health rule: player 1 hits the nearest living enemy with a small generic pain
        // three times; the "enemy damage:" lines show raw vs taken damage and the health.  An
        // enemy whose state ignores pain right now is passed over for the next nearest; the
        // enemy's health is restored afterwards.
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        guid Tried[8];
        s32  nTried = 0;
        extern guid g_QaDmgTarget;
        for( s32 Attempt = 0; p0 && (Attempt < 8); Attempt++ )
        {
            character* pBest = NULL;
            f32 Best = F32_MAX;
            for( s32 t = 0; t < object::TYPE_END_OF_LIST; t++ )
            {
                for( slot_id Slot = g_ObjMgr.GetFirst( (object::type)t ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
                {
                    object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                    if( !pObj || !pObj->IsKindOf( character::GetRTTI() ) ) continue;
                    character& C = character::GetSafeType( *pObj );
                    if( C.GetHealth() <= 0.0f ) continue;
                    // an enemy of the players (friendly NPCs ignore the players' pain)
                    if( !C.IsEnemyFaction( C.GetFactionForGuid( p0->GetGuid() ) ) ) continue;
                    xbool bTried = FALSE;
                    for( s32 k = 0; k < nTried; k++ ) bTried |= ( Tried[k] == C.GetGuid() );
                    if( bTried ) continue;
                    const f32 D = ( pObj->GetPosition() - p0->GetPosition() ).LengthSquared();
                    if( D < Best ) { Best = D; pBest = &C; }
                }
            }
            if( !pBest )
            {
                qa_bot_Log( "dmgtest: no living enemy in this level%s", nTried ? " that takes pain now" : "" );
                return;
            }
            Tried[nTried++] = pBest->GetGuid();
            g_QaDmgTarget = pBest->GetGuid();
            const f32 Start = pBest->GetHealth();
            for( s32 k = 0; k < 3; k++ )
            {
                const f32 Before = pBest->GetHealth();
                pain Pain;
                Pain.Setup( "GENERIC_1", p0->GetGuid(), pBest->GetPosition() );
                Pain.SetDirectHitGuid( pBest->GetGuid() );
                Pain.ApplyToObject( pBest );
                qa_bot_Log( "dmgtest: %s health %.1f -> %.1f (max %.1f)", pBest->GetTypeDesc().GetTypeName(),
                            Before, pBest->GetHealth(), pBest->GetMaxHealth() );
                if( (k == 0) && (pBest->GetHealth() == Before) )
                    break;                          // ignores pain now: try the next enemy
            }
            g_QaDmgTarget = 0;
            const xbool bTook = (pBest->GetHealth() != Start);
            if( pBest->GetHealth() > 0.0f )
                pBest->ResetHealth( Start );        // the test's hits don't use up the level's enemies
            if( bTook )
                return;
        }
        return;
    }

    // Reload test (owner 2026-11-30, left hand frozen during reloads): every player gets the
    // rifle (two, for the dual rifles), shotgun and pistol; "reloadall" empties each player's
    // clip and starts the reload; "nextgun" goes to the next of the four.
    if( (x_strcmp( pName, "guns" ) == 0) || (x_strcmp( pName, "reloadall" ) == 0) || (x_strcmp( pName, "nextgun" ) == 0) )
    {
        static const inven_item s_Guns[4] = { INVEN_WEAPON_SMP, INVEN_WEAPON_DUAL_SMP, INVEN_WEAPON_SHOTGUN, INVEN_WEAPON_DESERT_EAGLE };
        static s32 s_Gun = 0;
        if( x_strcmp( pName, "nextgun" ) == 0 )
            s_Gun = (s_Gun + 1) % 4;
        s32 nDone = 0;
        for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
        {
            player* p = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[i] );
            if( !p || p->IsDead() )
                continue;
            if( x_strcmp( pName, "reloadall" ) == 0 )
            {
                new_weapon* pWeapon = p->GetCurrentWeaponPtr();
                if( !pWeapon )
                    continue;
                pWeapon->FillAmmo();
                pWeapon->ClearClipAmmo( new_weapon::AMMO_PRIMARY );
                if( pWeapon->CanReload( new_weapon::AMMO_PRIMARY ) )
                {
                    p->QaStartReload();
                    nDone++;
                }
                continue;
            }
            if( x_strcmp( pName, "guns" ) == 0 )
            {
                inventory2& Inv = p->GetInventory2();
                if( Inv.GetAmount( INVEN_WEAPON_SMP ) < 2.0f )
                    Inv.AddAmount( INVEN_WEAPON_SMP, 2.0f - Inv.GetAmount( INVEN_WEAPON_SMP ) );
                if( Inv.GetAmount( INVEN_WEAPON_DUAL_SMP ) < 1.0f )      Inv.AddAmount( INVEN_WEAPON_DUAL_SMP, 1.0f );
                if( Inv.GetAmount( INVEN_WEAPON_SHOTGUN ) < 1.0f )       Inv.AddAmount( INVEN_WEAPON_SHOTGUN, 1.0f );
                if( Inv.GetAmount( INVEN_WEAPON_DESERT_EAGLE ) < 1.0f )  Inv.AddAmount( INVEN_WEAPON_DESERT_EAGLE, 1.0f );
                s_Gun = 0;
            }
            p->SetNextWeapon2( s_Guns[s_Gun], TRUE );
            nDone++;
        }
        qa_bot_Log( "%s: %d players, gun %d", pName, (int)nDone, (int)s_Gun );
        return;
    }

    if( x_strcmp( pName, "turretdump" ) == 0 )
    {
        // The owner's turret (The Last Stand) shows only its guns to the partners: list every
        // turret, what moves it, the turret actions' parts and anchor, and what stands near.
        char D[512];
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_TRIGGER_EX ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            if( !pObj || !pObj->IsKindOf( trigger_ex_object::GetRTTI() ) ) continue;
            trigger_ex_object& T = trigger_ex_object::GetSafeType( *pObj );
            for( s32 e = 0; e < 2; e++ )
            {
                const s32 n = e ? T.GetElseActionCount() : T.GetActionCount();
                for( s32 a = 0; a < n; a++ )
                {
                    actions_ex_base* pA = e ? T.GetElseAction( a ) : T.GetAction( a );
                    if( !pA || ( pA->GetType() != action_man_turret::GetTypeStatic() ) ) continue;
                    guid G[4];
                    ((action_man_turret*)pA)->CoopGetGuids( G[0], G[1], G[2], G[3] );
                    static const char* s_Part[4] = { "turret", "part2", "part3", "anchor" };
                    for( s32 k = 0; k < 4; k++ )
                    {
                        coupler::CoopDescribe( G[k], D, sizeof(D) );
                        qa_bot_Log( "turretdump man %08X %s: %s", (unsigned)pObj->GetGuid().GetLow(), s_Part[k], D );
                    }
                }
            }
        }
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_TURRET ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            if( !pObj || !pObj->IsKindOf( turret::GetRTTI() ) ) continue;
            turret& Tu = turret::GetSafeType( *pObj );
            coupler::CoopDescribe( pObj->GetGuid(), D, sizeof(D) );
            qa_bot_Log( "turretdump turret %s gunner=%08X", D, (unsigned)Tu.GetGunner().GetLow() );
            object* pC = g_ObjMgr.GetObjectByGuid( Tu.GetController() );
            if( pC && pC->IsKindOf( coupler::GetRTTI() ) )
            {
                coupler& C = coupler::GetSafeType( *pC );
                coupler::CoopDescribe( pC->GetGuid(), D, sizeof(D) );
                qa_bot_Log( "turretdump   controller %s", D );
                coupler::CoopDescribe( C.CoopParent(), D, sizeof(D) );
                qa_bot_Log( "turretdump   controller parent %s", D );
                for( s32 c = 0; c < COUPLER_MAX_CHILDREN; c++ )
                {
                    if( C.CoopChild( c ) == 0 ) continue;
                    coupler::CoopDescribe( C.CoopChild( c ), D, sizeof(D) );
                    qa_bot_Log( "turretdump   controller child %s", D );
                }
            }
            // everything (not characters) within 12 m
            const vector3 At = pObj->GetPosition();
            s32 nNear = 0;
            for( s32 t = 0; ( t < object::TYPE_END_OF_LIST ) && ( nNear < 40 ); t++ )
            {
                if( ( t == object::TYPE_TRIGGER_EX ) ) continue;
                for( slot_id S2 = g_ObjMgr.GetFirst( (object::type)t ); ( S2 != SLOT_NULL ) && ( nNear < 40 ); S2 = g_ObjMgr.GetNext( S2 ) )
                {
                    object* pN = g_ObjMgr.GetObjectBySlot( S2 );
                    if( !pN || ( pN == pObj ) || pN->IsKindOf( actor::GetRTTI() ) ) continue;
                    if( ( pN->GetPosition() - At ).LengthSquared() > 1200.0f * 1200.0f ) continue;
                    coupler::CoopDescribe( pN->GetGuid(), D, sizeof(D) );
                    qa_bot_Log( "turretdump   near %s", D );
                    nNear++;
                }
            }
        }
        return;
    }

    if( x_strcmp( pName, "turretcheck" ) == 0 )
    {
        // player 2's turret: the pod, its arm's animation and frame, and player 2 in the pod's space
        player* p = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[ ( LocalCoop_PlayerCount() > 1 ) ? 1 : 0 ] );
        object* pPod = NULL;
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_TURRET ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            const char* pGeom = pObj ? pObj->GetGeomName() : NULL;
            if( pGeom && x_stristr( pGeom, "MANNED" ) && ( coupler::FindParentOf( pObj->GetGuid() ) != 0 ) )
            {
                object* pArm = g_ObjMgr.GetObjectByGuid( coupler::FindParentOf( pObj->GetGuid() ) );
                if( pArm && x_stristr( pArm->GetGeomName(), "RIGHTARM" ) ) { pPod = pObj; break; }
            }
        }
        if( !p || !pPod ) { qa_bot_Log( "turretcheck: no player or pod" ); return; }
        object* pArm = g_ObjMgr.GetObjectByGuid( coupler::FindParentOf( pPod->GetGuid() ) );
        simple_anim_player* pAP = pArm ? pArm->GetSimpleAnimPlayer() : NULL;
        matrix4 W2L = pPod->GetL2W();
        W2L.InvertRT();
        const vector3 P  = p->GetPosition();
        const vector3 LP = W2L.Transform( P );
        const vector3 Pod = pPod->GetPosition();
        vector3 SensorPos( 0.0f, 0.0f, 0.0f );
        radian3 SensorRot( 0.0f, 0.0f, 0.0f );
        if( pPod->IsKindOf( turret::GetRTTI() ) )
            turret::GetSafeType( *pPod ).GetSensorInfo( SensorPos, SensorRot );
        qa_bot_Log( "turretcheck: active=%d sensor=(%.0f %.0f %.0f) sensor yaw=%.0f pitch=%.0f", (int)pPod->IsActive(),
                    SensorPos.GetX(), SensorPos.GetY(), SensorPos.GetZ(), RAD_TO_DEG( SensorRot.Yaw ), RAD_TO_DEG( SensorRot.Pitch ) );
        qa_bot_Log( "turretcheck: in turret=%d pod=(%.0f %.0f %.0f) arm anim=%d frame=%.0f player=(%.0f %.0f %.0f) in pod (%.0f %.0f %.0f)",
                    (int)p->InTurret(), Pod.GetX(), Pod.GetY(), Pod.GetZ(), pAP ? (int)pAP->GetAnimIndex() : -1,
                    pAP ? pAP->GetFrame() : -1.0f, P.GetX(), P.GetY(), P.GetZ(), LP.GetX(), LP.GetY(), LP.GetZ() );
        return;
    }

    if( x_strcmp( pName, "dropin" ) == 0 )
    {
        // drop-in: the first input device no player uses joins (as if its START was pressed)
        const s32 n = LocalCoop_PlayerCount();
        for( s32 Device = LocalCoop_KbmSeparate() ? 1 : 0; Device < LOCAL_COOP_MAX_PLAYERS; Device++ )
        {
            xbool bUsed = FALSE;
            for( s32 i = 0; i < n; i++ )
                bUsed |= ( LocalCoop_DeviceForSlot( i ) == Device );
            if( bUsed ) continue;
            const xbool bOk = s_pQaCampaign->CoopDropIn( Device );
            qa_bot_Log( "dropin: device %d -> %s", (int)Device, bOk ? "joined" : "REFUSED" );
            return;
        }
        qa_bot_Log( "dropin: no free device" );
        return;
    }
    if( x_strcmp( pName, "dropout1" ) == 0 )
    {
        const xbool bOk = s_pQaCampaign->CoopDropOut( 1 );
        qa_bot_Log( "dropout1: %s", bOk ? "left" : "REFUSED" );
        return;
    }
    if( x_strcmp( pName, "dropcheck" ) == 0 )
    {
        // every count of local players agrees, and each player has the number he is listed under
        const s32 Coop   = LocalCoop_PlayerCount();
        const s32 Net    = g_NetworkMgr.GetLocalPlayerCount();
        const s32 Server = g_NetworkMgr.GetServerObject().GetLocalPlayerCount();
        const s32 Config = g_ActiveConfig.GetPlayerCount();
        xbool bOk = (Coop == Net) && (Net == Server) && (Server == Config);
        char Players[256];
        Players[0] = 0;
        player* pLead = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        for( s32 i = 0; i < Coop; i++ )
        {
            player* p = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[i] );
            if( !p || (p->GetLocalSlot() != i) )
                bOk = FALSE;
            // pad N is player N: his profile is his pad's, and players 2-4 are in pad order
            const s32 Prof = g_StateMgr.GetProfileListIndex( i );
            if( (i > 0) && (Prof != g_StateMgr.CoopProfileIndexOfSlot( i )) )
                bOk = FALSE;
            if( (i > 1) && (LocalCoop_DeviceForSlot( i ) < LocalCoop_DeviceForSlot( i - 1 )) )
                bOk = FALSE;
            x_strcat( Players, xfs( " | P%d prof=%d", (int)g_StateMgr.CoopPlayerNumber( i ), (int)Prof ) );
            const f32 Dist = ( p && pLead ) ? ( p->GetPosition() - pLead->GetPosition() ).Length() / 100.0f : -1.0f;
            x_strcat( Players, xfs( " | p%d slot=%d dev=%d pad=%d dead=%d %.1fm", (int)( i + 1 ), p ? (int)p->GetLocalSlot() : -9,
                                    (int)LocalCoop_DeviceForSlot( i ), (int)g_GameInput.GetPlayerDevice( i ),
                                    p ? (int)p->IsDead() : -1, Dist ) );
        }
        qa_bot_Log( "dropcheck: %s coop=%d net=%d server=%d config=%d%s", bOk ? "consistent" : "MISMATCH",
                    (int)Coop, (int)Net, (int)Server, (int)Config, Players );
        return;
    }

    if( x_strcmp( pName, "ctltest" ) == 0 )
    {
        // control settings per input device (owner 2026-12-01): edit PAD 2's set as if PAD 2
        // opened the menu, then ALL, then swap players 1 and 2's devices
        #define QA_SENS( s ) ( (int)g_StateMgr.CoopControlsProfile( s ).GetSensitivity( profile_control_device::Gamepad, profile_control_axis::X ) )
        const s32 Real0 = (s32)g_StateMgr.GetActiveProfile( g_StateMgr.GetProfileListIndex( 0 ) ).GetSensitivity( profile_control_device::Gamepad, profile_control_axis::X );
        qa_bot_Log( "ctltest: start p1=%d p2=%d real profile p1=%d", QA_SENS( 0 ), QA_SENS( 1 ), (int)Real0 );
        const s32 Dev2 = LocalCoop_DeviceForSlot( 1 );
        g_StateMgr.SetActiveControllerID( Dev2 );
        g_StateMgr.CoopCtlBeginEdit();
        qa_bot_Log( "ctltest: %s", g_StateMgr.CoopCtlTargetText() );
        player_profile Original = g_StateMgr.GetPendingProfile();
        Original.Checksum();
        player_profile Page = Original;
        Page.SetSensitivity( profile_control_device::Gamepad, profile_control_axis::X, 150 );
        g_StateMgr.CoopCtlCommitPage( Page, Original );
        qa_bot_Log( "ctltest: PAD set 150 -> p1=%d p2=%d page changed=%d", QA_SENS( 0 ), QA_SENS( 1 ), (int)Page.HasChanged() );
        // ALL: every device to 120
        for( s32 k = 0; k < 6; k++ )
        {
            g_StateMgr.CoopCtlCycle( 1 );
            if( x_stristr( g_StateMgr.CoopCtlTargetText(), "ALL" ) ) break;
        }
        qa_bot_Log( "ctltest: %s", g_StateMgr.CoopCtlTargetText() );
        Original = g_StateMgr.GetPendingProfile();
        Original.Checksum();
        Page = Original;
        Page.SetSensitivity( profile_control_device::Gamepad, profile_control_axis::X, 120 );
        g_StateMgr.CoopCtlCommitPage( Page, Original );
        qa_bot_Log( "ctltest: ALL 120 -> p1=%d p2=%d p3=%d p4=%d", QA_SENS( 0 ), QA_SENS( 1 ), QA_SENS( 2 ), QA_SENS( 3 ) );
        // back to PAD 2 = 150, then swap players 1 and 2: the 150 goes with PAD 2 to player 1
        for( s32 k = 0; k < 6; k++ )
        {
            g_StateMgr.CoopCtlCycle( 1 );
            if( g_StateMgr.CoopCtlTargetText()[0] && x_stristr( g_StateMgr.CoopCtlTargetText(), "Player 2" ) ) break;
        }
        Original = g_StateMgr.GetPendingProfile();
        Original.Checksum();
        Page = Original;
        Page.SetSensitivity( profile_control_device::Gamepad, profile_control_axis::X, 150 );
        g_StateMgr.CoopCtlCommitPage( Page, Original );
        g_StateMgr.CoopCtlEndEdit();
        const s32 Keep0 = LocalCoop_InputMap()[0], Keep1 = LocalCoop_InputMap()[1];
        LocalCoop_InputMap()[0] = LocalCoop_DeviceForSlot( 1 );
        LocalCoop_InputMap()[1] = ( Keep0 >= 0 ) ? Keep0 : 0;
        g_StateMgr.CoopApplyInputMap();
        qa_bot_Log( "ctltest: swapped -> p1=%d p2=%d", QA_SENS( 0 ), QA_SENS( 1 ) );
        LocalCoop_InputMap()[0] = Keep0;
        LocalCoop_InputMap()[1] = Keep1;
        g_StateMgr.CoopApplyInputMap();
        const s32 RealAfter = (s32)g_StateMgr.GetActiveProfile( g_StateMgr.GetProfileListIndex( 0 ) ).GetSensitivity( profile_control_device::Gamepad, profile_control_axis::X );
        qa_bot_Log( "ctltest: back -> p1=%d p2=%d real profile p1=%d (was %d)", QA_SENS( 0 ), QA_SENS( 1 ), (int)RealAfter, (int)Real0 );
        // the chosen device stays when the Controls page opens again (back from Mouse/Gamepad)
        g_StateMgr.CoopCtlBeginEdit();
        g_StateMgr.CoopCtlCycle( 1 );
        g_StateMgr.CoopCtlCycle( 1 );
        char Chosen[64];
        x_strcpy( Chosen, g_StateMgr.CoopCtlTargetText() );
        g_StateMgr.CoopCtlBeginEdit();
        qa_bot_Log( "ctltest: reopen kept=%d (%s -> %s)", (int)( x_strcmp( Chosen, g_StateMgr.CoopCtlTargetText() ) == 0 ),
                    Chosen, g_StateMgr.CoopCtlTargetText() );
        g_StateMgr.CoopCtlEndEdit();
        #undef QA_SENS
        return;
    }

    if( ( x_strcmp( pName, "flashon" ) == 0 ) || ( x_strcmp( pName, "flashcheck" ) == 0 ) )
    {
        // player 2's flashlight next to player 1: player 2 must not shadow his own flashlight,
        // player 1 still must (owner 2026-12-01)
        player* p1 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        player* p2 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[ ( LocalCoop_PlayerCount() > 1 ) ? 1 : 0 ] );
        if( !p1 || !p2 ) return;
        if( x_strcmp( pName, "flashon" ) == 0 )
        {
            // player 1 stands 2 m in front of player 2, in his light
            radian Pitch, Yaw;
            p2->GetEyesPitchYaw( Pitch, Yaw );
            vector3 Ahead( 0.0f, 0.0f, 200.0f );
            Ahead.RotateY( Yaw );
            p1->Teleport( p2->GetPosition() + Ahead, (zone_mgr::zone_id)p2->GetZone1(), (zone_mgr::zone_id)p2->GetZone2(),
                          PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
            p2->SetFlashlightActive( TRUE );
            render::g_QaFlashSelfSkipped = 0;
            render::g_QaFlashOtherKept   = 0;
            qa_bot_Log( "flashon: player 2 flashlight on=%d", (int)p2->IsFlashlightOn() );
            return;
        }
        qa_bot_Log( "flashcheck: on=%d self skipped=%d other players kept=%d", (int)p2->IsFlashlightOn(),
                    (int)render::g_QaFlashSelfSkipped, (int)render::g_QaFlashOtherKept );
        return;
    }

    if( x_strcmp( pName, "turretyaw" ) == 0 )
    {
        // player 2 looks 40 degrees to the side and 10 down (the turret should turn with him)
        player* p = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[ ( LocalCoop_PlayerCount() > 1 ) ? 1 : 0 ] );
        if( !p ) return;
        radian Pitch, Yaw;
        p->GetEyesPitchYaw( Pitch, Yaw );
        p->SetYaw( Yaw + DEG_TO_RAD( 40.0f ) );
        p->SetPitch( Pitch + DEG_TO_RAD( 10.0f ) );
        qa_bot_Log( "turretyaw: from yaw %.0f pitch %.0f", RAD_TO_DEG( Yaw ), RAD_TO_DEG( Pitch ) );
        return;
    }

    if( ( x_strcmp( pName, "manturret" ) == 0 ) || ( x_strcmp( pName, "leaveturret" ) == 0 ) )
    {
        // player 2 mans the first turret of the level (or leaves it), as the turret trigger does
        player* p = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[ ( LocalCoop_PlayerCount() > 1 ) ? 1 : 0 ] );
        if( !p ) { qa_bot_Log( "%s: no player", pName ); return; }
        if( x_strcmp( pName, "leaveturret" ) == 0 )
        {
            p->ExitTurret();
            const vector3 P = p->GetPosition();
            qa_bot_Log( "leaveturret: in turret=%d at (%.0f %.0f %.0f)", (int)p->InTurret(), P.GetX(), P.GetY(), P.GetZ() );
            return;
        }
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_TRIGGER_EX ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
            if( !pObj || !pObj->IsKindOf( trigger_ex_object::GetRTTI() ) ) continue;
            trigger_ex_object& T = trigger_ex_object::GetSafeType( *pObj );
            for( s32 a = 0; a < T.GetActionCount(); a++ )
            {
                actions_ex_base* pA = T.GetAction( a );
                if( !pA || ( pA->GetType() != action_man_turret::GetTypeStatic() ) ) continue;
                guid G[4], B[4];
                for( s32 k = 0; k < 4; k++ ) B[k] = guid( 0 );
                ((action_man_turret*)pA)->CoopGetGuids( G[0], G[1], G[2], G[3] );
                object* pT = g_ObjMgr.GetObjectByGuid( G[0] );
                if( pT && pT->IsKindOf( turret::GetRTTI() ) )
                    turret::GetSafeType( *pT ).GetMannedBoundaryGuids( B[0], B[1], B[2], B[3] );
                p->ManTurret( G[0], G[1], G[2], G[3], B[0], B[1], B[2], B[3] );
                const vector3 P = p->GetPosition();
                qa_bot_Log( "manturret: in turret=%d at (%.0f %.0f %.0f)", (int)p->InTurret(), P.GetX(), P.GetY(), P.GetZ() );
                char D[512];
                for( s32 k = 0; k < 3; k++ )
                {
                    coupler::CoopDescribe( G[k], D, sizeof(D) );
                    qa_bot_Log( "manturret:   %s", D );
                }
                return;
            }
        }
        qa_bot_Log( "manturret: no turret in this level" );
        return;
    }

    if( x_strcmp( pName, "killnear" ) == 0 )
    {
        // Every living enemy within 60 m of a player dies (clears a room for a script trace).
        s32 nKilled = 0;
        for( s32 t = 0; t < object::TYPE_END_OF_LIST; t++ )
        {
            for( slot_id Slot = g_ObjMgr.GetFirst( (object::type)t ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
            {
                object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                if( !pObj || !pObj->IsKindOf( character::GetRTTI() ) ) continue;
                character& C = character::GetSafeType( *pObj );
                if( C.GetHealth() <= 0.0f ) continue;
                xbool bNear = FALSE, bEnemy = FALSE;
                for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
                {
                    player* p = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[i] );
                    if( !p ) continue;
                    bEnemy |= C.IsEnemyFaction( C.GetFactionForGuid( p->GetGuid() ) );
                    bNear  |= ( pObj->GetPosition() - p->GetPosition() ).LengthSquared() < 6000.0f * 6000.0f;
                }
                if( !bNear || !bEnemy ) continue;
                if( nKilled < 3 )
                    qa_bot_Log( "killnear: kills %08X %s", (unsigned)pObj->GetGuid().GetLow(), pObj->GetTypeDesc().GetTypeName() );
                C.KillMe();
                nKilled++;
            }
        }
        qa_bot_Log( "killnear: %d enemies killed", (int)nKilled );
        return;
    }

    if( x_strcmp( pName, "geominfo" ) == 0 )
    {
        // The owner's hazmat players look brighter than the hazmat NPCs and have no visor:
        // list the skin geometry of player 1 and of the nearest NPC (meshes, virtual meshes
        // and the mask in use, virtual textures, materials) to compare them.
        object* pTargets[2] = { g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] ), NULL };
        {
            f32 Best = F32_MAX;
            const vector3 P0 = pTargets[0] ? pTargets[0]->GetPosition() : vector3( 0, 0, 0 );
            for( s32 t = 0; t < object::TYPE_END_OF_LIST; t++ )
            {
                for( slot_id Slot = g_ObjMgr.GetFirst( (object::type)t ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
                {
                    object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                    if( !pObj || !pObj->IsKindOf( actor::GetRTTI() ) || pObj->IsKindOf( player::GetRTTI() ) )
                        continue;
                    const f32 D = ( pObj->GetPosition() - P0 ).LengthSquared();
                    if( D < Best ) { Best = D; pTargets[1] = pObj; }
                }
            }
        }
        for( s32 k = 0; k < 2; k++ )
        {
            if( !pTargets[k] ) { qa_bot_Log( "geominfo %d: none", k ); continue; }
            actor&     A  = actor::GetSafeType( *pTargets[k] );
            skin_inst& SI = A.GetSkinInst();
            skin_geom* pG = SI.GetSkinGeom();
            qa_bot_Log( "geominfo %d: %s geom=%s mask=%08X", k, pTargets[k]->GetTypeDesc().GetTypeName(),
                        SI.GetSkinGeomName() ? SI.GetSkinGeomName() : "?", (unsigned)SI.GetVMeshMask().VMeshMask );
            if( !pG ) continue;
            for( s32 i = 0; i < pG->m_nMeshes; i++ )
            {
                const geom::mesh& M = pG->m_pMesh[i];
                qa_bot_Log( "geominfo %d: mesh %d %s", k, (int)i, pG->GetMeshName( i ) );
                for( s32 j = 0; j < M.nSubMeshes; j++ )
                {
                    const s32 iMat = pG->m_pSubMesh[ M.iSubMesh + j ].iMaterial;
                    if( ( iMat < 0 ) || ( iMat >= pG->m_nMaterials ) ) continue;
                    const geom::material& Mat = pG->m_pMaterial[iMat];
                    const char* pTex = ( Mat.nTextures > 0 )
                                     ? &pG->m_pStringData[ pG->m_pTexture[ Mat.iTexture ].FileNameOffset ] : "-";
                    qa_bot_Log( "geominfo %d:   submesh %d material %d type %d flags %04X tex %s", k, (int)j, (int)iMat,
                                (int)Mat.Type, (unsigned)Mat.Flags, pTex );
                }
            }
            for( s32 i = 0; i < pG->m_nVirtualMeshes; i++ )
                qa_bot_Log( "geominfo %d: vmesh %d %s", k, (int)i, pG->GetVMeshName( i ) );
            for( s32 i = 0; i < pG->m_nVirtualTextures; i++ )
                qa_bot_Log( "geominfo %d: vtexture %d %s materials=%08X", k, (int)i,
                            &pG->m_pStringData[ pG->m_pVirtualTextures[i].NameOffset ], (unsigned)pG->m_pVirtualTextures[i].MaterialMask );
            qa_bot_Log( "geominfo %d: %d materials", k, (int)pG->m_nMaterials );
        }
        return;
    }

    if( x_strcmp( pName, "tomenu" ) == 0 )
    {
        // Quit to the main menu the way the pause menu's Quit does; the bot then presses A
        // through the menus again and the next level of A51_QA_LEVEL_ID starts.
        qa_bot_Log( "to menu" );
        qa_bot_Disarm( "quit to the main menu" );
        g_ActiveConfig.SetExitReason( GAME_EXIT_PLAYER_QUIT );
        return;
    }

    if( x_strcmp( pName, "warpmark" ) == 0 )
    {
        qa_bot_Log( "warp mark: the trigger is pulled" );
        return;
    }

    if( x_strcmp( pName, "bbg0" ) == 0 )
    {
        // Player 1 takes the blue gun whose shot warps the screen (the owner's
        // views froze when it was fired, 2026-11-25).
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        qa_bot_Log( "bbg player 0: %s", p0 ? "switching" : "no player" );
        if( p0 )
        {
            p0->AddNewWeapon2( INVEN_WEAPON_BBG );
            new_weapon* pWeapon = p0->GetWeaponPtr( INVEN_WEAPON_BBG );
            if( pWeapon )
            {
                const s32 PerClip = pWeapon->GetAmmoPerClip( new_weapon::AMMO_PRIMARY );
                pWeapon->SetAmmoState2( new_weapon::AMMO_PRIMARY, PerClip * 4, PerClip );
            }
            p0->SetNextWeapon2( INVEN_WEAPON_BBG, TRUE );
            qa_bot_Log( "bbg player 0: have=%d weapon_object=%d current=%d", (int)p0->GetInventory2().HasItem( INVEN_WEAPON_BBG ),
                        pWeapon ? 1 : 0, (int)p0->GetCurrentWeaponItem() );
        }
        return;
    }

    if( x_strcmp( pName, "pistol1" ) == 0 )
    {
        // Player 2 takes the pistol out (so a shot while downed would show in his rounds).
        player* p1 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[1] );
        qa_bot_Log( "pistol player 1: %s", p1 ? "switching" : "no player" );
        if( p1 )
            p1->SetNextWeapon2( INVEN_WEAPON_DESERT_EAGLE, TRUE );
        return;
    }

    if( x_strcmp( pName, "downstat" ) == 0 )
    {
        // What player 2 holds while downed: shots and grenades must not change.
        player* p1 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[1] );
        if( p1 )
        {
            new_weapon* pWeapon = p1->GetCurrentWeaponPtr();
            const s32 Rounds = pWeapon ? (s32)( pWeapon->GetAmmoCount( new_weapon::AMMO_PRIMARY ) ) : -1;
            qa_bot_Log( "downstat player 1: downed=%d grenades=%d rounds=%d",
                        (int)p1->CoopIsDowned(),
                        (int)p1->GetInventory2().GetAmount( INVEN_GRENADE_FRAG ), (int)Rounds );
        }
        return;
    }

    if( OnlineCoop_IsActive() && coop_world::QaCommand( pName ) )
        return;

    if( x_strcmp( pName, "kill0" ) == 0 )
    {
        // Player 1 dies: shared fate, the level restarts from the checkpoint.
        // The owner's game crashed there once (a cinema still running while the
        // level unloaded, 2026-11-24).
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        qa_bot_Log( "kill player 0: %s", p0 ? "dying" : "no player" );
        if( p0 )
            p0->DebugSuicide();
        return;
    }

    if( x_strcmp( pName, "carryover" ) == 0 )
    {
        // What a level change does with the inventory: store it (from player 1),
        // the new level's players start empty, restore it.  The owner's player 1
        // lost his weapons at a level change (2026-11-24).
        g_StateMgr.BackupPlayerInventory();
        for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
        {
            player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[i] );
            if( pPlayer )
                pPlayer->GetInventory2().Clear();
        }
        g_StateMgr.RestorePlayerInventory();
        for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
        {
            player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[i] );
            if( pPlayer )
                qa_bot_Log( "carryover player %d: scanner=%d pistol=%d",
                            (int)i,
                            (int)pPlayer->GetInventory2().GetAmount( INVEN_WEAPON_SCANNER ),
                            (int)pPlayer->GetInventory2().GetAmount( INVEN_WEAPON_DESERT_EAGLE ) );
        }
        return;
    }

    if( x_strcmp( pName, "scanner" ) == 0 )
    {
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[0] );
        if( p0 )
        {
            p0->AddItemToInventory2( INVEN_WEAPON_SCANNER );
        }

        for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
        {
            player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( s_pQaCampaign->m_PlayerGuid[i] );
            if( !pPlayer )
                continue;

            const s32 Has = (s32)pPlayer->GetInventory2().GetAmount( INVEN_WEAPON_SCANNER );
            pPlayer->SetNextWeapon2( INVEN_WEAPON_SCANNER, TRUE );
            qa_bot_Log( "scanner player %d: in inventory=%d", (int)i, (int)Has );
        }
    }
}

//==============================================================================

void logic_campaign::ArmQaBot( f32 DeltaTime )
{
    if( m_QaArmed )
    {
        return;
    }

    // The script starts once the level has been running for a while and no local
    // player is in a cinematic (the player cannot be steered during one).
    m_QaSinceBegin += DeltaTime;

    xbool Free = TRUE;
    for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( !pPlayer || pPlayer->IsCinemaRunning() )
        {
            Free = FALSE;
        }
    }

    // Online Co-op: only with the partner in the game.
    if( OnlineCoop_IsActive() )
    {
        if( !OnlineCoop_QaAllIn() )
            Free = FALSE;
    }

    m_QaFreeTime = Free ? (m_QaFreeTime + DeltaTime) : 0.0f;

    if( (m_QaSinceBegin >= 5.0f) && (m_QaFreeTime >= 5.0f) )
    {
        m_QaArmed = TRUE;
        s_pQaCampaign = this;
        qa_bot_SetCommandHook( QaCommand );
        qa_bot_Arm( "level running, no cinematic on any local player" );
        QaEquipPlayers();
    }
}

//==============================================================================
//  TEST ONLY.  The first level starts unarmed (the pistol is found later in the
//  level), so the bot could not shoot or reload.  Hand each local player the
//  pistol with a clip that is not full and some spare ammo, through the same calls
//  the game's own pickups use.  The script gives the weapon a few seconds to come up.

void logic_campaign::QaEquipPlayers( void )
{
    // What each player starts the level with (level select gives the level's
    // starting weapons, scanner included).
    for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( pPlayer )
            qa_bot_Log( "loadout player %d: scanner=%d smp=%d pistol=%d", (int)i,
                        (int)pPlayer->GetInventory2().GetAmount( INVEN_WEAPON_SCANNER ),
                        (int)pPlayer->GetInventory2().GetAmount( INVEN_WEAPON_SMP ),
                        (int)pPlayer->GetInventory2().GetAmount( INVEN_WEAPON_DESERT_EAGLE ) );
    }

    for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );
        if( !pPlayer )
        {
            qa_bot_Log( "equip player %d: no player object", (int)i );
            continue;
        }

        pPlayer->AddNewWeapon2( INVEN_WEAPON_DESERT_EAGLE );

        new_weapon* pWeapon = pPlayer->GetWeaponPtr( INVEN_WEAPON_DESERT_EAGLE );
        if( !pWeapon )
        {
            qa_bot_Log( "equip player %d: the pistol object does not exist", (int)i );
            continue;
        }

        const s32 PerClip = pWeapon->GetAmmoPerClip( new_weapon::AMMO_PRIMARY );
        pWeapon->SetAmmoState2( new_weapon::AMMO_PRIMARY, PerClip * 8, (PerClip > 2) ? (PerClip - 2) : PerClip );
        pPlayer->SetNextWeapon2( INVEN_WEAPON_DESERT_EAGLE, TRUE );

        qa_bot_Log( "equip player %d: pistol, %d rounds per clip", (int)i, (int)PerClip );
    }

    // Each local player's profile slot, name and body (player 2 has its own "Splitscreen P2" profile).
    for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
    {
        const s32 Index = g_StateMgr.GetProfileListIndex( i );
        qa_bot_Log( "profile player %d: index=%d name=%s avatar=%d",
                    (int)i, (int)Index,
                    (Index >= 0) ? g_StateMgr.GetActiveProfile( Index ).GetProfileName() : "-",
                    (Index >= 0) ? (int)g_StateMgr.GetActiveProfile( Index ).GetAvatarID() : -1 );
    }

    // Shared items: give player 0 one grenade the way a script does (the
    // "player inventory" trigger action calls AddItemToInventory2 on the first
    // player) and log what both players hold before and after.
    if( LocalCoop_PlayerCount() > 1 )
    {
        player* p0 = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[0] );
        player* p1 = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[1] );
        if( p0 && p1 )
        {
            const s32 Before0 = (s32)p0->GetInventory2().GetAmount( INVEN_GRENADE_FRAG );
            const s32 Before1 = (s32)p1->GetInventory2().GetAmount( INVEN_GRENADE_FRAG );
            p0->AddItemToInventory2( INVEN_GRENADE_FRAG );
            const s32 After0  = (s32)p0->GetInventory2().GetAmount( INVEN_GRENADE_FRAG );
            const s32 After1  = (s32)p1->GetInventory2().GetAmount( INVEN_GRENADE_FRAG );
            qa_bot_Log( "share item=grenade p0 %d->%d p1 %d->%d", (int)Before0, (int)After0, (int)Before1, (int)After1 );
        }
    }
}

//==============================================================================

void logic_campaign::WriteQaProbe( f32 DeltaTime )
{
    m_QaProbeTimer -= DeltaTime;
    if( m_QaProbeTimer > 0.0f )
    {
        return;
    }
    m_QaProbeTimer = 0.5f;

    // Audio: voices in use (a leak would make sounds cut out and finally stop;
    // the owner heard that in a co-op cutscene, not in single player).
    {
        static s32 s_AudioTick = 0;
        if( (s_AudioTick++ % 4) == 0 )
        {
            s32         nUsed = 0, TopCount = 0;
            const char* pTop  = "";
            g_AudioMgr.DebugVoiceStats( nUsed, pTop, TopCount );
            qa_bot_Log( "audio voices=%d top=%s x%d", (int)nUsed, (pTop && pTop[0]) ? pTop : "-", (int)TopCount );
        }
    }

    for( s32 i = 0; i < LocalCoop_PlayerCount(); i++ )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectByGuid( m_PlayerGuid[i] );

        if( !pPlayer )
        {
            qa_bot_Log( "player %d missing", (int)i );
            continue;
        }

        const vector3 Pos       = pPlayer->GetPosition();
        const s32     LocalSlot = pPlayer->GetLocalSlot();
        const s32     Pad       = (LocalSlot >= 0) ? g_GameInput.GetPlayerDevice( LocalSlot ) : -1;

        const char* pWeaponName = "none";
        s32         Ammo        = -1;
        s32         AmmoMax     = -1;
        s32         PerClip     = -1;
        s32         InClip      = -1;

        new_weapon* pWeapon = pPlayer->GetCurrentWeaponPtr();
        if( pWeapon )
        {
            switch( pWeapon->GetType() )                      // short codes as player::GetCurrentWeaponName
            {
            case object::TYPE_WEAPON_DESERT_EAGLE: pWeaponName = "EGL"; break;
            case object::TYPE_WEAPON_SCANNER:      pWeaponName = "SCN"; break;
            case object::TYPE_WEAPON_SMP:          pWeaponName = "SMP"; break;
            case object::TYPE_WEAPON_SHOTGUN:      pWeaponName = "SHT"; break;
            case object::TYPE_WEAPON_GAUSS:        pWeaponName = "BBG"; break;
            default:                               pWeaponName = "other"; break;
            }
            pWeapon->GetAmmoState( new_weapon::AMMO_PRIMARY, Ammo, AmmoMax, PerClip, InClip );
        }

        qa_bot_Log( "player %d guid=%08X slot=%d pad=%d pos=%d,%d,%d yaw=%d pitch=%d hp=%d weapon=%s ammo=%d inclip=%d perclip=%d cinema=%d",
                    (int)i,
                    (unsigned)m_PlayerGuid[i].GetLow(),
                    (int)LocalSlot,
                    (int)Pad,
                    (int)Pos.GetX(), (int)Pos.GetY(), (int)Pos.GetZ(),
                    (int)(RAD_TO_DEG( pPlayer->GetYaw()   ) * 10.0f),
                    (int)(RAD_TO_DEG( pPlayer->GetPitch() ) * 10.0f),
                    (int)pPlayer->GetHealth(),
                    pWeaponName,
                    (int)Ammo, (int)InClip, (int)PerClip,
                    (int)(pPlayer->IsCinemaRunning() ? 1 : 0) );

        // Moving platforms (The Last Exit train): what the player stands on, and the nearest
        // animated surface within 40 m with its position, so a run shows whether the train is
        // there at the start and leaves without him.
        {
            guid Plat = 0;
            if( pPlayer->GetLocoPointer() )
                Plat = pPlayer->GetLocoPointer()->m_Physics.GetMovingPlatformGuid();
            object* pNear = NULL;
            f32     Best  = 4000.0f * 4000.0f;
            for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_ANIM_SURFACE ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
            {
                object* pObj = g_ObjMgr.GetObjectBySlot( Slot );
                if( !pObj ) continue;
                const f32 D = ( pObj->GetPosition() - Pos ).LengthSquared();
                if( D < Best ) { Best = D; pNear = pObj; }
            }
            if( pNear )
            {
                const vector3 NP = pNear->GetPosition();
                const bbox    NB = pNear->GetBBox();
                const u32     A  = pNear->GetAttrBits();
                const s32     Sup = pPlayer->GetLocoPointer() ? (s32)pPlayer->GetLocoPointer()->m_Physics.GetSupportState() : -1;
                qa_bot_Log( "platform %d: on=%08X support=%d nearest=%08X at %d,%d,%d top=%d dist=%d collidable=%d rideable=%d",
                            (int)i, (unsigned)Plat.GetLow(), (int)Sup, (unsigned)pNear->GetGuid().GetLow(),
                            (int)NP.GetX(), (int)NP.GetY(), (int)NP.GetZ(), (int)NB.Max.GetY(), (int)x_sqrt( Best ),
                            ( A & object::ATTR_COLLIDABLE ) ? 1 : 0, ( A & object::ATTR_ACTOR_RIDEABLE ) ? 1 : 0 );
            }
            else
            {
                qa_bot_Log( "platform %d: on=%08X nearest=none", (int)i, (unsigned)Plat.GetLow() );
            }
        }
    }
}

#endif // A51_LOCAL_COOP_QA

//==============================================================================
