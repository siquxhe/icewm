#ifndef ICEAGENT_PANEL_H
#define ICEAGENT_PANEL_H

#include "ywindow.h"
#include "ypointer.h"
#include "yaction.h"
#include "applet.h"
#include "ymsgbox.h"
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

// One selectable model reported by models.list.
struct IceAgentModel {
    std::string providerId;
    std::string modelId;
    std::string label;
};

// A pending tool approval requested by the core.
struct IceAgentApproval {
    std::string id;
    std::string tool;
    std::string arguments;
};

// IceAgentPanel: task bar applet for the built-in AI Agent.
//
// P1: owns the core IPC client and the native chat view. Clicking the badge
// toggles the chat window; the core process is spawned on panel construction
// when the IceAgentAutoStart preference is enabled.
// P2: right-click badge opens a menu with session switch, model switch,
// stop run, and context compaction; tool approvals are confirmed via a dialog.
class IceAgentPanel:
    public IApplet,
    private Picturer,
    public IceAgentCoreListener,
    public YActionListener,
    public YMsgBoxListener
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

    // Menu construction and action dispatch.
    void popupMainMenu(const XButtonEvent& up);
    void refreshSessions(const IceAgentJson& sessions);
    void refreshModels(const IceAgentJson& models);
    void buildSessionMenu();
    void buildModelMenu();

    // IceAgentCoreListener
    virtual void coreConnected() override;
    virtual void coreDisconnected(int reason) override;
    virtual void coreResponse(long id, const IceAgentFrame& frame, const std::string& method) override;
    virtual void coreEvent(const IceAgentFrame& frame) override;
    virtual void coreError(const std::string& message) override;

    // YActionListener
    virtual void actionPerformed(YAction action, unsigned int modifiers) override;

    // YMsgBoxListener: tool approval dialog.
    virtual void handleMsgBox(YMsgBox* msgbox, int operation) override;
    void showNextApproval();

    mstring fLabel;
    bool fPainted;
    YColorName fBg;
    YColorName fFg;
    YFont fFont;

    IceAgentCore* fCore;
    IceAgentView* fView;
    bool fViewVisible;

    bool fRunning;

    std::vector<IceAgentSession> fSessions;
    std::vector<IceAgentModel> fModels;
    std::vector<IceAgentApproval> fPendingApprovals;

    std::map<int, std::string> fActionToSession;
    std::map<int, IceAgentModel> fActionToModel;
    std::map<int, std::string> fActionToCommand;

    osmart<YMenu> fRootMenu;
    osmart<YMenu> fSessionMenu;
    osmart<YMenu> fModelMenu;
    YMsgBox* fApprovalBox;
};

#endif

// vim: set sw=4 ts=4 et:
