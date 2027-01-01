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
#include "IOManager/io_mgr.hpp"
#include "IOManager/io_filesystem.hpp"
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
//  that runs on the 19-bone multiplayer avatar animations.  The animation
//  file owns the bind pose and hierarchy, so only the bone indices in the
//  geometry change: every vertex bone is folded onto the nearest of the
//  19 multiplayer bones (fingers -> hand, toes -> foot, neck and face ->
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

// Bone order of MP_AVATAR.anim (19 bones; B_Flag has no campaign counterpart and carries no vertices).
static char const* const s_MPBones[19] = {
    "B_01_Root", "B_01_Spine01", "B_01_Spine02", "B_01_Arm_R_UpperArm", "B_01_Arm_R_ForeArm",
    "B_02_Arm_R_Hand", "Attach_R", "B_01_Arm_L_UpperArm", "B_01_Arm_L_ForeArm", "B_02_Arm_L_Hand",
    "Attach_L", "B_01_Head", "B_01_Leg_L_Thigh", "B_01_Leg_L_Calf", "B_01_Leg_R_Thigh",
    "B_01_Leg_R_Calf", "B_02_Leg_L_Foot", "B_02_Leg_R_Foot", "B_Flag" };

static s32 CoopHD_FoldedName( s32 iCampaign )
{
    char const* n = s_CampaignBones[iCampaign];
    if( !std::strcmp( n, "B_01_Neck" ) || !std::strcmp( n, "face" ) ) n = "B_01_Head";
    else if( std::strstr( n, "B_03_Hand_R" ) ) n = "B_02_Arm_R_Hand";
    else if( std::strstr( n, "B_03_Hand_L" ) ) n = "B_02_Arm_L_Hand";
    else if( !std::strcmp( n, "B_03_Leg_R_Toe" ) ) n = "B_02_Leg_R_Foot";
    else if( !std::strcmp( n, "B_03_Leg_L_Toe" ) ) n = "B_02_Leg_L_Foot";
    for( s32 i = 0; i < 19; i++ )
        if( !std::strcmp( n, s_MPBones[i] ) ) return i;
    return -1;
}

static skin_geom* CoopHD_Build( X_FILE* pFile, s32 Variant, xstring& error )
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
    s32 Source[19];
    for( s32 j = 0; j < 19; j++ )
    {
        Source[j] = -1;
        for( s32 i = 0; i < 59; i++ )
            if( !std::strcmp( s_CampaignBones[i], s_MPBones[j] ) ) { Source[j] = i; break; }
    }
    Source[10] = Source[6];                            // Attach_L has no campaign bone: copy Attach_R
    Source[18] = Source[2];                            // B_Flag: copy Spine02

    geom::bone* pNewBone = new geom::bone[19];
    for( s32 j = 0; j < 19; j++ ) pNewBone[j] = pGeom->m_pBone[ Source[j] >= 0 ? Source[j] : 0 ];

    geom::bone_masks* pNewMasks = pGeom->m_nBoneMasks > 0 ? new geom::bone_masks[pGeom->m_nBoneMasks] : NULL;
    for( s32 m = 0; m < pGeom->m_nBoneMasks; m++ )
    {
        pNewMasks[m] = pGeom->m_pBoneMasks[m];
        x_memset( pNewMasks[m].Weights, 0, sizeof( pNewMasks[m].Weights ) );
        pNewMasks[m].nBones = 19;
        for( s32 j = 0; j < 19; j++ )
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

    // Meshes count the bones they use: the new skeleton has 19 (the animation player asserts otherwise).
    for( s32 i = 0; i < pGeom->m_nMeshes; i++ ) pGeom->m_pMesh[i].nBones = 19;

    // Suit colour: the team-colour texture of the suit is yellow; 1 = blue (the game's own blue
    // texture), 2 = red and 3 = green (the yellow one recoloured when it is loaded, see Texture.cpp).
    if( Variant >= 1 && Variant <= 3 )
    {
        static char const* const Names[4] = { "", "MIL_HAZMAT_TEAM_BLUE0.xbmp",
                                              "COOPCOL2_MIL_Hazmat_Team_Yellow[8_0000].xbmp",
                                              "COOPCOL3_MIL_Hazmat_Team_Yellow[8_0000].xbmp" };
        s32 nHit = 0;
        for( s32 i = 0; i < pGeom->m_nTextures; i++ )
            if( x_stristr( &pGeom->m_pStringData[ pGeom->m_pTexture[i].FileNameOffset ], "Team_Yellow" ) ) nHit++;
        const s32 Add = (s32)std::strlen( Names[Variant] ) + 1;
        char* pNew = new char[ pGeom->m_StringDataSize + Add ];
        std::memcpy( pNew, pGeom->m_pStringData, pGeom->m_StringDataSize );
        std::memcpy( pNew + pGeom->m_StringDataSize, Names[Variant], Add );
        for( s32 i = 0; i < pGeom->m_nTextures; i++ )
            if( x_stristr( &pGeom->m_pStringData[ pGeom->m_pTexture[i].FileNameOffset ], "Team_Yellow" ) )
                pGeom->m_pTexture[i].FileNameOffset = pGeom->m_StringDataSize;
        delete[] pGeom->m_pStringData;
        pGeom->m_pStringData     = pNew;
        pGeom->m_StringDataSize += Add;
        COOP_HD_LOG( "COOP-HD: colour variant %d, %d texture entries renamed", (int)Variant, (int)nHit );
    }

    delete[] pGeom->m_pBone;
    delete[] pGeom->m_pBoneMasks;
    pGeom->m_pBone      = pNewBone;
    pGeom->m_pBoneMasks = pNewMasks;
    pGeom->m_nBones     = 19;
    COOP_HD_LOG( "COOP-HD: built the hazmat body on the 19-bone avatar skeleton (%d faces, %d vertices, %d meshes)\n", pGeom->GetNFaces(), pGeom->GetNVerts(), pGeom->m_nMeshes );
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
        char const* pHD = std::strstr( pFileName, "COOP_HD_BODY" );
        if( pHD && ( std::strstr( pHD, ".skingeom" ) || std::strstr( pHD, ".SKINGEOM" ) ) )
        {
            const s32 Variant = ( pHD[12] >= '0' && pHD[12] <= '9' ) ? ( pHD[12] - '0' ) : 0;
            COOP_HD_LOG( "COOP-HD: loader asked for %s (colour %d)", pFileName, (int)Variant );
            // The suit is stored in a campaign level's resource folder, which is only mounted
            // while that level is loaded: mount it for the moment, read the suit, unmount.
            static char const* const kSuitFS = "LEVELS\\CAMPAIGN\\DREAMLND\\RESOURCE";
            xbool bMounted = FALSE;
            if( g_IOFSMgr.GetFileSystemIndex( kSuitFS ) < 0 )
                bMounted = g_IOFSMgr.MountFileSystem( kSuitFS, 3 );
            COOP_HD_LOG( "COOP-HD: suit folder %s", bMounted ? "mounted" : "already mounted or missing" );

            X_FILE* pSuit = x_fopen( COOP_HD_SOURCE, "rb" );
            COOP_HD_LOG( "COOP-HD: suit file %s", pSuit ? "found" : "NOT found" );
            void* p = NULL;
            xstring error;
            if( pSuit )
            {
                p = CoopHD_Build( pSuit, Variant, error );
                x_fclose( pSuit );
                if( !p ) COOP_HD_LOG( "COOP-HD: build failed: %s", (char const*)error );
            }
            if( bMounted ) g_IOFSMgr.UnmountFileSystem( kSuitFS );

            // The resource manager wants an open file to close afterwards: any small one will do.
            Fp = x_fopen( "MP_AVATAR_BIND.skingeom", "rb" );
            if( Fp == NULL ) { delete static_cast<skin_geom*>( p ); return NULL; }
            if( p == NULL ) { x_fclose( Fp ); Fp = NULL; return NULL; }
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
