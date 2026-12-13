// VSTPluginProxy: the presets and generic-parameter model behind a VST
// editor window's preset bar (MED: a QObject, vftable B61BB8, 44 bytes,
// which also built the Qt widgets). Only the UI-free part is here; the
// preset bar (combo box, "Save As..." / "Delete" buttons, name dialog) and
// the generic BallSlider panel are ui.vst's and call these.
//
// User presets: <home>/MED_VST/Plugin Presets/<plugin name>/<preset>.fxp,
// <home> = QDir::homePath() (sub_5584F0 -> GetUserProfileDirectoryW).
// Listed first (file base names, QDir order), then the plugin's own
// programs as "[Sys] <name>" ("-noname-" when empty).
//
// MED's .fxp writer (0x4C9DF0), big-endian through BigEndianStream:
//   'CcnK', int32 byteSize = 4*numParams+56 (always, even for chunks),
//   'FxCk' (or 'FBCh' - MED's constant 0x46424368, the bank-chunk magic,
//   not the program-chunk 'FPCh' - if effFlagsProgramChunks), int32 version 1,
//   int32 fxID = uniqueID, int32 fxVersion = AEffect::version,
//   int32 numParams, char prgName[28] (name, Latin-1, NUL padded), then
//   'FxCk': numParams values written with `<< float` = 8-byte doubles
//           (Qt 4.6 DoublePrecision: NOT the standard 4-byte floats);
//   'FBCh': effGetChunk(index 0) and effGetChunk(index 1), each as a
//           QByteArray (uint32 length + bytes) - two chunks, no
//           standard chunkSize field.
// The reader (0x4CFD20) expects the same, so MED's .fxp files are not
// interchangeable with other hosts'; kept as MED wrote them.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace med {

class VSTPlugin;

class VSTPluginProxy {
public:
    // 0x4CF8E0 (UI-free part): plugin, numUserPresets = 0; refreshPresetList().
    // The preset-bar widgets it built (32 px high, child of the editor
    // container) are ui.vst's.
    explicit VSTPluginProxy(VSTPlugin* plugin);
    // 0x4C92B0 (dtor), 0x4C9DD0 (scalar deleting)
    ~VSTPluginProxy();
    VSTPluginProxy(const VSTPluginProxy&) = delete;
    VSTPluginProxy& operator=(const VSTPluginProxy&) = delete;

    // --- presets ---
    // 0x4CC960: presetNames = user .fxp base names + "[Sys] " factory
    // program names (effGetProgramNameIndexed 29); numUserPresets.
    void refreshPresetList();
    const std::vector<std::string>& presets() const { return presetNames; }
    int32_t userPresetCount() const { return numUserPresets; }
    // added by ui-vst-midi: the preset combo box's index as 0x4CF8E0 set
    // it, effGetProgram (3) + numUserPresets.
    int32_t currentPreset() const;
    // 0x4D4870: index < numUserPresets -> loadPresetFile(presetNames[index]);
    // else effSetProgram(2, index - numUserPresets).
    void programChange(int32_t index);
    // 0x4CFD20: reads <presetDir>/<name>.fxp under the plugin's process lock;
    // fxID / numParams / fxVersion mismatch -> host().messageBox
    // "Incompatible preset file"; 'Could not open preset file' on failure.
    bool loadPresetFile(const std::string& name);
    // 0x4C9DF0: mkpath; asks "Overwrite preset" (host().messageBox YesNo) if
    // the file exists; writes the .fxp described above.
    bool writePresetFile(const std::string& name);
    // 0x4CD570 (UI-free part): the name was asked by the UI ("Save Preset" /
    // "New Preset Name", offering presetNames without "[Sys] "); rejects an
    // invalid name ("Invalid Preset Name"), else writePresetFile +
    // refreshPresetList.
    bool savePreset(const std::string& name);
    // 0x4CD570's QRegExp: a name is invalid if it contains a character
    // outside [A-Za-z0-9 whitespace ^&'@{}[],$=!-#()%.+~_]
    // (pattern "[^A-Z,a-z,0-9,\s,\^,\&,\',\@,\{,\},\[,\],\,,\$,\=,\!,\-,\#,\(,\),\%,\.,\+,\~,\_]").
    static bool isValidPresetName(const std::string& name);
    // 0x4CCEA0 (UI-free part): index >= numUserPresets -> "Cannot delete
    // factory presets"; confirm "Are you sure?"; remove the file ("Could not
    // delete preset"), remove the folder when empty; refreshPresetList.
    bool deletePreset(int32_t index);
    // <home>/MED_VST/Plugin Presets/<plugin name> (new helper; inlined in MED).
    std::string presetDirectory() const;

    // --- generic parameter editor (plugins without their own editor) ---
    // 0x4CC1D0 (UI-free part): one row per parameter, effGetParamName (8).
    // The scroll area / labels / BallSliders are ui.vst's.
    int32_t numParameters() const;
    std::string parameterName(int32_t index) const;
    // 0x4CC780: set ? setParameter(param, value) : value = getParameter(param);
    // returns effGetParamDisplay (7) text (128-byte buffer) for the value label.
    std::string controlHandler(int32_t param, float& value, bool set);

private:
    // +0 QObject base (vptr, d_ptr): dropped.
    VSTPlugin* plugin = nullptr;           // +8
    int32_t numUserPresets = 0;            // +12
    std::vector<std::string> presetNames;  // +16 QStringList
    // +20 QWidget* presetBar, +24 QComboBox* presetCombo, +28/+32 buttons,
    // +36 QMap<QObject*,int> sliderToParam, +40 QMap<int,QLabel*>
    // paramValueLabels: UI, ui.vst.
};

}  // namespace med
