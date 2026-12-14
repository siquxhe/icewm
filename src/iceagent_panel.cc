/*
 * IceWM
 *
 * IceAgent task bar applet.
 */

#include "config.h"

#include "iceagent_panel.h"
#include "iceagent_view.h"
#include "wpixmaps.h"
#include "base.h"
#include "prefs.h"
#include "yapp.h"
#include "ymenu.h"
#include "ymenuitem.h"

#include <cstdlib>
#include <string>

namespace {

std::string lastSegment(const std::string& path)
{
    if (path.empty())
        return std::string();
    size_t pos = path.find_last_of('/');
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

} // namespace

IceAgentPanel::IceAgentPanel(IAppletContainer* /*iapp*/, YWindow* parent):
    IApplet(this, parent),
    fLabel("Agent"),
    fPainted(false),
    fBg(&clrLabel),
    fFg(&clrLabelText),
    fFont(),
    fCore(nullptr),
    fView(nullptr),
    fViewVisible(false),
    fRunning(false),
    fApprovalBox(nullptr)
{
    if (fFont == null)
        fFont = labelFontName;

    int w = fFont ? fFont->textWidth(fLabel) : 24;
    setSize(unsigned(w + 6), unsigned(taskBarGraphHeight));

    setTitle("IceAgent");
    setToolTip("IceAgent - AI Agent panel");
    show();

    fCore = new IceAgentCore();
    fCore->setListener(this);

    fView = new IceAgentView(nullptr);
    fView->setCore(fCore);
    fView->hide();

    const char* cmd = iceagentCoreCommand;
    if (iceagentAutoStart && cmd != nullptr && cmd[0] != '\0') {
        const char* home = getenv("HOME");
        std::string appRoot = std::string(home ? home : "") + "/.local/share/iceagent";
        fCore->start(cmd, appRoot);
    } else {
        fView->appendSystem("Core not configured: set the launch command in IceAgentCoreCommand");
    }
}

IceAgentPanel::~IceAgentPanel()
{
    if (fApprovalBox) {
        delete fApprovalBox;
        fApprovalBox = nullptr;
    }
    if (fCore)
        fCore->stop();
    delete fView;
    delete fCore;
}

void IceAgentPanel::toggleView()
{
    if (fViewVisible) {
        fView->hide();
        fViewVisible = false;
    } else {
        fView->show();
        fView->raise();
        fViewVisible = true;
    }
}

void IceAgentPanel::handleClick(const XButtonEvent& up, int /*count*/)
{
    if (up.button == 1)
        toggleView();
    else if (up.button == 3)
        popupMainMenu(up);
}

// ---------------------------------------------------------------------------
// Menu construction
// ---------------------------------------------------------------------------

void IceAgentPanel::refreshSessions(const IceAgentJson& sessions)
{
    fSessions.clear();
    int n = sessions.arraySize();
    for (int i = 0; i < n; ++i) {
        IceAgentJson s = sessions.item(i);
        std::string id = s.getString("id");
        if (id.empty())
            continue;
        std::string project = lastSegment(s.getString("project"));
        std::string model = s.getString("modelId");
        std::string label = project.empty() ? model : project + " · " + model;
        fSessions.push_back({ id, label });
    }
}

void IceAgentPanel::refreshModels(const IceAgentJson& models)
{
    fModels.clear();
    int n = models.arraySize();
    for (int i = 0; i < n; ++i) {
        IceAgentJson m = models.item(i);
        std::string id = m.getString("id");
        if (id.empty())
            continue;
        std::string providerName = m.getString("providerName");
        std::string name = m.getString("name");
        if (name.empty())
            name = id;
        std::string label = providerName.empty() ? name : providerName + " · " + name;
        fModels.push_back({ m.getString("providerId"), id, label });
    }
}

void IceAgentPanel::buildSessionMenu()
{
    if (!fSessionMenu)
        fSessionMenu = new YMenu();
    fSessionMenu->removeAll();
    fActionToSession.clear();

    if (fSessions.empty()) {
        fSessionMenu->addItem("No sessions", -2, mstring(""), actionNull)->setEnabled(false);
    } else {
        for (size_t i = 0; i < fSessions.size(); ++i) {
            YAction action;
            fActionToSession[action.ident()] = fSessions[i].id;
            fSessionMenu->addItem(mstring(fSessions[i].label.c_str()), -2,
                                  mstring(fSessions[i].id.c_str()), action);
        }
    }
}

void IceAgentPanel::buildModelMenu()
{
    if (!fModelMenu)
        fModelMenu = new YMenu();
    fModelMenu->removeAll();
    fActionToModel.clear();

    if (fModels.empty()) {
        fModelMenu->addItem("No models", -2, mstring(""), actionNull)->setEnabled(false);
    } else {
        for (size_t i = 0; i < fModels.size(); ++i) {
            YAction action;
            fActionToModel[action.ident()] = fModels[i];
            fModelMenu->addItem(mstring(fModels[i].label.c_str()), -2,
                                mstring(fModels[i].modelId.c_str()), action);
        }
    }
}

void IceAgentPanel::popupMainMenu(const XButtonEvent& up)
{
    fRootMenu = new YMenu();
    fRootMenu->setActionListener(this);

    buildSessionMenu();
    buildModelMenu();

    fRootMenu->addSubmenu("Sessions", -2, fSessionMenu);
    fRootMenu->addSubmenu("Model", -2, fModelMenu);
    fRootMenu->addSeparator();

    YAction stopAction;
    fActionToCommand[stopAction.ident()] = "stop";
    fRootMenu->addItem("Stop run", -2, mstring(""), stopAction);

    YAction compactAction;
    fActionToCommand[compactAction.ident()] = "compact";
    fRootMenu->addItem("Compact context", -2, mstring(""), compactAction);

    fRootMenu->popup(nullptr, nullptr, nullptr, up.x_root, up.y_root,
                     YPopupWindow::pfCanFlipVertical |
                     YPopupWindow::pfCanFlipHorizontal |
                     YPopupWindow::pfPopupMenu);
}

// ---------------------------------------------------------------------------
// IceAgentCoreListener
// ---------------------------------------------------------------------------

void IceAgentPanel::coreConnected()
{
    fView->setStatus("Core connected");
    fCore->appInfo();
    fCore->listProviders();
    fCore->listSessions();
    fCore->listModels();
}

void IceAgentPanel::coreDisconnected(int reason)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d", reason);
    fView->setStatus("Core disconnected: " + std::string(buf));
}

void IceAgentPanel::coreResponse(long /*id*/, const IceAgentFrame& frame, const std::string& method)
{
    if (!frame.result.valid()) {
        if (frame.error.valid())
            fView->appendSystem(frame.error.getString("message"));
        return;
    }

    if (method == "app.info") {
        std::string active = frame.result.getString("activeSessionId");
        if (!active.empty())
            fCore->requestSnapshot(active);
    } else if (method == "session.snapshot" || method == "sessions.open") {
        fView->renderSnapshot(frame.result);
    } else if (method == "sessions.list") {
        refreshSessions(frame.result);
    } else if (method == "models.list") {
        refreshModels(frame.result);
    } else if (method == "session.model") {
        std::string model = frame.result.getString("modelId");
        fView->setStatus("Model: " + model);
    }
}

void IceAgentPanel::coreEvent(const IceAgentFrame& frame)
{
    if (frame.kind != IceAgentFrameEvent)
        return;

    std::string type = frame.event.getString("type");
    IceAgentJson data = frame.event.object("data");

    if (type == "approval.requested") {
        std::string id = data.getString("id");
        if (!id.empty()) {
            std::string tool = data.getString("tool");
            IceAgentJson args = data.object("arguments");
            std::string arguments = args.valid() ? args.dump() : std::string();
            fPendingApprovals.push_back({ id, tool, arguments });
            showNextApproval();
        }
        return;
    }

    if (type == "approval.resolved") {
        std::string state = data.getBool("allowed") ? "approved" : "denied";
        fView->appendSystem("Approval " + state);
        return;
    }

    if (type == "run.state") {
        std::string state = data.getString("state");
        fRunning = (state == "starting" || state == "running" ||
                    state == "compacting" || state == "stopping");
    }

    fView->renderEvent(frame);
}

void IceAgentPanel::coreError(const std::string& message)
{
    fView->appendSystem(message);
}

// ---------------------------------------------------------------------------
// Action dispatch
// ---------------------------------------------------------------------------

void IceAgentPanel::actionPerformed(YAction action, unsigned int /*modifiers*/)
{
    auto sessionIt = fActionToSession.find(action.ident());
    if (sessionIt != fActionToSession.end()) {
        if (fCore)
            fCore->openSession(sessionIt->second);
        return;
    }

    auto modelIt = fActionToModel.find(action.ident());
    if (modelIt != fActionToModel.end()) {
        if (fCore)
            fCore->selectModel(modelIt->second.providerId, modelIt->second.modelId);
        return;
    }

    auto commandIt = fActionToCommand.find(action.ident());
    if (commandIt == fActionToCommand.end())
        return;

    if (!fCore)
        return;
    if (commandIt->second == "stop")
        fCore->stopRun();
    else if (commandIt->second == "compact")
        fCore->compactContext("");
}

// ---------------------------------------------------------------------------
// Approval dialog
// ---------------------------------------------------------------------------

void IceAgentPanel::showNextApproval()
{
    if (fApprovalBox || fPendingApprovals.empty())
        return;

    const IceAgentApproval& approval = fPendingApprovals.front();
    std::string text = "Tool: " + approval.tool + "\nArguments: " + approval.arguments;

    fApprovalBox = new YMsgBox(YMsgBox::mbBoth, "Approve action", text.c_str(), this);
}

void IceAgentPanel::handleMsgBox(YMsgBox* msgbox, int operation)
{
    if (fPendingApprovals.empty()) {
        delete msgbox;
        fApprovalBox = nullptr;
        return;
    }

    IceAgentApproval approval = fPendingApprovals.front();
    fPendingApprovals.erase(fPendingApprovals.begin());

    bool allowed = (operation == YMsgBox::mbOK);
    if (fCore)
        fCore->respondApproval(approval.id, allowed);

    delete msgbox;
    fApprovalBox = nullptr;
    showNextApproval();
}

// ---------------------------------------------------------------------------
// Applet painting
// ---------------------------------------------------------------------------

bool IceAgentPanel::picture()
{
    bool create = (hasPixmap() == false);
    Graphics G(getPixmap(), width(), height(), depth());

    if (create)
        G.clear();

    if (!fPainted) {
        draw(G);
        fPainted = true;
        return true;
    }
    return create;
}

void IceAgentPanel::draw(Graphics& g)
{
    g.setColor(fBg);
    g.fillRect(0, 0, width(), height());

    if (fFont) {
        g.setColor(fFg);
        g.setFont(fFont);
        int y = 1 + fFont->ascent();
        g.drawChars(fLabel, 3, y);
    }
}

void IceAgentPanel::updateToolTip()
{
    setToolTip("IceAgent - AI Agent panel");
}

// vim: set sw=4 ts=4 et:
