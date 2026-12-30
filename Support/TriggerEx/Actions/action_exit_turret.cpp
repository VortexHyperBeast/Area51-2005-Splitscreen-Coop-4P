///////////////////////////////////////////////////////////////////////////////
//
//  action_exit_turret.cpp
//
///////////////////////////////////////////////////////////////////////////////

//=========================================================================
//  INCLUDES
//=========================================================================

#include "action_exit_turret.hpp"
#include "../xCore/Auxiliary/MiscUtils/Property.hpp"
#include "../MiscUtils/SimpleUtils.hpp"
#include "Entropy.hpp"
#include "Obj_mgr/obj_mgr.hpp"
#include "Objects/Player/Player.hpp"
#ifdef A51_LOCAL_COOP
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"
#endif

static const xcolor s_LogicColor          (200,200,0);

//=========================================================================
// CLASS FUNCTIONS
//=========================================================================

action_exit_turret::action_exit_turret( guid ParentGuid ):  
actions_ex_base     ( ParentGuid    )
{
}

//=============================================================================

xbool action_exit_turret::Execute( f32 DeltaTime )
{    
    (void) DeltaTime;

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )
    // Online Co-op: it is the partner who used it; his PC does it.
    if( coop_world::PartnerTurret( GetTriggerGuid(), NULL_GUID, FALSE ) )
        return TRUE;
#endif

    player* pPlayerObj = SMP_UTIL_GetActivePlayer();
#ifdef A51_LOCAL_COOP
    // Local co-op: the player who is in a turret (any of the 2 to 4), not player 1.
    if( LocalCoop_IsActive() )
    {
        for( slot_id Slot = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); Slot != SLOT_NULL; Slot = g_ObjMgr.GetNext( Slot ) )
        {
            player* pPlayer = (player*)g_ObjMgr.GetObjectBySlot( Slot );
            if( pPlayer && (pPlayer->GetLocalSlot() >= 0) && pPlayer->InTurret() )
            {
                pPlayerObj = pPlayer;
                break;
            }
        }
    }
#endif
    if ( pPlayerObj )
    {
        pPlayerObj->ExitTurret();
        return TRUE;
    }

    m_bErrorInExecute = TRUE;
    return (!RetryOnError());
}    

//=============================================================================

const char* action_exit_turret::GetDescription( void )
{
    static big_string   Info;
    Info.Set("Exit Turret");
    return Info.Get();
}

//=============================================================================
