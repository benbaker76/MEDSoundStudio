// The UI the VST layer asks for (med/VstUi.h), as ui.vst's Qt widgets gave
// it to MED: the VstConfig dialog, the scan splash, the folder chooser and
// the editor windows (VSTWidget). Installed with med::setVstUi at start-up.
//
// MED's Qt calls were modal (QDialog::exec, QFileDialog); the window's
// dialogs are not. So:
// * execConfigDialog shows the dialog and returns at once (with the
//   Steinberg mode unchanged); when the dialog closes the provider's
//   showConfig is run again, and this time execConfigDialog answers with
//   the checkbox at once, so what MED did after exec (save, rescan) runs
//   then. The FX engine is held (fxengine_ref) while the dialog is open.
// * chooseFolder starts the folder chooser and answers "cancelled"; the
//   chosen folder comes back by calling addFolder again, which this time
//   gets it.
#pragma once

#include <med/VstUi.h>

namespace vst {

class VSTWidget;

// The editor window with this id, if it is still open.
VSTWidget* FindEditor(int id);

} // namespace vst
