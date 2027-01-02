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
#include "NetworkMgr/Game/LocalCoop.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#define COOP_HD_LOG( ... ) do { x_DebugMsg( __VA_ARGS__ ); qa_bot_Log( __VA_ARGS__ ); LocalCoop_Probe( __VA_ARGS__ ); } while( 0 )
#else
#define COOP_HD_LOG( ... ) do { x_DebugMsg( __VA_ARGS__ ); LocalCoop_Probe( __VA_ARGS__ ); } while( 0 )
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


// Retarget: the bind pose (joint positions) of the campaign soldier differs from the multiplayer
// avatar's, and the animations pivot about the avatar's joints.  A vertex left at its campaign
// position then tears at the seams (waist) in bent poses.  Every vertex is moved by the difference
// between the avatar's and the campaign's world bind transform of the bones that hold it, so it sits
// in the same place relative to the avatar's joints.  A51_COOP_HD_RETARGET=0 switches it off.
struct CoopHD_Xf { double R[3][3]; double P[3]; };

static CoopHD_Xf CoopHD_Local( const geom::bone& B )
{
    CoopHD_Xf X;
    const vector3 ex = B.BindRotation * vector3( 1,0,0 ), ey = B.BindRotation * vector3( 0,1,0 ), ez = B.BindRotation * vector3( 0,0,1 );
    X.R[0][0]=ex.GetX(); X.R[1][0]=ex.GetY(); X.R[2][0]=ex.GetZ();
    X.R[0][1]=ey.GetX(); X.R[1][1]=ey.GetY(); X.R[2][1]=ey.GetZ();
    X.R[0][2]=ez.GetX(); X.R[1][2]=ez.GetY(); X.R[2][2]=ez.GetZ();
    X.P[0]=B.BindPosition.GetX(); X.P[1]=B.BindPosition.GetY(); X.P[2]=B.BindPosition.GetZ();
    return X;
}

static CoopHD_Xf CoopHD_Mul( const CoopHD_Xf& A, const CoopHD_Xf& B )      // A * B (B expressed in A's space)
{
    CoopHD_Xf X;
    for( int i = 0; i < 3; i++ )
    {
        for( int j = 0; j < 3; j++ ) X.R[i][j] = A.R[i][0]*B.R[0][j] + A.R[i][1]*B.R[1][j] + A.R[i][2]*B.R[2][j];
        X.P[i] = A.P[i] + A.R[i][0]*B.P[0] + A.R[i][1]*B.P[1] + A.R[i][2]*B.P[2];
    }
    return X;
}

static void CoopHD_Apply( const CoopHD_Xf& M, const double* v, double* o )
{
    for( int i = 0; i < 3; i++ ) o[i] = M.P[i] + M.R[i][0]*v[0] + M.R[i][1]*v[1] + M.R[i][2]*v[2];
}

static CoopHD_Xf CoopHD_Inverse( const CoopHD_Xf& A )
{
    CoopHD_Xf X;
    for( int i = 0; i < 3; i++ ) for( int j = 0; j < 3; j++ ) X.R[i][j] = A.R[j][i];
    for( int i = 0; i < 3; i++ ) X.P[i] = -( X.R[i][0]*A.P[0] + X.R[i][1]*A.P[1] + X.R[i][2]*A.P[2] );
    return X;
}

// World bind transforms of a skeleton, with a parent table by bone index.
static void CoopHD_World( const geom::bone* pB, const s32* Parent, s32 n, CoopHD_Xf* W )
{
    for( s32 i = 0; i < n; i++ )          // parents come before their children in both skeletons
    {
        const CoopHD_Xf L = CoopHD_Local( pB[i] );
        W[i] = ( Parent[i] >= 0 && Parent[i] < i ) ? CoopHD_Mul( W[ Parent[i] ], L ) : L;
    }
}



// Diagnostic: hashes of the built suit (FNV-1a), written to the probe log, so the same suit built on two machines
// (cloud and a real PC) can be compared: vertices, weights and bone indices, bone palettes, sections.
static u32 CoopHD_Fnv( u32 h, const void* p, size_t n )
{
    const unsigned char* b = (const unsigned char*)p;
    for( size_t i = 0; i < n; i++ ) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static void CoopHD_HashReport( const skin_geom* pGeom, s32 Variant, const char* pWhen )
{
    u32 hPos = 2166136261u, hWgt = 2166136261u, hPal = 2166136261u, hSec = 2166136261u, hBind = 2166136261u;
    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        const skin_geom::section& S = pGeom->m_pSection[sIdx];
        const s32 Info[4] = { S.FirstVertex, S.nVertices, S.FirstBone, S.nBones };
        hSec = CoopHD_Fnv( hSec, Info, sizeof( Info ) );
        for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices; v++ )
        {
            const skin_geom::vertex& V = pGeom->m_pVertex[v];
            const f32 P[3] = { V.Position.X, V.Position.Y, V.Position.Z };
            hPos = CoopHD_Fnv( hPos, P, sizeof( P ) );
            const f32 W[2] = { V.Weights.X, V.Weights.Y };
            hWgt = CoopHD_Fnv( hWgt, W, sizeof( W ) );
            const s32 B[2] = { (s32)V.Bones[0], (s32)V.Bones[1] };
            hWgt = CoopHD_Fnv( hWgt, B, sizeof( B ) );
        }
    }
    for( s32 i = 0; i < pGeom->m_nBonePalette; i++ ) { const u16 b = pGeom->m_pBonePalette[i]; hPal = CoopHD_Fnv( hPal, &b, sizeof( b ) ); }
    for( s32 i = 0; i < pGeom->m_nBones; i++ )
    {
        const f32 R[7] = { pGeom->m_pBone[i].BindRotation.X, pGeom->m_pBone[i].BindRotation.Y, pGeom->m_pBone[i].BindRotation.Z, pGeom->m_pBone[i].BindRotation.W,
                           pGeom->m_pBone[i].BindPosition.GetX(), pGeom->m_pBone[i].BindPosition.GetY(), pGeom->m_pBone[i].BindPosition.GetZ() };
        hBind = CoopHD_Fnv( hBind, R, sizeof( R ) );
    }
    COOP_HD_LOG( "COOP-HD-HASH %s colour %d: %d sections, %d vertices, %d bones, palette %d, sizeof(vertex) %d, pos %08x weights+bones %08x palette %08x sections %08x bind %08x",
                 pWhen, (int)Variant, (int)pGeom->m_nSections, (int)pGeom->GetNVerts(), (int)pGeom->m_nBones, (int)pGeom->m_nBonePalette, (int)sizeof( skin_geom::vertex ),
                 (unsigned)hPos, (unsigned)hWgt, (unsigned)hPal, (unsigned)hSec, (unsigned)hBind );
}

// QA log: how far the suit's bind skeleton is from the avatar's, bone by bone (local and world rotation in
// degrees, world position in game units).  If the rotations differ, the avatar's animations turn the suit's
// bones about other axes than the ones the mesh was made for.
static double CoopHD_AngleBetween( const CoopHD_Xf& A, const CoopHD_Xf& B )
{
    double tr = 0;
    for( int i = 0; i < 3; i++ ) for( int k = 0; k < 3; k++ ) tr += A.R[k][i] * B.R[k][i];     // trace( A^T * B )
    double c = ( tr - 1.0 ) * 0.5;
    if( c > 1.0 ) c = 1.0;
    if( c < -1.0 ) c = -1.0;
    return std::acos( c ) * 57.29578;
}

static void CoopHD_BindReport( const skin_geom* pGeom, const skin_geom* pMP, const s32* CampParent, const s32* MPParent, const s32* Source )
{
    if( !pMP || pMP->m_nBones < 19 ) return;
    CoopHD_Xf Wc[59], Wm[32];
    CoopHD_World( pGeom->m_pBone, CampParent, 59, Wc );
    const s32 nm = pMP->m_nBones < 32 ? pMP->m_nBones : 32;
    CoopHD_World( pMP->m_pBone, MPParent, nm, Wm );
    for( s32 j = 0; j < 19 && j < nm; j++ )
    {
        const s32 sj = Source[j] >= 0 ? Source[j] : 0;
        const double dl = CoopHD_AngleBetween( CoopHD_Local( pGeom->m_pBone[sj] ), CoopHD_Local( pMP->m_pBone[j] ) );
        const double dw = CoopHD_AngleBetween( Wc[sj], Wm[j] );
        const double dp = std::sqrt( (Wc[sj].P[0]-Wm[j].P[0])*(Wc[sj].P[0]-Wm[j].P[0]) + (Wc[sj].P[1]-Wm[j].P[1])*(Wc[sj].P[1]-Wm[j].P[1]) +
                                     (Wc[sj].P[2]-Wm[j].P[2])*(Wc[sj].P[2]-Wm[j].P[2]) );
        COOP_HD_LOG( "COOP-HD-BINDROT bone %d %s: local rotation differs %.1f deg, world rotation %.1f deg, world position %.2f", (int)j, s_MPBones[j], dl, dw, dp );
    }
}

static void CoopHD_Retarget( skin_geom* pGeom, const skin_geom* pMP, const s32* Fold, const s32* CampParent, const s32* MPParent,
                             const s32* Source )
{
    // Off by default: the avatar's joints sit where the soldier's do (run 153), so it changes nothing useful.
    const char* pR = getenv( "A51_COOP_HD_RETARGET" );
    if( !pR || pR[0] != '1' ) return;
    if( !pMP || pMP->m_nBones < 18 ) { COOP_HD_LOG( "COOP-HD: retarget skipped (no avatar skeleton)" ); return; }

    CoopHD_Xf Wc[59], Wm[32];
    CoopHD_World( pGeom->m_pBone, CampParent, 59, Wc );
    const s32 nm = pMP->m_nBones < 32 ? pMP->m_nBones : 32;
    CoopHD_World( pMP->m_pBone, MPParent, nm, Wm );

    // Transform per campaign bone: (avatar world bind of the bone it is folded onto) * (campaign world bind)^-1
    CoopHD_Xf M[59];
    for( s32 b = 0; b < 59; b++ )
    {
        const s32 j = Fold[b] >= 0 ? Fold[b] : 0;               // avatar bone index (19-bone order)
        const s32 jm = j < nm ? j : 0;
        M[b] = CoopHD_Mul( Wm[jm], CoopHD_Inverse( Wc[ Source[j] >= 0 ? Source[j] : b ] ) );
    }
    for( s32 j = 0; j < 19 && j < nm; j++ )
    {
        const CoopHD_Xf& c = Wc[ Source[j] >= 0 ? Source[j] : 0 ];
        COOP_HD_LOG( "COOP-HD-BIND bone %d campaign (%.1f %.1f %.1f) avatar (%.1f %.1f %.1f)", (int)j,
                     c.P[0], c.P[1], c.P[2], Wm[j].P[0], Wm[j].P[1], Wm[j].P[2] );
    }

    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        const skin_geom::section& S = pGeom->m_pSection[sIdx];
        for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices; v++ )
        {
            skin_geom::vertex& V = pGeom->m_pVertex[v];
            const double p[3] = { V.Position.X, V.Position.Y, V.Position.Z };
            const double n[3] = { V.Normal.X, V.Normal.Y, V.Normal.Z };
            const double w[2] = { V.Weights.X, V.Weights.Y };
            double pos[3] = {0,0,0}, nor[3] = {0,0,0}, wsum = 0;
            for( s32 k = 0; k < 2; k++ )
            {
                if( V.Bones[k] >= S.nBones || w[k] <= 0.0 ) continue;
                const u16 b = pGeom->m_pBonePalette[ S.FirstBone + V.Bones[k] ];
                if( b == 0xffffu || b >= 59 ) continue;
                double o[3], no[3];
                CoopHD_Apply( M[b], p, o );
                CoopHD_Xf Rn = M[b]; Rn.P[0] = Rn.P[1] = Rn.P[2] = 0;
                CoopHD_Apply( Rn, n, no );
                for( int a = 0; a < 3; a++ ) { pos[a] += w[k]*o[a]; nor[a] += w[k]*no[a]; }
                wsum += w[k];
            }
            if( wsum <= 1e-6 ) continue;
            V.Position.X = (f32)(pos[0]/wsum); V.Position.Y = (f32)(pos[1]/wsum); V.Position.Z = (f32)(pos[2]/wsum);
            V.Normal.X = (f32)(nor[0]/wsum);   V.Normal.Y = (f32)(nor[1]/wsum);   V.Normal.Z = (f32)(nor[2]/wsum);
        }
    }
    COOP_HD_LOG( "COOP-HD: retargeted the suit onto the avatar's bind pose" );
}


// Waist: the suit's armour plates overlap and rely on the soldier's small spine bend.  The multiplayer
// animations bend the spine a lot (aiming up and down, crouching), which stretches the triangles
// between hard-weighted belt and vest vertices and opens a gap.  Torso vertices held only by
// Root, Spine01 and Spine02 are given a gradual blend over their height (Root at the hips,
// Spine01 in the middle, Spine02 at the chest) so that the bend spreads over the waist.
// A51_COOP_HD_WAIST=0 switches it off.

// QA log: triangles of the torso whose corners are held hard (weight >= 0.95) by different spine
// bones.  Those are the seams that stretch open when the multiplayer animations bend the spine.
static void CoopHD_SeamStats( skin_geom* pGeom, char const* pLabel )
{
    s32 nTri = 0, nSeam = 0, nPure[3] = {0,0,0};
    double maxEdge = 0;
    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        const skin_geom::section& S = pGeom->m_pSection[sIdx];
        for( s32 i = 0; i + 2 < S.nIndices; i += 3 )
        {
            s32 Bone[3]; xbool Ok = TRUE;
            const skin_geom::vertex* V[3];
            for( s32 k = 0; k < 3 && Ok; k++ )
            {
                V[k] = &pGeom->m_pVertex[ pGeom->m_pIndex[ S.FirstIndex + i + k ] ];
                const s32 d = (V[k]->Weights.X >= V[k]->Weights.Y) ? 0 : 1;
                const f32 w = d ? V[k]->Weights.Y : V[k]->Weights.X;
                if( V[k]->Bones[d] >= S.nBones ) { Ok = FALSE; break; }
                const u16 b = pGeom->m_pBonePalette[ S.FirstBone + V[k]->Bones[d] ];
                if( b > 2 ) { Ok = FALSE; break; }
                Bone[k] = (w >= 0.95f) ? (s32)b : -1;
            }
            if( !Ok ) continue;
            nTri++;
            xbool Mixed = FALSE;
            for( s32 k = 1; k < 3; k++ ) if( Bone[k] != Bone[0] && Bone[k] >= 0 && Bone[0] >= 0 ) Mixed = TRUE;
            if( Bone[0] >= 0 && Bone[1] >= 0 && Bone[2] >= 0 ) nPure[ Bone[0] ]++;
            if( Mixed ) nSeam++;
            for( s32 k = 0; k < 3; k++ )
            {
                const skin_geom::vertex* A = V[k]; const skin_geom::vertex* B = V[(k+1)%3];
                const double dx = A->Position.X-B->Position.X, dy = A->Position.Y-B->Position.Y, dz = A->Position.Z-B->Position.Z;
                const double e = std::sqrt( dx*dx+dy*dy+dz*dz );
                if( e > maxEdge ) maxEdge = e;
            }
        }
    }
    COOP_HD_LOG( "COOP-HD: waist seams (%s): %d torso triangles, %d joined across different spine bones, pure root/spine01/spine02 %d/%d/%d, longest edge %.1f",
                 pLabel, (int)nTri, (int)nSeam, (int)nPure[0], (int)nPure[1], (int)nPure[2], maxEdge );
}

static void CoopHD_SmoothWaist( skin_geom* pGeom, s32 Variant, const skin_geom* pMP )
{
    // Method per suit colour: 0 none, r stiff (lower torso on Root only, gradient above), g height gradient, m copy of the avatar mesh's own torso weights
    // (default).  A51_COOP_HD_WAIST = one letter, or four ("m,0,g,m": yellow, blue, red, green) for QA.
    // Default for the waist test build: HD Hazmat 1 (yellow) m, 2 (blue) none, 3 (red) g, 4 (green) m.
    static const char s_Default[4] = { 'm', '0', 'g', 'r' };   // r = stiff: the lower torso (belly, belt, cloth) only on Root
    char Method = s_Default[ Variant > 3 ? 3 : Variant ];
    const char* pW = getenv( "A51_COOP_HD_WAIST" );
    if( pW )
    {
        const char* q = pW;
        for( s32 k = 0; k < Variant && q; k++ ) { q = strchr( q, ',' ); if( q ) q++; }
        if( q && *q ) Method = *q;
    }
    if( Method == 'm' && !pMP ) Method = 'g';
    if( Method == '0' ) { COOP_HD_LOG( "COOP-HD: waist method 0 (none) for colour %d", (int)Variant ); return; }
    COOP_HD_LOG( "COOP-HD: waist method %c for colour %d", Method, (int)Variant );

    // group centroids
    double c[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
    s32    n[3] = {0,0,0};
    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        const skin_geom::section& S = pGeom->m_pSection[sIdx];
        for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices; v++ )
        {
            const skin_geom::vertex& V = pGeom->m_pVertex[v];
            const s32 k = (V.Weights.X >= V.Weights.Y) ? 0 : 1;
            if( V.Bones[k] >= S.nBones ) continue;
            const u16 b = pGeom->m_pBonePalette[ S.FirstBone + V.Bones[k] ];
            if( b > 2 ) continue;
            c[b][0] += V.Position.X; c[b][1] += V.Position.Y; c[b][2] += V.Position.Z; n[b]++;
        }
    }
    CoopHD_SeamStats( pGeom, "before" );
    COOP_HD_LOG( "COOP-HD: waist: dominant vertices root %d spine01 %d spine02 %d", (int)n[0], (int)n[1], (int)n[2] );
    if( ( Method == 'g' || Method == 'r' ) && ( n[0] < 20 || n[2] < 20 ) ) return;
    for( int g = 0; g < 3; g++ ) if( n[g] > 0 ) for( int a = 0; a < 3; a++ ) c[g][a] /= n[g];
    double u[3] = { c[2][0]-c[0][0], c[2][1]-c[0][1], c[2][2]-c[0][2] };
    const double ul = std::sqrt( u[0]*u[0]+u[1]*u[1]+u[2]*u[2] );
    if( ( Method == 'g' || Method == 'r' ) && ul < 5.0 ) return;
    if( ul > 1e-9 ) for( int a = 0; a < 3; a++ ) u[a] /= ul;
    const double h0 = c[0][0]*u[0]+c[0][1]*u[1]+c[0][2]*u[2];
    const double h1 = c[2][0]*u[0]+c[2][1]*u[1]+c[2][2]*u[2];
    COOP_HD_LOG( "COOP-HD: waist: up axis (%.2f %.2f %.2f), hips %.1f chest %.1f", u[0], u[1], u[2], h0, h1 );

    auto IsTorso = [&]( const skin_geom::section& S, const skin_geom::vertex& V ) -> xbool
    {
        for( s32 k = 0; k < 2; k++ )
        {
            const f32 w = k ? V.Weights.Y : V.Weights.X;
            if( w <= 0.02f ) continue;
            if( V.Bones[k] >= S.nBones ) return FALSE;
            if( pGeom->m_pBonePalette[ S.FirstBone + V.Bones[k] ] > 2 ) return FALSE;
        }
        return TRUE;
    };

    // palette: sections with torso vertices can address Root, Spine01 and Spine02
    std::vector<u16> NewPal;
    std::vector<s32> NewFirst( pGeom->m_nSections ), NewCount( pGeom->m_nSections );
    std::vector<s32> Idx( pGeom->m_nSections * 3 );
    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        const skin_geom::section& S = pGeom->m_pSection[sIdx];
        NewFirst[sIdx] = (s32)NewPal.size();
        for( s32 i = 0; i < S.nBones; i++ ) NewPal.push_back( pGeom->m_pBonePalette[ S.FirstBone + i ] );
        xbool Any = FALSE;
        for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices && !Any; v++ )
            Any = IsTorso( S, pGeom->m_pVertex[v] );
        for( s32 b = 0; b < 3 && Any; b++ )
        {
            s32 f = -1;
            for( s32 i = 0; i < S.nBones; i++ ) if( pGeom->m_pBonePalette[ S.FirstBone + i ] == b ) { f = i; break; }
            if( f < 0 ) { f = (s32)NewPal.size() - NewFirst[sIdx]; NewPal.push_back( (u16)b ); }
            Idx[sIdx*3 + b] = f;
        }
        NewCount[sIdx] = (s32)NewPal.size() - NewFirst[sIdx];
    }

    // The avatar's own torso vertices (held by Root, Spine01 and Spine02 only): position, two bones, two weights.
    struct mpv { float p[3]; s32 b0, b1; float w0, w1; };
    std::vector<mpv> MPV;
    if( Method == 'm' )
    {
        for( s32 sIdx = 0; sIdx < pMP->m_nSections; sIdx++ )
        {
            const skin_geom::section& S = pMP->m_pSection[sIdx];
            for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices; v++ )
            {
                const skin_geom::vertex& V = pMP->m_pVertex[v];
                xbool Ok = TRUE; s32 B[2] = { 0, 0 };
                const float W[2] = { V.Weights.X, V.Weights.Y };
                for( s32 k = 0; k < 2; k++ )
                {
                    if( W[k] <= 0.02f ) continue;
                    if( V.Bones[k] >= S.nBones ) { Ok = FALSE; break; }
                    const u16 b = pMP->m_pBonePalette[ S.FirstBone + V.Bones[k] ];
                    if( b > 2 ) { Ok = FALSE; break; }
                    B[k] = b;
                }
                if( !Ok ) continue;
                mpv m = { { V.Position.X, V.Position.Y, V.Position.Z }, B[0], B[1], W[0], W[1] };
                MPV.push_back( m );
            }
        }
        COOP_HD_LOG( "COOP-HD: waist: %d torso vertices of the avatar body as the weight source", (int)MPV.size() );
        if( MPV.size() < 100 ) Method = 'g';
    }

    s32 nChanged = 0;
    double SumDist = 0;
    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        const skin_geom::section& S = pGeom->m_pSection[sIdx];
        for( s32 v = S.FirstVertex; v < S.FirstVertex + S.nVertices; v++ )
        {
            skin_geom::vertex& V = pGeom->m_pVertex[v];
            if( !IsTorso( S, V ) ) continue;
            if( Method == 'm' )
            {
                double best = 1e30; size_t bi = 0;
                for( size_t i = 0; i < MPV.size(); i++ )
                {
                    const double dx = V.Position.X-MPV[i].p[0], dy = V.Position.Y-MPV[i].p[1], dz = V.Position.Z-MPV[i].p[2];
                    const double d = dx*dx+dy*dy+dz*dz;
                    if( d < best ) { best = d; bi = i; }
                }
                const mpv& m = MPV[bi];
                SumDist += std::sqrt( best );
                V.Bones[0]  = (u16)Idx[sIdx*3 + m.b0];  V.Bones[1]  = (u16)Idx[sIdx*3 + m.b1];
                V.Weights.X = m.w0;                     V.Weights.Y = m.w1;
                nChanged++;
                continue;
            }
            double t = ( (V.Position.X*u[0]+V.Position.Y*u[1]+V.Position.Z*u[2]) - h0 ) / ( h1 - h0 );
            if( t < 0 ) { t = 0; }
            if( t > 1 ) { t = 1; }
            if( Method == 'r' )
            {
                if( t < 0.4 ) { V.Bones[0] = (u16)Idx[sIdx*3+0]; V.Bones[1] = (u16)Idx[sIdx*3+0]; V.Weights.X = 1.0f; V.Weights.Y = 0.0f; nChanged++; continue; }
                t = ( t - 0.4 ) / 0.6;
            }
            if( t < 0.5 ) { V.Bones[0] = (u16)Idx[sIdx*3+0]; V.Bones[1] = (u16)Idx[sIdx*3+1]; V.Weights.X = (f32)(1.0-2.0*t); V.Weights.Y = (f32)(2.0*t); }
            else          { V.Bones[0] = (u16)Idx[sIdx*3+1]; V.Bones[1] = (u16)Idx[sIdx*3+2]; V.Weights.X = (f32)(2.0-2.0*t); V.Weights.Y = (f32)(2.0*t-1.0); }
            nChanged++;
        }
    }
    // install the new palette
    u16* pPal = new u16[ NewPal.size() ];
    for( size_t i = 0; i < NewPal.size(); i++ ) pPal[i] = NewPal[i];
    delete[] pGeom->m_pBonePalette;
    pGeom->m_pBonePalette = pPal;
    pGeom->m_nBonePalette = (s32)NewPal.size();
    for( s32 sIdx = 0; sIdx < pGeom->m_nSections; sIdx++ )
    {
        pGeom->m_pSection[sIdx].FirstBone = NewFirst[sIdx];
        pGeom->m_pSection[sIdx].nBones    = NewCount[sIdx];
    }
    COOP_HD_LOG( "COOP-HD: waist: %d torso vertices re-weighted (method %c), mean distance to the source vertex %.2f", (int)nChanged, Method, nChanged ? SumDist / nChanged : 0.0 );
    CoopHD_SeamStats( pGeom, "after" );
}


// QA: list what a suit offers (virtual meshes, virtual textures, textures), so that the looks of the
// campaign soldiers can be matched without the game files being readable here.
static void CoopHD_Dump( skin_geom* pGeom, char const* pLabel )
{
    COOP_HD_LOG( "COOP-HD-DUMP file %s: %d bones, %d meshes", pLabel, (int)pGeom->m_nBones, (int)pGeom->m_nMeshes );
    for( s32 i = 0; i < pGeom->m_nVirtualMeshes; i++ )
        COOP_HD_LOG( "COOP-HD-DUMP %s vmesh %d %s (lods %d)", pLabel, (int)i, &pGeom->m_pStringData[ pGeom->m_pVirtualMeshes[i].NameOffset ], (int)pGeom->m_pVirtualMeshes[i].nLODs );
    for( s32 i = 0; i < pGeom->m_nVirtualTextures; i++ )
        COOP_HD_LOG( "COOP-HD-DUMP %s vtex %d %s mask %x", pLabel, (int)i, &pGeom->m_pStringData[ pGeom->m_pVirtualTextures[i].NameOffset ], (unsigned)pGeom->m_pVirtualTextures[i].MaterialMask );
    for( s32 i = 0; i < pGeom->m_nTextures; i++ )
        COOP_HD_LOG( "COOP-HD-DUMP %s tex %d %s", pLabel, (int)i, &pGeom->m_pStringData[ pGeom->m_pTexture[i].FileNameOffset ] );
}

static skin_geom* CoopHD_Build( X_FILE* pFile, s32 Variant, xstring& error, const skin_geom* pMP )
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

    CoopHD_Dump( pGeom, "main" );
    CoopHD_HashReport( pGeom, Variant, "suit as loaded" );

    // Parent tables (campaign 59-bone order and avatar order; parents come first).
    static const s32 CampParent[59] = { -1,0,1,2,3, 2,5,6,7, 2,9,10, 0,12,13, 0,15,16,
                                        7,7,10+1,10+1, 7,22,7,24, 11,26,11,28, 14,17,
                                        4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4 };
    static const s32 MPParent[19]   = { -1,0,1, 2,3,4,5, 2,7,8,9, 2, 0,12, 0,14, 13,15, 1 };
    CoopHD_BindReport( pGeom, pMP, CampParent, MPParent, Source );
    CoopHD_Retarget( pGeom, pMP, Fold, CampParent, MPParent, Source );

    CoopHD_SmoothWaist( pGeom, Variant, pMP );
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

    // Look 1 (yellow suit) wore the Ramirez face, which has glasses: give it the game's own Cole face
    // texture instead (same face mesh, another picture), so that no HD skin has glasses.
    if( Variant == 0 )
    {
        static char const* const kCole = "MIL_HAZMAT_FACEINHELMET_COLE[8_0000].xbmp";
        s32 nHit = 0;
        for( s32 i = 0; i < pGeom->m_nTextures; i++ )
            if( x_stristr( &pGeom->m_pStringData[ pGeom->m_pTexture[i].FileNameOffset ], "FaceInHelmet_Ramirez" ) ) nHit++;
        if( nHit > 0 )
        {
            const s32 Add = (s32)std::strlen( kCole ) + 1;
            char* pNew = new char[ pGeom->m_StringDataSize + Add ];
            std::memcpy( pNew, pGeom->m_pStringData, pGeom->m_StringDataSize );
            std::memcpy( pNew + pGeom->m_StringDataSize, kCole, Add );
            for( s32 i = 0; i < pGeom->m_nTextures; i++ )
                if( x_stristr( &pGeom->m_pStringData[ pGeom->m_pTexture[i].FileNameOffset ], "FaceInHelmet_Ramirez" ) )
                    pGeom->m_pTexture[i].FileNameOffset = pGeom->m_StringDataSize;
            delete[] pGeom->m_pStringData;
            pGeom->m_pStringData     = pNew;
            pGeom->m_StringDataSize += Add;
        }
        COOP_HD_LOG( "COOP-HD: Ramirez face texture replaced by the Cole face (%d entries)", (int)nHit );
    }

    delete[] pGeom->m_pBone;
    delete[] pGeom->m_pBoneMasks;
    pGeom->m_pBone      = pNewBone;
    pGeom->m_pBoneMasks = pNewMasks;
    pGeom->m_nBones     = 19;
    CoopHD_HashReport( pGeom, Variant, "built" );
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
            // Colour 4 (HD Hazmat 5): Cole's suit of The Last Stand, from that level's folder.
            static char const* const kSuitFS = ( Variant == 4 ) ? "LEVELS\\CAMPAIGN\\LASTSTND\\RESOURCE" : "LEVELS\\CAMPAIGN\\DREAMLND\\RESOURCE";
            xbool bMounted = FALSE;
            if( g_IOFSMgr.GetFileSystemIndex( kSuitFS ) < 0 )
                bMounted = g_IOFSMgr.MountFileSystem( kSuitFS, 3 );
            COOP_HD_LOG( "COOP-HD: suit folder %s", bMounted ? "mounted" : "already mounted or missing" );

            X_FILE* pSuit = x_fopen( ( Variant == 4 ) ? "NPC_MIL_HAZMAT_01_LEVELBLUE_SL2.skingeom" : COOP_HD_SOURCE, "rb" );
            COOP_HD_LOG( "COOP-HD: suit file %s", pSuit ? "found" : "NOT found" );
            void* p = NULL;
            xstring error;
            skin_geom* pMP = NULL;
            {
                X_FILE* pMPFile = x_fopen( "MP_AVATAR_BIND.skingeom", "rb" );
                xstring mpErr;
                if( pMPFile ) { geom_file::LoadSkin( pMPFile, pMP, mpErr ); x_fclose( pMPFile ); }
            }
            if( pSuit )
            {
                p = CoopHD_Build( pSuit, Variant, error, pMP );
                x_fclose( pSuit );
                if( !p ) COOP_HD_LOG( "COOP-HD: build failed: %s", (char const*)error );
            }
            delete pMP;
            if( bMounted ) g_IOFSMgr.UnmountFileSystem( kSuitFS );

            // QA: list the other campaign hazmat suits (Last Stand has the Delta team), once
            static xbool s_bDumped = FALSE;
            if( !s_bDumped && Variant == 0 && getenv( "A51_COOP_HD_DUMP" ) )
            {
                s_bDumped = TRUE;
                static char const* const kOther[][2] = {
                    { "LEVELS\\CAMPAIGN\\LASTSTND\\RESOURCE", "NPC_MIL_HAZMAT_01_LEVELBLUE_SL2.skingeom" },
                    { "LEVELS\\CAMPAIGN\\ONEOFTHM\\RESOURCE", "NPC_MIL_HAZMAT_03_ILLUMINATI_LOAD0-0.skingeom" },
                    { "LEVELS\\CAMPAIGN\\GETBIG\\RESOURCE",   "NPC_MIL_HAZMAT_01_LEVELBLUE_SL1-3.skingeom" },
                    { "LEVELS\\CAMPAIGN\\HOTZONE\\RESOURCE",  "NPC_MIL_HAZMAT_01_LEVELBLUE_SL1-1.skingeom" },
                    { "LEVELS\\CAMPAIGN\\SEARCH\\RESOURCE",   "NPC_MIL_HAZMAT_01_LEVELBLUE_SL1-2.skingeom" },
                    { "LEVELS\\CAMPAIGN\\UNDRGRND\\RESOURCE", "NPC_MIL_HAZMAT_01_LEVELBLUE_SL0-5.skingeom" } };
                for( s32 o = 0; o < 6; o++ )
                {
                    const xbool bM = ( g_IOFSMgr.GetFileSystemIndex( kOther[o][0] ) < 0 ) ? g_IOFSMgr.MountFileSystem( kOther[o][0], 3 ) : FALSE;
                    X_FILE* pF = x_fopen( kOther[o][1], "rb" );
                    if( pF )
                    {
                        skin_geom* pG = NULL; xstring er;
                        if( geom_file::LoadSkin( pF, pG, er ) && pG ) CoopHD_Dump( pG, kOther[o][1] );
                        delete pG;
                        x_fclose( pF );
                    }
                    else COOP_HD_LOG( "COOP-HD-DUMP file %s not found", kOther[o][1] );
                    if( bM ) g_IOFSMgr.UnmountFileSystem( kOther[o][0] );
                }
            }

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
