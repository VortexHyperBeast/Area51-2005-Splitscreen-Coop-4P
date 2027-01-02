//=========================================================================
//
//  PlayerProperties.cpp
//
//=========================================================================

// GS: This entire system is complete nonsense. 
// Player prop's shouldn't be configurable by level, 
// or at least they should be something like .tweak files. 
// This system needs to be reconsidered.

//=========================================================================
//  INCLUDES
//=========================================================================

#include "Decals/DecalPackage.hpp"
#include "Characters/FloorProperties.hpp"
#include "Objects/Corpse.hpp"
#include "Player.hpp"
#include "Objects/WeaponMutation.hpp"
#include "StateMgr/StateMgr.hpp"
#include "PerceptionMgr/PerceptionMgr.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#ifndef X_EDITOR
#include "NetworkMgr/Game/CoopWorld.hpp"
#include "NetworkMgr/NetworkMgr.hpp"
#endif
#include "NetworkMgr/Game/GameMgr.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#endif
#include "CollisionMgr/CollisionMgr.hpp"
#include "InputMgr/GamePad.hpp"

//=========================================================================
//  IMPLEMENTATION
//=========================================================================

void player::OnEnumProp( prop_enum&  rList )
{
    actor::OnEnumProp       ( rList );
    
    //
    // Player info
    //
    rList.PropEnumHeader     ( "Player", "Player/Mutation information", PROP_TYPE_HEADER );

    rList.PropEnumAngle      ( "Player\\CamFOV",       "This is the Field of View in degrees.", PROP_TYPE_EXPOSE );
    rList.PropEnumRotation   ( "Player\\View Rotation","This rotation sets up the player view on startup. Use the cyan cone as your pointer", 0 );

    rList.PropEnumInt        ( "Player\\LoreDiscoveries", "", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SHOW );
    rList.PropEnumBool       ( "Player\\RenderSkeleton",  "Renders the skeleton of the player. This is use for debugging.", PROP_TYPE_DONT_SAVE_GAME );
    rList.PropEnumBool       ( "Player\\RenderBoneNames", "When the Skeleton is render whether you want to render the name of the bones as well", PROP_TYPE_DONT_SAVE_GAME );
    rList.PropEnumBool       ( "Player\\RenderBBox",      "This allows to turn off and on the BBox of the player.", PROP_TYPE_DONT_SAVE_GAME );

    rList.PropEnumFloat      ( "Player\\ArmPitchModifier+1", "This is a scaler value use to multiply the camera pitch (when>0)so that the arms don't fallow exactly the camera.", PROP_TYPE_DONT_SAVE_GAME );
    rList.PropEnumFloat      ( "Player\\ArmPitchModifier-1", "This is a scaler value use to multiply the camera pitch (when<0)so that the arms don't fallow exactly the camera.", PROP_TYPE_DONT_SAVE_GAME );

    rList.PropEnumBool       ( "Player\\Can Die" , "Determines if the player can die.", PROP_TYPE_DONT_SAVE_GAME | PROP_TYPE_EXPOSE );
    rList.PropEnumBool       ( "Player\\Can Jump" , "Determines if the player can jump.", PROP_TYPE_DONT_SAVE_GAME | PROP_TYPE_EXPOSE );
    rList.PropEnumBool       ( "Player\\Hide Player Arms" , "Do we need to hide the player arms for a special event?.", PROP_TYPE_DONT_SAVE_GAME | PROP_TYPE_EXPOSE );
    rList.PropEnumBool       ( "Player\\Play SwitchTo", "If this is true, this will play the SwitchTo animation after arms re-appear from Hide Player Arms(default is TRUE).", PROP_TYPE_DONT_SAVE_GAME | PROP_TYPE_EXPOSE );
    rList.PropEnumBool       ( "Player\\Using Flashlight", "Indicates if the player is using the flashlight", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SHOW | PROP_TYPE_DONT_SAVE | PROP_TYPE_READ_ONLY );
    rList.PropEnumFloat      ( "Player\\Melee Damage", "This is the damage dished out in one direct melee hit -- not mutation melee", 0 );
    rList.PropEnumFloat      ( "Player\\Melee Force", "This is the force dished out in one direct melee hit -- not mutation melee", 0 );
    rList.PropEnumFloat      ( "Player\\Health", "Player's Health (1-100, 100 = Full Health)", PROP_TYPE_EXPOSE );
    rList.PropEnumFloat      ( "Player\\Mutagen", "Player's Mutagen level (0-100, 100 = Full Mutagen)", PROP_TYPE_EXPOSE );    
    rList.PropEnumBool      ( "Player\\In Mutation Tutorial", "TRUE if we are the mutation tutorial is running, changing mutagen behavior", PROP_TYPE_EXPOSE );
    // Third Person Geometry
    m_SkinInst.OnEnumProp       ( rList );
    rList.PropEnumExternal           ( "RenderInst\\Anim", "Resource\0anim\0", "Resource File", PROP_TYPE_MUST_ENUM | PROP_TYPE_DONT_SAVE_GAME );

    // Skins and animations
    // Enumerate the different strains.
    rList.PropEnumHeader( "Player\\Human Strain", "Properties of the human strain", 0 );
    rList.PropEnumHeader( "Player\\Strain One", "Properties of strain one.", 0 );
    rList.PropEnumHeader( "Player\\Strain Two", "Properties of strain two.", 0 );
    rList.PropEnumHeader( "Player\\Strain Three", "Properties of strain three.", 0 );

//    rList.PropEnumEnum (  "Player\\Current Strain", GetStrainEnum(), "Current strain.", PROP_TYPE_EXPOSE  );

    rList.PropEnumBool (  "Player\\Holster Weapon", "When TRUE, player weapon is hidden, and the user can't cycle or fire", PROP_TYPE_EXPOSE );
    
    // Enumerate the human specific properties
    s32 PathIndex = rList.PushPath( "Player\\Human Strain\\" );
    m_Physics.OnEnumProp( rList );
    m_Skin.OnEnumProp( rList );
    rList.PropEnumExternal( "RenderInst\\AnimFile", "Resource\0anim\0", "Resource Animation File", PROP_TYPE_MUST_ENUM | PROP_TYPE_DONT_SAVE_GAME );
    rList.PropEnumExternal( "Audio Package", "Resource\0audiopkg\0","The audio package associated with human strain.", PROP_TYPE_DONT_SAVE_GAME );
    EnumrateStrainControls( rList );
    rList.PropEnumHeader("Friendly Factions", "Reticle doesn't highlight on friends", 0 );
    s32 ID = rList.PushPath( "Friendly Factions\\" );
    factions_manager::OnEnumFriends( rList );
    rList.PopPath( ID );
    rList.PopPath( PathIndex );

    //  Mutation properties
    rList.PropEnumHeader( "Player\\Mutation", "Properties for mutation behavior", 0 );
    rList.PropEnumBool( "Player\\Mutation\\Is Mutated", "READ ONLY: Indicates if the player is mutated or not.", PROP_TYPE_READ_ONLY | PROP_TYPE_EXPOSE );
    rList.PropEnumBool( "Player\\Mutation\\Can Melee", "TRUE if the player can use the mutant melee attack.", PROP_TYPE_EXPOSE );
    rList.PropEnumBool( "Player\\Mutation\\Can Fire Primary Ammo", "TRUE if the player can use primary mutation ammo.", PROP_TYPE_EXPOSE  );
    rList.PropEnumBool( "Player\\Mutation\\Can Fire Secondary Ammo", "TRUE if the player can use secondary mutation ammo.", PROP_TYPE_EXPOSE  );
    rList.PropEnumBool( "Player\\Mutation\\User Can Toggle Mutation", "TRUE if the user can control mutation through the controller.", PROP_TYPE_EXPOSE );
    rList.PropEnumBool( "Player\\Mutation\\Force To Mutant", "Set to TRUE to force the player to mutate, assuming he has the mutation weapon.", PROP_TYPE_EXPOSE );
    rList.PropEnumBool( "Player\\Mutation\\Force To Human", "Set to TRUE to force the player to become human, assuming he has the mutation weapon.", PROP_TYPE_EXPOSE  );
    rList.PropEnumHeader( "Player\\Cinema", "Properties for cinemas", 0 );
    rList.PropEnumBool  ( "Player\\Cinema\\CinemaOn", "Turns cinema mode and off", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SAVE );
    rList.PropEnumGuid  ( "Player\\Cinema\\CinemaCameraGuid", "This points to the camera that should be the player's view", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SAVE );     
    rList.PropEnumBool  ( "Player\\Cinema\\UseViewCorrection", "Do we correct the view at the end of cinema. Don't use this if you are popping player to position", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SAVE );
    rList.PropEnumGuid  ( "Player\\Cinema\\LookAtTarget", "Object to focus camera on", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SAVE );
    rList.PropEnumFloat ( "Player\\Cinema\\BlendInTime", "How long to blend to desired view", PROP_TYPE_EXPOSE | PROP_TYPE_DONT_SAVE );
}

//=========================================================================

void player::EnumrateStrainControls( prop_enum& List )
{
    List.PropEnumFloat   ( "MaxHealth",    "Maximum health value", 0 );
    List.PropEnumFloat   ( "Proximity Alert Radius", "Radius of Proximity Broadcast which will alert NPC's to player presence.", 0 );

    List.PropEnumHeader  ( "Controls" , "Variables that effect the player's control" , PROP_TYPE_HEADER );
    List.PropEnumFloat   ( "Controls\\MaxFowardVel", "Maximum player movement speed in every horizontal direction", 0 );
    List.PropEnumFloat   ( "Controls\\FowardAccel", "Gamepad acceleration in every horizontal direction", 0 );
    List.PropEnumFloat   ( "Controls\\JumpVelocity", "How fast does the player jump. This is the initial velocity for the jump.", 0 );
    List.PropEnumVector3 ( "Controls\\EyesOffSet",   "This is where the eyes are relative to the top of his head", 0 );
    List.PropEnumFloat   ( "Controls\\Pitch Stick Sensitivity" , "Maximum gamepad pitch rate. Expects a number above zero.", 0 );
    List.PropEnumFloat   ( "Controls\\Yaw Stick Sensitivity" , "Maximum gamepad yaw rate. Expects a number above zero.", 0 );
    List.PropEnumFloat   ( "Controls\\MinWalkSpeed" , "Minimum speed at which the player walks.", 0 );
    List.PropEnumFloat   ( "Controls\\MinRunSpeed" , "Minimum speed at which the player runs.", 0 );
    List.PropEnumFloat   ( "Controls\\Deceleration Multiplier" , "This is how many times faster the player slows down than speeds up.", 0 );
    List.PropEnumFloat   ( "Controls\\Crouch Change Rate" , "This is how fast the player crouches.  10 is a good place to start tweaking.  Lower is slower, higher is faster", 0 );
    List.PropEnumFloat   ( "Controls\\Movement Aim Degradation", "How much aim you are going to lose by movement 0 -> 1", 0 );

    List.PropEnumHeader  ( "Controls\\Stun Properties", "Effects the way this guy is stunned", 0 );
    List.PropEnumAngle   ( "Controls\\Stun Properties\\MaxStunPitchOffset",   "How far does the pitch go?", 0 );
    List.PropEnumAngle   ( "Controls\\Stun Properties\\MaxStunYawOffset",     "How far does the yaw go?", 0 );
    List.PropEnumAngle   ( "Controls\\Stun Properties\\MaxStunRollOffset",    "How far does the roll go?", 0 );
    List.PropEnumFloat   ( "Controls\\Stun Properties\\StunYawChangeSpeed",   "How fast does the yaw change", 0 );
    List.PropEnumFloat   ( "Controls\\Stun Properties\\StunPitchChangeSpeed", "How fast does the yaw change", 0 );
    List.PropEnumFloat   ( "Controls\\Stun Properties\\StunRollChangeSpeed",  "How fast does the yaw change", 0 );
    List.PropEnumFloat   ( "Controls\\Stun Properties\\Stun Time",  "How long does he stay stunned?", 0 );
}

//=========================================================================

xbool player::OnStrainControlProperty( prop_query& I )
{
    if( I.VarFloat( "Proximity Alert Radius", m_StrainControls.m_StrainProximityAlertRadius ) )
    {
        return TRUE;
    }

    if( I.VarFloat( "Controls\\MaxFowardVel", m_StrainControls.m_StrainMaxFowardVelocity ) )
    {
        return TRUE;
    }
    
    // Consume the retired property so existing strain data remains loadable.
    f32 LegacyMaxStrafeVelocity = m_StrainControls.m_StrainMaxFowardVelocity;
    if( I.VarFloat( "Controls\\MaxStrafeVel", LegacyMaxStrafeVelocity ) )
    {
        return TRUE;
    }
    
    if( I.VarFloat( "Controls\\JumpVelocity", m_StrainControls.m_StrainJumpVelocity ) )
    {
        return TRUE;
    }
    
    if( I.VarVector3( "Controls\\EyesOffSet", m_StrainControls.m_StrainEyesOffset ) )
    {
        return TRUE;
    }
    

    if( I.VarFloat( "MaxHealth", m_StrainControls.m_StrainMaxHealth ) )
    {
        return TRUE;
    }

    if( I.VarFloat( "Controls\\FowardAccel" , m_StrainControls.m_fStrainForwardAccel) )
    {
        return TRUE;
    }

    // Consume the retired property so existing strain data remains loadable.
    f32 LegacyStrafeAcceleration = m_StrainControls.m_fStrainForwardAccel;
    if( I.VarFloat( "Controls\\StrafeAccel", LegacyStrafeAcceleration ) )
    {
        return TRUE;
    }


    if( I.VarFloat( "Controls\\Pitch Stick Sensitivity" , m_StrainControls.m_fStrainPitchSensitivity ) )
    {
        return TRUE;
    }

    if( I.VarFloat( "Controls\\Yaw Stick Sensitivity" , m_StrainControls.m_fStrainYawSensitivity ) )
    {
        return TRUE;
    }

    if( I.VarFloat( "Controls\\MinWalkSpeed" , m_StrainControls.m_StrainMinWalkSpeed ) )
    {

        return TRUE;
    }

    if( I.VarFloat  ( "Controls\\MinRunSpeed" , m_StrainControls.m_StrainMinRunSpeed ) )
    {

        return TRUE;
    }

    if( I.VarFloat( "Controls\\Deceleration Multiplier" , m_StrainControls.m_StrainDecelerationFactor ) )
    {
        return TRUE;
    }

    if( I.VarFloat( "Controls\\Crouch Change Rate" , m_StrainControls.m_StrainCrouchChangeRate ) )
    {
        return TRUE;
    }

    if( I.VarFloat( "Controls\\Movement Aim Degradation" , m_StrainControls.m_StrainReticleMovementDegrade, 0.0f, 1.0f ) )
    {
        return TRUE;
    }

    if ( I.VarAngle( "Controls\\Stun Properties\\MaxStunPitchOffset", m_MaxStunPitchOffset ) )
    {
        return TRUE;
    }
    
    if ( I.VarAngle( "Controls\\Stun Properties\\MaxStunYawOffset", m_MaxStunYawOffset ) )
    {
        return TRUE;
    }

    if ( I.VarAngle( "Controls\\Stun Properties\\MaxStunRollOffset", m_MaxStunRollOffset ) )
    {
        return TRUE;
    }
   
    if ( I.VarFloat( "Controls\\Stun Properties\\StunYawChangeSpeed", m_fStunYawChangeSpeed ) )
    {
        return TRUE;
    }

    if ( I.VarFloat( "Controls\\Stun Properties\\StunPitchChangeSpeed", m_fStunPitchChangeSpeed ) )
    {
        return TRUE;
    }

    if ( I.VarFloat( "Controls\\Stun Properties\\StunRollChangeSpeed", m_fStunRollChangeSpeed ) )
    {
        return TRUE;
    }
    
    if ( I.VarFloat( "Controls\\Stun Properties\\Stun Time", m_fMaxStunTime ) )
    {
        return TRUE;
    }
    
    return FALSE;    
}

