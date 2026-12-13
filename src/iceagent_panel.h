#ifndef ICEAGENT_PANEL_H
#define ICEAGENT_PANEL_H

#include "ywindow.h"
#include "ypointer.h"
#include "yaction.h"
#include "applet.h"

class IAppletContainer;

// IceAgentPanel: task bar applet for the built-in AI Agent.
//
// P0 skeleton: renders a static label badge in the task bar. The native
// chat panel, IPC client and core process wiring are added in later stages.
class IceAgentPanel:
    public IApplet,
    private Picturer
{
public:
    IceAgentPanel(IAppletContainer* iapp, YWindow* parent);
    virtual ~IceAgentPanel();

private:
    virtual bool picture();
    virtual void updateToolTip();

    void draw(Graphics& g);

    mstring fLabel;
    bool fPainted;
    YColorName fBg;
    YColorName fFg;
    YFont fFont;
};

#endif

// vim: set sw=4 ts=4 et:
