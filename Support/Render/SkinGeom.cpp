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
#include <cstdlib>
#include <cmath>
#include <vector>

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


// Hand grip: the campaign hands are modelled open, and the avatar skeleton has no finger
// bones, so the fingers cannot bend.  Bake a gripping curl into the finger vertices (those
// weighted to the finger, thumb and mitten bones) before the bones are folded.  The joint
// is found from the vertices themselves: fingers run from the palm centre outwards, the
// width is the widest direction of the finger plate, and the fingers curl about the width
// axis.  A51_COOP_HD_CURL=<degrees> (signed) changes or switches it off (0).
static void CoopHD_CurlHands( skin_geom* pGeom )
{
    float Deg = 55.0f;
    const char* pC = getenv( "A51_COOP_HD_CURL" );
    if( pC ) Deg = (float)atof( pC );
    if( Deg == 0.0f ) return;

    for( s32 Side = 0; Side < 2; Side++ )
    {
        const s32 HandBone = Side ? 11 : 7;
        std::vector<skin_geom::vertex*> F, P;
        for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
        {
            const skin_geom::section& S = pGeom->m_pSection[sIdx];
            for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices; v++ )
            {
                skin_geom::vertex& V = pGeom->m_pVertex[v];
                const s32 k = (V.Weights.X >= V.Weights.Y) ? 0 : 1;
                if( V.Bones[k] >= S.nBones ) continue;
                const u16 b = pGeom->m_pBonePalette[ S.FirstBone + V.Bones[k] ];
                if( b == 0xffffu ) continue;
                const xbool Right = (b == 18 || b == 19 || (b >= 22 && b <= 25));
                const xbool Left  = (b == 20 || b == 21 || (b >= 26 && b <= 29));
                if( (Side == 0 && Right) || (Side == 1 && Left) ) F.push_back( &V );
                else if( b == HandBone )                           P.push_back( &V );
            }
        }
        if( F.size() < 8 || P.size() < 8 ) { COOP_HD_LOG( "COOP-HD: hand %d: %d finger / %d palm vertices, no curl", (int)Side, (int)F.size(), (int)P.size() ); continue; }

        double cf[3] = {0,0,0}, cp[3] = {0,0,0};
        for( size_t i = 0; i < F.size(); i++ ) { cf[0]+=F[i]->Position.X; cf[1]+=F[i]->Position.Y; cf[2]+=F[i]->Position.Z; }
        for( size_t i = 0; i < P.size(); i++ ) { cp[0]+=P[i]->Position.X; cp[1]+=P[i]->Position.Y; cp[2]+=P[i]->Position.Z; }
        for( int a = 0; a < 3; a++ ) { cf[a] /= F.size(); cp[a] /= P.size(); }
        double d[3] = { cf[0]-cp[0], cf[1]-cp[1], cf[2]-cp[2] };
        double dl = std::sqrt( d[0]*d[0]+d[1]*d[1]+d[2]*d[2] );
        if( dl < 1e-5 ) continue;
        for( int a = 0; a < 3; a++ ) d[a] /= dl;
        // basis perpendicular to d
        double t0[3] = { 1,0,0 };
        if( std::fabs( d[0] ) > 0.9 ) { t0[0]=0; t0[1]=1; }
        double e1[3] = { d[1]*t0[2]-d[2]*t0[1], d[2]*t0[0]-d[0]*t0[2], d[0]*t0[1]-d[1]*t0[0] };
        double l1 = std::sqrt( e1[0]*e1[0]+e1[1]*e1[1]+e1[2]*e1[2] );
        for( int a = 0; a < 3; a++ ) e1[a] /= l1;
        double e2[3] = { d[1]*e1[2]-d[2]*e1[1], d[2]*e1[0]-d[0]*e1[2], d[0]*e1[1]-d[1]*e1[0] };
        double cxx = 0, cyy = 0, cxy = 0, minT = 1e30, maxT = -1e30;
        for( size_t i = 0; i < F.size(); i++ )
        {
            double r[3] = { F[i]->Position.X-cf[0], F[i]->Position.Y-cf[1], F[i]->Position.Z-cf[2] };
            double x = r[0]*e1[0]+r[1]*e1[1]+r[2]*e1[2], y = r[0]*e2[0]+r[1]*e2[1]+r[2]*e2[2];
            cxx += x*x; cyy += y*y; cxy += x*y;
            double q[3] = { F[i]->Position.X-cp[0], F[i]->Position.Y-cp[1], F[i]->Position.Z-cp[2] };
            double t = q[0]*d[0]+q[1]*d[1]+q[2]*d[2];
            if( t < minT ) minT = t;
            if( t > maxT ) maxT = t;
        }
        const double th = 0.5 * std::atan2( 2*cxy, cxx-cyy );
        double w[3];
        for( int a = 0; a < 3; a++ ) w[a] = std::cos(th)*e1[a] + std::sin(th)*e2[a];     // curl axis (finger width)
        double K[3];
        for( int a = 0; a < 3; a++ ) K[a] = cp[a] + d[a]*minT;                           // knuckle line
        const double span = (maxT - minT) > 1e-5 ? (maxT - minT) : 1e-5;
        const double Rad  = Deg * 3.14159265358979 / 180.0;

        // Each vertex turns by a share of the angle that grows towards the fingertip.  A vertex
        // shared by two hand bones is turned only if it belongs to the fingers.
        for( size_t i = 0; i < F.size(); i++ )
        {
            skin_geom::vertex& V = *F[i];
            double q[3] = { V.Position.X-K[0], V.Position.Y-K[1], V.Position.Z-K[2] };
            double t = (q[0]*d[0]+q[1]*d[1]+q[2]*d[2]) / span;
            if( t < 0 ) { t = 0; }
            if( t > 1 ) { t = 1; }
            const double ang = Rad * t, c = std::cos(ang), sn = std::sin(ang);
            auto rot = [&]( double x, double y, double z, double* o )
            {   // Rodrigues about w
                double wx = w[0]*x+w[1]*y+w[2]*z;
                double cr[3] = { w[1]*z-w[2]*y, w[2]*x-w[0]*z, w[0]*y-w[1]*x };
                o[0] = x*c + cr[0]*sn + w[0]*wx*(1-c);
                o[1] = y*c + cr[1]*sn + w[1]*wx*(1-c);
                o[2] = z*c + cr[2]*sn + w[2]*wx*(1-c);
            };
            double o[3];
            rot( q[0], q[1], q[2], o );
            V.Position.X = (f32)(K[0]+o[0]); V.Position.Y = (f32)(K[1]+o[1]); V.Position.Z = (f32)(K[2]+o[2]);
            rot( V.Normal.X, V.Normal.Y, V.Normal.Z, o );
            V.Normal.X = (f32)o[0]; V.Normal.Y = (f32)o[1]; V.Normal.Z = (f32)o[2];
        }
        COOP_HD_LOG( "COOP-HD: hand %d curled %.0f degrees (%d finger / %d palm vertices)", (int)Side, (double)Deg, (int)F.size(), (int)P.size() );
    }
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

    // QA: list what the suit offers (virtual meshes, virtual textures, textures), so that the looks of
    // the campaign soldiers can be matched without the game files being readable here.
    {
        for( s32 i = 0; i < pGeom->m_nVirtualMeshes; i++ )
            COOP_HD_LOG( "COOP-HD-DUMP vmesh %d %s (lods %d)", (int)i, &pGeom->m_pStringData[ pGeom->m_pVirtualMeshes[i].NameOffset ], (int)pGeom->m_pVirtualMeshes[i].nLODs );
        for( s32 i = 0; i < pGeom->m_nVirtualTextures; i++ )
            COOP_HD_LOG( "COOP-HD-DUMP vtex %d %s mask %x", (int)i, &pGeom->m_pStringData[ pGeom->m_pVirtualTextures[i].NameOffset ], (unsigned)pGeom->m_pVirtualTextures[i].MaterialMask );
        for( s32 i = 0; i < pGeom->m_nMaterials; i++ )
        {
            const geom::material& M = pGeom->m_pMaterial[i];
            (void)M;
        }
        for( s32 i = 0; i < pGeom->m_nTextures; i++ )
            COOP_HD_LOG( "COOP-HD-DUMP tex %d %s", (int)i, &pGeom->m_pStringData[ pGeom->m_pTexture[i].FileNameOffset ] );
    }

    CoopHD_CurlHands( pGeom );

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