//=========================================================================

#ifdef A51_LOCAL_COOP

//=========================================================================
//  Local co-op: scripted scenes are shared.  Triggers and cinemas address
//  "the player" (the first player object), so a property that takes control
//  away or changes what the player may do is copied to every other local
//  player, and a player that is put into a scene is first moved next to the
//  player who started it.
//=========================================================================

static xbool s_CoopMirroring = FALSE;

static xbool CoopIsSharedProperty( prop_query& rPropQuery )
{
    return rPropQuery.IsBasePath( "Player\\Cinema" )               ||
           rPropQuery.IsVar     ( "Player\\Can Jump" )             ||
           rPropQuery.IsVar     ( "Player\\Hide Player Arms" )     ||
           rPropQuery.IsVar     ( "Player\\Holster Weapon" )       ||
           rPropQuery.IsVar     ( "Player\\In Mutation Tutorial" ) ||
           rPropQuery.IsVar     ( "Player\\Mutagen" )              ||   // scripted refills: both
           rPropQuery.IsBasePath( "Player\\Mutation" );
}

//  A free spot next to the leader: behind, right, left or in front of him at
//  about a metre, with a clear line from him (nothing that blocks players) and
//  floor under it.  If none is free, the leader's own spot (the bodies then
//  push apart).  The old fixed sideways metre could land outside the level
//  (player 2 fell off the map after a cutscene, 2026-11-24).
static vector3 CoopFreeSpotNear( player& Leader, guid Mover )
{
    const vector3 Base  = Leader.GetPosition();
    const vector3 Chest( 0.0f, 90.0f, 0.0f );
    static const f32 s_Offsets[4][2] = { { 0.0f, -90.0f }, { 90.0f, 0.0f }, { -90.0f, 0.0f }, { 0.0f, 90.0f } };

    for( s32 i = 0; i < 4; i++ )
    {
        vector3 Offset( s_Offsets[i][0], 0.0f, s_Offsets[i][1] );
        Offset.RotateY( Leader.GetYaw() );
        const vector3 Spot = Base + Offset;

        // Clear from the leader to the spot?
        g_CollisionMgr.RaySetup( Mover, Base + Chest, Spot + Chest );
        g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER, object::ATTR_LIVING );
        if( g_CollisionMgr.m_nCollisions > 0 )
            continue;

        // Floor under it (within 1.5 m)?
        g_CollisionMgr.RaySetup( Mover, Spot + vector3( 0.0f, 50.0f, 0.0f ), Spot - vector3( 0.0f, 150.0f, 0.0f ) );
        g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER, object::ATTR_LIVING );
        if( g_CollisionMgr.m_nCollisions == 0 )
            continue;

        return Spot;
    }

    return Base;
}

void player::CoopMoveNextTo( player& Leader )
{
    if( (&Leader == this) || IsDead() )
        return;

    m_CoopFallTime = 0.0f;

    Teleport( CoopFreeSpotNear( Leader, GetGuid() ),
              Leader.m_Pitch,
              Leader.m_Yaw,
              static_cast<zone_mgr::zone_id>( Leader.GetZone1() ),
              static_cast<zone_mgr::zone_id>( Leader.GetZone2() ),
              PlayerTeleportVelocityPolicy::Clear,
              FALSE,
              FALSE );
}

void player::CoopFollowCinema( player& Leader )
{
    if( (&Leader == this) || IsDead() )
        return;

    const xbool WasMirroring = s_CoopMirroring;
    s_CoopMirroring = TRUE;

    const xbool On = Leader.IsCinemaRunning();
    if( On && !IsCinemaRunning() )
    {
        CoopMoveNextTo( Leader );
    }
    else if( !On && IsCinemaRunning() )
    {
        // Scene over: the scene may still move the leader to its end marker this
        // frame, so join him a moment later (CoopUpdate).
        m_CoopFollowGuid  = Leader.GetGuid();
        m_CoopFollowTimer = 0.3f;
    }

    m_CinemaSettings = Leader.m_CinemaSettings;
    m_CinemaController.UpdateSettings( m_CinemaSettings );

    prop_query Query;
    Query.WQueryBool( "Player\\Cinema\\CinemaOn", On );
    OnProperty( Query );

    s_CoopMirroring = WasMirroring;
}

//  Once per frame (co-op): join the partner after a scene, rescue from a fall
//  out of the level, and the "join partner" button (Back / View).
static void CoopDownLog( const char* pFormat, s32 A, f32 B )
{
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( pFormat, (int)A, (double)B );
#endif
    LocalCoop_Probe( pFormat, (int)A, (double)B );
}

xbool player::CoopTryGoDown( void )
{
    if( !(LocalCoop_IsActive() || OnlineCoop_IsActive()) || (m_LocalSlot == -1) || m_CoopDowned || IsCinemaRunning() )
        return FALSE;
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    if( !Rules.bEnabled )
        return FALSE;

#if defined( A51_LOCAL_COOP_QA ) && !defined( X_EDITOR )
    if( OnlineCoop_IsActive() && coop_world::QaShield( *this ) )
    {
        CoopSetHealth( 35.0f );
        return TRUE;
    }
#endif

    // Only while the partner is up: with both players down the checkpoint restarts.
    xbool bPartnerUp = FALSE;
    for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
    {
        player* pOther = (player*)g_ObjMgr.GetObjectBySlot( ID );
        if( pOther && (pOther != this) && (pOther->GetLocalSlot() != -1) &&
            !pOther->IsDead() && !pOther->CoopIsDowned() )
            bPartnerUp = TRUE;
    }
#ifndef X_EDITOR
    if( OnlineCoop_IsActive() && coop_world::AnyoneElseUp( *this ) )
        bPartnerUp = TRUE;
#endif
    if( !bPartnerUp )
        return FALSE;

    m_CoopDowned     = TRUE;
    m_CoopBleedLeft  = Rules.BleedoutSec;
    m_CoopReviveTime = 0.0f;
    m_CoopRevivedThisFrame = FALSE;
    CoopSetHealth( 1.0f );

    // Drop out of zoom, stop any shot, grenade or melee in progress, stop moving.
    new_weapon* pWeapon = GetCurrentWeaponPtr();
    if( pWeapon )
    {
        pWeapon->ReleaseAudio();
        pWeapon->ClearZoom();
    }
    SetAnimState( ANIM_STATE_IDLE );
    m_NextAnimState = ANIM_STATE_UNDEFINED;
    ClearMoveLookInput();
    CoopStartDownedPose();

    CoopDownLog( "coop downed slot=%d bleedout=%.1f", m_LocalSlot, Rules.BleedoutSec );
    return TRUE;
}

// The body the other player sees falls and lies on the floor: the same limp
// body (ragdoll corpse) a killed player leaves in multiplayer.  The avatar has
// no death animation of its own.  The live body is hidden meanwhile (see
// PlayerRender.cpp); revive removes the lying body and shows the live one.
void player::CoopStartDownedPose( void )
{
    xbool bMade = FALSE;
    if( m_pLoco && UsingLoco() && (m_CoopCorpseGuid == NULL_GUID) )
    {
        const guid OldCorpse = m_CorpseGuid;
        corpse* pCorpse = CreateCorpseObject( FALSE );
        if( pCorpse )
        {
            m_CoopCorpseGuid = pCorpse->GetGuid();
            bMade = TRUE;
        }
        m_CorpseGuid = OldCorpse;   // the real death keeps its own corpse
    }
    CoopDownLog( "coop down_pose slot=%d played=%.0f", m_LocalSlot, bMade ? 1.0f : 0.0f );
}

