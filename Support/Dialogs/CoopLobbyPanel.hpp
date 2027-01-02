//==============================================================================
//
//  CoopLobbyPanel.hpp
//
//  Online Co-op: the lobby to the right of a menu (owner 2026-12-31).  Top: who is there; for the
//  host the addresses the others can type; bottom: the chat.  Shown by the host's campaign menu and
//  by the page of a player who waits for the host (dlg_OnlineCoop.cpp).  The dialog forwards
//  navigation, accept, cancel and the mouse.
//
//==============================================================================

#ifndef COOP_LOBBY_PANEL_HPP
#define COOP_LOBBY_PANEL_HPP

#ifdef A51_LOCAL_COOP

#include "x_types.hpp"
#include "x_math.hpp"
#include "x_string.hpp"
#include "UI/ui_manager.hpp"
#include "UI/ui_dlg_vkeyboard.hpp"

class ui_font;

class coop_lobby_panel
{
public:
                coop_lobby_panel    ( void );
               ~coop_lobby_panel    ( void );

    void        Init                ( s32 UserID, xbool bHost );    // the lobby must exist
    void        Kill                ( void );
    xbool       IsOn                ( void ) const { return m_bOn; }
    void        Show                ( xbool bShow );                // hidden while another page needs the room
    void        Update              ( f32 DeltaTime );
    void        Render              ( const irect& Dialog );

    // TRUE: used up by the panel.
    xbool       Navigate            ( ui_navigation Code );         // right goes in, left comes back out
    xbool       Accept              ( void );
    xbool       Cancel              ( void );
    xbool       Delete              ( void );
    xbool       Hit                 ( s32 x, s32 y ) const;         // something to click (screen coordinates)
    xbool       PointerDown         ( s32 x, s32 y );
    xbool       IsFocused           ( void ) const { return m_bOn && m_bShow && (m_Focus >= 0); }
    xbool       IsWriting           ( void ) const { return m_bWriting; }
    xbool       IsLit               ( void ) const;     // the lobby lights up, not the menu

    void        OpenChat            ( void );                       // keyboard: type in the bar; controller: the on-screen keyboard
    void        CloseChat           ( void );
    static void RenderBand          ( const irect& Box );           // the menus' soft light, for a part that is chosen
#ifdef A51_LOCAL_COOP_QA
    void        QaType              ( const char* pText );          // TEST ONLY: typed in the bar, one key a frame
    void        QaAddress           ( void );                       // TEST ONLY: is the home address covered, and does it show?
#endif
    static void NextSkin            ( s32 Local );                  // the next one nobody has; saved
    static const char* SkinName     ( s32 Skin );                   // "Hazmat 1"

    // Breaks Text so that no line is wider than Width.  Returns the lines, joined by \n.
    static xstring Wrap             ( s32 iFont, const char* pText, s32 Width, s32* pLines = NULL );

private:
    enum { MAX_ROWS = 32 };
    struct row { xstring Text; xcolor Color; };

    void        SendLine            ( void );
    void        StopWriting         ( void );
    s32         ChatFocus           ( void ) const;
    irect       HomeBox             ( void ) const;
    void        ToggleHome          ( void );
    xbool       IsPointedAt         ( const irect& Box ) const;     // the mouse is over it
    void        Layout              ( const irect& Dialog );
    void        AddRows             ( row* pRows, s32& n, s32 Max, const char* pText, xcolor Color );
    static void TakeSkins           ( void );                       // the players' saved ones
    static void StoreSkin           ( s32 Local, s32 Skin );
    static xbool IsTaken            ( s32 Skin, s32 Before );

    xbool       m_bOn;
    xbool       m_bHost;
    xbool       m_bShow;
    s32         m_UserID;
    s32         m_Focus;            // -1: in the menu; 0..n-1: that player of this PC; then the home address, if there is one; last the chat
    s32         m_Portrait[12];
    irect       m_Dialog;
    irect       m_Screen;
    u32         m_Revision;         // what the layout was made of
    s32         m_Line;             // height of a text line
    irect       m_ListBox, m_InfoBox, m_ChatBox, m_SayBox;
    irect       m_PlayerBox[4];
    row         m_Info[MAX_ROWS];
    s32         m_nInfo;
    u32         m_HomeRows;         // which rows of m_Info show a home network's address
    xbool       m_bHomeShown;       // covered until he clicks it (owner 2027-01-01)
    row         m_Chat[MAX_ROWS];
    s32         m_nChat;
    xbool       m_bTyping;
    xbool       m_bTypeDone;
    xbool       m_bTypeOk;
    xbool       m_bWriting;         // in the bar
    xbool       m_bSent;            // just sent: the bar let go, Enter opens it again
    xbool       m_bEnter;           // the key is (still) down
    xbool       m_bEnterUsed;       // and was the bar's: no button of the menu gets it
    char        m_Say[72];
    s32         m_nSay;
    ui_typed_keys m_Keys;
#ifdef A51_LOCAL_COOP_QA
    xstring     m_QaKeys;
    s32         m_QaNext;
    s32         m_QaHold;           // frames that Enter still stays down
#endif
    xwstring    m_Typed;
};

#endif // A51_LOCAL_COOP
#endif // COOP_LOBBY_PANEL_HPP
