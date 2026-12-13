// VSTPluginProxy: preset list, MED's .fxp files and the generic parameter
// model behind a VST editor window (the widgets are ui.vst's).
#include "med/VSTPluginProxy.h"

#include "Vst/VSTPlugin.h"
#include "Vst/VstHost.h"
#include "Vst/VstPaths.h"
#include "med/BigEndianStream.h"
#include "med/Host.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace med {

namespace fs = std::filesystem;

namespace {

constexpr int32_t kCcnK = 0x43636E4B;  // 'CcnK'
constexpr int32_t kFxCk = 0x4678436B;  // 'FxCk'
// MED wrote 'FBCh' (the bank-chunk magic) for chunk presets, not 'FPCh';
// its reader only tests for 'FxCk'.
constexpr int32_t kFBCh = 0x46424368;  // 'FBCh'

// QDir::homePath (sub_5584F0 -> GetUserProfileDirectoryW on Windows), with
// '/' separators.
std::string homePath() {
#if defined(_WIN32)
    const char* h = std::getenv("USERPROFILE");
#else
    const char* h = std::getenv("HOME");
#endif
    std::string s = h ? h : "";
    for (char& c : s)
        if (c == '\\') c = '/';
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    return s;
}

std::string lower(std::string s) { return vstpath::toLower(std::move(s)); }

}  // namespace

// 0x4CF8E0 (UI-free part). MED then built the preset bar and selected
// effGetProgram + numUserPresets in its combo box: ui.vst's.
VSTPluginProxy::VSTPluginProxy(VSTPlugin* p) : plugin(p), numUserPresets(0) { refreshPresetList(); }

// 0x4C92B0
VSTPluginProxy::~VSTPluginProxy() = default;

std::string VSTPluginProxy::presetDirectory() const {
    return homePath() + "/MED_VST/Plugin Presets/" + plugin->name();
}

// 0x4CC960
void VSTPluginProxy::refreshPresetList() {
    if (!plugin) return;
    presetNames.clear();
    const fs::path dir = vstpath::fromUtf8(presetDirectory());
    std::error_code ec;
    if (fs::is_directory(dir, ec)) {
        // QDir::entryInfoList("*.fxp", QDir::Files), sorted by name ignoring
        // case (QDir's default); completeBaseName of each.
        std::vector<std::string> names;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const std::string file = vstpath::toUtf8(it->path().filename());
            if (file.size() < 4 || lower(file.substr(file.size() - 4)) != ".fxp") continue;
            // completeBaseName: everything before the last '.'.
            names.push_back(file.substr(0, file.size() - 4));
        }
        std::stable_sort(names.begin(), names.end(),
                         [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
        presetNames = names;
        numUserPresets = int32_t(names.size());
    } else {
        numUserPresets = 0;
    }

    AEffect* e = plugin->aeffect();
    for (int32_t i = 0; e && i < e->numPrograms; ++i) {
        char buf[257] = {};
        AEffect_dispatch(e, effGetProgramNameIndexed, i, 0, buf, 0.0f);
        buf[256] = 0;
        std::string prog = buf;
        if (prog.empty()) prog = "-noname-";
        presetNames.push_back("[Sys] " + prog);
    }
}

// added by ui-vst-midi: part of 0x4CF8E0 (the combo box's first index).
int32_t VSTPluginProxy::currentPreset() const {
    AEffect* e = plugin ? plugin->aeffect() : nullptr;
    return int32_t(AEffect_dispatch(e, effGetProgram, 0, 0, nullptr, 0.0f)) + numUserPresets;
}

// 0x4D4870
void VSTPluginProxy::programChange(int32_t index) {
    if (!plugin) return;
    if (index < numUserPresets) {
        if (index >= 0 && size_t(index) < presetNames.size()) loadPresetFile(presetNames[size_t(index)]);
    } else {
        AEffect_dispatch(plugin->aeffect(), effSetProgram, 0, index - numUserPresets, nullptr, 0.0f);
    }
}

// 0x4CFD20
bool VSTPluginProxy::loadPresetFile(const std::string& name) {
    const std::string path = presetDirectory() + "/" + name + ".fxp";
    std::ifstream f(vstpath::fromUtf8(path), std::ios::binary);
    if (!f) {
        host().messageBox("Could not open preset file", "Error");
        return false;
    }
    const std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();

    std::lock_guard<std::recursive_mutex> lock(plugin->processMutex());
    AEffect* e = plugin->aeffect();
    BigEndianStream s(bytes);
    int32_t chunkMagic = 0, byteSize = 0, fxMagic = 0, version = 0, fxID = 0, fxVersion = 0, numParams = 0;
    s >> chunkMagic >> byteSize >> fxMagic >> version >> fxID >> fxVersion >> numParams;
    char prgName[28];
    s.readRawData(prgName, 28);
    (void)chunkMagic;
    (void)byteSize;
    (void)version;
    if (fxID != e->uniqueID || numParams != e->numParams || fxVersion != e->version) {
        debugTrace("fxID: %i\nnumParams: %i\nfxVersion: %i\n", e->uniqueID, e->numParams, e->version);
        host().messageBox("Incompatible preset file", "Preset load error");
        return false;
    }
    if (fxMagic == kFxCk) {
        // MED's own .fxp: one 8-byte double per parameter (see header).
        for (int32_t i = 0; i < numParams; ++i) {
            float v = 0.0f;
            s >> v;
            if (e->setParameter && i < e->numParams) AEffect_setParameter(e, i, v);
        }
    } else {
        static uint8_t empty = 0;
        for (VstInt32 index = 0; index < 2; ++index) {
            std::vector<uint8_t> chunk;
            s.readQByteArray(chunk);
            AEffect_dispatch(e, effSetChunk, index, VstIntPtr(chunk.size()), chunk.empty() ? &empty : chunk.data(),
                             0.0f);
        }
    }
    // MED then repainted every BallSlider of the generic editor: the UI
    // re-reads them through controlHandler.
    return true;
}

// 0x4C9DF0
bool VSTPluginProxy::writePresetFile(const std::string& name) {
    const std::string dirPath = presetDirectory();
    const fs::path dir = vstpath::fromUtf8(dirPath);
    std::error_code ec;
    if (!fs::exists(dir, ec)) fs::create_directories(dir, ec);

    AEffect* e = plugin->aeffect();
    BigEndianStream s;
    const bool chunks = (e->flags & effFlagsProgramChunks) != 0;
    // byteSize is 4 * numParams + 56 in both forms (MED never wrote the real size).
    s << kCcnK << int32_t(4 * e->numParams + 56) << (chunks ? kFBCh : kFxCk) << int32_t(1) << int32_t(e->uniqueID)
      << int32_t(e->version) << int32_t(e->numParams);
    // prgName[28]: name.left(28).toLatin1, NUL padded.
    char prgName[28] = {};
    std::memcpy(prgName, name.data(), std::min<size_t>(name.size(), 28));
    s.writeRawData(prgName, 28);
    if (!chunks) {
        for (int32_t i = 0; i < e->numParams; ++i) {
            if (e->getParameter) {
                const float v = AEffect_getParameter(e, i);
                s << v;  // 8-byte double (Qt 4.6 DoublePrecision)
            } else {
                s << int32_t(0);  // MED wrote a 4-byte 0 here
            }
        }
    } else {
        for (VstInt32 index = 0; index < 2; ++index) {
            void* data = nullptr;
            const VstIntPtr size = AEffect_dispatch(e, effGetChunk, index, 0, &data, 0.0f);
            s.writeQByteArray(data && size > 0 ? data : nullptr, data && size > 0 ? size_t(size) : 0);
        }
    }

    const fs::path file = vstpath::fromUtf8(dirPath + "/" + name + ".fxp");
    if (fs::exists(file, ec)) {
        if (host().messageBox("A preset with this name already exists. Do you want to overwrite?", "Overwrite preset",
                              MsgBoxButtons::YesNo) != MsgBoxResult::Yes)
            return false;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const std::vector<uint8_t>& d = s.data();
    out.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
    return true;
}

// 0x4CD570's QRegExp "[^A-Z,a-z,0-9,\s,\^,\&,\',\@,\{,\},\[,\],\,,\$,\=,\!,\-,\#,\(,\),\%,\.,\+,\~,\_]":
// any character outside the class makes the name invalid. (Non-ASCII
// characters are rejected here; QRegExp's \s also accepted Unicode spaces.)
bool VSTPluginProxy::isValidPresetName(const std::string& name) {
    static const char kAllowed[] = ",^&'@{}[]$=!-#()%.+~_";
    for (char ch : name) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) continue;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v') continue;
        if (c != 0 && std::strchr(kAllowed, c)) continue;
        return false;
    }
    return true;
}

// 0x4CD570 (UI-free part): MED asked the name with QInputDialog::getItem
// first; a cancelled dialog gave an empty name, which passes the check and
// writes nothing.
bool VSTPluginProxy::savePreset(const std::string& name) {
    if (!isValidPresetName(name)) {
        host().messageBox("Invalid Preset Name", "Error");
        return false;
    }
    bool written = false;
    if (!name.empty()) written = writePresetFile(name);
    refreshPresetList();
    return written;
}

// 0x4CCEA0 (UI-free part)
bool VSTPluginProxy::deletePreset(int32_t index) {
    // MED tested the combo item's Qt::UserRole data, which addItems never
    // set: it was always 0. So "Cannot delete factory presets" only came
    // with no user presets; with some, a factory entry fell through to the
    // file test below ("Could not delete preset"). Kept.
    const int32_t itemData = 0;
    if (itemData >= numUserPresets) {
        host().messageBox("Cannot delete factory presets", "Error");
        return false;
    }
    if (index < 0 || size_t(index) >= presetNames.size()) return false;
    const std::string dirPath = presetDirectory();
    const fs::path file = vstpath::fromUtf8(dirPath + "/" + presetNames[size_t(index)] + ".fxp");
    std::error_code ec;
    if (!fs::exists(file, ec)) {
        host().messageBox("Could not delete preset", "Error");
        return false;
    }
    if (host().messageBox("Are you sure?", "Delete preset", MsgBoxButtons::YesNo) != MsgBoxResult::Yes) return false;
    const bool removed = fs::remove(file, ec);
    if (!removed) host().messageBox("Could not delete preset", "Error");
    // The plugin's preset folder goes when it is empty.
    const fs::path dir = vstpath::fromUtf8(dirPath);
    if (fs::is_directory(dir, ec) && fs::is_empty(dir, ec)) fs::remove(dir, ec);
    refreshPresetList();
    return removed;
}

// 0x4CC1D0 (UI-free part): rows 0 .. numParams-1.
int32_t VSTPluginProxy::numParameters() const {
    AEffect* e = plugin ? plugin->aeffect() : nullptr;
    return e ? e->numParams : 0;
}

// 0x4CC1D0: effGetParamName (8) into a zeroed 256-byte buffer.
std::string VSTPluginProxy::parameterName(int32_t index) const {
    char buf[257] = {};
    AEffect_dispatch(plugin ? plugin->aeffect() : nullptr, effGetParamName, index, index, buf, 0.0f);
    buf[256] = 0;
    return buf;
}

// 0x4CC780: the BallSlider protocol. MED's 128-byte buffer was not cleared
// (QByteArray::resize); the port zeroes it.
std::string VSTPluginProxy::controlHandler(int32_t param, float& value, bool set) {
    if (!plugin) return {};
    AEffect* e = plugin->aeffect();
    if (set)
        AEffect_setParameter(e, param, value);
    else
        value = AEffect_getParameter(e, param);
    char buf[129] = {};
    AEffect_dispatch(e, effGetParamDisplay, param, 0, buf, 0.0f);
    buf[128] = 0;
    return buf;
}

}  // namespace med
