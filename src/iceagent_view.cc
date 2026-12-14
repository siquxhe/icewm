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

#include <string>

IceAgentView::IceAgentView(YWindow* parent):
    YWindow(parent),
    fCore(nullptr),
    fStatus(nullptr),
    fScroll(nullptr),
    fList(nullptr),
    fInput(nullptr),
    fDraft(nullptr)
{
    setTitle("IceAgent");

    fStatus = new YLabel("IceAgent: connecting...", this);

    fScroll = new YScrollView(this);
    fList = new YListBox(fScroll, fScroll);
    fScroll->setView(fList);

    fInput = new YInputLine(this, this);

    fStatus->show();
    fScroll->show();
    fList->show();
    fInput->show();

    // 子控件创建完成后再设尺寸：setSize() 会触发 configure()，此时指针必须已就位。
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
    // 构造早期（子控件尚未创建）可能被回调；此时直接返回，避免解引用空指针。
    if (!fStatus || !fScroll || !fInput)
        return;

    int w = r.width();
    int h = r.height();
    fStatus->setGeometry(YRect(0, 0, w, 22));
    fInput->setGeometry(YRect(0, h - 24, w, 24));
    fScroll->setGeometry(YRect(0, 22, w, h - 22 - 24));
}

void IceAgentView::appendEntry(const mstring& text)
{
    IceAgentEntry* entry = new IceAgentEntry(text);
    fList->addItem(entry);
}

void IceAgentView::appendEntry(const std::string& role, const std::string& text)
{
    const char* prefix = (role == "user") ? "你: " : "助手: ";
    appendEntry(mstring(prefix) + mstring(text.c_str()));
}

void IceAgentView::appendSystem(const std::string& text)
{
    appendEntry(mstring("系统: ") + mstring(text.c_str()));
}

void IceAgentView::setStatus(const std::string& text)
{
    if (fStatus)
        fStatus->setText(text.c_str());
}

IceAgentEntry* IceAgentView::ensureDraft(const mstring& prefix)
{
    if (fDraft == nullptr) {
        fDraft = new IceAgentEntry(prefix);
        fList->addItem(fDraft);
    }
    return fDraft;
}

void IceAgentView::finishDraft()
{
    fDraft = nullptr;
}

void IceAgentView::renderEvent(const IceAgentFrame& frame)
{
    if (frame.kind != IceAgentFrameEvent)
        return;

    std::string type = frame.event.getString("type");
    IceAgentJson data = frame.event.object("data");

    if (type == "run.state") {
        setStatus("状态: " + data.getString("state"));
    } else if (type == "text.delta") {
        std::string delta = data.getString("text");
        IceAgentEntry* draft = ensureDraft(mstring("助手: "));
        mstring current = draft->getText();
        draft->setText(current + mstring(delta.c_str()));
    } else if (type == "message.completed") {
        IceAgentJson msg = data.object("message");
        std::string role = msg.getString("role");
        std::string text = msg.getString("text");
        finishDraft();
        if (!text.empty())
            appendEntry(role, text);
    } else if (type == "tool.started") {
        setStatus("工具: " + data.getString("name"));
    } else if (type == "tool.completed") {
        setStatus("工具完成");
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

// vim: set sw=4 ts=4 et:
