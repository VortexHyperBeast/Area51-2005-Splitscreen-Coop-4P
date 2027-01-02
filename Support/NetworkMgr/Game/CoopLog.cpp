//==============================================================================
//
//  CoopLog.cpp    (see CoopLog.hpp)
//
//==============================================================================

#include "Entropy.hpp"
#include "NetworkMgr/Game/CoopLog.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>

static const long   FILE_LIMIT = 2 * 1024 * 1024;

static FILE*        s_pFile    = NULL;
static bool         s_bTried   = false;

void coop_log::Line( const char* pFormat, ... )
{
    if( !s_pFile )
    {
        if( s_bTried )
            return;                         // the folder can't be written to
        s_bTried = true;
        s_pFile  = fopen( "a51_online.log", "a" );
        if( s_pFile )
        {
            fseek( s_pFile, 0, SEEK_END );
            if( ftell( s_pFile ) > FILE_LIMIT )
            {
                fclose( s_pFile );
                s_pFile = fopen( "a51_online.log", "w" );
            }
        }
        if( !s_pFile )
            return;
#ifdef A51_COOP_BUILD
        fprintf( s_pFile, "\n==== game started, build %d ====\n", (int)A51_COOP_BUILD );
#else
        fprintf( s_pFile, "\n==== game started ====\n" );
#endif
    }
    if( ftell( s_pFile ) > 2 * FILE_LIMIT )
        return;

    char    Text[512];
    va_list Args;
    va_start( Args, pFormat );
    vsnprintf( Text, sizeof(Text), pFormat, Args );
    va_end( Args );

    const auto        Now = std::chrono::system_clock::now();
    const std::time_t Sec = std::chrono::system_clock::to_time_t( Now );
    const int         Ms  = (int)( std::chrono::duration_cast<std::chrono::milliseconds>( Now.time_since_epoch() ).count() % 1000 );
    const std::tm*    pTm = std::localtime( &Sec );
    if( pTm )
        fprintf( s_pFile, "%02d:%02d:%02d.%03d ", pTm->tm_hour, pTm->tm_min, pTm->tm_sec, Ms );
    fprintf( s_pFile, "%s\n", Text );
    fflush( s_pFile );                      // a crash keeps it
}

#endif
