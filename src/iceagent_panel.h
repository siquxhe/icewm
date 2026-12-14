#ifndef ICEAGENT_PANEL_H
#define ICEAGENT_PANEL_H

#include "ywindow.h"
#include "ypointer.h"
#include "yaction.h"
#include "applet.h"
#include "iceagent_core.h"

#include <map>
#include <string>
#include <vector>

class IAppletContainer;
class IceAgentView;
class YMenu;

// One known conversation reported by the core.
struct IceAgentSession {
    std::string id;
    std::string label;
};

// IceAgentPanel: task bar applet for the built-in AI Agent.
//
// P1: owns the core IPC client and the native chat view. Clicking the badge
// toggles the chat window; the core process is spawned on panel construction
// when the IceAgentAutoStart preference is enabled.
// P2: right-click badge opens the session switch menu.
class IceAgentPanel:
    public IApplet,
    private Picturer,
    public IceAgentCoreListener,
    public YActionListener
{
public:
    IceAgentPanel(IAppletContainer* iapp, YWindow* parent);
    virtual ~IceAgentPanel();

    virtual void handleClick(const XButtonEvent& up, int count) override;

private:
    virtual bool picture();
    virtual void updateToolTip();
    virtual void draw(Graphics& g);
    void toggleView();
    void popupSessionMenu(const XButtonEvent& up);
    void refreshSessions(const IceAgentJson& sessions);

    // IceAgentCoreListener
    virtual void coreConnected() override;
    virtual void coreDisconnected(int reason) override;
    virtual void coreResponse(long id, const IceAgentFrame& frame, const std::string& method) override;
    virtual void coreEvent(const IceAgentFrame& frame) override;
    virtual void coreError(const std::string& message) override;

    // YActionListener
    virtual void actionPerformed(YAction action, unsigned int modifiers) override;

    mstring fLabel;
    bool fPainted;
    YColorName fBg;
    YColorName fFg;
    YFont fFont;

    IceAgentCore* fCore;
    IceAgentView* fView;
    bool fViewVisible;

    std::vector<IceAgentSession> fSessions;
    std::map<int, std::string> fActionToSession;
    osmart<YMenu> fSessionMenu;
};

#endif

// vim: set sw=4 ts=4 et:
