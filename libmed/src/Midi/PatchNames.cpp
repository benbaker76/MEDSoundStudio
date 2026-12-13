// MIDI patch names (0x473DB0..0x47E710): PatchBank, PatchDevice,
// PatchNames and the legacy XG name file.
#include "med/PatchNames.h"

#include "med/AppState.h"
#include "med/Errors.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MidiOut.h"
#include "med/Song.h"

#include "Config/AsciiUtil.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace med {

namespace {

// g_patchHelpFields (D54970) / g_patchDevHelpFields (D54A1C): the patch
// names window's controls (DialogManager::refreshControls lists).
constexpr int PatchHelpFields[] = {1430, 1424, 1449, 1426, 1134, 1046, 1427, 1428, 1429};
constexpr int PatchDevHelpFields[] = {1130, 1127, 1132, 1133, 1123};

template <size_t N>
void refreshControls(const int (&ids)[N])
{
    for (int id : ids)
        host().refreshControl(id);
}

// MED shifted by (channel - 1) in a 32-bit register: x86 uses the low five
// bits of the count.
uint32_t channelBit(int channel)
{
    return 1u << ((channel - 1) & 31);
}

int popCount(uint32_t m)
{
    int n = 0;
    for (; m; m >>= 1) {
        if (m & 1)
            ++n;
    }
    return n;
}

// The device name of MIDI out port 0 / `port`, or string 652, as MED read
// it from g_app+2612.
std::string portDeviceNameOf(int port)
{
    MidiOut* out = app().midiOut.get();
    if (!out || port < 0 || port >= MidiOut::NumPorts)
        return loadStr(652);
    return out->getPortDeviceName(port);
}

int findPortByName(const std::string& name)
{
    MidiOut* out = app().midiOut.get();
    return out ? out->findPortByDeviceName(name) : -1;
}

// The legacy block of g_app's PatchNames (g_app+2596..+2608), which
// PatchDevice reads directly.
const LegacyPatchNames* appLegacy()
{
    PatchNames* pn = app().patchNames.get();
    return pn ? &pn->legacy : nullptr;
}

// The legacy names were char*[banks][129], indexed flat by MED.
const std::string* legacyName(const LegacyPatchNames& l, size_t flat)
{
    size_t bank = flat / 129, idx = flat % 129;
    if (bank >= l.names.size())
        return nullptr;
    return &l.names[bank][idx];
}

void stripLeadingSpaces(std::string& s)
{
    while (!s.empty() && s[0] == ' ')
        s = s.substr(1);
}

} // namespace

// ---------------------------------------------------------------------------
// PatchBank

// 0x477C80
PatchBank::PatchBank(bool fillDefault)
{
    if (fillDefault) {
        for (long i = 1; i <= 128; ++i) {
            char buf[20];
            std::snprintf(buf, sizeof buf, "%03ld:\r\n", i);
            patchText += buf;
        }
    }
}

