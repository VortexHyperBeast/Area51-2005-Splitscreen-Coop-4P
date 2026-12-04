//==============================================================================
//
//  CoopSettingsPage.hpp
//
//  Local co-op (A51_LOCAL_COOP): the Co-op Settings page (downed and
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
        ROW_DOWNED = 0,     // (difficulty moved to the Difficulty page, owner 2026-12-04)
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

//  The Difficulty page (owner 2026-12-04): every difficulty option of Splitscreen Co-op in one
//  place.  Uses the same row buttons as Co-op Settings (only one of the two pages shows).
class coop_difficulty_page
{
public:
    enum
    {
        ROW_CAMPAIGN = 0,       // the game's Easy / Medium / Hard, or Realistic Co-op
        ROW_ENEMY_HEALTH,       // co-op enemy and boss health: Easy / Normal / Hard
        ROW_EXTRA,              // Realistic Co-op: extra enemies per player beyond the first
        ROW_EXTRA_MAX,          // Realistic Co-op: extra enemies alive at once per extra player
        ROW_BOSS_HEALTH,        // Realistic Co-op: boss health per player
        ROW_BOSS_DAMAGE,        // Realistic Co-op: boss damage
        ROW_BACK,
        ROWS
    };
    enum result { RESULT_CHANGED, RESULT_CAMPAIGN, RESULT_BACK, RESULT_NONE };

                coop_difficulty_page( void );

    void        Init                ( ui_button* const pRows[ROWS] );
    void        Show                ( xbool bShow );
    xbool       IsShown             ( void ) const { return m_bShow; }
    s32         FocusedRow          ( void ) const;
    ui_button*  RowButton           ( s32 Row ) const { return m_pRow[Row]; }
    // The campaign difficulty the host shows: 0-2 the profile's, 3 Realistic Co-op.
    void        SetCampaign         ( s32 Index ) { m_Campaign = Index; }
    void        UpdateLabels        ( void );
    // A (+1) or left/right (-1/+1) on a row.  RESULT_CAMPAIGN: the host changes the campaign
    // difficulty (profile) in that direction, then calls SetCampaign and UpdateLabels.
    result      Change              ( s32 Row, s32 Direction );
    void        RenderHelp          ( const irect& Dialog, const char* pBackHelp ) const;

protected:
    ui_button*  m_pRow[ROWS];
    xbool       m_bShow;
    s32         m_Campaign;
};

#endif // A51_LOCAL_COOP
#endif // COOP_SETTINGS_PAGE_HPP
