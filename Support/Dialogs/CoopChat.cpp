//==============================================================================
//  CoopChat.cpp - see CoopChat.hpp
//==============================================================================

#include "Entropy.hpp"
#include "CoopChat.hpp"

#if defined( A51_LOCAL_COOP ) && !defined( X_EDITOR )

#include "CoopLobbyPanel.hpp"
#include "InputMgr/GamePad.hpp"
#include "NetworkMgr/NetworkMgr.hpp"
#include "NetworkMgr/Game/CoopLobby.hpp"
#include "NetworkMgr/Game/CoopWorld.hpp"
#include "NetworkMgr/Game/LocalCoop.hpp"
#include "UI/ui_dlg_vkeyboard.hpp"
#include "UI/ui_font.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_renderer.hpp"
#ifdef A51_LOCAL_COOP_QA
#include "Input/backend/sdl/qa_bot.hpp"
#include "Objects/Player/Player.hpp"
#include "StateMgr/StateMgr.hpp"
#endif

namespace
{
    enum { MAX_LINES = 6, MAX_ROWS = 10, TEXT_LENGTH = coop_lobby::TEXT_LENGTH };
    const f32 SHOW_TIME   = 9.0f;
    const f32 FADE_TIME   = 1.0f;
    const f32 HEALTH_ROOM = 76.0f;              // the health display below
    const f32 REPEAT_WAIT = 0.4f;
    const f32 REPEAT_NEXT = 0.05f;

    struct chat_line
    {
        char    Name[24];                       // empty: a note of the game
        char    Text[TEXT_LENGTH];
        f32     Left;                           // seconds
    };

    chat_line       s_Lines[MAX_LINES];         // oldest first
    s32             s_nLines     = 0;
    xbool           s_bWriting   = FALSE;
    xbool           s_bReleasing = FALSE;       // closed, but that key is still down
    xbool           s_bHinted    = FALSE;
    char            s_Say[TEXT_LENGTH];
    s32             s_nSay       = 0;
    ui_typed_keys   s_Keys;
    xbool           s_bEnter     = TRUE;        // was down in the last frame
    xbool           s_bBack      = FALSE;
    f32             s_BackTimer  = 0.0f;
    f32             s_Blink      = 0.0f;

#ifdef A51_LOCAL_COOP_QA
    xstring         s_QaKeys;
    s32             s_QaNext     = 0;
    vector3         s_QaFrom;
    f32             s_QaAfter    = 0.0f;

    player* QaPlayer( void )
    {
        for( slot_id ID = g_ObjMgr.GetFirst( object::TYPE_PLAYER ); ID != SLOT_NULL; ID = g_ObjMgr.GetNext( ID ) )
        {
            player* p = (player*)g_ObjMgr.GetObjectBySlot( ID );
            if( p && (p->GetLocalSlot() == 0) )
                return p;
        }
        return NULL;
    }

    s32 QaMoved( void )
    {
        player* p = QaPlayer();
        return p ? (s32)(p->GetPosition() - s_QaFrom).Length() : -1;
    }
#endif
}

//==============================================================================

//  The player of this PC who has the keyboard and mouse, or -1.
static s32 KeyboardPlayer( void )
{
    for( s32 i = 0; i < g_NetworkMgr.GetLocalPlayerCount(); i++ )
        if( g_GameInput.GetPlayerDevice( i ) == 0 )
            return i;
    return -1;
}

static void AddLine( const char* pName, const char* pText )
{
    if( s_nLines == MAX_LINES )
    {
        for( s32 i = 1; i < MAX_LINES; i++ )
            s_Lines[i - 1] = s_Lines[i];
        s_nLines--;
    }
    chat_line& L = s_Lines[s_nLines++];
    const char* const pFrom[2] = { pName, pText };
    char* const       pTo  [2] = { L.Name, L.Text };
    const s32         Size [2] = { (s32)sizeof(L.Name), (s32)sizeof(L.Text) };
    for( s32 k = 0; k < 2; k++ )                // plain characters only: it comes from another PC
    {
        s32 n = 0;
        for( ; pFrom[k] && pFrom[k][n] && (n < Size[k] - 1); n++ )
            pTo[k][n] = ((pFrom[k][n] >= 32) && (pFrom[k][n] < 127)) ? pFrom[k][n] : '?';
        pTo[k][n] = 0;
    }
    L.Left = SHOW_TIME;
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online chat line: %s: %s", L.Name, L.Text );
#endif
}

static void Close( void )
{
    s_bWriting   = FALSE;
    s_bReleasing = TRUE;
    s_nSay       = 0;
    s_Say[0]     = 0;
    input_ClearText();
#ifdef A51_LOCAL_COOP_QA
    s_QaKeys = "";
    s_QaNext = 0;
    qa_bot_Log( "online chat: closed, moved %d", (int)QaMoved() );
    if( player* p = QaPlayer() )
        s_QaFrom = p->GetPosition();
    s_QaAfter = 2.5f;
#endif
}

static void Open( void )
{
    s_bWriting  = TRUE;
    s_nSay      = 0;
    s_Say[0]    = 0;
    s_bBack     = TRUE;
    s_BackTimer = REPEAT_WAIT;
    s_Blink     = 0.0f;
    s_Keys.Reset();
#ifdef A51_LOCAL_COOP_QA
    qa_bot_Log( "online chat: opened" );
    if( player* p = QaPlayer() )
        s_QaFrom = p->GetPosition();
#endif
}

static void Send( void )
{
    const char* pText = s_Say;
    while( *pText == ' ' )
        pText++;
    if( *pText )
    {
        const s32 iPlayer = KeyboardPlayer();
        char      Name[24];
        x_strncpy( Name, coop_lobby::PlayerName( MAX( iPlayer, 0 ), (iPlayer < 0) ? 1 : g_NetworkMgr.GetLocalPlayerCount() ), sizeof(Name) - 1 );
        Name[sizeof(Name) - 1] = 0;
        if( coop_world::TellChat( Name, pText ) )
            AddLine( Name, pText );
        else
            AddLine( "", "Not sent: still connecting to the host." );
    }
    Close();
}

//==============================================================================

xbool coop_chat::IsWriting( void )
{
    return s_bWriting;
}

void coop_chat::Add( const char* pName, const char* pText )
{
    AddLine( pName, pText );
}

void coop_chat::Clear( void )
{
    s_nLines     = 0;
    s_bWriting   = s_bReleasing = s_bHinted = FALSE;
    s_bEnter     = TRUE;
}

//==============================================================================

static xbool IsDown( const input_snapshot& Snapshot, input_gadget Key )
{
    return Snapshot.IsPressed( Key ) || Snapshot.WasPressed( Key );
}

xbool coop_chat::Update( const input_snapshot& Snapshot, f32 DeltaTime, xbool bInLevel )
{
    const xbool bEnterDown = IsDown( Snapshot, INPUT_KBD_RETURN ) || IsDown( Snapshot, INPUT_KBD_NUMPADENTER );
    const xbool bEscape    = IsDown( Snapshot, INPUT_KBD_ESCAPE );
    const xbool bAlt       = IsDown( Snapshot, INPUT_KBD_LMENU )  || IsDown( Snapshot, INPUT_KBD_RMENU );
    const xbool bEnter     = bEnterDown && !s_bEnter && !bAlt;
    s_bEnter = bEnterDown;

    if( !OnlineCoop_IsActive() || !bInLevel )
    {
        // a menu, the end of the level
        if( s_bWriting )
            Close();
        s_bReleasing = FALSE;
        return FALSE;
    }

    for( s32 i = 0; i < s_nLines; i++ )
        s_Lines[i].Left = MAX( 0.0f, s_Lines[i].Left - DeltaTime );
    if( !s_bHinted && (coop_world::PlayerCount() > g_NetworkMgr.GetLocalPlayerCount()) )
    {
        s_bHinted = TRUE;
        AddLine( "", "Press Enter to write a message." );
    }

#ifdef A51_LOCAL_COOP_QA
    if( (s_QaAfter > 0.0f) && ((s_QaAfter -= DeltaTime) <= 0.0f) )
        qa_bot_Log( "online chat: after it moved %d, paused=%d", (int)QaMoved(), (int)g_StateMgr.IsPaused() );
#endif

    if( !s_bWriting )
    {
        if( s_bReleasing && (bEnterDown || bEscape) )
            return TRUE;
        s_bReleasing = FALSE;
        if( !bEnter )
            return FALSE;
        Open();
        return TRUE;
    }

    s_Blink += DeltaTime;
    char      Typed[8];
    const s32 n = s_Keys.Read( Typed, 8, DeltaTime );
#ifdef A51_LOCAL_COOP_QA
    if( (s_QaNext < s_QaKeys.GetLength()) && input_IsTextOn() )
    {
        const char Key[2] = { s_QaKeys.GetAt( s_QaNext++ ), 0 };
        input_PushText( Key );
    }
#endif
    for( s32 i = 0; (i < n) && (s_nSay < TEXT_LENGTH - 1); i++ )
    {
        s_Say[s_nSay++] = Typed[i];
        s_Say[s_nSay]   = 0;
    }

    // backspace, with repeat
    const xbool bBack = IsDown( Snapshot, INPUT_KBD_BACK );
    xbool       bErase = bBack && !s_bBack;
    if( bErase )
        s_BackTimer = REPEAT_WAIT;
    else if( bBack && ((s_BackTimer -= DeltaTime) <= 0.0f) )
    {
        bErase      = TRUE;
        s_BackTimer = REPEAT_NEXT;
    }
    s_bBack = bBack;
    if( bErase && (s_nSay > 0) )
        s_Say[--s_nSay] = 0;

    if( bEscape )
        Close();
    else if( bEnter )
        Send();
    return TRUE;
}

//==============================================================================

static s32 TextWidth( ui_font* pFont, const char* pText )
{
    irect Size;
    Size.Clear();
    if( *pText )
        pFont->TextSize( Size, pText );
    return Size.GetWidth();
}

void coop_chat::Render( const rect& Area, s32 LocalPlayer, xbool bOneView )
{
    if( !OnlineCoop_IsActive() || (!bOneView && (LocalPlayer != MAX( KeyboardPlayer(), 0 ))) )
        return;
    const s32 iFont = g_UiMgr->FindFont( "small" );
    ui_font*  pFont = g_UiMgr->GetFont( iFont );
    if( !pFont )
        return;

    irect Size;
    Size.Clear();
    pFont->TextSize( Size, "Ag" );
    const s32    LineH  = Size.GetHeight() + 1;
    const s32    L      = (s32)Area.Min.X;
    const s32    Width  = (s32)MIN( 300.0f, Area.GetWidth() * 0.6f );
    const s32    nMax   = MINMAX( 2, (s32)(Area.GetHeight() * 0.4f) / LineH, (s32)MAX_ROWS );
    s32          Bottom = (s32)(Area.Max.Y - HEALTH_ROOM);
    const xcolor Title( 255, 230, 140, 255 );
    const u32    Flags  = ui_font::h_left | ui_font::v_top;

    if( s_bWriting )
    {
        const irect Bar( L, Bottom - LineH - 4, L + Width, Bottom );
        const irect Text( Bar.l + 4, Bar.t + 2, Bar.r - 4, Bar.b );
        g_UIRenderer.DrawRect( Bar, xcolor( 0, 0, 0, 170 ) );
        g_UIRenderer.DrawRect( irect( Bar.l, Bar.b - 1, Bar.r, Bar.b ), Title );
        const char* pShow = s_Say;              // the end of a long line
        while( *pShow && (TextWidth( pFont, pShow ) > Text.GetWidth() - 4) )
            pShow++;
        if( s_nSay )
            pFont->RenderText( Text, Flags, XCOLOR_WHITE, pShow );
        else
            pFont->RenderText( Text, Flags, xcolor( 170, 190, 170, 255 ), " Enter: send   Esc: close" );
        if( x_fmod( s_Blink, 1.0f ) < 0.6f )
        {
            const s32 X = Text.l + TextWidth( pFont, pShow ) + 1;
            g_UIRenderer.DrawRect( irect( X, Bar.t + 3, X + 1, Bar.b - 3 ), Title );
        }
        Bottom = Bar.t - 3;
    }

    // upwards from the newest
    s32 nRows = 0;
    for( s32 i = s_nLines - 1; i >= 0; i-- )
    {
        const chat_line& Line = s_Lines[i];
        if( !s_bWriting && (Line.Left <= 0.0f) )
            break;
        char Name[32];
        char All [32 + TEXT_LENGTH];
        x_sprintf( Name, Line.Name[0] ? "%s: " : "%s", Line.Name );
        x_sprintf( All, "%s%s", Name, Line.Text );
        s32           n     = 0;
        const xstring Rows  = coop_lobby_panel::Wrap( iFont, All, Width - 8, &n );
        if( nRows + n > nMax )
            break;
        nRows += n;

        const f32   Shown = s_bWriting ? 1.0f : MIN( 1.0f, Line.Left / FADE_TIME );
        const u8    A     = (u8)(255.0f * Shown);
        const irect Box( L, Bottom - n * LineH - 2, L + Width, Bottom );
        g_UIRenderer.DrawRect( Box, xcolor( 0, 0, 0, (u8)(110.0f * Shown) ) );
        const char* p = (const char*)Rows;
        for( s32 Row = 0; Row < n; Row++ )
        {
            char Text[32 + TEXT_LENGTH];
            s32  k = 0;
            for( ; *p && (*p != '\n') && (k < (s32)sizeof(Text) - 1); p++ )
                Text[k++] = *p;
            Text[k] = 0;
            p += (*p == '\n');
            const s32 Y     = Box.t + 1 + Row * LineH;
            s32       X     = Box.l + 4;
            const s32 nName = x_strlen( Name );
            const char* pRest = Text;
            if( (Row == 0) && nName && (x_strncmp( Text, Name, nName ) == 0) )
            {
                pFont->RenderText( irect( X, Y, Box.r, Y + LineH + 2 ), Flags, xcolor( Title.R, Title.G, Title.B, A ), Name );
                X    += TextWidth( pFont, Name );
                pRest = Text + nName;
            }
            const xcolor Color = Line.Name[0] ? xcolor( 255, 255, 255, A ) : xcolor( 200, 235, 200, A );
            if( *pRest )
                pFont->RenderText( irect( X, Y, Box.r, Y + LineH + 2 ), Flags, Color, pRest );
        }
        Bottom = Box.t - 1;
    }

#ifdef A51_LOCAL_COOP_QA
    static s32 s_LoggedRows = -1;
    if( s_LoggedRows != nRows )
    {
        s_LoggedRows = nRows;
        qa_bot_Log( "online chat layout: %s view=%d rows=%d of %d top=%d area=%d,%d,%d,%d width=%d", (Bottom >= (s32)Area.Min.Y) ? "ok" : "BAD", (int)LocalPlayer,
                    (int)nRows, (int)nMax, (int)Bottom, (int)Area.Min.X, (int)Area.Min.Y, (int)Area.Max.X, (int)Area.Max.Y, (int)Width );
    }
#endif
}

//==============================================================================

#ifdef A51_LOCAL_COOP_QA
void coop_chat::QaType( const char* pText )
{
    s_QaKeys = pText;
    s_QaNext = 0;
}
#endif

#endif
