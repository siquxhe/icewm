/*
 * IceWM
 *
 * IceAgent task bar applet (P0 skeleton).
 */

#include "config.h"

#include "iceagent_panel.h"
#include "wpixmaps.h"
#include "base.h"
#include "prefs.h"

IceAgentPanel::IceAgentPanel(IAppletContainer* /*iapp*/, YWindow* parent):
    IApplet(this, parent),
    fLabel("Agent"),
    fPainted(false),
    fBg(&clrLabel),
    fFg(&clrLabelText),
    fFont()
{
    if (fFont == null)
        fFont = labelFontName;

    int w = fFont ? fFont->textWidth(fLabel) : 24;
    setSize(unsigned(w + 6), unsigned(taskBarGraphHeight));

    setTitle("IceAgent");
    setToolTip("IceAgent - AI Agent panel (skeleton)");
    show();
}

IceAgentPanel::~IceAgentPanel()
{
}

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
    setToolTip("IceAgent - AI Agent panel (skeleton)");
}

// vim: set sw=4 ts=4 et:
