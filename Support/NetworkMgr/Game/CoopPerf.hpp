//==============================================================================
//
//  CoopPerf.hpp
//
//  Co-op (splitscreen and online): where the time of a slow moment went.  A second that was clearly
//  slower than usual, or had a long frame, gets one line in a51_frames.log next to the game: the
//  milliseconds per frame of each part, the level, the characters and the network's queue (owner
//  2027-01-02: 30 to 40 fps at times on the joining PC, never while the menu is open).
//
//==============================================================================

#ifndef COOP_PERF_HPP
#define COOP_PERF_HPP

#include "x_types.hpp"
#include "x_time.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include <thread>

namespace coop_perf
{
    enum part
    {
        OTHER, WAIT, INPUT, NET, SERVICES, SOUND, PHYSICS, OBJECTS, PLAYERS, GHOSTS, CHARACTERS, SURFACES, COLLISION,
        SCRIPTS, COOP, CREATE, LOAD, EFFECTS, VIEW1, VIEW2, VIEW3, VIEW4, SUBMIT, HUD, MENU, PRESENT, PARTS
    };

    struct clock_state
    {
        xtick           Time[PARTS];
        u32             Count[PARTS];
        xtick           Since;
        s32             Now;
        std::thread::id Thread;
    };
    inline clock_state g_Clock = {};

    //  What came into the world or off the disk, and the kind of object that took longest in a frame.
    struct note_state
    {
        s32         nCreated;           // since the game began
        s32         nEnemies;
        s32         nLoaded;
        f32         LoadMs;             // the longest load of this second
        char        Load[48];
        xtick       KindTime;           // of this frame
        const char* pKind;
        xtick       StepTime;           // the longest single step of what the host said (an event, a script action)
        const char* pStep;
        s32         StepID;
    };
    inline note_state g_Notes = {};

    inline s32 Switch( s32 Part )
    {
        clock_state& C = g_Clock;
        const xtick  T = x_GetTime();
        C.Time[C.Now] += T - C.Since;
        C.Since        = T;
        const s32 Was  = C.Now;
        C.Now          = Part;
        return Was;
    }

    //  Each moment counts for the innermost part only.
    struct scope
    {
        s32 Was;
        scope( s32 Part )
        {
            Was = -1;
            if( (g_Clock.Since != 0) && (std::this_thread::get_id() == g_Clock.Thread) )
            {
                Was = Switch( Part );
                g_Clock.Count[Part]++;
            }
        }
        ~scope( void )
        {
            if( Was >= 0 )
                Switch( Was );
        }
    };

    //  One whole object type's turn.
    struct kind_scope
    {
        xtick       T;
        const char* pName;
        kind_scope( const char* pKind ) : T( x_GetTime() ), pName( pKind ) {}
        ~kind_scope( void )
        {
            const xtick D = x_GetTime() - T;
            if( D > g_Notes.KindTime )
            {
                g_Notes.KindTime = D;
                g_Notes.pKind    = pName;
            }
        }
    };

    //  One event or script action from the host.
    struct step_scope
    {
        xtick       T;
        const char* pName;
        s32         ID;
        step_scope( const char* pStep, s32 StepID ) : T( x_GetTime() ), pName( pStep ), ID( StepID ) {}
        ~step_scope( void )
        {
            const xtick D = x_GetTime() - T;
            if( D > g_Notes.StepTime )
            {
                g_Notes.StepTime = D;
                g_Notes.pStep    = pName;
                g_Notes.StepID   = ID;
            }
        }
    };

    struct load_scope
    {
        scope       S;
        xtick       T;
        const char* pName;
        load_scope( const char* p ) : S( LOAD ), T( x_GetTime() ), pName( p ) {}
        ~load_scope( void )
        {
            if( S.Was < 0 )
                return;                 // another thread, or no level yet
            g_Notes.nLoaded++;
            const f32 Ms = x_TicksToMs( x_GetTime() - T );
            if( Ms <= g_Notes.LoadMs )
                return;
            g_Notes.LoadMs = Ms;
            s32 i = 0;
            for( ; pName[i] && (i < (s32)sizeof( g_Notes.Load ) - 1); i++ )
                g_Notes.Load[i] = pName[i];
            g_Notes.Load[i] = 0;
        }
    };

    inline u32 g_nPictures = 0;                 // of the level, since the program began
    void Frame ( xbool bMenu, s32 nViews );     // main loop, once a frame
    void Flush ( void );                        // the level ends
}

#define COOP_PERF( PART )   coop_perf::scope CoopPerfScope( coop_perf::PART )
#else
#define COOP_PERF( PART )
#endif

#endif // COOP_PERF_HPP
