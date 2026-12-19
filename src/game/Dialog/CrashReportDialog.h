// ============================================================================
// src/game/Dialog/CrashReportDialog.h -- the crash report prompt (NOT RETAIL)
// ============================================================================
// The dialog of src/diag/crash_report.h: at the front end's main menu, when the last run left a
// crash or hang report, it shows the report and takes one of four answers. Resource:
// src/ext/ui/Dialog/CrashReport.rsc (built inside the exe as the extension dialogs are).
//
// Shape: ExtensionsDialog's. OnOpened gives the three buttons their ids, colours the anonymity line
// and fills the list with the report's lines; OnElementEvent dispatches the ids. Send, Don't send
// and Never ask each close the dialog; with the "Reset settings to default" box checked, the answer
// also arms the launcher's reset for the next start. Not a reflected type: it is only ever built by
// CrashReportDialog_OpenIfPending.
// ============================================================================
#pragma once

#include <cstdint>
#include "ui/DialogInstance.h"
#include "object/Internal.h"

class MainMenuDialog;   // Dialog/MainMenuDialog.h

class CrashReportDialog final : public UI::DialogInstance {
public:
    CrashReportDialog(UI::UserInterface* ui, const UI::Dialog* dialog);
    ~CrashReportDialog() override;

    void OnOpened() override;
    void OnElementEvent(Object::InternalPtr<UI::Element>* element, UI::EventId msg, int32_t id, int32_t c,
                        int32_t d, int32_t e, void* userData) override;

private:
    void Close();
};

// The seam in MainMenuDialog::OnOpened (the front end only, `inGame` false): opens the prompt over
// the menu when CrashReport::ShouldPrompt says so, once per process. Without the resource (or in
// an unattended run) the menu is retail's.
void CrashReportDialog_OpenIfPending(MainMenuDialog* menu, bool inGame);
