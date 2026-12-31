//=========================================================================
//
//  SkinGeom.cpp
//
//=========================================================================

//=========================================================================
//  INCLUDES
//=========================================================================

#include "SkinGeom.hpp"
#include "GeomFile.hpp"
#include "ResourceMgr/ResourceMgr.hpp"
#include "FrameGraph/RenderFailure.hpp"
#ifdef A51_LOCAL_COOP
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#define COOP_HD_LOG( ... ) do { x_DebugMsg( __VA_ARGS__ ); qa_bot_Log( __VA_ARGS__ ); } while( 0 )
#else
#define COOP_HD_LOG( ... ) x_DebugMsg( __VA_ARGS__ )
#endif
#endif


#ifdef A51_LOCAL_COOP
//=========================================================================
//  CO-OP HD BODY
//
//  Builds a player body from the campaign hazmat suit (59-bone skeleton)
//  that runs on the 18-bone multiplayer avatar animations.  The animation
//  file owns the bind pose and hierarchy, so only the bone indices in the
//  geometry change: every vertex bone is folded onto the nearest of the
//  18 multiplayer bones (fingers -> hand, toes -> foot, neck and face ->
//  head).  Nothing from the game data is written to disk.
//=========================================================================

#include <cstring>

#define COOP_HD_BODY_NAME "COOP_HD_BODY.skingeom"
#define COOP_HD_SOURCE    "NPC_MIL_HAZMAT_01_LEVELBLUE_SL0-1.skingeom"

// Bone order of NPC_MILITARY*.anim (campaign soldiers, 59 bones).
static char const* const s_CampaignBones[59] = {
    "B_01_Root", "B_01_Spine01", "B_01_Spine02", "B_01_Neck", "B_01_Head",
    "B_01_Arm_R_UpperArm", "B_01_Arm_R_ForeArm", "B_02_Arm_R_Hand", "Attach_R",
    "B_01_Arm_L_UpperArm", "B_01_Arm_L_ForeArm", "B_02_Arm_L_Hand",
    "B_01_Leg_R_Thigh", "B_01_Leg_R_Calf", "B_02_Leg_R_Foot",
    "B_01_Leg_L_Thigh", "B_01_Leg_L_Calf", "B_02_Leg_L_Foot",
    "B_03_Hand_R_Mit01", "B_03_Hand_R_Mit02", "B_03_Hand_L_Mit01", "B_03_Hand_L_Mit02",
    "B_03_Hand_R_Thumb01", "B_03_Hand_R_Thumb02", "B_03_Hand_R_Finger01", "B_03_Hand_R_Finger02",
    "B_03_Hand_L_Thumb01", "B_03_Hand_L_Thumb02", "B_03_Hand_L_Finger01", "B_03_Hand_L_Finger02",
    "B_03_Leg_R_Toe", "B_03_Leg_L_Toe",
    // 32..58: face bones, all folded onto the head
    "face", "face", "face", "face", "face", "face", "face", "face", "face", "face", "face", "face",
    "face", "face", "face", "face", "face", "face", "face", "face", "face", "face", "face", "face",
    "face", "face", "face" };

// Bone order of MP_AVATAR.anim (18 bones).
static char const* const s_MPBones[18] = {
    "B_01_Root", "B_01_Spine01", "B_01_Spine02", "B_01_Arm_R_UpperArm", "B_01_Arm_R_ForeArm",
    "B_02_Arm_R_Hand", "Attach_R", "B_01_Arm_L_UpperArm", "B_01_Arm_L_ForeArm", "B_02_Arm_L_Hand",
    "Attach_L", "B_01_Head", "B_01_Leg_L_Thigh", "B_01_Leg_L_Calf", "B_01_Leg_R_Thigh",
    "B_01_Leg_R_Calf", "B_02_Leg_L_Foot", "B_02_Leg_R_Foot" };

static s32 CoopHD_FoldedName( s32 iCampaign )
{
    char const* n = s_CampaignBones[iCampaign];
    if( !std::strcmp( n, "B_01_Neck" ) || !std::strcmp( n, "face" ) ) n = "B_01_Head";
    else if( std::strstr( n, "B_03_Hand_R" ) ) n = "B_02_Arm_R_Hand";
    else if( std::strstr( n, "B_03_Hand_L" ) ) n = "B_02_Arm_L_Hand";
    else if( !std::strcmp( n, "B_03_Leg_R_Toe" ) ) n = "B_02_Leg_R_Foot";
    else if( !std::strcmp( n, "B_03_Leg_L_Toe" ) ) n = "B_02_Leg_L_Foot";
    for( s32 i = 0; i < 18; i++ )
        if( !std::strcmp( n, s_MPBones[i] ) ) return i;
    return -1;
}

static skin_geom* CoopHD_Build( X_FILE* pFile, xstring& error )
{
    skin_geom* pGeom = NULL;
    if( !geom_file::LoadSkin( pFile, pGeom, error ) || !pGeom ) return NULL;
    if( pGeom->m_nBones != 59 )
    {
        COOP_HD_LOG( "COOP-HD: hazmat suit has %d bones, expected 59; not usable\n", pGeom->m_nBones );
        delete pGeom;
        error = "unexpected bone count";
        return NULL;
    }

    s32 Fold[59];
    for( s32 i = 0; i < 59; i++ ) Fold[i] = CoopHD_FoldedName( i );

    // The bone that stands in for each new bone (its own campaign bone).
    s32 Source[18];
    for( s32 j = 0; j < 18; j++ )
    {
        Source[j] = -1;
        for( s32 i = 0; i < 59; i++ )
            if( !std::strcmp( s_CampaignBones[i], s_MPBones[j] ) ) { Source[j] = i; break; }
    }
    Source[10] = Source[6];                            // Attach_L has no campaign bone: copy Attach_R

    geom::bone* pNewBone = new geom::bone[18];
    for( s32 j = 0; j < 18; j++ ) pNewBone[j] = pGeom->m_pBone[ Source[j] >= 0 ? Source[j] : 0 ];

    geom::bone_masks* pNewMasks = pGeom->m_nBoneMasks > 0 ? new geom::bone_masks[pGeom->m_nBoneMasks] : NULL;
    for( s32 m = 0; m < pGeom->m_nBoneMasks; m++ )
    {
        pNewMasks[m] = pGeom->m_pBoneMasks[m];
        x_memset( pNewMasks[m].Weights, 0, sizeof( pNewMasks[m].Weights ) );
        pNewMasks[m].nBones = 18;
        for( s32 j = 0; j < 18; j++ )
            pNewMasks[m].Weights[j] = pGeom->m_pBoneMasks[m].Weights[ Source[j] >= 0 ? Source[j] : 0 ];
    }

    for( s32 i = 0; i < pGeom->m_nBonePalette; i++ )
    {
        u16 b = pGeom->m_pBonePalette[i];
        if( b != 0xffffu && b < 59 ) pGeom->m_pBonePalette[i] = (u16)( Fold[b] >= 0 ? Fold[b] : 0 );
    }
    for( s32 i = 0; i < pGeom->m_nRigidBodies; i++ )
    {
        s16 b = pGeom->m_pRigidBodies[i].iBone;
        if( b >= 0 && b < 59 ) pGeom->m_pRigidBodies[i].iBone = (s16)( Fold[b] >= 0 ? Fold[b] : 0 );
    }

    delete[] pGeom->m_pBone;
    delete[] pGeom->m_pBoneMasks;
    pGeom->m_pBone      = pNewBone;
    pGeom->m_pBoneMasks = pNewMasks;
    pGeom->m_nBones     = 18;
    COOP_HD_LOG( "COOP-HD: built the hazmat body on the 18-bone avatar skeleton (%d faces, %d vertices, %d meshes)\n", pGeom->GetNFaces(), pGeom->GetNVerts(), pGeom->m_nMeshes );
    return pGeom;
}
#endif // A51_LOCAL_COOP