void player::CoopEndDownedPose( void )
{
    if( m_CoopCorpseGuid != NULL_GUID )
    {
        object* pObj = g_ObjMgr.GetObjectByGuid( m_CoopCorpseGuid );
        if( pObj && pObj->IsKindOf( corpse::GetRTTI() ) )
            g_ObjMgr.DestroyObject( m_CoopCorpseGuid );
        m_CoopCorpseGuid = NULL_GUID;
    }
}

void player::CoopClearDowned( void )
{
    if( m_CoopDowned )
        CoopEndDownedPose();
    m_CoopDowned     = FALSE;
    m_CoopBleedLeft  = 0.0f;
    m_CoopReviveTime = 0.0f;
    m_CoopRevivedThisFrame = FALSE;
}

f32 player::CoopReviveProgress( void ) const
{
    if( !m_CoopDowned )
        return 0.0f;
    f32 T = m_CoopReviveTime / LocalCoop_ReviveRules().ReviveSec;
    return (T > 1.0f) ? 1.0f : T;
}

//  Where the downed player's body lies: the limp body can be thrown away by an
//  explosion (owner, 2026-11-25), so revive and the HUD go by the body.
vector3 player::CoopDownSpot( void ) const
{
    if( m_CoopCorpseGuid != NULL_GUID )
    {
        object* pObj = g_ObjMgr.GetObjectByGuid( m_CoopCorpseGuid );
        if( pObj )
            return pObj->GetPosition();
    }
    return GetPosition();
}

