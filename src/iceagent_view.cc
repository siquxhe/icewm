/*
 * IceWM
 *
 * IceAgent native chat panel view.
 */

#include "config.h"
#include "iceagent_view.h"
#include "iceagent_core.h"
#include "ylabel.h"
#include "yscrollview.h"
#include "prefs.h"

#include <string>
#include <algorithm>

namespace {

static const int PADX = 6;
static const int PADY = 4;

static YColorName listBoxBg(&clrListBox);
static YColorName listBoxFg(&clrListBoxText);

// Return the length in bytes of the UTF-8 character starting at s.
static int utf8CharLen(const char* s, int avail) {
    unsigned char c = static_cast<unsigned char>(s[0]);
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

} // namespace

// ===========================================================================
// IceAgentHistory
// ===========================================================================

IceAgentHistory::IceAgentHistory(YScrollView* view, YWindow* parent):
    YWindow(parent),
    fView(view),
    fVBar(nullptr),
    fOffsetY(0),
    fGraphics(this)
{
    if (!fFont)
        fFont = listBoxFontName;
    addStyle(wsNoExpose);
    if (fView)
        fVBar = fView->getVerticalScrollBar();
    if (fVBar)
        fVBar->setScrollBarListener(this);
    setTitle("IceAgentHistory");
}

int IceAgentHistory::rowHeight(const IceAgentHistoryRow& row) const {
    return row.lineCount * (fFont ? fFont->height() : 8) + 2 * PADY;
}

void IceAgentHistory::wrapRow(IceAgentHistoryRow& row) {
    row.lines.clear();
    int maxW = std::max(40, int(width()) - 2 * PADX);
    const std::string& s = row.text;
    size_t n = s.size();
    size_t start = 0;
    size_t i = 0;

    while (i < n) {
        int clen = utf8CharLen(s.c_str() + i, int(n - i));
        if (i + clen > n)
            clen = int(n - i);

        if (s[i] == '\n') {
            row.lines.push_back(s.substr(start, i - start));
            start = i + 1;
            i += clen;
            continue;
        }

        size_t candEnd = i + clen;
        int w = fFont->textWidth(s.c_str() + start, int(candEnd - start));
        if (candEnd - start > 0 && w > maxW) {
            // Wrap before this character. The current character starts the
            // next line; leading spaces are kept by the next evaluation.
            row.lines.push_back(s.substr(start, i - start));
            start = i;
            continue;
        }
        i += clen;
    }
    row.lines.push_back(s.substr(start, n - start));
    row.lineCount = int(row.lines.size());
}

void IceAgentHistory::relayout() {
    for (size_t i = 0; i < fRows.size(); ++i)
        wrapRow(fRows[i]);
    fOffsetY = std::max(0, int(contentHeight()) - int(height()));
}

void IceAgentHistory::resetScrollBars() {
    if (fVBar) {
        fVBar->setValues(fOffsetY, height(), 0, contentHeight());
        fVBar->setBlockIncrement(height());
        fVBar->setUnitIncrement(fFont ? fFont->height() : 8);
    }
    // Re-evaluate scrollbar visibility and geometry against the new content height.
    if (fView)
        fView->layout();
}

void IceAgentHistory::clampOffset() {
    int maxOff = std::max(0, int(contentHeight()) - int(height()));
    if (fOffsetY < 0)
        fOffsetY = 0;
    if (fOffsetY > maxOff)
        fOffsetY = maxOff;
}

int IceAgentHistory::addRow(const std::string& text) {
    IceAgentHistoryRow row;
    row.text = text;
    row.lineCount = 0;
    wrapRow(row);
    fRows.push_back(row);
    fOffsetY = std::max(0, int(contentHeight()) - int(height()));
    resetScrollBars();
    fGraphics.paint();
    return int(fRows.size()) - 1;
}

void IceAgentHistory::updateRow(int index, const std::string& text) {
    if (index < 0 || index >= int(fRows.size()))
        return;
    fRows[index].text = text;
    wrapRow(fRows[index]);
    fOffsetY = std::max(0, int(contentHeight()) - int(height()));
    resetScrollBars();
    fGraphics.paint();
}

void IceAgentHistory::removeRow(int index) {
    if (index < 0 || index >= int(fRows.size()))
        return;
    fRows.erase(fRows.begin() + index);
    fOffsetY = std::max(0, int(contentHeight()) - int(height()));
    resetScrollBars();
    fGraphics.paint();
}

void IceAgentHistory::clearRows() {
    fRows.clear();
    fOffsetY = 0;
    resetScrollBars();
    fGraphics.paint();
}

unsigned IceAgentHistory::contentWidth() {
    return width();
}

unsigned IceAgentHistory::contentHeight() {
    unsigned h = 0;
    for (size_t i = 0; i < fRows.size(); ++i)
        h += rowHeight(fRows[i]);
    return h;
}

void IceAgentHistory::scroll(YScrollBar* scroll, int delta) {
    if (scroll == fVBar) {
        fOffsetY += delta;
        clampOffset();
        fGraphics.paint();
    }
}

void IceAgentHistory::move(YScrollBar* scroll, int pos) {
    if (scroll == fVBar) {
        fOffsetY = pos;
        clampOffset();
        fGraphics.paint();
    }
}

void IceAgentHistory::handleButton(const XButtonEvent& button) {
    // Forward mouse wheel (Button4 up / Button5 down) to the vertical bar so
    // the history can be scrolled without clicking the bar itself.
    if (fVBar && fVBar->handleScrollMouse(button))
        return;
    YWindow::handleButton(button);
}

void IceAgentHistory::configure(const YRect2& rr) {
    YWindow::configure(rr);
    if (!rr.resized())
        return;
    relayout();
    resetScrollBars();
    fGraphics.paint();
}

void IceAgentHistory::paint(Graphics& g, const YRect& r) {
    g.setFont(fFont);
    int y = 0;
    for (size_t i = 0; i < fRows.size(); ++i) {
        IceAgentHistoryRow& row = fRows[i];
        int h = rowHeight(row);
        int top = y - fOffsetY;
        if (top + h >= int(r.y()) && top <= int(r.y() + r.height())) {
            g.setColor(listBoxBg);
            g.fillRect(0, top, width(), h);
            g.setColor(listBoxFg);
            for (size_t k = 0; k < row.lines.size(); ++k) {
                int ty = top + PADY + int(k) * fFont->height();
                g.drawChars(row.lines[k].c_str(), 0,
                            int(row.lines[k].size()), PADX, ty);
            }
        }
        y += h;
    }
    int restTop = y - fOffsetY;
    g.setColor(listBoxBg);
    g.fillRect(0, restTop, width(), std::max(0, int(height()) - restTop));
}

// ===========================================================================
// IceAgentView
// ===========================================================================

IceAgentView::IceAgentView(YWindow* parent):
    YWindow(parent),
    fCore(nullptr),
    fStatus(nullptr),
    fScroll(nullptr),
    fHistory(nullptr),
    fInput(nullptr),
    fDraft(-1)
{
    setTitle("IceAgent");

    fStatus = new YLabel("IceAgent: connecting...", this);

    fScroll = new YScrollView(this);
    fHistory = new IceAgentHistory(fScroll, fScroll);
    fScroll->setView(fHistory);

    fInput = new YInputLine(this, this);

    fStatus->show();
    fScroll->show();
    fHistory->show();
    fInput->show();

    // Set the size after child widgets exist: setSize() triggers configure(),
    // at which point the pointers must already be in place.
    setSize(480, 360);
}

IceAgentView::~IceAgentView()
{
}

void IceAgentView::configure(const YRect2& r)
{
    YWindow::configure(r);
    if (!r.resized())
        return;
    // configure() may fire early before child widgets exist; bail out to
    // avoid dereferencing a null pointer.
    if (!fStatus || !fScroll || !fInput)
        return;

    int w = r.width();
    int h = r.height();
    fStatus->setGeometry(YRect(0, 0, w, 22));
    fInput->setGeometry(YRect(0, h - 24, w, 24));
    fScroll->setGeometry(YRect(0, 22, w, h - 22 - 24));
}

void IceAgentView::appendEntry(const std::string& text)
{
    fHistory->addRow(text);
}

void IceAgentView::appendEntry(const std::string& role, const std::string& text)
{
    const char* prefix = (role == "user") ? "You: " : "Assistant: ";
    appendEntry(std::string(prefix) + text);
}

void IceAgentView::appendSystem(const std::string& text)
{
    // Collapse consecutive identical system notices (for example a compaction
    // failure reported both as a context.compacted event and an error event).
    if (!fLastSystem.empty() && fLastSystem == text)
        return;
    fLastSystem = text;
    appendEntry(std::string("System: ") + text);
}

void IceAgentView::setStatus(const std::string& text)
{
    if (fStatus)
        fStatus->setText(text.c_str());
}

int IceAgentView::ensureDraft(const std::string& prefix)
{
    if (fDraft < 0)
        fDraft = fHistory->addRow(prefix);
    return fDraft;
}

void IceAgentView::finishDraft()
{
    if (fDraft >= 0) {
        fHistory->removeRow(fDraft);
        fDraft = -1;
    }
}

void IceAgentView::renderEvent(const IceAgentFrame& frame)
{
    if (frame.kind != IceAgentFrameEvent)
        return;

    std::string type = frame.event.getString("type");
    IceAgentJson data = frame.event.object("data");

    if (type == "run.state") {
        setStatus("State: " + data.getString("state"));
    } else if (type == "text.delta") {
        std::string delta = data.getString("text");
        int draft = ensureDraft("Assistant: ");
        std::string current = fHistory->rowText(draft);
        fHistory->updateRow(draft, current + delta);
    } else if (type == "message.completed") {
        IceAgentJson msg = data.object("message");
        std::string role = msg.getString("role");
        std::string text = msg.getString("text");
        // Remove the streaming draft row first, then commit the final message.
        finishDraft();
        // The user's own message was already echoed locally on inputReturn();
        // skip the completion event for it to avoid a duplicated row.
        if (role != "user" && !text.empty())
            appendEntry(role, text);
    } else if (type == "tool.started") {
        setStatus("Tool: " + data.getString("name"));
    } else if (type == "tool.completed") {
        std::string name = data.getString("name");
        bool isError = data.getBool("isError");
        setStatus(std::string("Tool ") + (isError ? "failed: " : "finished: ") + name);
    } else if (type == "context.compacted") {
        if (data.getBool("aborted")) {
            appendSystem("Context compaction aborted");
        } else if (!data.getString("error").empty()) {
            appendSystem("Compaction failed: " + data.getString("error"));
        } else {
            appendSystem("Context compacted");
        }
    } else if (type == "error") {
        appendSystem(data.getString("message"));
    }
}

void IceAgentView::inputReturn(YInputLine* /*input*/, bool /*control*/)
{
    mstring text = fInput->getText();
    if (text.isEmpty())
        return;

    if (fCore)
        fCore->sendMessage(std::string(text.c_str()));
    appendEntry("user", std::string(text.c_str()));
    fInput->setText("", false);
}

void IceAgentView::inputEscape(YInputLine* /*input*/)
{
    fInput->setText("", false);
}

void IceAgentView::inputLostFocus(YInputLine* /*input*/)
{
}

void IceAgentView::clearHistory()
{
    if (!fHistory)
        return;
    fHistory->clearRows();
    fDraft = -1;
    fLastSystem.clear();
}

void IceAgentView::renderSnapshot(const IceAgentJson& result)
{
    clearHistory();
    IceAgentJson messages = result.object("messages");
    int n = messages.arraySize();
    for (int i = 0; i < n; ++i) {
        IceAgentJson m = messages.item(i);
        std::string role = m.getString("role");
        std::string text = m.getString("text");
        if (!text.empty())
            appendEntry(role, text);
    }
}

// vim: set sw=4 ts=4 et:
