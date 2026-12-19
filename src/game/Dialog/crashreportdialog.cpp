// ============================================================================
// src/game/Dialog/crashreportdialog.cpp -- the crash report prompt (NOT RETAIL)
// ============================================================================
// CrashReportDialog.h has the design. Standalone code, not a retail body: the guards are ours to
// place, and a failed step logs one `[CrashReport]` line and leaves the menu as retail's.
// ============================================================================

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "ui/TextElement.h"
#include "ui/ButtonElement.h"
#include "ui/CheckElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/DialogInstance.h"
#include "ui/UserInterface.h"
#include "ui/StringTable.h"
#include "ui/String.h"
#include "ui/Dialog.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "system/Filename.h"
#include "system/MemoryAllocator.h"
#include "Dialog/CrashReportDialog.h"
#include "Dialog/MainMenuDialog.h"
#include "crash_report.h"         // src/diag: the pending report and the four answers
#include "crash_report_rules.h"   // DisplayLines

#include <cstdint>
#include <cstdio>
#include <new>
#include <string>
#include <vector>

namespace {

constexpr const char* kDialogRsc = "Dialog/CrashReport.rsc";

// The buttons' element ids.
constexpr int32_t kIdSend = 100;
constexpr int32_t kIdDontSend = 101;
constexpr int32_t kIdNever = 102;

// The list shows this much of the report; the rest is counted in its last line and sent all the same.
constexpr size_t kMaxShownLines = 400;

// The anonymity line's colour (ARGB): the warm yellow of the game's highlighted text.
constexpr uint32_t kAnonymousColor = 0xFFFFD870u;

const UI::Dialog* LoadDialog(const char* path) {
    if (!::Object::ExternalFactory::_singleton) return nullptr;
    const ::Object::External* ext = ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename(path));
    if (!::Object::IsDerivedFromNullSafe(ext, UI::Dialog::TypeId())) {
        std::fprintf(stderr, "[CrashReport] %s did not load as a UI::Dialog: no prompt\n", path);
        return nullptr;
    }
    return static_cast<const UI::Dialog*>(ext);
}

UI::TextElement* AsText(UI::Element* e) {
    if (!::Object::IsDerivedFromNullSafe(e, UI::TextElement::TypeId())) return nullptr;
    return static_cast<UI::TextElement*>(e);
}

UI::Element* Find(UI::DialogInstance* d, const char* name) {
    return d->FindElement(System::String(name)).Get();
}

void GiveId(UI::DialogInstance* d, const char* name, int32_t id) {
    if (UI::Element* e = Find(d, name)) {
        e->SetElementId(id);
    } else {
        std::fprintf(stderr, "[CrashReport] the dialog has no %s\n", name);
    }
}

}  // namespace

CrashReportDialog::CrashReportDialog(UI::UserInterface* ui, const UI::Dialog* dialog)
    : UI::DialogInstance(ui, dialog, Object::InternalPtr<UI::DialogInstance>(), nullptr, nullptr, 0) {}

CrashReportDialog::~CrashReportDialog() {}

void CrashReportDialog::OnOpened() {
    GiveId(this, "buttonSend", kIdSend);
    GiveId(this, "buttonDontSend", kIdDontSend);
    GiveId(this, "buttonNever", kIdNever);

    if (UI::Element* anonymous = Find(this, "textAnonymous")) anonymous->SetColor(kAnonymousColor);

    // The report, one row per line.
    UI::Element* table = Find(this, "tableReport");
    const UI::Dialog* dialog = _dialog;
    if (table == nullptr || dialog == nullptr) {
        std::fprintf(stderr, "[CrashReport] no tableReport / dialog resource: the report is not listed\n");
        return;
    }
    const std::vector<std::string> lines = CrashReport::DisplayLines(CrashReport::Text(), kMaxShownLines);
    for (const std::string& line : lines) {
        Object::ExternalPtr<UI::ElementDescription> rowTemplate = dialog->GetTemplate(0);   // reportLine
        if (rowTemplate.Get() == nullptr) break;
        Object::InternalPtr<UI::Element> row;
        rowTemplate->CreateInstance(&row, dialog);
        if (row.Get() == nullptr) break;
        table->AddChild(&row);
        if (UI::TextElement* text = AsText(row.Get())) text->SetParameter(0, System::String(line.c_str()));
    }
}

void CrashReportDialog::Close() {
    Object::InternalPtr<UI::DialogInstance> self(this);
    _ui->CloseDialog(&self);
}

void CrashReportDialog::OnElementEvent(Object::InternalPtr<UI::Element>* element, UI::EventId msg, int32_t id,
                                       int32_t c, int32_t d, int32_t e, void* userData) {
    if (msg == UI::EventId::Activated && (id == kIdSend || id == kIdDontSend || id == kIdNever)) {
        if (id == kIdSend) {
            CrashReport::Send();
        } else if (id == kIdDontSend) {
            CrashReport::Discard();
        } else {
            CrashReport::NeverAskAgain();
        }
        // The check box goes with whichever answer closed the dialog.
        UI::Element* reset = Find(this, "checkReset");
        if (::Object::IsDerivedFromNullSafe(reset, UI::CheckElement::TypeId())
            && static_cast<UI::CheckElement*>(reset)->_checked != 0) {
            CrashReport::RequestSettingsReset();
        }
        Close();
    }
    Object::InternalPtr<UI::Element> copy = *element;
    UI::DialogInstance::OnElementEvent(&copy, msg, id, c, d, e, userData);
}

void CrashReportDialog_OpenIfPending(MainMenuDialog* menu, bool inGame) {
    if (inGame || menu == nullptr || menu->_ui == nullptr) return;
    // A report sent earlier that did not arrive: tried again when its wait is over, silently.
    CrashReport::RetryUnsent();
    if (!CrashReport::ShouldPrompt()) return;
    CrashReport::MarkPrompted();
    const UI::Dialog* rsc = LoadDialog(kDialogRsc);
    if (rsc == nullptr) return;
    void* mem = System::MemoryAllocator::MemAlloc(sizeof(CrashReportDialog), 8);
    if (mem == nullptr) return;
    CrashReportDialog* dlg = ::new (mem) CrashReportDialog(menu->_ui, rsc);
    Object::InternalPtr<UI::DialogInstance> ref(dlg);
    menu->_ui->AddDialog(&ref);   // dispatches OnOpened
    std::fprintf(stderr, "[CrashReport] prompt opened\n");
}
