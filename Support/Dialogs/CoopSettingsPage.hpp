//==============================================================================
//
//  CoopSettingsPage.hpp
//
//  Local co-op (A51_LOCAL_COOP): the Co-op Settings page (difficulty, downed and
//  revive, Controllers Swap).  Shown by the campaign menu in Splitscreen Co-op
//  (owner 2026-12-02: after choosing the players).  The host dialog owns the
//  row buttons and forwards accept, left/right and rendering to this object.
//
//==============================================================================

#ifndef COOP_SETTINGS_PAGE_HPP
#define COOP_SETTINGS_PAGE_HPP

#ifdef A51_LOCAL_COOP

#include "x_types.hpp"
#include "x_math.hpp"

class ui_button;

class coop_settings_page
{
public:
    enum
    {
        ROW_DIFFICULTY = 0,
        ROW_DOWNED,
        ROW_BLEEDOUT,
        ROW_REVIVE_TIME,
        ROW_REVIVE_HEALTH,
        ROW_SWAP,
        ROW_BACK,
        ROWS
    };
    enum result { RESULT_CHANGED, RESULT_SWAP, RESULT_BACK, RESULT_NONE };

                coop_settings_page  ( void );

    void        Init                ( ui_button* const pRows[ROWS] );
    void        Show                ( xbool bShow );
    xbool       IsShown             ( void ) const { return m_bShow; }
    s32         FocusedRow          ( void ) const;
    ui_button*  RowButton           ( s32 Row ) const { return m_pRow[Row]; }
    void        UpdateLabels        ( void );
    // A on a row (Direction +1) or left/right on a setting (-1/+1).  Settings are written to
    // a51_coop.cfg at once; Controllers Swap and Back are for the host dialog to act on.
    result      Change              ( s32 Row, s32 Direction );
    // One or two lines under the dialog about the focused row.
    void        RenderHelp          ( const irect& Dialog, const char* pBackHelp ) const;

protected:
    ui_button*  m_pRow[ROWS];
    xbool       m_bShow;
};

#endif // A51_LOCAL_COOP
#endif // COOP_SETTINGS_PAGE_HPP