// 0x47CBF0
std::string PatchBank::getPatchName(int patch) const
{
    std::string result;
    std::istringstream text(patchText);
    debugTrace("Patchnumber is %d\n", patch);
    std::string line;
    while (std::getline(text, line)) {
        std::istringstream ls(line);
        int n = 0;
        if ((ls >> n) && ls.get() == ':') {
            debugTrace("Checking %d\n", n);
            if (unsigned(n - 1) <= 0x7F && n - 1 == patch) {
                std::getline(ls, result);
                debugTrace("Returning %s for %d\n", result.c_str(), n);
                break;
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// PatchDevice

// 0x47B510
PatchDevice::PatchDevice()
    : portDeviceName(portDeviceNameOf(0))
{
}

// 0x4783D0
PatchDevice::~PatchDevice() = default;

// 0x476410
void PatchDevice::setCurrentBank(int oneBased)
{
    int n = int(banks.size());
    if (n) {
        if (oneBased >= 1 && oneBased <= n)
            currentBank = oneBased - 1;
    } else {
        currentBank = 0;
    }
    host().refreshControl(1424);
    host().refreshControl(1449);
    host().refreshControl(1426);
    host().refreshControl(1134);
}

// 0x476490
int PatchDevice::numBanks() const
{
    if (nameType == PatchNameType::XG) {
        const LegacyPatchNames* l = appLegacy();
        return l ? l->numBanks : 0;
    }
    if (nameType == PatchNameType::UserDefined)
        return int(banks.size());
    return 0;
}

// 0x47B5D0
void PatchDevice::insertBank()
{
    if (banks.size() >= size_t(MaxBanks))
        return;
    auto b = std::make_unique<PatchBank>(true);
    PatchBank* bank = b.get();
    size_t at = std::min(size_t(currentBank), banks.size());
    banks.insert(banks.begin() + std::ptrdiff_t(at), std::move(b));
    bank->bankNumber = currentBank + 1;
    host().reinitControl(0x416);
    host().reinitControl(0x40F);
    refreshControls(PatchHelpFields);
}

// 0x47C050
void PatchDevice::appendBank(bool fillDefault)
{
    if (banks.size() >= size_t(MaxBanks))
        return;
    banks.push_back(std::make_unique<PatchBank>(fillDefault));
    banks.back()->bankNumber = int32_t(banks.size());
    host().reinitControl(0x416);
    host().reinitControl(0x40F);
    refreshControls(PatchHelpFields);
}

// 0x47B6A0. (A UserDefined index out of range dereferenced null in MED.)
std::string PatchDevice::getBankName(unsigned i) const
{
    if (nameType == PatchNameType::XG) {
        const LegacyPatchNames* l = appLegacy();
        if (l && int(i) < l->numBanks && i < l->names.size())
            return l->names[i][0];
        return std::string();
    }
    if (nameType == PatchNameType::UserDefined) {
        if (i < banks.size() && banks[i])
            return banks[i]->name;
        return std::string();
    }
    return std::string();
}

// 0x47B720
int PatchDevice::getBankNumber(int i) const
{
    if (nameType == PatchNameType::XG) {
        const LegacyPatchNames* l = appLegacy();
        if (l && i < l->numBanks && i >= 0 && size_t(i) < l->bankNumbers.size())
            return l->bankNumbers[size_t(i)];
        return 0;
    }
    if (nameType != PatchNameType::UserDefined)
        return 0;
    if (unsigned(i) >= banks.size())
        return 0;
    return banks[size_t(i)]->bankNumber;
}

// 0x47CF70
std::string PatchDevice::lookupPatchName(const PatchDevice& dev, unsigned bank, int patch, bool bankIsIndex)
{
    const PatchBank* b = nullptr;
    if (bankIsIndex) {
        if (bank >= dev.banks.size())
            return std::string();
        b = dev.banks[bank].get();
        if (!b)
            return std::string();
    } else {
        // By bank number among the first numBanks() banks; MED used an
        // uninitialised pointer when numBanks() <= 0.
        if (dev.numBanks() <= 0)
            return std::string();
        unsigned i = 0;
        for (;;) {
            if (i >= dev.banks.size())
                return std::string();
            b = dev.banks[i].get();
            if (!b)
                break;
            if (unsigned(b->bankNumber) != bank && int(++i) < dev.numBanks())
                continue;
            break;
        }
        if (!b || b->patchText.empty() || unsigned(b->bankNumber) != bank)
            return std::string();
    }
    std::string name = b->getPatchName(patch);
    while (!name.empty() && (name.back() == '\n' || name.back() == '\r'))
        name.pop_back();
    if (name.size() > 511)
        name.resize(511);  // g_patchNameBuf DC8030[512], strncpy 511
    return name;
}

// ---------------------------------------------------------------------------
// PatchNames

// 0x47CEF0
PatchNames::PatchNames() = default;

// 0x47CF10
PatchNames::~PatchNames() = default;

// 0x47E710 (each load in its own catch(...))
void PatchNames::loadDefaults()
{
    try {
        loadLegacyFile("Patchnames/PatchNames_XG.txt", legacy);
    } catch (...) {
    }
    try {
        load("PatchNames.txt", false);
    } catch (...) {
    }
}

PatchDevice* PatchNames::currentDevicePtr() const
{
    if (unsigned(currentDevice) < devices.size())
        return devices[size_t(currentDevice)].get();
    return nullptr;
}

// 0x4764C0
void PatchNames::setCurrentDevice(unsigned idx)
{
    unsigned n = unsigned(devices.size());
    currentDevice = int32_t(idx);
    if (idx >= n)
        currentDevice = int32_t((n <= 1 ? 1 : n) - 1);
    refreshControls(PatchDevHelpFields);
    refreshControls(PatchHelpFields);
}

// 0x479BA0
void PatchNames::removeDevice(int idx)
{
    if (unsigned(idx) < devices.size())
        devices.erase(devices.begin() + idx);
    setCurrentDevice(unsigned(currentDevice));
    host().reinitControl(0x46F);
    host().refreshControl(1135);
    host().reinitControl(0x416);
    host().reinitControl(0x40F);
    host().refreshControl(1046);
}

// 0x47B790
void PatchNames::insertDevice(int pos)
{
    size_t at = std::min(size_t(std::max(pos, 0)), devices.size());
    devices.insert(devices.begin() + std::ptrdiff_t(at), std::make_unique<PatchDevice>());
    setCurrentDevice(unsigned(currentDevice));
}

// 0x47C130
PatchDevice* PatchNames::appendDevice()
{
    devices.push_back(std::make_unique<PatchDevice>());
    PatchDevice* d = devices.back().get();
    setCurrentDevice(unsigned(currentDevice));
    return d;
}

// 0x47BB80
void PatchNames::deleteAllDevices()
{
    devices.clear();
}

// 0x47C1B0
void PatchNames::clear()
{
    deleteAllDevices();
    currentDevice = 0;
    refreshControls(PatchDevHelpFields);
    refreshControls(PatchHelpFields);
    host().reinitControl(0x46F);
    host().refreshControl(1135);
}

// 0x47B8C0
int PatchNames::findDeviceIndex(int port, uint8_t channel) const
{
    for (size_t i = 0; i < devices.size(); ++i) {
        const PatchDevice& d = *devices[i];
        if (port == findPortByName(d.portDeviceName) && (channelBit(channel) & d.channelMask) != 0)
            return int(i);
    }
    return -1;
}

// 0x47B940
PatchDevice* PatchNames::findDevice(int port, uint8_t channel) const
{
    int i = findDeviceIndex(port, channel);
    if (i < 0 || unsigned(i) >= devices.size())
        return nullptr;
    return devices[size_t(i)].get();
}

// 0x47B810
int PatchNames::flatIndexOf(int port, uint8_t channel) const
{
    int base = 0;
    for (size_t i = 0; i < devices.size(); ++i) {
        const PatchDevice& d = *devices[i];
        if (port == findPortByName(d.portDeviceName) && (channelBit(channel) & d.channelMask) != 0)
            return base + popCount(d.channelMask & (channelBit(channel) - 1));
        base += popCount(d.channelMask);
    }
    return -1;
}

// 0x47B980
void PatchNames::flatIndexToPortChannel(unsigned idx, int* port, int* channel) const
{
    for (size_t i = 0; i < devices.size(); ++i) {
        const PatchDevice& d = *devices[i];
        uint32_t mask = d.channelMask;
        unsigned n = unsigned(popCount(mask));
        if (mask && idx < n) {
            *channel = 1;
            int p = findPortByName(d.portDeviceName);
            *port = p < 0 ? 0 : p;
            for (;;) {
                if (mask & 1) {
                    if (idx-- == 0)
                        break;
                }
                ++*channel;
                mask >>= 1;
            }
            return;
        }
        idx -= n;
    }
}

// 0x47BA30 fillCombo (CB_RESETCONTENT, then CB_ADDSTRING per row)
std::vector<std::string> PatchNames::comboEntries() const
{
    std::vector<std::string> rows;
    for (const auto& dev : devices) {
        uint32_t mask = dev->channelMask;
        int n = popCount(mask);
        if (n == 1) {
            rows.push_back(dev->name);
        } else if (n > 1) {
            std::string fmt = loadStr(390);  // "%s (channel %d)"
            for (int j = 0; j < 16; ++j) {
                if (mask & 1) {
                    char buf[200];
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#endif
                    std::snprintf(buf, sizeof buf, fmt.c_str(), dev->name.c_str(), j + 1);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
                    rows.push_back(buf);
                }
                mask >>= 1;
            }
        }
    }
    return rows;
}

// 0x47D180
std::string PatchNames::getPatchNameForDevice(const std::string& portDevName, uint8_t channel, unsigned bank,
                                              int patch) const
{
    uint32_t bit = channelBit(channel);
    for (const auto& dev : devices) {
        if ((bit & dev->channelMask) == 0 || dev->portDeviceName != portDevName)
            continue;
        switch (dev->nameType) {
        case PatchNameType::GM: {
            // legacy names[0][patch + 1], whatever the bank
            const std::string* s = legacyName(legacy, size_t(patch + 1));
            return s ? *s : std::string();
        }
        case PatchNameType::XG: {
            for (int b = 0; b < legacy.numBanks && size_t(b) < legacy.bankNumbers.size(); ++b) {
                if (unsigned(legacy.bankNumbers[size_t(b)]) == bank) {
                    const std::string* s = legacyName(legacy, size_t(patch + 129 * b + 1));
                    return s ? *s : std::string();
                }
            }
            return std::string();
        }
        case PatchNameType::UserDefined:
            return PatchDevice::lookupPatchName(*dev, bank, patch, false);
        default:
            break;
        }
    }
    return std::string();
}

// 0x47D2B0
std::string PatchNames::getPatchName(int port, uint8_t channel, unsigned bank, int patch) const
{
    return getPatchNameForDevice(portDeviceNameOf(port), channel, bank, patch);
}

// 0x473DB0 (MED: a free function on g_app's PatchNames). The current
// device index is handed to flatIndexToPortChannel as a flat index, as MED
// did.
void PatchNames::setCurrentBankText(const std::string& text)
{
    PatchDevice* dev = currentDevicePtr();
    if (!dev)
        return;
    if (unsigned(dev->currentBank) < dev->banks.size()) {
        if (PatchBank* b = dev->banks[size_t(dev->currentBank)].get())
            b->patchText = text;
    }
    Song* song = app().curSong.get();
    if (!song)
        return;
    const Instrument& in = song->instruments[size_t(song->curInstrument)];
    int port = 0, channel = 0;
    flatIndexToPortChannel(unsigned(currentDevice), &port, &channel);
    if (port == in.outputPort && channel == in.midiChannel)
        host().reinitControl(0x40F);
}

// 0x4741C0
void PatchNames::setCurrentBankNumber(int bank)
{
    debugTrace("Changing Midi bank to %x\n", unsigned(bank));
    PatchDevice* dev = currentDevicePtr();
    PatchBank* b = nullptr;
    if (dev && unsigned(dev->currentBank) < dev->banks.size()) {
        b = dev->banks[size_t(dev->currentBank)].get();
        if (b) {
            b->bankNumber = bank;
            host().reinitControl(0x416);
            host().reinitControl(0x40F);
            host().refreshControl(1046);
            host().refreshControl(1039);
        }
    }
    host().refreshControl(1449);
    if (b)
        host().setSpinPos(0x5AB, b->bankNumber);
}

// 0x47D310. MED read through a text-mode std::ifstream: the CR of a CRLF
// line is dropped here.
void PatchNames::load(const std::string& path, bool append)
{
    std::ifstream in(path, std::ios::binary);
    bool found = false;
    PatchDevice* cur = nullptr;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::istringstream ss(line);
        if (ss.peek() != '#') {
            // "bank/program:name"
            if (!found || !cur)
                continue;
            int bank = 0, prog = 0;
            if (!(ss >> bank) || ss.get() != '/')
                continue;
            if (!(ss >> prog) || ss.get() != ':')
                continue;
            if (unsigned(bank - 1) > 0x7F || unsigned(prog - 1) > 0x7F)
                continue;
            std::string name;
            std::getline(ss, name);
            while (!name.empty() && (name.back() == '\n' || name.back() == '\r'))
                name.pop_back();
            PatchBank* b = size_t(bank - 1) < cur->banks.size() ? cur->banks[size_t(bank - 1)].get() : nullptr;
            if (b) {
                char buf[300];
                std::snprintf(buf, sizeof buf, "%03d:%s\r\n", prog, name.c_str());
                b->patchText += buf;
            }
            continue;
        }

        std::string kw;
        ss >> kw;
        for (char& c : kw)
            c = char(ascii::upper(static_cast<unsigned char>(c)));
        if (kw == "#END")
            break;
        if (kw == "#OCTAMED_PATCHNAMES") {
            if (!found) {
                found = true;
                if (!append)
                    clear();
                continue;
            }
        } else if (!found) {
            continue;
        }

        if (kw == "#DEVICE") {
            devices.push_back(std::make_unique<PatchDevice>());
            cur = devices.back().get();
            std::getline(ss, cur->name);
            stripLeadingSpaces(cur->name);
            continue;
        }
        if (!cur)
            continue;
        if (kw == "#PORT") {
            std::getline(ss, cur->portDeviceName);
            stripLeadingSpaces(cur->portDeviceName);
        } else if (kw == "#CHANNELS") {
            int ch = 0;
            if (ss >> ch) {
                do {
                    cur->channelMask |= channelBit(ch);
                    ss.ignore(1);
                } while (ss >> ch);
            }
        } else if (kw == "#NAMETYPE") {
            std::string t;
            ss >> t;
            if (t == "GM")
                cur->nameType = PatchNameType::GM;
            else
                cur->nameType = t == "XG" ? PatchNameType::XG : PatchNameType::None;
        } else if (kw == "#NUMBANKS") {
            int n = 0;
            if ((ss >> n) && unsigned(n - 1) <= 0x7F) {
                for (int i = 0; i < n; ++i)
                    cur->appendBank(false);
                cur->nameType = PatchNameType::UserDefined;
            }
        } else if (kw == "#BANKNAME") {
            int n = 0;
            if ((ss >> n) && unsigned(n - 1) <= 0x7F) {
                ss.ignore(1);
                // MED read into a null bank when the number was past the
                // device's banks; the port discards the name then.
                PatchBank* b = size_t(n - 1) < cur->banks.size() ? cur->banks[size_t(n - 1)].get() : nullptr;
                std::string name;
                std::getline(ss, name);
                if (b)
                    b->name = name;
            }
        } else if (kw == "#BANKNUMMAPPING") {
            int n = 0;
            if ((ss >> n) && n - 1 <= 0x7F) {
                ss.ignore(1);
                PatchBank* b = unsigned(n - 1) < cur->banks.size() ? cur->banks[size_t(n - 1)].get() : nullptr;
                int v = 0;
                if ((ss >> v) && b && v <= 0x4000)
                    b->bankNumber = v;
            }
        }
    }
    setCurrentDevice(unsigned(currentDevice));
    if (!found)
        throw OM_Error_File(loadStr(384), path);
}

// 0x47DF50. MED's text-mode std::ofstream wrote each '\n' as CRLF.
void PatchNames::save(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const char* nl = "\r\n";
    out << "#OctaMED_patchnames" << nl;
    for (const auto& devp : devices) {
        const PatchDevice& dev = *devp;
        out << "#Device " << dev.name << nl;
        out << "#Port " << dev.portDeviceName << nl;
        out << "#Channels ";
        uint32_t m = uint16_t(dev.channelMask);
        for (int i = 0; i < 16; ++i) {
            if (m & 1) {
                out << (i + 1);
                if (m & ~1u)
                    out << ',';
            }
            m >>= 1;
        }
        out << nl;
        out << "#NameType ";
        switch (dev.nameType) {
        case PatchNameType::None:
            out << "None";
            break;
        case PatchNameType::GM:
            out << "GM";
            break;
        case PatchNameType::XG:
            out << "XG";
            break;
        case PatchNameType::UserDefined:
            out << "UserDefined";
            break;
        }
        out << nl;
        if (dev.nameType == PatchNameType::UserDefined) {
            out << "#NumBanks " << dev.banks.size() << nl;
            for (size_t b = 0; b < dev.banks.size(); ++b) {
                const PatchBank* bank = dev.banks[b].get();
                if (!bank->name.empty())
                    out << "#BankName " << (b + 1) << ',' << bank->name << nl;
                out << "#BankNumMapping " << (b + 1) << ',' << bank->bankNumber << nl;
                for (int p = 0; p < 128; ++p)
                    out << (b + 1) << '/' << (p + 1) << ':'
                        << PatchDevice::lookupPatchName(dev, unsigned(b), p, true) << nl;
            }
        }
        out << nl;
    }
    out << "#End" << nl;
}

// 0x475250 loadLegacyPatchNames. The whole file is parsed in place (MED
// kept char* into the buffer, cutting each line with a NUL): the offsets
// collected here become strings at the end. Lines: "#BANKS n" (until it is
// seen nothing else counts), then "b=number", "b:bank name",
// "b/p:patch name". Note the parser's quirk kept: after "b=number" the
// character following the number is consumed, so with bare LF line ends
// the next line is skipped (CRLF files are fine).
void PatchNames::loadLegacyFile(const std::string& path, LegacyPatchNames& out)
{
    MFile f(path, false);
    int32_t size = f.getSize();
    std::string buf(size_t(size) + 16, '\0');
    if (size > 0)
        f.read(buf.data(), size);
    auto c = [&](size_t i) -> signed char { return i < buf.size() ? static_cast<signed char>(buf[i]) : 0; };
    auto isDigit = [](signed char ch) { return ch >= '0' && ch <= '9'; };

    int banks = 0;
    bool allocated = false;
    std::vector<long> nameOfs;
    std::vector<int32_t> bankNums;
    size_t p = 0;
    while (p < size_t(size)) {
        int v7 = 0, v8 = 0;
        if (banks) {
            while (isDigit(c(p)))
                v7 = c(p++) + 10 * v7 - '0';
            if (c(p) == '=') {
                ++p;
                int v17 = 0;
                while (isDigit(c(p)))
                    v17 = c(p++) + 10 * v17 - '0';
                if (allocated && v7 >= 1 && v7 <= banks && v17 <= 0x4000)
                    bankNums[size_t(v7 - 1)] = v17;
            }
            signed char sep = c(p++);
            if (sep == ':') {
                if (v7 >= 1 && v7 <= banks)
                    nameOfs[size_t(129 * (v7 - 1))] = long(p);
            } else if (sep == '/') {
                while (isDigit(c(p)))
                    v8 = c(p++) + 10 * v8 - '0';
                signed char colon = c(p++);
                if (colon == ':' && v7 >= 1 && v7 <= banks && unsigned(v8 - 1) <= 0x7F)
                    nameOfs[size_t(v8 + 129 * (v7 - 1))] = long(p);
            }
        } else {
            signed char first = c(p++);
            if (first == '#' && p + 6 <= buf.size() && ascii::strnicmp(buf.c_str() + p, "BANKS", 5) == 0 &&
                c(p + 5) == ' ') {
                p += 6;
                if (c(p) >= '0') {
                    while (isDigit(c(p)))
                        banks = c(p++) + 10 * banks - '0';
                    if (banks) {
                        out.numBanks = banks;
                        nameOfs.assign(size_t(129 * banks), -1);
                        bankNums.assign(size_t(banks), 0);
                        allocated = true;
                    }
                }
            }
        }
        while (c(p) && c(p) != '\n' && c(p) != '\r')
            ++p;
        if (p < buf.size())
            buf[p] = 0;
        signed char ch;
        do {
            do
                ch = c(++p);
            while (ch == '\n');
        } while (ch == '\r' || ch == ' ' || ch == '\t');
    }

    out.text = buf;
    if (allocated) {
        out.names.assign(size_t(banks), {});
        for (size_t i = 0; i < nameOfs.size(); ++i) {
            if (nameOfs[i] >= 0)
                out.names[i / 129][i % 129] = std::string(buf.c_str() + nameOfs[i]);
        }
        out.bankNumbers = bankNums;
    }
}

} // namespace med
