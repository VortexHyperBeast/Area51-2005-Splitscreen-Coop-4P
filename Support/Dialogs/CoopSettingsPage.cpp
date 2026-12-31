//==============================================================================
//
//  CoopSettingsPage.cpp
//
//  Local co-op: the Co-op Settings page (see CoopSettingsPage.hpp).  Each row shows
//  a setting of a51_coop.cfg; A (or left/right) changes it, the file is written at
//  once and the game uses the new value from the next hit / next down.
//
//==============================================================================

#include "Entropy.hpp"
#include "CoopSettingsPage.hpp"

#ifdef A51_LOCAL_COOP

#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_button.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"

namespace
{
    const s32 s_BleedoutChoices[]     = { 15, 25, 40, 60 };
    const s32 s_ReviveTimeChoices[]   = { 2, 4, 6 };
    const s32 s_ReviveHealthChoices[] = { 25, 35, 50, 100 };

    // The next choice after Value in Direction (+1/-1), wrapping.  A value not in the list
    // (set by hand in the file) goes to the first or last choice.
    s32 CoopNextChoice( const s32* pChoices, s32 Count, f32 Value, s32 Direction )
    {
        for( s32 i = 0; i < Count; i++ )
            if( x_abs( Value - (f32)pChoices[i] ) < 0.5f )
                return pChoices[ (i + Direction + Count) % Count ];
        return (Direction > 0) ? pChoices[0] : pChoices[Count - 1];
    }
}

coop_settings_page::coop_settings_page( void )
{
    for( s32 i = 0; i < ROWS; i++ )
        m_pRow[i] = NULL;
    m_bShow = FALSE;
}

void coop_settings_page::Init( ui_button* const pRows[ROWS] )
{
    for( s32 i = 0; i < ROWS; i++ )
        m_pRow[i] = pRows[i];
    Show( FALSE );
}

void coop_settings_page::Show( xbool bShow )
{
    m_bShow = bShow;
    for( s32 i = 0; i < ROWS; i++ )
    {
        if( !m_pRow[i] )
            continue;
        m_pRow[i]->SetFlag( ui_win::WF_VISIBLE,   bShow );
        m_pRow[i]->SetFlag( ui_win::WF_DISABLED, !bShow );
    }
    if( bShow )
        UpdateLabels();
}

s32 coop_settings_page::FocusedRow( void ) const
{
    if( !m_bShow )
        return -1;
    for( s32 Row = 0; Row < ROWS; Row++ )
        if( m_pRow[Row] && m_pRow[Row]->IsFocused() )
            return Row;
    return -1;
}

void coop_settings_page::UpdateLabels( void )
{
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    for( s32 Row = 0; Row < ROWS; Row++ )
    {
        if( !m_pRow[Row] )
            continue;
        char Text[64];
        switch( Row )
        {
            case ROW_DOWNED:        x_sprintf( Text, "Downed and revive: %s", Rules.bEnabled ? "On" : "Off" );       break;
            case ROW_BLEEDOUT:      x_sprintf( Text, "Bleed-out time: %d s", (int)(Rules.BleedoutSec + 0.5f) );     break;
            case ROW_REVIVE_TIME:   x_sprintf( Text, "Revive time: %d s", (int)(Rules.ReviveSec + 0.5f) );          break;
            case ROW_REVIVE_HEALTH: x_sprintf( Text, "Revive health: %d%%", (int)(Rules.ReviveHealthPct + 0.5f) );  break;
            case ROW_SWAP:          x_strcpy( Text, LocalCoop_IsActive() ? "Controllers Swap..." : "Controllers Swap: 2+ players here" );                                        break;
            default:                x_strcpy( Text, "Back" );                                                       break;
        }
        m_pRow[Row]->SetLabel( xwstring( (const char*)Text ) );
    }
}

coop_settings_page::result coop_settings_page::Change( s32 Row, s32 Direction )
{
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    switch( Row )
    {
        case ROW_DOWNED:
            LocalCoop_SetConfigValue( "downed", Rules.bEnabled ? 0 : 1 );
            break;
        case ROW_BLEEDOUT:
            LocalCoop_SetConfigValue( "bleedout_seconds",
                CoopNextChoice( s_BleedoutChoices, (s32)(sizeof(s_BleedoutChoices) / sizeof(s32)), Rules.BleedoutSec, Direction ) );
            break;
        case ROW_REVIVE_TIME:
            LocalCoop_SetConfigValue( "revive_seconds",
                CoopNextChoice( s_ReviveTimeChoices, (s32)(sizeof(s_ReviveTimeChoices) / sizeof(s32)), Rules.ReviveSec, Direction ) );
            break;
        case ROW_REVIVE_HEALTH:
            LocalCoop_SetConfigValue( "revive_health_percent",
                CoopNextChoice( s_ReviveHealthChoices, (s32)(sizeof(s_ReviveHealthChoices) / sizeof(s32)), Rules.ReviveHealthPct, Direction ) );
            break;
        case ROW_SWAP:
            return LocalCoop_IsActive() ? RESULT_SWAP : RESULT_NONE;     // Online Co-op with one player here
        case ROW_BACK:
            return RESULT_BACK;
        default:
            return RESULT_NONE;
    }
    LocalCoop_ReloadRules();
    UpdateLabels();
    return RESULT_CHANGED;
}

void coop_settings_page::RenderHelp( const irect& Dialog, const char* pBackHelp ) const
{
    const s32 Row = FocusedRow();
    if( Row < 0 )
        return;
    static const char* const s_Help[ROWS][2] =
    {
        { "On: a player with no health goes down",        "and the partner can revive him. Off: checkpoint." },
        { "How long a downed player waits for help",      "before the checkpoint restarts." },
        { "How long the partner holds USE to revive.",    "" },
        { "Health a revived player gets back.",           "" },
        { "Which controller plays which part of",        "the screen, and keyboard and mouse." },
        { "",                                             "" },
    };
    const char* pLines[2] = { s_Help[Row][0], s_Help[Row][1] };
    if( Row == ROW_BACK )
        pLines[0] = pBackHelp ? pBackHelp : "";
    const s32   iFont = g_UiMgr->FindFont( "small" );
    ui_font*    pFont = g_UiMgr->GetFont( iFont );
    const s32   Line  = pFont ? MAX( 12, pFont->GetLineHeight() + 2 ) : 18;
    s32 y = Dialog.b + 6;
    for( s32 i = 0; i < 2; i++, y += Line )
    {
        if( pLines[i][0] == 0 )
            continue;
        g_UiMgr->RenderText( iFont, irect( Dialog.l, y, Dialog.r, y + Line + 6 ),
                             ui_font::h_center | ui_font::v_top, xcolor( 200, 235, 200, 255 ), pLines[i] );
    }
}

//==============================================================================
//  The Difficulty page
//==============================================================================

namespace
{
    const s32 s_ExtraChoices[]      = { 0, 25, 50, 75, 100, 150, 200 };
    const s32 s_ExtraMaxChoices[]   = { 2, 4, 8, 12, 16, 20 };
    const s32 s_BossHealthChoices[] = { 0, 25, 50, 75, 100 };
    const s32 s_BossDamageChoices[] = { 100, 125, 150, 200 };
}

coop_difficulty_page::coop_difficulty_page( void )
{
    for( s32 i = 0; i < ROWS; i++ )
        m_pRow[i] = NULL;
    m_bShow    = FALSE;
    m_Campaign = 1;
}

void coop_difficulty_page::Init( ui_button* const pRows[ROWS] )
{
    for( s32 i = 0; i < ROWS; i++ )
        m_pRow[i] = pRows[i];
    m_bShow = FALSE;
}

void coop_difficulty_page::Show( xbool bShow )
{
    m_bShow = bShow;
    for( s32 i = 0; i < ROWS; i++ )
    {
        if( !m_pRow[i] )
            continue;
        m_pRow[i]->SetFlag( ui_win::WF_VISIBLE,   bShow );
        m_pRow[i]->SetFlag( ui_win::WF_DISABLED, !bShow );
    }
    if( bShow )
        UpdateLabels();
}

s32 coop_difficulty_page::FocusedRow( void ) const
{
    if( !m_bShow )
        return -1;
    for( s32 Row = 0; Row < ROWS; Row++ )
        if( m_pRow[Row] && m_pRow[Row]->IsFocused() )
            return Row;
    return -1;
}

void coop_difficulty_page::UpdateLabels( void )
{
    static const char* const s_Campaign[4] = { "Easy", "Medium", "Hard", "Realistic Co-op" };
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    const xbool bRealistic = ( m_Campaign == 3 );
    const s32   Level      = LocalCoop_DifficultyOf( Rules.EnemyHealthPct );
    for( s32 Row = 0; Row < ROWS; Row++ )
    {
        if( !m_pRow[Row] )
            continue;
        char Text[64];
        switch( Row )
        {
            case ROW_CAMPAIGN:
                x_sprintf( Text, "Campaign: %s", s_Campaign[ (m_Campaign < 0) ? 1 : MIN( 3, m_Campaign ) ] );
                break;
            case ROW_ENEMY_HEALTH:
                if( bRealistic )      x_strcpy( Text, "Enemy health: 100%" );
                else if( Level >= 0 ) x_sprintf( Text, "Enemy health: %s %d%%", LocalCoop_DifficultyName( Level ), LocalCoop_DifficultyPercent( Level ) );
                else                  x_sprintf( Text, "Enemy health: Custom %d%%", (int)(Rules.EnemyHealthPct + 0.5f) );
                break;
            case ROW_EXTRA:
                if( Rules.RealisticExtraPct < 0.5f ) x_strcpy( Text, "Extra enemies: Off" );
                else                                 x_sprintf( Text, "Extra enemies: +%d%%", (int)(Rules.RealisticExtraPct + 0.5f) );
                break;
            case ROW_EXTRA_MAX:     x_sprintf( Text, "Max extras: %d per player", (int)(Rules.RealisticMaxExtras + 0.5f) );         break;
            case ROW_BOSS_HEALTH:   x_sprintf( Text, "Boss health: +%d%%/player", (int)(Rules.BossHealthPerPlayerPct + 0.5f) ); break;
            case ROW_BOSS_DAMAGE:   x_sprintf( Text, "Boss damage: %d%%", (int)(Rules.BossDamagePct + 0.5f) );                      break;
            default:                x_strcpy( Text, "Back" );                                                                         break;
        }
        m_pRow[Row]->SetLabel( xwstring( (const char*)Text ) );
    }
}

coop_difficulty_page::result coop_difficulty_page::Change( s32 Row, s32 Direction )
{
    const local_coop_revive_rules& Rules = LocalCoop_ReviveRules();
    switch( Row )
    {
        case ROW_CAMPAIGN:
            return RESULT_CAMPAIGN;
        case ROW_ENEMY_HEALTH:
        {
            if( m_Campaign == 3 )
                return RESULT_NONE;             // Realistic Co-op: always 100%
            s32 Level = LocalCoop_DifficultyOf( Rules.EnemyHealthPct );
            Level = (Level < 0) ? 1 : (Level + Direction + LOCAL_COOP_DIFFICULTY_COUNT) % LOCAL_COOP_DIFFICULTY_COUNT;
            LocalCoop_SetConfigValue( "enemy_health_percent", LocalCoop_DifficultyPercent( Level ) );
            break;
        }
        case ROW_EXTRA:
            LocalCoop_SetConfigValue( "realistic_extra_percent",
                CoopNextChoice( s_ExtraChoices, (s32)(sizeof(s_ExtraChoices) / sizeof(s32)), Rules.RealisticExtraPct, Direction ) );
            break;
        case ROW_EXTRA_MAX:
            LocalCoop_SetConfigValue( "realistic_max_extra_alive",
                CoopNextChoice( s_ExtraMaxChoices, (s32)(sizeof(s_ExtraMaxChoices) / sizeof(s32)), Rules.RealisticMaxExtras, Direction ) );
            break;
        case ROW_BOSS_HEALTH:
            LocalCoop_SetConfigValue( "realistic_boss_health_percent",
                CoopNextChoice( s_BossHealthChoices, (s32)(sizeof(s_BossHealthChoices) / sizeof(s32)), Rules.BossHealthPerPlayerPct, Direction ) );
            break;
        case ROW_BOSS_DAMAGE:
            LocalCoop_SetConfigValue( "realistic_boss_damage_percent",
                CoopNextChoice( s_BossDamageChoices, (s32)(sizeof(s_BossDamageChoices) / sizeof(s32)), Rules.BossDamagePct, Direction ) );
            break;
        case ROW_BACK:
            return RESULT_BACK;
        default:
            return RESULT_NONE;
    }
    LocalCoop_ReloadRules();
    UpdateLabels();
    return RESULT_CHANGED;
}

void coop_difficulty_page::RenderHelp( const irect& Dialog, const char* pBackHelp ) const
{
    const s32 Row = FocusedRow();
    if( Row < 0 )
        return;
    const xbool bRealistic = ( m_Campaign == 3 );
    static const char* const s_Help[ROWS][2] =
    {
        { "Damage you take, ammo and drops.",             "Realistic Co-op: Medium, 100% health, more enemies." },
        { "Co-op enemy and boss health: Easy 100%,",           "Normal 150%, Hard 200% (+25% per player past 2)." },
        { "Extra enemies at their own spots, this much",  "more for each player after the first." },
        { "Most extra enemies alive at once",             "for each player after the first." },
        { "Boss health added for each player.",           "" },
        { "Damage a boss does to you.",                   "" },
        { "",                                                   "" },
    };
    const char* pLines[2] = { s_Help[Row][0], s_Help[Row][1] };
    if( Row == ROW_BACK )
        pLines[0] = pBackHelp ? pBackHelp : "";
    if( ( Row == ROW_ENEMY_HEALTH ) && bRealistic )
    {
        pLines[0] = "Realistic Co-op: enemies have 100% health.";
        pLines[1] = "Pick Easy, Medium or Hard above to choose it.";
    }
    else if( ( Row >= ROW_EXTRA ) && ( Row <= ROW_BOSS_DAMAGE ) && !bRealistic )
        pLines[1] = "Used only on Realistic Co-op.";
    const s32   iFont = g_UiMgr->FindFont( "small" );
    ui_font*    pFont = g_UiMgr->GetFont( iFont );
    const s32   Line  = pFont ? MAX( 12, pFont->GetLineHeight() + 2 ) : 18;
    s32 y = Dialog.b + 6;
    for( s32 i = 0; i < 2; i++, y += Line )
    {
        if( pLines[i][0] == 0 )
            continue;
        g_UiMgr->RenderText( iFont, irect( Dialog.l, y, Dialog.r, y + Line + 6 ),
                             ui_font::h_center | ui_font::v_top, xcolor( 200, 235, 200, 255 ), pLines[i] );
    }
}

#endif // A51_LOCAL_COOP
