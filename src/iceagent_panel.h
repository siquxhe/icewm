#ifndef ICEAGENT_PANEL_H
#define ICEAGENT_PANEL_H

#include "ywindow.h"
#include "ypointer.h"
#include "yaction.h"
#include "applet.h"
#include "iceagent_core.h"

class IAppletContainer;
class IceAgentView;

// IceAgentPanel: task bar applet for the built-in AI Agent.
//
// P1: owns the core IPC client and the native chat view. Clicking the badge
// toggles the chat window; the core process is spawned on panel construction
// when the IceAgentAutoStart preference is enabled.
class IceAgentPanel:
    public IApplet,
    private Picturer,
    public IceAgentCoreListener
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

    // IceAgentCoreListener
    virtual void coreConnected() override;
    virtual void coreDisconnected(int reason) override;
    virtual void coreResponse(long id, const IceAgentFrame& frame, const std::string& method) override;
    virtual void coreEvent(const IceAgentFrame& frame) override;
    virtual void coreError(const std::string& message) override;

    mstring fLabel;
    bool fPainted;
    YColorName fBg;
    YColorName fFg;
    YFont fFont;

    IceAgentCore* fCore;
    IceAgentView* fView;
    bool fViewVisible;
};

#endif

// vim: set sw=4 ts=4 et:
