// MIDI patch names (0x473DB0..0x47E710): the instrument names a MIDI
// device has per bank and program, shown in the instrument parameters and
// the MIDI patch names window. PatchNames sits at g_app+2568
// (AppState::patchNames).
//
// Two sources:
// * the user's devices, "PatchNames.txt" (current directory), also
//   "Patchnames/*.txt" loaded by the user:
//       #OctaMED_patchnames
//       #Device Roland JD-990
//       #Port Microsoft GS Wavetable SW Synth    (MIDI out device name)
//       #Channels 1,2,3,4,5,6,7
//       #NameType UserDefined                    (GM / XG / UserDefined)
//       #NumBanks 2
//       #BankName 1,Preset Patch A + B
//       #BankNumMapping 1,10369
//       1/001:Killer Pad                         (bank/program:name)
//       ...
//       #End
//   Keywords are matched upper-cased on load ("#OCTAMED_PATCHNAMES", error
//   string 384 without it).
// * the legacy XG name file "Patchnames/PatchNames_XG.txt" (LegacyPatchNames:
//   "#BANKS n", "b=number", "b:bank name", "b/p:patch name"), used by
//   devices of name type GM (bank 0 of it) and XG.
//
// A device applies to the MIDI out port whose device name equals its
// "#Port" and to the channels in its mask.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace med {

// PatchDevice::nameType
enum class PatchNameType : int32_t {
    None = 0,
    GM = 1,           // legacy file, bank 0
    XG = 2,           // legacy file, bank by bank number
    UserDefined = 3,  // the device's own PatchBanks
};

// 60 bytes.
class PatchBank {
public:
    // 0x477C80: with fillDefault, patchText = "001:\r\n" .. "128:\r\n".
    explicit PatchBank(bool fillDefault);
    // 0x473470 deletePatchEntry: destructor + delete (unique_ptr).

    // 0x47CBF0: the name of program `patch` (0-based; line "NNN:" with
    // NNN = patch + 1), "" if none. Lines parsed with an istringstream as
    // "%d:" + rest of line, the CR kept (lookupPatchName strips it).
    // Traces "Patchnumber is %d", "Checking %d", "Returning %s for %d".
    std::string getPatchName(int patch) const;

    std::string name;          // +0
    std::string patchText;     // +28 "NNN:name\r\n" lines
    int32_t bankNumber = 0;    // +56 MIDI bank select value (CC0 << 7 | CC32?)
};

// 92 bytes.
class PatchDevice {
public:
    static constexpr int MaxBanks = 128;

    // 0x47B510: name "", channels none, port = name of MIDI out port 0
    // (or string 652), type None, no banks.
    PatchDevice();
    // 0x4783D0
    ~PatchDevice();
    PatchDevice(const PatchDevice&) = delete;
    PatchDevice& operator=(const PatchDevice&) = delete;

    // 0x476410: 1-based; out-of-range values ignored (0 when no banks);
    // refreshes controls 1424, 1449, 1426, 1134.
    void setCurrentBank(int oneBased);
    // 0x476490: XG: the legacy file's bank count; UserDefined: banks;
    // else 0.
    int numBanks() const;
    // 0x47B5D0 insertBankAtCurrent: a new default bank numbered
    // currentBank + 1 inserted at currentBank (max 128 banks).
    void insertBank();
    // 0x47C050: a new bank numbered banks.size() at the end (max 128).
    void appendBank(bool fillDefault);
    // 0x47B6A0: XG: the legacy file's bank name; UserDefined: the bank's
    // name; else "".
    std::string getBankName(unsigned i) const;
    // 0x47B720: XG: the legacy bank number; UserDefined: the bank's.
    int getBankNumber(int i) const;

    // 0x47CF70: the bank by index (bankIsIndex) or by bank number among
    // the first numBanks(), then its getPatchName with trailing CR / LF
    // stripped, at most 511 chars (MED: static buffer g_patchNameBuf
    // DC8030). "" if no bank.
    static std::string lookupPatchName(const PatchDevice& dev, unsigned bank, int patch,
                                       bool bankIsIndex);

    std::string name;                                // +0  "#Device"
    uint32_t channelMask = 0;                        // +28 bit n = channel n+1
    std::string portDeviceName;                      // +32 "#Port"
    PatchNameType nameType = PatchNameType::None;    // +60
    std::vector<std::unique_ptr<PatchBank>> banks;   // +64
    int32_t currentBank = 0;                         // +88 0-based
};

// The legacy patch name block, embedded in PatchNames at +28 (g_app+2596).
struct LegacyPatchNames {
    int32_t numBanks = 0;                              // +28 "#BANKS n"
    // +32: the whole file (size + 16 bytes, zeroed), parsed in place.
    std::string text;
    // +36: char*[banks][129]: [b][0] bank name, [b][1..128] programs.
    std::vector<std::array<std::string, 129>> names;
    std::vector<int32_t> bankNumbers;                  // +40 "b=number"
};

// 44 bytes.
class PatchNames {
public:
    // 0x47CEF0
    PatchNames();
    // 0x47CF10
    ~PatchNames();
    PatchNames(const PatchNames&) = delete;
    PatchNames& operator=(const PatchNames&) = delete;

    // 0x47E710 loadAll: loadLegacyFile("Patchnames/PatchNames_XG.txt"),
    // then load("PatchNames.txt", false).
    void loadDefaults();
    // 0x47D310: parses a patch names file (format in the file comment).
    // Without `append` the devices are cleared when the header is seen.
    // Throws OM_Error_File (string 384) without the header.
    void load(const std::string& path, bool append);
    // 0x47DF50: writes every device ("#OctaMED_patchnames", "#Device ",
    // "#Port ", "#Channels ", "#NameType GM/XG/UserDefined", "#NumBanks ",
    // "#BankName ", "#BankNumMapping ", "b/ppp:name" lines, "#End").
    void save(const std::string& path) const;
    // 0x475250 loadLegacyPatchNames.
    static void loadLegacyFile(const std::string& path, LegacyPatchNames& out);

    // 0x4764C0: clamps to the device count (0 when empty); refreshes the
    // help-bar field groups g_patchDevHelpFields / g_patchHelpFields.
    void setCurrentDevice(unsigned idx);
    // 0x479BA0: deletes it, re-clamps current; refreshes fields
    // 0x46F, 1135, 0x416, 0x40F, 1046.
    void removeDevice(int idx);
    // 0x47B790: a new PatchDevice at pos; re-clamps current.
    void insertDevice(int pos);
    // 0x47C130: a new PatchDevice at the end; re-clamps current.
    PatchDevice* appendDevice();
    // 0x47BB80
    void deleteAllDevices();
    // 0x47C1B0: deleteAllDevices, current 0, help bar refreshed.
    void clear();

    // 0x47B8C0: index of the device whose port name is MIDI out port
    // `port`'s device name and whose mask has `channel` (1..16); -1.
    int findDeviceIndex(int port, uint8_t channel) const;
    // 0x47B940
    PatchDevice* findDevice(int port, uint8_t channel) const;
    // 0x47B810: position of (port, channel)'s device in the flattened
    // list fillCombo shows (one row per channel of multi-channel
    // devices); -1.
    int flatIndexOf(int port, uint8_t channel) const;
    // 0x47B980: inverse of flatIndexOf.
    void flatIndexToPortChannel(unsigned idx, int* port, int* channel) const;
    // 0x47BA30 fillCombo(HWND): the rows MED added to the combo box:
    // device names; a multi-channel device one row per channel, formatted
    // with string 390.
    std::vector<std::string> comboEntries() const;

    // 0x47D180: the device for (port device name, channel), then by type:
    // GM: legacy names[0][patch + 1]; XG: the legacy bank whose number is
    // `bank`, names[b][patch + 1]; UserDefined: lookupPatchName(bank by
    // number). "" when nothing matches.
    std::string getPatchNameForDevice(const std::string& portDevName, uint8_t channel,
                                      unsigned bank, int patch) const;
    // 0x47D2B0: MIDI out port -> device name (string 652 if unmapped) ->
    // getPatchNameForDevice.
    std::string getPatchName(int port, uint8_t channel, unsigned bank, int patch) const;

    // 0x473DB0 (free function in MED, on g_app's PatchNames): the text of
    // the current device's current bank; if the current instrument uses
    // that device (port and channel), reinitialises control 0x40F.
    void setCurrentBankText(const std::string& text);
    // 0x4741C0: "Changing Midi bank to %x"; the current bank's number;
    // reinit 0x416, 0x40F, refresh 1046, 1039, 1449, spin 0x5AB.
    void setCurrentBankNumber(int bank);

    // Port helper: devices[currentDevice] or nullptr (MED inlined it).
    PatchDevice* currentDevicePtr() const;

    std::vector<std::unique_ptr<PatchDevice>> devices;   // +0
    int32_t currentDevice = 0;                           // +24
    LegacyPatchNames legacy;                             // +28..+40
};

} // namespace med
