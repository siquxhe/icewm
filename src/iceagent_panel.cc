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

#include <cstdlib>
#include <string>

IceAgentPanel::IceAgentPanel(IAppletContainer* /*iapp*/, YWindow* parent):
    IApplet(this, parent),
    fLabel("Agent"),
    fPainted(false),
    fBg(&clrLabel),
    fFg(&clrLabelText),
    fFont(),
    fCore(nullptr),
    fView(nullptr),
    fViewVisible(false)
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
        // P2: populate the session switch menu from the session array.
    }
}

void IceAgentPanel::coreEvent(const IceAgentFrame& frame)
{
    fView->renderEvent(frame);
}

void IceAgentPanel::coreError(const std::string& message)
{
    fView->appendSystem(message);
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
