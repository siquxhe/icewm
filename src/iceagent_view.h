#ifndef ICEAGENT_VIEW_H
#define ICEAGENT_VIEW_H

#include "ywindow.h"
#include "yscrollbar.h"
#include "yscrollview.h"
#include "ypaint.h"
#include "mstring.h"
#include "yinputline.h"
#include "iceagent_json.h"

#include <vector>
#include <string>

class YLabel;
class YScrollView;
class IceAgentCore;

// One wrapped conversation row in the history list. Long text is broken at
// the panel width, so entries never push a horizontal scrollbar.
struct IceAgentHistoryRow {
    std::string text;      // original text, including the "You: "/"Assistant: " prefix
    std::vector<std::string> lines; // wrapped lines (split at panel width)
    int lineCount;
};

// IceAgentHistory: a lightweight self-drawn vertical message list. It is both
// a YScrollable and the scrollbar listener, mirroring the offset/paint model
// used by YListBox, but with per-row wrapped heights instead of a fixed line
// height. Only vertical scrolling is supported; the content width follows the
// viewport so long messages wrap instead of scrolling sideways.
class IceAgentHistory :
    public YWindow,
    public YScrollable,
    public YScrollBarListener
{
public:
    IceAgentHistory(YScrollView* view, YWindow* parent);

    int addRow(const std::string& text);
    void updateRow(int index, const std::string& text);
    void removeRow(int index);
    void clearRows();
    int rowCount() const { return int(fRows.size()); }
    const std::string& rowText(int index) const { return fRows.at(index).text; }

    // YScrollable
    virtual unsigned contentWidth() override;
    virtual unsigned contentHeight() override;

    // YScrollBarListener
    virtual void scroll(YScrollBar* scroll, int delta) override;
    virtual void move(YScrollBar* scroll, int pos) override;

    virtual void configure(const YRect2& r) override;
    virtual void paint(Graphics& g, const YRect& r) override;
    virtual void handleButton(const XButtonEvent& button) override;

private:
    int rowHeight(const IceAgentHistoryRow& row) const;
    void wrapRow(IceAgentHistoryRow& row);
    void relayout();
    void resetScrollBars();
    void clampOffset();

    YScrollView* fView;
    YScrollBar* fVBar;
    YFont fFont;
    int fOffsetY;
    GraphicsBuffer fGraphics;
    std::vector<IceAgentHistoryRow> fRows;
};

// IceAgentView: native chat panel window. History list on top, an input
// line at the bottom. It renders frames dispatched by the IPC client; the
// panel owns the core connection.
class IceAgentView :
    public YWindow,
    public YInputListener
{
public:
    IceAgentView(YWindow* parent);
    virtual ~IceAgentView();

    void setCore(IceAgentCore* core) { fCore = core; }

    // Rendering entry points invoked from the panel/core listener.
    void appendEntry(const std::string& role, const std::string& text);
    void appendSystem(const std::string& text);
    void setStatus(const std::string& text);
    void renderEvent(const IceAgentFrame& frame);

    // P1: restore history from a session.snapshot response.
    void clearHistory();
    void renderSnapshot(const IceAgentJson& result);

    // YInputListener
    virtual void inputReturn(YInputLine* input, bool control);
    virtual void inputEscape(YInputLine* input);
    virtual void inputLostFocus(YInputLine* input);

    virtual void configure(const YRect2& r) override;

private:
    int ensureDraft(const std::string& prefix);
    void finishDraft();
    void appendEntry(const std::string& text);

    IceAgentCore* fCore;
    YLabel* fStatus;
    YScrollView* fScroll;
    IceAgentHistory* fHistory;
    YInputLine* fInput;
    int fDraft;
    std::string fLastSystem;
};

#endif

// vim: set sw=4 ts=4 et:
