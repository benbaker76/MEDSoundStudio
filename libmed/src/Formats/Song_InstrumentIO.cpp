// Song's instrument file methods (io.formats): synth / hybrid ("MSH\0" /
// MMD SynthInstr), HighLife ('HILI' / MMD type -3) and VST instrument
// ('VSTi' / MMD type -4) chunks, and the instrument file loader.
#include "med/Song.h"

#include "med/BinaryIO.h"
#include "med/Errors.h"
#include "med/FXEngine.h"
#include "med/FXPlugin.h"
#include "med/HighLife.h"
#include "med/Host.h"
#include "med/MFile.h"
#include "med/MmdSampleHeader.h"
#include "med/MmdSaver.h"

#include <cstdio>
#include <memory>
#include <vector>

namespace med {

namespace {

constexpr uint32_t kIdHILI = 0x48494C49;  // 'HILI'
constexpr uint32_t kIdMSH = 0x4D534800;   // "MSH\0"
constexpr uint32_t kIdVSTi = 0x56535469;  // 'VSTi'
constexpr uint32_t kIdRIFF = 0x52494646;  // 'RIFF'
constexpr uint32_t kIdFORM = 0x464F524D;  // 'FORM'
constexpr uint32_t kIdSAFF = 0x53414646;  // 'SAFF'

// MED's OM_Error_Multi::report (0x460290) of collected warnings: one
// message as is, several as "- msg\n" lines; nothing when empty.
void reportWarnings(const std::vector<std::string>& warnings)
{
    if (warnings.empty())
        return;
    OM_Error_Multi err;
    err.messages = warnings;
    host().messageBox(err.message(), loadStr(err.captionId()));
}

// _splitpath's file name: after the last path separator, before the last '.'.
std::string fileBaseName(const std::string& path)
{
    const size_t slash = path.find_last_of("/\\:");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos)
        name.erase(dot);
    return name;
}

// A length field read from a file, checked against what is left in it.
// MED allocated whatever the field said (see loadHighLifeInstrument).
void checkLength(MFile& f, uint32_t len)
{
    const int32_t pos = f.tell();
    const int32_t size = f.getSize();
    if (len > uint32_t(size - pos))
        throw OM_EOF();
}

} // namespace

// 0x463D90 (symbols: saveSynthPluginChunk). The whole HighLife bank:
// embedded (MMD) the chunk length + 6 replaces the 'HILI' id, then word -3,
// the length and the chunk.
bool Song::saveHighLifeInstrument(MFile& f, unsigned instr, bool embedded)
{
    Instrument* ins = instrument(instr);
    if (!ins->highLife)
        return false;
    const std::vector<uint8_t> chunk = ins->highLife->getChunk(false);
    const uint32_t len = uint32_t(chunk.size());
    if (embedded)
        f.writeBE32(len + 6);
    else
        f.writeBE32(kIdHILI);
    f.writeBE16s(-3);
    f.writeBE32(len);
    f.write(chunk.data(), int32_t(len));
    // MED then freed CHighLife's chunk buffer (+1009560): getChunk returns
    // its own vector here.
    return true;
}

// 0x465D10. The MMD SynthInstr: a hybrid when the instrument also has a
// non-empty sample. forMmd: length 272 instead of "MSH\0", and both tables
// written at their full 128 bytes. Waveform offsets are relative to the
// struct start; a hybrid's wave 0 is the sample (MmdSaver::writeSampleData).
void Song::writeSynthInstr(MFile& f, unsigned instr, bool forMmd)
{
    Instrument* ins = instrument(instr);
    SynthSound* synth = ins->synth.get();
    if (!synth)
        return;
    const Sample* smp = samples[instr].get();
    if (smp && !smp->data->length)
        smp = nullptr;

    if (forMmd)
        f.writeBE32(272);
    else
        f.writeBE32(kIdMSH);
    f.writeBE16s(int16_t(-(smp != nullptr) - 1));
    f.writeU8(uint8_t(ins->decay));
    f.writeU8(0);
    f.writeU8(0);
    f.writeU8(0);
    if (smp) {
        f.writeBE16(uint16_t(smp->data->loopStart >> 1));
        f.writeBE16(uint16_t((smp->data->loopEnd - smp->data->loopStart) >> 1));
    } else {
        f.writeLE32s(0);
    }
    if (forMmd) {
        f.writeBE16(128);
        f.writeBE16(128);
    } else {
        f.writeBE16(uint16_t(synth->volTableLen));
        f.writeBE16(uint16_t(synth->wfTableLen));
    }
    f.writeU8(uint8_t(synth->volSpeed));
    f.writeU8(uint8_t(synth->wfSpeed));
    const int numWaves = int(synth->waves.size());
    f.writeBE16(uint16_t(numWaves));
    f.write(synth->volTable.data(), forMmd ? 128 : synth->volTableLen);
    f.write(synth->wfTable.data(), forMmd ? 128 : synth->wfTableLen);

    int32_t offset = forMmd ? 4 * numWaves + 278 : synth->volTableLen + synth->wfTableLen + 4 * numWaves + 22;
    for (int k = 0; k < numWaves; ++k) {
        f.writeBE32(uint32_t(offset));
        if (k || !smp)
            offset += synth->waves[size_t(k)].length + 2;
        else
            offset += smp->data->length * smp->data->numChannels * (smp->is16Bit + 1) + 6;
    }
    int first = 0;
    if (smp) {
        MmdSaver::writeSampleData(f, *smp, false, 0);
        first = 1;
    }
    for (int k = first; k < numWaves; ++k) {
        const SynthWave& w = synth->waves[size_t(k)];
        // Length in words, then the high bytes of the samples.
        f.writeBE16(uint16_t(uint16_t(w.length) >> 1));
        for (int i = 0; i < w.length; ++i)
            f.writeS8(int8_t(uint16_t(w.data[size_t(i)]) >> 8));
    }
}

// 0x465FF0
bool Song::saveSynthInstrFile(unsigned instr, const std::string& path)
{
    Instrument* ins = instrument(instr);
    if (!ins->synth)
        return false;
    MFile f(path, true, false, false);
    writeSynthInstr(f, instr, false);
    return true;
}

// 0x4663C0. The plugin's state (FXPlugin::getState), or the state kept
// while the plugin is unavailable (Instrument::pluginState). Embedded
// (MMD) the length + 8 replaces the 'VSTi' id; then word -4, word
// vstProgram, the length and the state.
void Song::saveVstInstrChunk(MFile& f, unsigned instr, bool embedded)
{
    Instrument* ins = instrument(instr);
    std::vector<char> state = ins->vstPlugin ? ins->vstPlugin->getState() : ins->pluginState;
    const uint32_t len = uint32_t(state.size());
    if (embedded)
        f.writeBE32(len + 8);
    else
        f.writeBE32(kIdVSTi);
    f.writeBE16s(-4);
    f.writeBE16s(int16_t(ins->vstProgram));
    f.writeBE32(len);
    f.write(state.data(), int32_t(len));
}

// 0x4674B0. A length and the HighLife bank. Note: from a 'HILI' file
// (loadInstrumentFile) MED read this length straight after the id, where
// saveHighLifeInstrument had put the -3 type word: MED cannot read its own
// HILI files back. Kept; the length check below turns the bogus length
// into OM_EOF instead of a 4 GB allocation.
void Song::loadHighLifeInstrument(unsigned instrIdx, MFile& f)
{
    Instrument* ins = instrument(instrIdx);
    if (!ins)
        return;
    ins->setType(InstrumentType::HighLife);
    if (!ins->highLife)
        return;
    const uint32_t len = f.readBE32();
    checkLength(f, len);
    std::vector<uint8_t> chunk(len);
    if (len)
        f.read(chunk.data(), int32_t(len));
    ins->highLife->setChunk(chunk.data(), chunk.size(), false);
}

// 0x4675E0. Program word, length, plugin state. The plugin is recreated
// through the FXEngine; when that or setState fails the state is kept in
// pluginState (so it is saved again) and string 706 "%s (%s)" with the
// plugin's name is shown. Same file-format caveat as the HighLife loader:
// the 'VSTi' file's -4 type word is read as the program.
void Song::loadVstiInstrument(unsigned instrIdx, MFile& f)
{
    Instrument* ins = instrument(instrIdx);
    if (!ins)
        return;
    ins->setType(InstrumentType::Midi);
    ins->setType(InstrumentType::Vst);
    const int16_t program = f.readBE16s();
    const uint32_t len = f.readBE32();
    checkLength(f, len);
    std::vector<char> state(len);
    if (len)
        f.read(state.data(), int32_t(len));
    FXEngine* engine = fxengine_ref();
    ins->vstProgram = program;
    FXPlugin* plugin = state.empty() ? nullptr : engine->restorePlugin(state);
    ins->vstPlugin = plugin;
    if ((!plugin && !state.empty()) || (!state.empty() && !plugin->setState(state))) {
        ins->pluginState = state;
        const std::string plugName = state.empty() ? std::string() : engine->pluginNameFromState(state);
        char text[512];
        std::snprintf(text, sizeof text, "%s (%s)", loadStr(706).c_str(), plugName.c_str());
        reportWarnings({text});
    }
    fxengine_unref();
}

// 0x467920. After the 6-byte length/id and type: header "BBBBWWWWBBW"
// (decay, 3 reserved, rep, replen, voltbllen, wftbllen, volspeed, wfspeed,
// wforms), the tables (each up to its 0xFF end mark, the rest skipped),
// the waveform offsets (from the struct start) and the waveforms. A
// hybrid's wave 0 is an MMD sample (MmdSampleHeader) and becomes the
// instrument's sample; its waveform slot is a silent 128-sample wave.
void Song::loadSynthInstrument(unsigned instrIdx, MFile& f, bool keepParams, bool isHybrid)
{
    const int32_t base = f.tell() - 6;
    auto synth = std::make_unique<SynthSound>();
    std::vector<std::string> warnings;
#pragma pack(push, 1)
    struct Header {
        uint8_t decay;
        uint8_t reserved[3];
        uint16_t rep;
        uint16_t replen;
        uint16_t volTableLen;
        uint16_t wfTableLen;
        uint8_t volSpeed;
        uint8_t wfSpeed;
        uint16_t numWaves;
    } h{};
#pragma pack(pop)
    f.readStruct(&h, "BBBBWWWWBBW");
    debugTrace("Reading synth sound with %d waveforms\n", h.numWaves);
    Instrument* ins = instrument(instrIdx);
    ins->setType(InstrumentType::Synth);
    if (!keepParams) {
        ins->decay = h.decay > 0x80 ? 128 : h.decay;
        setSampleLoop(instrIdx, 2 * h.rep, 2 * h.replen, h.replen > 1);
    }
    synth->volSpeed = h.volSpeed;
    synth->wfSpeed = h.wfSpeed;

    // The table length is only set when the 0xFF end mark is found (it is
    // counted); MED stored past the 128-byte tables for longer ones.
    unsigned i = 0;
    if (h.volTableLen) {
        for (;;) {
            const uint8_t b = f.readU8();
            if (i < 128)
                synth->volTable[i] = b;
            ++i;
            if (b == 0xFF) {
                synth->volTableLen = int32_t(i);
                break;
            }
            if (i >= h.volTableLen)
                break;
        }
    }
    f.skip(int32_t(h.volTableLen - i));
    i = 0;
    if (h.wfTableLen) {
        for (;;) {
            const uint8_t b = f.readU8();
            if (i < 128)
                synth->wfTable[i] = b;
            ++i;
            if (b == 0xFF) {
                synth->wfTableLen = int32_t(i);
                break;
            }
            if (i >= h.wfTableLen)
                break;
        }
    }
    f.skip(int32_t(h.wfTableLen - i));

    const std::vector<uint32_t> offsets = readU32Table(f, h.numWaves);
    for (unsigned w = 0; w < h.numWaves; ++w) {
        debugTrace("Reading waveform %d\n", w);
        f.seek(int32_t(base + int32_t(offsets[w])));
        SynthWave wave;
        if (w || !isHybrid) {
            const uint16_t words = f.readBE16();
            wave.length = 2 * words;
            debugTrace("Reading waveform of %d samples...\n", wave.length);
            // MED read into a 128-entry stack buffer (longer waves overran it).
            for (int j = 0; j < wave.length; ++j) {
                const int8_t b = f.readS8();
                if (j < 128)
                    wave.data[size_t(j)] = int16_t(b << 8);
            }
        } else {
            debugTrace("Reading sample for hybid...\n");
            MmdSampleHeader hdr(f, warnings);
            if (hdr.type >= 0)
                setInstrumentSample(int(instrIdx), hdr.readSampleData(f));
            wave.length = 128;
        }
        synth->waves.push_back(wave);
    }
    ins->synth = std::move(synth);
    ins->type = InstrumentType::Synth;
    reportWarnings(warnings);
}

// 0x467D50. Dispatch on the first long: RIFF (WAV), FORM (8SVX / AIFF /
// MAUD), HILI, "MSH\0" (synth; type word -2 = hybrid), SAFF (native
// chunk; keepParams is passed as its noLoop), VSTi, else a raw sample.
// Unless keepParams: volume 127 if it was 0, the file's base name as the
// instrument name, refreshAllInstruments.
void Song::loadInstrumentFile(unsigned instrIdx, const std::string& path, bool keepParams)
{
    MFile f(path, false, false, false);
    const uint32_t id = f.readBE32();
    if (id == kIdRIFF) {
        debugTrace("Found RIFF sample\n");
        loadSampleWav(path, instrIdx, f, keepParams);
    } else if (id == kIdFORM) {
        debugTrace("Found IFF sample\n");
        loadIffInstrument(instrIdx, f, keepParams, false);
    } else if (id == kIdHILI) {
        debugTrace("Found HighLife sound\n");
        loadHighLifeInstrument(instrIdx, f);
    } else if (id == kIdMSH) {
        debugTrace("Found synth sound\n");
        const int16_t type = f.readBE16s();
        loadSynthInstrument(instrIdx, f, keepParams, type == -2);
    } else if (id == kIdSAFF) {
        debugTrace("Found SAFF sample\n");
        loadSampleChunk(instrIdx, f, keepParams);
    } else if (id == kIdVSTi) {
        debugTrace("Found Vsti sound\n");
        loadVstiInstrument(instrIdx, f);
    } else {
        debugTrace("Found raw sample\n");
        loadSampleRaw(instrIdx, f);
    }
    if (!keepParams) {
        Instrument* ins = instrument(instrIdx);
        if (!ins->volume)
            ins->setVolume(127);
        ins->setName(fileBaseName(path));
        refreshAllInstruments();
    }
}

} // namespace med