void player::CoopRevive( void )
{
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();

    // Stand up where the body lies (on the floor under it), not where he fell.
    const vector3 Body = CoopDownSpot();
    if( (Body - GetPosition()).LengthSquared() > x_sqr( 50.0f ) )
    {
        vector3 Spot = Body;
        g_CollisionMgr.RaySetup( GetGuid(), Body + vector3( 0.0f, 100.0f, 0.0f ), Body - vector3( 0.0f, 300.0f, 0.0f ) );
        g_CollisionMgr.CheckCollisions( object::TYPE_ALL_TYPES, object::ATTR_BLOCKS_PLAYER, object::ATTR_LIVING );
        if( g_CollisionMgr.m_nCollisions > 0 )
        {
            Spot = g_CollisionMgr.m_Collisions[0].Point;
            Teleport( Spot, m_Pitch, m_Yaw,
                      static_cast<zone_mgr::zone_id>( GetZone1() ),
                      static_cast<zone_mgr::zone_id>( GetZone2() ),
                      PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
        }
    }

    CoopClearDowned();
    f32 Health = GetMaxHealth() * Rules.ReviveHealthPct / 100.0f;
    if( Health < 1.0f )
        Health = 1.0f;
    CoopSetHealth( Health );
    CoopDownLog( "coop revived slot=%d health=%.0f", m_LocalSlot, Health );
}

//  In an online game the host keeps two running totals of every player's health, which only grow
//  (actor_health): he changes them, and a joining player starts from zero to take his over.
void player::CoopSetHealth( f32 Health )
{
#ifndef X_EDITOR
    if( OnlineCoop_IsActive() && g_NetworkMgr.IsServer() )
    {
        const f32 Delta = Health - m_Health.GetHealth();
        if( Delta > 0.0f )  m_Health.Add( Delta );
        else                m_Health.Sub( -Delta );
        m_NetDirtyBits |= HEALTH_BIT;
        return;
    }
#endif
    ResetHealth( Health );
}

u8 player::CoopMutationBits( void ) const
{
    return (u8)( (m_bMutationMeleeEnabled         ? 1 : 0) | (m_bPrimaryMutationFireEnabled ? 2 : 0) |
                 (m_bSecondaryMutationFireEnabled ? 4 : 0) | (m_bCanToggleMutation          ? 8 : 0) );
}

void player::CoopSetMutationBits( u8 Bits )
{
    m_bMutationMeleeEnabled         = (Bits & 1) != 0;
    m_bPrimaryMutationFireEnabled   = (Bits & 2) != 0;
    m_bSecondaryMutationFireEnabled = (Bits & 4) != 0;
    m_bCanToggleMutation            = (Bits & 8) != 0;
}

#ifdef A51_LOCAL_COOP_QA
//  Everything here must be the same for all players (coopqa_online.py score_same has the exceptions).
void player::QaStory( char* pLine )
{
    u32 Arms = 0, Items = 0;
    for( s32 i = INVEN_WEAPON_FIRST; i <= INVEN_WEAPON_LAST; i++ )
        Arms  |= m_Inventory2.HasItem( (inven_item)i ) ? (1u << (i - INVEN_WEAPON_FIRST)) : 0;
    for( s32 i = INVEN_GLOVES; i < INVEN_COUNT; i++ )
        Items |= ((i - INVEN_GLOVES < 32) && m_Inventory2.HasItem( (inven_item)i )) ? (1u << (i - INVEN_GLOVES)) : 0;
    x_sprintf( pLine, "up=%d cinema=%d seat=%d mutant=%d body=%x can=%d tutorial=%d arms=%x items=%x maxhp=%d maxmut=%d jump=%d hidearms=%d holster=%d candie=%d held=%d",
               (int)(!IsDead() && !m_CoopDowned), (int)IsCinemaRunning(), (int)m_bInTurret, (int)m_bIsMutated, (unsigned)CoopBodyMeshMask(),
               (int)CoopMutationBits(), (int)m_bInMutationTutorial, (unsigned)Arms, (unsigned)Items, (int)GetMaxHealth(), (int)GetMaxMutagen(),
               (int)m_bCanJump, (int)m_bHidePlayerArms, (int)m_bHolsterWeapon, (int)m_bCanDie, (int)m_CurrentWeaponItem );
}
#endif

void player::CoopBecome( xbool bMutant )
{
    if( bMutant )
    {
        AddNewWeapon2( INVEN_WEAPON_MUTATION );
        if( GetMutagen() < 1.0f )
            SetMutagen( GetMaxMutagen() );
    }
    ForceMutationChange( bMutant );
}

void player::CoopBleedOut( void )
{
    CoopDownLog( "coop bledout slot=%d t=%.1f", m_LocalSlot, 0.0f );
    CoopClearDowned();
    m_Health.Sub( m_Health.GetHealth() + 1.0f, TRUE );
    OnDeath();
#ifndef X_EDITOR
    if( OnlineCoop_IsActive() && g_NetworkMgr.IsClient() )
        net_ReportNetPain( m_NetSlot, m_NetSlot, 0, m_Net.LifeSeq, TRUE, 1000.0f );
    else if( pGameLogic )
        pGameLogic->PlayerDied( m_NetSlot, m_NetSlot, 0 );
#endif
}

void player::CoopUpdate( f32 DeltaTime )
{
    // Camera height while down (eased over half a second).
    {
        const f32 Target = m_CoopDowned ? 1.0f : 0.0f;
        const f32 Step   = DeltaTime * 2.0f;
        if( m_CoopDownBlend < Target )      m_CoopDownBlend = x_min( Target, m_CoopDownBlend + Step );
        else if( m_CoopDownBlend > Target ) m_CoopDownBlend = x_max( Target, m_CoopDownBlend - Step );
    }

    if( !(LocalCoop_IsActive() || OnlineCoop_IsActive()) || (m_LocalSlot == -1) || IsDead() )
    {
        if( m_CoopDowned )
            CoopEndDownedPose();
        m_CoopDowned = FALSE;
        m_CoopDownBlend = 0.0f;
        return;
    }

#ifndef X_EDITOR
    if( m_CoopDowned && OnlineCoop_IsActive() )
    {
        if( !coop_world::AnyoneElseUp( *this ) )
        {
            CoopBleedOut();             // nobody left to come
            return;
        }
        if( coop_world::IsBeingRevived( m_NetSlot ) )
        {
            m_CoopReviveTime      += DeltaTime;
            m_CoopRevivedThisFrame = TRUE;
            if( m_CoopReviveTime >= LocalCoop_ReviveRules().ReviveSec )
            {
                CoopRevive();
                return;
            }
        }
    }
#endif
    // Diagnostic (probe log): the posed spine and leg matrices of HD bodies, a few times per player, to compare the
    // pose on a real PC with the cloud test.  Column vectors, position, and the aim yaw / pitch.
    if( m_CoopHDBody && m_pLoco )
    {
        static f32 s_T[4] = { 0, 0, 0, 0 };
        static s32 s_N[4] = { 0, 0, 0, 0 };
        const s32 Sl = (m_LocalSlot >= 0 && m_LocalSlot < 4) ? m_LocalSlot : 0;
        s_T[Sl] += DeltaTime;
        if( s_T[Sl] >= 6.0f && s_N[Sl] < 12 )
        {
            s_T[Sl] = 0.0f;
            s_N[Sl]++;
            radian Pitch, Yaw;
            GetEyesPitchYaw( Pitch, Yaw );
            static const s32 s_Bones[5] = { 0, 1, 2, 12, 14 };
            for( s32 k = 0; k < 5; k++ )
            {
                const matrix4& M = m_pLoco->m_Player.GetBoneL2W( s_Bones[k] );
                vector3 A, B, C;
                M.GetColumns( A, B, C );
                const vector3 T = M.GetTranslation();
#ifdef A51_LOCAL_COOP_QA
                qa_bot_Log( "COOP-HD-POSE slot %d n %d bone %d yaw %.2f pitch %.2f  x(%.2f %.2f %.2f) y(%.2f %.2f %.2f) z(%.2f %.2f %.2f) pos(%.1f %.1f %.1f)",
                            (int)Sl, (int)s_N[Sl], (int)s_Bones[k], (double)Yaw, (double)Pitch,
                            (double)A.GetX(), (double)A.GetY(), (double)A.GetZ(), (double)B.GetX(), (double)B.GetY(), (double)B.GetZ(),
                            (double)C.GetX(), (double)C.GetY(), (double)C.GetZ(), (double)T.GetX(), (double)T.GetY(), (double)T.GetZ() );
#endif
                LocalCoop_Probe( "COOP-HD-POSE slot %d n %d bone %d yaw %.2f pitch %.2f  x(%.2f %.2f %.2f) y(%.2f %.2f %.2f) z(%.2f %.2f %.2f) pos(%.1f %.1f %.1f)",
                                 (int)Sl, (int)s_N[Sl], (int)s_Bones[k], (double)Yaw, (double)Pitch,
                                 (double)A.GetX(), (double)A.GetY(), (double)A.GetZ(), (double)B.GetX(), (double)B.GetY(), (double)B.GetZ(),
                                 (double)C.GetX(), (double)C.GetY(), (double)C.GetZ(), (double)T.GetX(), (double)T.GetY(), (double)T.GetZ() );
            }
        }
    }

    // Downed: bleed out unless the partner is reviving us.
    if( m_CoopDowned )
    {
        if( !m_CoopRevivedThisFrame )
            m_CoopReviveTime = 0.0f;
        m_CoopRevivedThisFrame = FALSE;
        if( !IsCinemaRunning() && (m_CoopReviveTime <= 0.0f) )
            m_CoopBleedLeft -= DeltaTime;
        if( m_CoopBleedLeft <= 0.0f )
        {
            CoopBleedOut();
            return;
        }
    }

#ifndef X_EDITOR
    if( OnlineCoop_IsActive() )
    {
        CoopOnlineUpdate( DeltaTime );
        return;
    }
#endif

    // The level keeps player 1 a mutant ("One of Them"): so are the others, also after they came back.
    if( (m_LocalSlot > 0) && !m_bIsMutated && !IsCinemaRunning() && !m_bInTurret )
    {
        for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        {
            player* pLeader = (player*)g_ObjMgr.GetObjectBySlot( ID );
            if( pLeader && (pLeader->GetLocalSlot() == 0) && !pLeader->IsDead() && !pLeader->IsCinemaRunning() &&
                pLeader->IsMutated() && !pLeader->m_bCanToggleMutation )
            {
                CoopSetMutationBits( pLeader->CoopMutationBits() );
                CoopBecome( TRUE );
                CoopDownLog( "coop story: player %d becomes the mutant too, now %.0f", m_LocalSlot, m_bIsMutated ? 1.0f : 0.0f );
                break;
            }
        }
    }

    // The other local players (2 to 4 in all):
    //   pLeader   player 1 (the level's own player),
    //   pPartner  who to regroup with: player 1 if this is someone else and player 1 is up,
    //             else the nearest other player who is up, else any other living player,
    //   pDowned   the nearest other player who is down (to revive).
    player* pLeader  = NULL;
    player* pPartner = NULL;
    player* pDowned  = NULL;
    {
        player* pNearestUp = NULL;
        player* pAnyAlive  = NULL;
        f32     BestUp     = F32_MAX;
        f32     BestDown   = F32_MAX;
        slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER );
        while( ID != SLOT_NULL )
        {
            player* pOther = (player*)g_ObjMgr.GetObjectBySlot( ID );
            ID = g_ObjMgr.GetNext( ID );
            if( !pOther || (pOther == this) || (pOther->GetLocalSlot() == -1) || pOther->IsDead() )
                continue;
            if( pOther->GetLocalSlot() == 0 )
                pLeader = pOther;
            if( !pAnyAlive )
                pAnyAlive = pOther;
            const f32 D = (pOther->GetPosition() - GetPosition()).LengthSquared();
            if( pOther->m_CoopDowned ) { if( D < BestDown ) { BestDown = D; pDowned = pOther; } }
            else                       { if( D < BestUp   ) { BestUp   = D; pNearestUp = pOther; } }
        }
        pPartner = (pLeader && !pLeader->m_CoopDowned) ? pLeader : (pNearestUp ? pNearestUp : pAnyAlive);
    }

    // After a scene ended.
    if( m_CoopFollowTimer > 0.0f )
    {
        m_CoopFollowTimer -= DeltaTime;
        if( m_CoopFollowTimer <= 0.0f )
        {
            player* pLeader = (player*)g_ObjMgr.GetObjectByGuid( m_CoopFollowGuid );
            if( pLeader && (pLeader != this) && !pLeader->IsDead() && !pLeader->IsCinemaRunning() && !m_bInTurret )
                CoopMoveNextTo( *pLeader );
            m_CoopFollowTimer = 0.0f;
        }
    }

    // The level's own player (player 1) gets the mutation abilities from the
    // level file and scripts before player 2 exists, so player 2 could mutate
    // but not attack (owner, 2026-11-25).  Player 2 follows player 1's
    // mutation permissions.
    if( pLeader && (m_LocalSlot > 0) )
    {
        m_bMutationMeleeEnabled         = pLeader->m_bMutationMeleeEnabled;
        m_bPrimaryMutationFireEnabled   = pLeader->m_bPrimaryMutationFireEnabled;
        m_bSecondaryMutationFireEnabled = pLeader->m_bSecondaryMutationFireEnabled;
        m_bCanToggleMutation            = pLeader->m_bCanToggleMutation;
    }

    if( !pPartner || IsCinemaRunning() || pPartner->IsCinemaRunning() )
    {
        m_CoopFallTime = 0.0f;
        return;
    }

    // Revive: hold Use beside a downed player (the nearest one).
    if( pDowned && !m_CoopDowned && !pDowned->IsCinemaRunning() )
    {
        const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
        const f32 Range = Rules.ReviveRange;
        // Beside the lying body (an explosion can throw it away) or where he fell.
        const xbool bNear = ((pDowned->CoopDownSpot() - GetPosition()).LengthSquared() < Range * Range) ||
                            ((pDowned->GetPosition()  - GetPosition()).LengthSquared() < Range * Range);
        if( bNear && m_Input.GetState().IsHeld( PlayerAction::Use ) )
        {
            if( pDowned->m_CoopReviveTime <= 0.0f )
                CoopDownLog( "coop revive_start slot=%d left=%.1f", pDowned->m_LocalSlot, pDowned->m_CoopBleedLeft );
            pDowned->m_CoopReviveTime += DeltaTime;
            pDowned->m_CoopRevivedThisFrame = TRUE;
            if( pDowned->m_CoopReviveTime >= Rules.ReviveSec )
                pDowned->CoopRevive();
        }
    }

    // A downed player can't regroup, nor one in a turret (it would take him out of it without
    // the turret's own exit).
    if( m_CoopDowned || m_bInTurret )
    {
        m_CoopFallTime = 0.0f;
        return;
    }

    // Falling far below the partner for a while: out of the level.  Join him.
    const f32 Below = pPartner->GetPosition().GetY() - GetPosition().GetY();
    if( IsAirborn() && (GetVelocity().GetY() < -300.0f) && (Below > 1000.0f) )
    {
        m_CoopFallTime += DeltaTime;
        if( m_CoopFallTime > 1.0f )
            CoopMoveNextTo( *pPartner );
    }
    else
    {
        m_CoopFallTime = 0.0f;
    }

    // Back / View button: join the partner.
    if( (m_ActivePlayerPad >= 0) && (m_ActivePlayerPad < MAX_LOCAL_PLAYERS) )
    {
        const input_action_state& Button = g_GameInput[ m_ActivePlayerPad ].GetFrameLogical( ingame_pad::ACTION_SCOREBOARD );
        if( (Button.GetIsValue() > 0.5f) && (Button.GetWasValue() <= 0.5f) )
            CoopMoveNextTo( *pPartner );
    }
}

//  Online Co-op: the partners are on other PCs (net ghosts here).  Revive one, join one, and come
//  back when falling out of the level.
void player::CoopOnlineUpdate( f32 DeltaTime )
{
#ifndef X_EDITOR
    // Splitscreen on this PC: players 2 to 4 follow player 1 here as they do offline, after a scene
    // and in what the level lets a mutant do.
    if( m_CoopFollowTimer > 0.0f )
    {
        m_CoopFollowTimer -= DeltaTime;
        player* pLeader = (player*)g_ObjMgr.GetObjectByGuid( m_CoopFollowGuid );
        if( (m_CoopFollowTimer <= 0.0f) && pLeader && (pLeader != this) && !pLeader->IsDead() && !pLeader->IsCinemaRunning() && !m_bInTurret )
            CoopMoveNextTo( *pLeader );
    }
    if( m_LocalSlot > 0 )
    {
        for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        {
            player* pLeader = (player*)g_ObjMgr.GetObjectBySlot( ID );
            if( pLeader && (pLeader->GetLocalSlot() == 0) )
                CoopSetMutationBits( pLeader->CoopMutationBits() );
        }
    }

    if( m_CoopDowned || m_bInTurret || IsCinemaRunning() )
    {
        m_CoopFallTime = 0.0f;
        return;
    }

    xbool bUse = m_Input.GetState().IsHeld( PlayerAction::Use );
#ifdef A51_LOCAL_COOP_QA
    bUse |= coop_world::QaHoldsUse( *this );
#endif
    actor* pDown = coop_world::NearestOther( *this, TRUE );
    if( bUse && pDown && ( ((pDown->GetPosition() - GetPosition()).LengthSquared() < x_sqr( LocalCoop_ReviveRules().ReviveRange )) ||
          ((pDown->GetType() == object::TYPE_PLAYER) &&
           ((((player*)pDown)->CoopDownSpot() - GetPosition()).LengthSquared() < x_sqr( LocalCoop_ReviveRules().ReviveRange ))) ) )
        coop_world::Revive( *this, pDown->net_GetSlot() );

    actor* pUp = coop_world::NearestOther( *this, FALSE );
    if( !pUp )
        return;

    const f32 Below = pUp->GetPosition().GetY() - GetPosition().GetY();
    m_CoopFallTime  = ( IsAirborn() && (GetVelocity().GetY() < -300.0f) && (Below > 1000.0f) ) ? (m_CoopFallTime + DeltaTime) : 0.0f;
    if( m_CoopFallTime > 1.0f )
        CoopJoinActor( *pUp );

    if( (m_ActivePlayerPad >= 0) && (m_ActivePlayerPad < MAX_LOCAL_PLAYERS) )
    {
        const input_action_state& Button = g_GameInput[ m_ActivePlayerPad ].GetFrameLogical( ingame_pad::ACTION_SCOREBOARD );
        if( (Button.GetIsValue() > 0.5f) && (Button.GetWasValue() <= 0.5f) )
            CoopJoinActor( *pUp );
    }
#else
    (void)DeltaTime;
#endif
}

void player::CoopJoinActor( actor& Other )
{
    m_CoopFallTime = 0.0f;
    Teleport( Other.GetPosition() + vector3( 0.0f, 10.0f, 0.0f ), R_0, Other.GetYaw(),
              static_cast<zone_mgr::zone_id>( Other.GetZone1() ), static_cast<zone_mgr::zone_id>( Other.GetZone2() ),
              PlayerTeleportVelocityPolicy::Clear, FALSE, FALSE );
    coop_world::FixZone( *this );
    CoopDownLog( "coop join: player %d beside his partner", m_NetSlot, 0.0f );
}

static void CoopForEachOtherPlayer( player* pSelf, prop_query& rPropQuery, xbool CinemaOnWrite )
{
    slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER );
    while( ID != SLOT_NULL )
    {
        player* pOther = (player*)g_ObjMgr.GetObjectBySlot( ID );
        ID = g_ObjMgr.GetNext( ID );

        if( !pOther || (pOther == pSelf) || (pOther->GetLocalSlot() == -1) || pOther->IsDead() )
            continue;

        if( CinemaOnWrite )
            pOther->CoopFollowCinema( *pSelf );
        else
            static_cast<object*>( pOther )->OnProperty( rPropQuery );
    }
}

#endif // A51_LOCAL_COOP

//=========================================================================

xbool player::OnProperty( prop_query& rPropQuery )
{
#ifdef A51_LOCAL_COOP
    if( LocalCoop_IsActive() && !s_CoopMirroring && !rPropQuery.IsRead() &&
        (GetLocalSlot() != -1) && CoopIsSharedProperty( rPropQuery ) )
    {
        const xbool CinemaOnWrite = rPropQuery.IsVar( "Player\\Cinema\\CinemaOn" );

        s_CoopMirroring = TRUE;
        const xbool Result = OnProperty( rPropQuery );
        CoopForEachOtherPlayer( this, rPropQuery, CinemaOnWrite );
        s_CoopMirroring = FALSE;

        return Result;
    }
#endif

    if( rPropQuery.VarBool( "Player\\Can Die", m_bCanDie ) )
    {
        return TRUE;
    }

    if( rPropQuery.VarBool( "Player\\Can Jump", m_bCanJump ) )
    {
        return TRUE;
    }

    if( rPropQuery.VarBool( "Player\\Hide Player Arms", m_bHidePlayerArms ) )
    {
        return TRUE;
    }

    if( rPropQuery.VarBool( "Player\\Play SwitchTo", m_bPlaySwitchTo ) )
    {
        return TRUE;
    }    

    if ( rPropQuery.VarBool( "Player\\Using Flashlight", m_bUsingFlashlight ) )
    {
        return TRUE;
    }

    if ( rPropQuery.IsVar(  "Player\\Cinema\\CinemaOn" ) )
    {
        if ( rPropQuery.IsRead() )
        {
            rPropQuery.SetVarBool( IsCinemaRunning() );
        }
        else
        {
            xbool const CinemaOn = rPropQuery.GetVarBool();
            SetCinemaActive( CinemaOn );

            if ( m_bIsMutated )
            {
                // make sure our mutant vision is on, since the cinema will interrupt any
                // animations, and this will prevent the mutant vision event from firing
                m_bIsMutantVisionOn = TRUE;

                if( CinemaOn )
                {
                    // we need to turn off the mutant perception stuff.
                    g_PerceptionMgr.EndMutate();
                }
                else
                {
                    // we need to turn mutant perception stuff back on.
                    g_PerceptionMgr.BeginMutate();

                    // Force switch to mutation weapon?
                    new_weapon* pWeapon = GetCurrentWeaponPtr();
                    if( ( !pWeapon ) || ( !pWeapon->IsKindOf( weapon_mutation::GetRTTI() ) ) )
                    {
                        m_NextWeaponItem = INVEN_WEAPON_MUTATION;
                        ForceNextWeapon();
                    }

                    // Make sure the weapon mesh is set properly
                    pWeapon = GetCurrentWeaponPtr();
                    ASSERT( pWeapon && pWeapon->IsKindOf( weapon_mutation::GetRTTI() ) );
                    render_inst* pInst = pWeapon->GetRenderInstPtr();
                    ASSERT( pInst );
                    pInst->SetVMeshMask( 0xffffffff );
                }
            }
            else
            {
                // make sure our mutant vision is OFF, since the cinema will interrupt any
                // animations, and this will prevent the mutant vision event from firing
                m_bIsMutantVisionOn = FALSE;

                if( !CinemaOn )
                {
                    // Make sure the weapon mesh is set properly
                    new_weapon* pWeapon = GetCurrentWeaponPtr();
                    if( pWeapon && pWeapon->IsKindOf( weapon_mutation::GetRTTI() ) )
                    {
                        // Turn off mutant hands
                        render_inst* pInst = pWeapon->GetRenderInstPtr();
                        ASSERT( pInst );
                        pInst->SetVMeshMask( 0 );
                        
                        // Force switch to previous weapon?
                        m_NextWeaponItem = m_PreMutationWeapon2;
                        ForceNextWeapon();
                    }
                }
            }

            if ( m_bIsCrouching )
            {
                SetIsCrouching( FALSE );
            }
        }

        if( IsCinemaRunning() )
        {
            // Stop leaning
            m_LeanAmount     = 0.0f;
            m_SoftLeanAmount = 0.0f;
        }
        return TRUE;
    }

    if( rPropQuery.VarGUID( "Player\\Cinema\\CinemaCameraGuid", m_CinemaSettings.CameraGuid ) )
    {
        m_CinemaController.UpdateSettings( m_CinemaSettings );
        return TRUE;
    }

    if( rPropQuery.VarGUID( "Player\\Cinema\\LookAtTarget", m_CinemaSettings.LookAtTargetGuid ) )
    {
        m_CinemaController.UpdateSettings( m_CinemaSettings );
        return TRUE;
    }

    if( rPropQuery.VarBool( "Player\\Cinema\\UseViewCorrection", m_CinemaSettings.UseViewCorrection ) )
    {
        m_CinemaController.UpdateSettings( m_CinemaSettings );
        return TRUE;
    }

    if( rPropQuery.VarFloat( "Player\\Cinema\\BlendInTime", m_CinemaSettings.LookAtBlendTime ) )
    {
        m_CinemaController.UpdateSettings( m_CinemaSettings );
        return TRUE;
    }

    if( rPropQuery.IsVar( "Player\\Health" ) )
    {
        if( rPropQuery.IsRead() )
        {
            rPropQuery.SetVarFloat( m_Health.GetHealth() );
        }
        else
        {
            // Get new health value
            f32 NewHealth = rPropQuery.GetVarFloat();
            if( NewHealth < 1.0f )
            {
                NewHealth = 1.0f;
            }

            // Now add the difference between the new health and current health
            f32 DeltaHealth = NewHealth - m_Health.GetHealth();
            if( DeltaHealth != 0.0f )
            {
                m_Health.Add( DeltaHealth, FALSE );
            }
        }

        return TRUE;
    }

    if ( rPropQuery.VarFloat( "Player\\Mutagen", m_Mutagen, 0, 100.0f ) )
    {
        return TRUE;
    }
    
    if ( rPropQuery.VarBool( "Player\\In Mutation Tutorial", m_bInMutationTutorial ) )
    {
        return TRUE;
    }

    if( object::OnProperty( rPropQuery ) )
    {
        if( !rPropQuery.IsRead() &&
            (rPropQuery.IsVar( "Base\\Position" ) || rPropQuery.IsVar( "Base\\ZoneInfo" )) )
        {
            InitZoneTracking();
        }

        if( rPropQuery.IsVar( "Base\\Position" ) )
        {
            if( rPropQuery.IsRead() )
            {
                m_PositionOfLastSafeSpot = GetPosition();
                m_NextPositionOfLastSafeSpot = m_PositionOfLastSafeSpot ;
                m_RespawnPosition =  GetPosition();
            }
            else
            {
                m_PositionOfLastSafeSpot = rPropQuery.GetVarVector3();
                m_NextPositionOfLastSafeSpot = m_PositionOfLastSafeSpot ;
                m_RespawnPosition = rPropQuery.GetVarVector3();
            }
        }
        else if ( rPropQuery.IsVar( "Base\\ZoneInfo" )  && !rPropQuery.IsRead())
        {
            m_NextZoneIDOfLastSafeSpot = (u8)GetZone1();
            m_ZoneIDOfLastSafeSpot = (u8)GetZone1();
            m_RespawnZone = (u8)GetZone1();
        }
        return TRUE;
    }


    if( rPropQuery.VarString( "Player", m_pPlayerTitle, 256 ) )
    {
        // You can only read this guy
        ASSERT( rPropQuery.IsRead() == TRUE );
        return TRUE;
    }

    if( rPropQuery.VarInt(   "Player\\LoreDiscoveries", m_nLoreDiscoveries) )
    {
        return TRUE;
    }
    
#if !defined( CONFIG_RETAIL )
    if( rPropQuery.VarBool( "Player\\RenderSkeleton", m_bRenderSkeleton ) )
    {
        return TRUE;
    }

    if( rPropQuery.VarBool( "Player\\RenderBoneNames", m_bRenderSkeletonNames ) )
    {
        return TRUE;
    }

    if( rPropQuery.VarBool( "Player\\RenderBBox", m_bRenderBBox ) )
    {
        return TRUE;
    } 
#endif // !defined( CONFIG_RETAIL )

    if( rPropQuery.VarFloat( "Player\\ArmPitchModifier+1", m_PitchArmsScalerPositive ) )
    {
        return TRUE;
    } 

    if( rPropQuery.VarFloat( "Player\\ArmPitchModifier-1", m_PitchArmsScalerNegative ) )
    {
        return TRUE;
    }

    if ( rPropQuery.VarFloat( "Player\\Melee Damage", m_MeleeDamage ) )
    {
        return TRUE;
    }

    if ( rPropQuery.VarFloat( "Player\\Melee Force", m_MeleeForce) )
    {
        return TRUE;
    }

    // GS: This is so stupid I'm speechless. 
    // Why the hell is FOV set in the level editor? What the fuck? 
    // FOV should be controlled by the user, period! I won't use this code.

    // Also TODO: Make FOV settingable and auto scalable in hud_MutantVision, hud_ContagiousVision and weapons stuff.

    //if( rPropQuery.IsVar( "Player\\CamFOV" ) )
    //{
    //    if( rPropQuery.IsRead() )
    //    {
    //        rPropQuery.SetVarAngle( m_ViewInfo.XFOV );
    //    }
    //    else
    //    {
    //        m_ViewInfo.XFOV = rPropQuery.GetVarAngle();
    //        m_OriginalViewInfo.XFOV = m_ViewInfo.XFOV;
    //    }
    //    return TRUE;
    //}

    radian3 Rot( m_Pitch, m_Yaw, 0.0f );
    if ( rPropQuery.VarRotation( "Player\\View Rotation", Rot ) )
    {
        m_Pitch     = Rot.Pitch;
        m_Yaw       = Rot.Yaw;
        return TRUE;
    }

    xbool bIsMutated = m_bIsMutated;
#ifdef A51_LOCAL_COOP
    // Local co-op: scripts ask "the player" (player 1) whether he is mutated,
    // e.g. to move a tutorial on.  Either player being mutated counts.
    if( rPropQuery.IsRead() && LocalCoop_IsActive() && (GetLocalSlot() != -1) && !bIsMutated &&
        rPropQuery.IsVar( "Player\\Mutation\\Is Mutated" ) )
    {
        for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        {
            player* pOther = (player*)g_ObjMgr.GetObjectBySlot( ID );
            if( pOther && (pOther != this) && (pOther->GetLocalSlot() != -1) && !pOther->IsDead() && pOther->IsMutated() )
                bIsMutated = TRUE;
        }
    }
#ifndef X_EDITOR
    // Online Co-op: the others are on other PCs.
    if( rPropQuery.IsRead() && OnlineCoop_IsActive() && (GetLocalSlot() != -1) && !bIsMutated &&
        rPropQuery.IsVar( "Player\\Mutation\\Is Mutated" ) )
    {
        for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_NET_GHOST ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        {
            actor* pOther = (actor*)g_ObjMgr.GetObjectBySlot( ID );
            if( pOther && !pOther->IsDead() && (pOther->GetAvatarMutationState() == AVATAR_MUTANT) )
                bIsMutated = TRUE;
        }
    }
#endif
#endif
    if ( rPropQuery.VarBool( "Player\\Mutation\\Is Mutated", bIsMutated ) )
    {
        m_bIsMutated = bIsMutated;
        return TRUE;
    }

    if ( rPropQuery.VarBool( "Player\\Mutation\\Can Melee", m_bMutationMeleeEnabled ) )
    {
        return TRUE;
    }

    if ( rPropQuery.VarBool( "Player\\Mutation\\Can Fire Primary Ammo", m_bPrimaryMutationFireEnabled ) )
    {
        return TRUE;
    }

    if ( rPropQuery.VarBool( "Player\\Mutation\\Can Fire Secondary Ammo", m_bSecondaryMutationFireEnabled ) )
    {
        return TRUE;
    }

    // HACK: old editor assets may still serialize these retired convulsion
    // properties. Accept them without enumerating or restoring dead behavior.
    f32 IgnoredConvulsionValue = 0.0f;
    if ( rPropQuery.VarFloat( "Player\\Mutation\\Convulsion Feedback Duration", IgnoredConvulsionValue ) )
    {
        return TRUE;
    }

    if ( rPropQuery.VarFloat( "Player\\Mutation\\Convulsion Feedback Intensity", IgnoredConvulsionValue ) )
    {
        return TRUE;
    }

    xbool Temp = m_bCanToggleMutation;
    if ( rPropQuery.VarBool( "Player\\Mutation\\User Can Toggle Mutation", Temp ) )
    {
        m_bCanToggleMutation = Temp;
        return TRUE;
    }

    xbool TempForce = FALSE;
    if ( rPropQuery.VarBool( "Player\\Mutation\\Force To Mutant", TempForce ) )
    {
#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )
        if( TempForce && !rPropQuery.IsRead() && (GetLocalSlot() == 0) )
            coop_world::OnStoryForm( TRUE );
#endif
        // if we're not mutated, get there
        if ( TempForce && m_Inventory2.HasItem( INVEN_WEAPON_MUTATION ) && !IsMutated() )
        {
            ForceMutationChange( TRUE );
        }

        return TRUE;
    }

    if ( rPropQuery.VarBool( "Player\\Mutation\\Force To Human", TempForce ) )
    {
#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )
        if( TempForce && !rPropQuery.IsRead() && (GetLocalSlot() == 0) )
            coop_world::OnStoryForm( FALSE );
#endif
        // if we're mutant, go human
        if ( TempForce && IsMutated() )
        {
            SetupMutationChange( FALSE );
        }

        return TRUE;
    }

    if( actor::OnProperty( rPropQuery ) )
    {
        return TRUE;
    }

    // Human
    s32 PathIndex = rPropQuery.PushPath( "Player\\Human Strain\\" );
    {
        if ( OnStrainProperty( rPropQuery ) )
        {
            return TRUE;
        }
        if ( OnStrainControlProperty( rPropQuery ) )
        {
            return TRUE;
        }
    }
    rPropQuery.PopPath( PathIndex );

    return FALSE;
}

//=========================================================================

xbool player::OnStrainProperty( prop_query& rPropQuery )
{
    if( m_Skin.OnProperty( rPropQuery ) )
    {
        return TRUE;
    }

    if ( m_Physics.OnProperty( rPropQuery ) )
    {
        return TRUE;
    }

    if( rPropQuery.IsVar( "RenderInst\\AnimFile" ) )
    {
        if( rPropQuery.IsRead() )
        {
            rPropQuery.SetVarExternal( m_AnimGroup.GetName(), RESOURCE_NAME_SIZE );
        }
        else            
        {
            // WARNING:
            // It may be some problem here. The resurce handles can't start counting references 
            // untill a name has been assign to them. Not only that but when a new name is set it
            // must make sure that the old name is decremented reference wise.
            m_AnimGroup.SetName( rPropQuery.GetVarExternal() );

            // Make sure that this are clear not matter what
            m_iCameraBone        = -1;
            m_iCameraTargetBone  = -1;

            // If we can load this animgoup then we need to extract some info
            if( m_AnimGroup.GetPointer() )
                OnAnimationInit( );

            // Notify the user if we don't have certain key bones
            if( m_iCameraBone == -1 )
                x_DebugMsg( "WARNING: There is not Camera bone (bone_cam) in the skeleton of the player(%d)\n", m_pPlayerTitle );

            if( m_iCameraTargetBone == -1 )
                x_DebugMsg( "WARNING: There is not Camera TargetBone bone(bone_cam.Target) in the skeleton of the player(%d)\n", m_pPlayerTitle );
        }
        return TRUE;
    }

    // External
    if( rPropQuery.IsVar( "Audio Package" ) )
    {
        if( rPropQuery.IsRead() )
        {
            rPropQuery.SetVarExternal( m_hAudioPackage.GetName(), RESOURCE_NAME_SIZE );
        }
        else
        {
            // Get the FileName
            const char* pString = rPropQuery.GetVarExternal();

            if( pString[0] )
            {
                if( xstring(pString) == "<null>" )
                {
                    m_hAudioPackage.SetName( "" );
                }
                else
                {
                    m_hAudioPackage.SetName( pString );                

                    // Load the audio package.
                    if( m_hAudioPackage.IsLoaded() == FALSE )
                        m_hAudioPackage.GetPointer();
                }
            }
        }
        return TRUE;
    } 
    
     s32 ID = rPropQuery.PushPath( "Friendly Factions\\" );
     if ( factions_manager::OnPropertyFriends( rPropQuery, m_StrainFriendFlags ) )
     {
         return TRUE;
     }
     rPropQuery.PopPath( ID );



    return FALSE;
}