//=========================================================================
//  RESOURCE LOADER
//=========================================================================

static
struct skin_geom_loader : public rsc_loader
{
    skin_geom_loader( void ) : rsc_loader( "SKIN GEOM", ".skingeom" )
    {
    }

    //-------------------------------------------------------------------------

    virtual void* PreLoad( X_FILE*& Fp, const char* pFileName )
    {
#ifdef A51_LOCAL_COOP
        // Virtual resource: the hazmat suit refitted onto the multiplayer skeleton.
        if( std::strstr( pFileName, COOP_HD_BODY_NAME ) )
        {
            COOP_HD_LOG( "COOP-HD: loader asked for %s", pFileName );
            char Real[512];
            x_strcpy( Real, pFileName );
            char* pSlash = std::strstr( Real, COOP_HD_BODY_NAME );
            x_strcpy( pSlash, COOP_HD_SOURCE );
            Fp = x_fopen( Real, "rb" );
            if( Fp == NULL )
            {
                // The suit lives in a campaign level's resource folder, which is not searched
                // outside that level: try the folders it is stored in.
                static char const* const Dirs[] = { "LEVELS/CAMPAIGN/DREAMLND/RESOURCE/", "LEVELS/CAMPAIGN/DREAMLND/",
                                                    "LEVELS/CAMPAIGN/DREAMLND/RESOURCE/", "" };
                static char const* const Names[] = { "NPC_MIL_HAZMAT_01_LEVELBLUE_SL0-1.SKINGEOM", COOP_HD_SOURCE };
                char Base[512];
                x_strcpy( Base, pFileName );
                *std::strstr( Base, COOP_HD_BODY_NAME ) = 0;
                for( s32 d = 0; d < 3 && Fp == NULL; d++ )
                    for( s32 n = 0; n < 2 && Fp == NULL; n++ )
                    {
                        x_strcpy( Real, xfs( "%s%s%s", Base, Dirs[d], Names[n] ) );
                        Fp = x_fopen( Real, "rb" );
                    }
                COOP_HD_LOG( "COOP-HD: suit file %s (%s)\n", Fp ? "found" : "NOT found", Real );
            }
            if( Fp == NULL ) return NULL;
            xstring error;
            void* p = CoopHD_Build( Fp, error );
            if( !p ) COOP_HD_LOG( "COOP-HD: build failed: %s\n", (char const*)error );
            return p;
        }
#endif
        Fp = x_fopen( pFileName, "rb" );
        if( Fp == NULL ) return NULL;
        return PreLoad( Fp );
    }

    //-------------------------------------------------------------------------

    virtual void* PreLoad( X_FILE* pFile )
    {
        MEMORY_OWNER( "SKIN GEOM DATA" );

        skin_geom* pGeom = NULL;
        xstring    error;
        if ( !geom_file::LoadSkin( pFile, pGeom, error ) )
        {
            RENDER_THROW( "SkinGeom", "load failed: %s", (char const*)error );
            x_throw( (char const*)error );
        }

        return ( pGeom );
    }

    //-------------------------------------------------------------------------

    virtual void* Resolve( void* pData )
    {
        return ( pData );
    }

    //-------------------------------------------------------------------------

    virtual void Unload( void* pData )
    {
        skin_geom* pSkinGeom = static_cast<skin_geom*>( pData );
        ASSERT( pSkinGeom );

        delete pSkinGeom;
    }

} s_SkinGeomLoader;

//=========================================================================
//  SKIN GEOM
//=========================================================================

skin_geom::skin_geom( void )
    : geom(), m_nSections( 0 ), m_pSection( NULL ), m_nIndices( 0 ), m_pIndex( NULL ), m_nVertexData( 0 ),
      m_pVertex( NULL ), m_nBonePalette( 0 ), m_pBonePalette( NULL )
{
}

//=========================================================================

skin_geom::~skin_geom( void )
{
    delete[] m_pSection;
    delete[] m_pIndex;
    delete[] m_pVertex;
    delete[] m_pBonePalette;
}
