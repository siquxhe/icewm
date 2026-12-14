#ifndef ICEAGENT_VIEW_H
#define ICEAGENT_VIEW_H

#include "ywindow.h"
#include "yicon.h"
#include "ylistbox.h"
#include "yinputline.h"
#include "mstring.h"
#include "iceagent_json.h"

class YLabel;
class YScrollView;
class IceAgentCore;

// One conversation row in the history list.
class IceAgentEntry : public YListItem {
public:
    IceAgentEntry(const mstring& text) : fText(text) { }
    virtual mstring getText() { return fText; }
    void setText(const mstring& text) { fText = text; }
private:
    mstring fText;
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
    IceAgentEntry* ensureDraft(const mstring& prefix);
    void finishDraft();
    void appendEntry(const mstring& text);

    IceAgentCore* fCore;
    YLabel* fStatus;
    YScrollView* fScroll;
    YListBox* fList;
    YInputLine* fInput;
    IceAgentEntry* fDraft;
};

#endif

// vim: set sw=4 ts=4 et:
