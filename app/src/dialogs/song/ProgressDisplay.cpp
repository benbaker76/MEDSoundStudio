#include "dialogs/song/ProgressDisplay.h"

#include "LangStrings.h"

#include <cstdio>

namespace song {

// ProgrDlg (vftable B5F200, 0x50 bytes): +76 the owner's cancelled flag.
class ProgressDisplay::ProgrDlg : public ui::Dialog {
public:
    explicit ProgrDlg(std::shared_ptr<bool> cancelled) : ui::Dialog(135), cancelled_(std::move(cancelled))
    {
        SetModal(false);
    }

protected:
    void OnCommand(int id, int code) override
    {
        // 0x490600 ProgrDlg::onCancel: Abort / Esc sets the flag
        if (id == ui::IDCANCEL)
            *cancelled_ = true;
        ui::Dialog::OnCommand(id, code);
    }

private:
    std::shared_ptr<bool> cancelled_;
};

// 0x4907F0
ProgressDisplay::ProgressDisplay(const std::string& text)
{
    auto d = std::make_unique<ProgrDlg>(cancelled_);
    ProgrDlg* p = d.get();
    p->onClosed = [this, p](int) {
        if (dlg_ == p)
            dlg_ = nullptr;
    };
    ui::Dialog::Show(std::move(d));
    dlg_ = dynamic_cast<ProgrDlg*>(ui::OpenDialog(135));
    if (!dlg_)
        return;
    if (!text.empty())
        dlg_->SetText(1183, text);
    SetPercent(0);
}

ProgressDisplay::~ProgressDisplay()
{
    if (dlg_) {
        dlg_->onClosed = nullptr;
        dlg_->End(ui::IDOK);
    }
}

// 0x490660
void ProgressDisplay::SetText(const std::string& s)
{
    if (dlg_)
        dlg_->SetText(1183, s);
}

// 0x490680
void ProgressDisplay::SetPercent(unsigned pct)
{
    if (!dlg_)
        return;
    char buf[60];
    std::snprintf(buf, sizeof buf, strings::Get(391).c_str(), long(pct));
    percent_ = pct;
    dlg_->SetPos(1184, int(pct));
    dlg_->SetText(1185, buf);
}

// 0x490700
bool ProgressDisplay::Update(unsigned pct)
{
    if (*cancelled_)
        return true;
    if (pct != percent_)
        SetPercent(pct);
    return false;
}

// 0x490640
void ProgressDisplay::Close()
{
    if (!*cancelled_ && dlg_) {
        ProgrDlg* d = dlg_;
        d->onClosed = nullptr;
        dlg_ = nullptr;
        d->End(ui::IDOK);
    }
}

} // namespace song
