///////////////////////////////////////////////////////////////////////////////
//
//  action_man_turret.cpp
//
///////////////////////////////////////////////////////////////////////////////

//=========================================================================
//  INCLUDES
//=========================================================================

#include "action_man_turret.hpp"
#include "../xCore/Auxiliary/MiscUtils/Property.hpp"
#include "../MiscUtils/SimpleUtils.hpp"
#include "Entropy.hpp"
#include "Obj_mgr/obj_mgr.hpp"
#include "Objects/Player/Player.hpp"
#include "Objects/Turret.hpp"
#ifdef A51_LOCAL_COOP
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"

//  Local co-op: the level's script means the player at the turret (the one who used it), not
//  player 1.  The scripts don't say who that was, so: the nearest player who is up and not
//  already in a turret, to the anchor (where the gunner sits) or the turret.
guid CoopLastButtonPlayer( f32 MaxAgeSec );   // condition_player_button_state.cpp

//  The player who pressed the button that started the turret's trigger; else the nearest to the
//  trigger itself (where the players stand to use it), not to the anchor up in the air.
static player* CoopTurretGunner( guid TriggerGuid, guid TurretGuid )
{
    {
        player* pPresser = (player*)g_ObjMgr.GetObjectByGuid( CoopLastButtonPlayer( 3.0f ) );
        if( pPresser && pPresser->IsKindOf( player::GetRTTI() ) && (pPresser->GetLocalSlot() >= 0) &&
            !pPresser->IsDead() && !pPresser->CoopIsDowned() && !pPresser->InTurret() )
        {
            LocalCoop_Probe( "turret: player %d pressed use, gets in", (int)pPresser->GetLocalSlot() );
            return pPresser;
        }
    }
    object* pAt = g_ObjMgr.GetObjectByGuid( TriggerGuid );
    if( !pAt )
        pAt = g_ObjMgr.GetObjectByGuid( TurretGuid );
    if( !pAt )
        return NULL;
    const vector3 At = pAt->GetPosition();
    player* pBest  = NULL;
    f32     BestD2 = F32_MAX;
    for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
    {
        player* pPlayer = (player*)g_ObjMgr.GetObjectBySlot( Slot );
        if( !pPlayer || (pPlayer->GetLocalSlot() < 0) || pPlayer->IsDead() || pPlayer->CoopIsDowned() || pPlayer->InTurret() )
            continue;
        const f32 D2 = (pPlayer->GetPosition() - At).LengthSquared();
        if( D2 < BestD2 )
        {
            BestD2 = D2;
            pBest  = pPlayer;
        }
    }
    return pBest;
}
#endif

static const xcolor s_LogicColor          (200,200,0);

//=========================================================================
// CLASS FUNCTIONS
//=========================================================================

action_man_turret::action_man_turret( guid ParentGuid ):  
actions_ex_base     ( ParentGuid    ),
m_TurretObject      ( NULL_GUID     )
{
}

//=============================================================================

xbool action_man_turret::Execute( f32 DeltaTime )
{    
    (void) DeltaTime;

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )
    // Online Co-op: it is the partner who used it; his PC does it.
    if( coop_world::PartnerTurret( GetTriggerGuid(), m_TurretObject, TRUE ) )
        return TRUE;
#endif

    player* pPlayerObj = SMP_UTIL_GetActivePlayer();
#ifdef A51_LOCAL_COOP
    if( LocalCoop_IsActive() )
    {
        player* pGunner = CoopTurretGunner( GetTriggerGuid(), m_TurretObject );
        if( pGunner )
            pPlayerObj = pGunner;
    }
#endif
    if ( pPlayerObj )
    {
        guid LeftBoundary  = NULL_GUID;
        guid RightBoundary = NULL_GUID;
        guid LowerBoundary = NULL_GUID;
        guid UpperBoundary = NULL_GUID;

        object* pObj = g_ObjMgr.GetObjectByGuid( m_TurretObject );
        if ( pObj && pObj->IsKindOf( turret::GetRTTI() ) )
        {
            turret* pTurret = (turret*)pObj;
            pTurret->GetMannedBoundaryGuids( LeftBoundary, RightBoundary, UpperBoundary, LowerBoundary );
        }

        pPlayerObj->ManTurret( m_TurretObject, m_TurretObject2, m_TurretObject3, m_AnchorObject, LeftBoundary, RightBoundary, UpperBoundary, LowerBoundary );
        return TRUE;
    }

    m_bErrorInExecute = TRUE;
    return (!RetryOnError());
}    

//=============================================================================

void action_man_turret::OnEnumProp ( prop_enum& rPropList )
{ 
    rPropList.PropEnumGuid      ( "Turret Object",          "Turret we're manning, which will stop the turret's rendering while the player is manning it (different turret to render).", 0 );
    rPropList.PropEnumGuid      ( "Turret Object 2",        "Part of turret we're manning, which will stop the object's rendering while the player is manning it.", 0 );
    rPropList.PropEnumGuid      ( "Turret Object 3",        "Part of turret we're manning, which will stop the object's rendering while the player is manning it.", 0 );
    rPropList.PropEnumGuid      ( "Anchor Object",          "This object's position and rotation will be given to the player, and is where he'll plant.", 0 );
    rPropList.PropEnumGuid      ( "Left Boundary",          "No aiming left of this object. The position of this object will represent the left boundary for horizontal rotation of the turret.", 0 );
    rPropList.PropEnumGuid      ( "Right Boundary",         "No aiming right of this object. The position of this object will represent the right boundary for horizontal rotation of the turret.", 0 );
    rPropList.PropEnumGuid      ( "Upper Boundary",         "No aiming above this object. The position of this object will represent the upper boundary for horizontal rotation of the turret.", 0 );
    rPropList.PropEnumGuid      ( "Lower Boundary",         "No aiming below this object. The position of this object will represent the lower boundary for horizontal rotation of the turret.", 0 );

    actions_ex_base::OnEnumProp( rPropList );
}

//=============================================================================

xbool action_man_turret::OnProperty ( prop_query& rPropQuery )
{
    if ( rPropQuery.VarGUID( "Turret Object" ,   m_TurretObject  ) )
        return TRUE;

    if ( rPropQuery.VarGUID( "Turret Object 2" , m_TurretObject2 ) )
        return TRUE;

    if ( rPropQuery.VarGUID( "Turret Object 3" , m_TurretObject3 ) )
        return TRUE;

    if ( rPropQuery.VarGUID( "Anchor Object" ,   m_AnchorObject  ) )
        return TRUE;

    if(  rPropQuery.VarGUID( "Left Boundary",     m_LeftBoundary  ) )
        return TRUE;

    if(  rPropQuery.VarGUID( "Right Boundary",    m_RightBoundary ) )
        return TRUE;

    if(  rPropQuery.VarGUID( "Upper Boundary",    m_UpperBoundary ) )
        return TRUE;

    if(  rPropQuery.VarGUID( "Lower Boundary",    m_LowerBoundary ) )
        return TRUE;

    if( actions_ex_base::OnProperty( rPropQuery ) )
        return TRUE;

    return FALSE;
}

//=============================================================================

const char* action_man_turret::GetDescription( void )
{
    static big_string   Info;
    Info.Set("Man Turret");
    return Info.Get();
}

//=============================================================================
