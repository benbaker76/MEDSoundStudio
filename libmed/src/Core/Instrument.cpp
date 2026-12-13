// Instrument methods classified core.song: construction and copies (the
// SynthSound, HighLife and VST plugin are deep-copied: HighLife through its
// chunk, the plugin recreated through the FXEngine and given the source's
// state), setType / clear, and the parameter setters with the control
// refreshes MED did.
#include "med/AppState.h"
#include "med/Config.h"
#include "med/FXEngine.h"
#include "med/HighLife.h"
#include "med/Host.h"
#include "med/MidiOut.h"
#include "med/PatchNames.h"
#include "med/Player.h"
#include "med/Song.h"

namespace med {

namespace {

// dword_D4FB58: the instrument parameter controls.
constexpr int kInstrCtrlIds[] = {1001, 1009, 1008, 1003, 1005, 1019, 1020, 1022, 1026, 1028, 1013,
                                 1014, 1024, 1015, 1017, 1016, 1011, 1012, 1030, 1035, 1034, 1039,
                                 1135, 1218, 1018, 1042, 1046, 1032, 1542, 1543, 1544};

// OctaMEDApp::notifyWindow6001 (0x4B3900): 0x8101 to the instrument list
// window (g_app+24004) with the instrument index.
void notifyInstrumentParams(int index)
{
    host().notifyInstrWindow(InstrWindow::InstrumentList, InstrMsg::ParamsChanged, 0, index);
}

// The VST plugin's close and delete (vtable +32 suspend, +68 delete).
void destroyPlugin(FXPlugin*& p)
{
    if (p) {
        p->suspend();
        delete p;
    }
    p = nullptr;
}

// MED's "is MIDI out OK" check after a port / channel change: the result
// flag is the argument's own stack slot, so without a song its low byte
// decides whether string 298 is shown.
void checkMidiDevices(bool failed)
{
    AppState& a = app();
    if (a.curSong && a.midiOut)
        a.midiOut->openUsedDevices(*a.curSong, failed);
    if (failed)
        host().showStatusTimed(loadStr(298));
    host().notify(MainMsg::InstrumentsChanged);
}

} // namespace

// 0x43E560: vstProgram (+156) is not initialised by MED (0 here).
Instrument::Instrument()
    : uniqueId(nextUniqueId())
{
}

// 0x43E5F0: a new id; the parameters, type, owner and index are copied,
// vstProgram (+156) and pluginState are not.
Instrument::Instrument(const Instrument& o)
    : uniqueId(nextUniqueId())
{
    type = o.type;
    owner = o.owner;
    volume = o.volume;
    transpose = o.transpose;
    fineTune = o.fineTune;
    hold = o.hold;
    decay = o.decay;
    midiChannel = o.midiChannel;
    midiProgram = o.midiProgram;
    midiBank = o.midiBank;
    unk128 = o.unk128;
    index = o.index;
    outputPort = o.outputPort;
    midiInChannel = o.midiInChannel;
    defaultFreq = o.defaultFreq;
    if (o.synth)
        synth = std::make_unique<SynthSound>(*o.synth);
    flags = o.flags;
    name = o.name;

    if (o.highLife) {
        highLife = HighLifeInstrument::create();
        // The whole bank (isPreset false).
        std::vector<uint8_t> chunk = o.highLife->getChunk(false);
        if (!chunk.empty())
            highLife->setChunk(chunk.data(), chunk.size(), false);
    }
    if (o.vstPlugin) {
        FXEngine* engine = fxengine_ref();
        vstPlugin = engine ? engine->createPlugin(o.vstPlugin->name()) : nullptr;
        fxengine_unref();
        if (vstPlugin)
            vstPlugin->setState(o.vstPlugin->getState());
        else
            pluginState = o.vstPlugin->getState();   // kept for saving while the plugin is missing
    }
}

// 0x43F240: uniqueId and owner stay. A HighLife instance of this one is kept
// (and gets o's chunk) even when o has none; a plugin is recreated only
// when o's has another name.
Instrument& Instrument::operator=(const Instrument& o)
{
    if (this == &o)
        return *this;
    type = o.type;
    index = o.index;
    midiInChannel = o.midiInChannel;
    // MED leaked its SynthSound when o had none; it is released here.
    if (o.synth)
        synth = std::make_unique<SynthSound>(*o.synth);
    else
        synth.reset();
    if (!highLife && o.highLife)
        highLife = HighLifeInstrument::create();

    if (vstPlugin && o.vstPlugin && vstPlugin->name() != o.vstPlugin->name()) {
        destroyPlugin(vstPlugin);
        vstRateBlockValid = false;
        vstResumed = false;
        vstBlockSize = 0;
        vstSampleRate = 0;
        pluginState.clear();
    }
    pluginState = o.pluginState;
    if (!vstPlugin && o.vstPlugin) {
        FXEngine* engine = fxengine_ref();
        vstPlugin = engine ? engine->createPlugin(o.vstPlugin->name()) : nullptr;
        fxengine_unref();
        if (!vstPlugin)
            pluginState = o.vstPlugin->getState();
        vstRateBlockValid = false;
        vstResumed = false;
        vstBlockSize = 0;
        vstSampleRate = 0;
    }
    // MED calls setState on its plugin unchecked (a crash when the plugin
    // could not be created).
    if (o.vstPlugin && vstPlugin)
        vstPlugin->setState(o.vstPlugin->getState());

    if (o.highLife) {
        std::vector<uint8_t> chunk = o.highLife->getChunk(false);
        if (!chunk.empty())
            highLife->setChunk(chunk.data(), chunk.size(), false);
    }
    name = o.name;
    volume = o.volume;
    transpose = o.transpose;
    fineTune = o.fineTune;
    hold = o.hold;
    decay = o.decay;
    midiChannel = o.midiChannel;
    midiProgram = o.midiProgram;
    midiBank = o.midiBank;
    unk128 = o.unk128;
    outputPort = o.outputPort;
    defaultFreq = o.defaultFreq;
    flags = o.flags;
    vstProgram = o.vstProgram;
    return *this;
}

// 0x4415F0
Instrument::~Instrument()
{
    clear();
}

// 0x437390: +124, +128, +140, +156 are not compared; the SynthSound,
// HighLife and plugin by pointer.
bool Instrument::operator==(const Instrument& o) const
{
    return volume == o.volume && transpose == o.transpose && fineTune == o.fineTune && hold == o.hold &&
           decay == o.decay && midiChannel == o.midiChannel && midiProgram == o.midiProgram &&
           outputPort == o.outputPort && defaultFreq == o.defaultFreq && name == o.name && flags == o.flags &&
           synth.get() == o.synth.get() && highLife.get() == o.highLife.get() && vstPlugin == o.vstPlugin;
}

// 0x43F620: a SynthSound is created for type Synth but never deleted here
// (it stays when the type changes away).
void Instrument::setType(InstrumentType t)
{
    if (t == type)
        return;
    if (t == InstrumentType::Synth) {
        if (!synth)
            synth = std::make_unique<SynthSound>();
    } else if (t == InstrumentType::HighLife && !highLife) {
        highLife = HighLifeInstrument::create();
    }
    type = t;
    if (t != InstrumentType::HighLife)
        highLife.reset();
    if (t != InstrumentType::Vst && vstPlugin) {
        destroyPlugin(vstPlugin);
        vstRateBlockValid = false;
        vstResumed = false;
        vstBlockSize = 0;
        vstSampleRate = 0;
        pluginState.clear();
    }
}

// 0x43F750: index, owner and vstProgram stay.
void Instrument::clear()
{
    synth.reset();
    highLife.reset();
    destroyPlugin(vstPlugin);
    vstRateBlockValid = false;
    vstResumed = false;
    vstBlockSize = 0;
    vstSampleRate = 0;
    pluginState.clear();
    type = InstrumentType::Sample;
    name.clear();
    volume = 127;
    transpose = 0;
    hold = 0;
    decay = 0;
    fineTune = 0;
    unk128 = 0;
    flags = 0;
    midiChannel = 0;
    midiProgram = 0;
    outputPort = 0;
    midiBank = 0;
    defaultFreq = 0;
    midiInChannel = 0;
}

// 0x4348A0 (symbols: junk_4348A0; Armadillo int3 + 4 bytes at 0x4348A3,
// ported from 0x4348A8 on)
void Instrument::refresh()
{
    host().reinitControl(0x416);
    host().reinitControl(0x40F);
    for (int id : kInstrCtrlIds)
        host().refreshControl(id);
    host().notify(MainMsg::InstrumentChanged, uintptr_t(index), 1);
}

// 0x4344C0: char[44] in MED, 40 characters kept.
void Instrument::setName(const std::string& n)
{
    name = n.substr(0, 40);
    host().refreshControl(1001);
    host().notify(MainMsg::InstrumentChanged, uintptr_t(index));
}

// 0x434520
uint8_t Instrument::checkFreq() const
{
    const Player* p = app().player.get();
    return p ? p->freqToNote(unsigned(defaultFreq), nullptr) : 0;
}

// 0x434540: the instrument window (window id 2, the sample editor) gets 0x507.
void Instrument::setDefaultFreq(int hz)
{
    debugTrace("setting default frequency to %d\n", hz);
    defaultFreq = hz;
    host().refreshControl(1218);
    host().notifyInstrWindow(InstrWindow::SampleEditor, InstrMsg::DefaultFreqChanged, 0, hz);
}

// 0x437220: the mixer's table, row fineTune + 8; notes past 72 take the
// row's last entry.
void Instrument::setDefaultPitchFromNote(uint8_t note)
{
    if (!note) {
        setDefaultFreq(0);
        return;
    }
    const Player* p = app().player.get();
    if (!p)
        return;
    const auto& row = p->noteFreq[size_t(fineTune + 8)];
    const uint8_t n = uint8_t(note - 1);
    if (n <= 0x47)
        setDefaultFreq(row[n]);
    else
        setDefaultFreq(row[NoteFreqNotes - 1]);
}

// 0x437120
void Instrument::setVolume(unsigned v)
{
    volume = v <= 0x7F ? int32_t(v) : 127;
    host().refreshControl(1019);
    host().refreshControl(1020);
    notifyInstrumentParams(index);
}

// 0x437180
void Instrument::setTranspose(int16_t t)
{
    if (t < -128)
        t = -128;
    else if (t > 127)
        t = 127;
    transpose = t;
    notifyInstrumentParams(index);
}

// 0x4371D0
void Instrument::setFineTune(int16_t ft)
{
    if (ft < -8)
        ft = -8;
    else if (ft > 7)
        ft = 7;
    fineTune = ft;
    notifyInstrumentParams(index);
}

// 0x437280: switching between MIDI (channel != 0) and not refreshes the
// whole instrument panel, else only control 1030.
void Instrument::setMidiChannel(int ch)
{
    const bool switched = ch ? midiChannel == 0 : midiChannel != 0;
    midiChannel = ch;
    if (switched)
        refresh();
    else
        host().refreshControl(1030);
    host().refreshControl(1135);
    host().refreshControl(1018);
    host().reinitControl(0x416);
    host().reinitControl(0x40F);
    checkMidiDevices((ch & 0xFF) != 0);
}

// 0x4347D0 (symbols: setField120). MED posted 0x8104.
void Instrument::setMidiPreset(int preset)
{
    midiProgram = preset;
    host().refreshControl(1035);
    host().refreshControl(1039);
    host().notify(MainMsg::InstrumentsChanged);
}

// 0x434830 (symbols: setField124). MED posted 0x8104.
void Instrument::setMidiBank(int bank)
{
    midiBank = bank;
    host().refreshControl(1042);
    host().refreshControl(1046);
    host().reinitControl(0x40F);
    host().notify(MainMsg::InstrumentsChanged);
}

// 0x4346C0 (symbols: setOutputChannel): ports >= 256 (the file's 254 is
// below that) become the default port, cfg 2701.
void Instrument::setOutputPort(unsigned port)
{
    unsigned v = port;
    if (port >= 0x100)
        v = unsigned(Config::getValue(2701));
    outputPort = int32_t(v);
    host().refreshControl(1034);
    host().refreshControl(1135);
    host().refreshControl(1018);
    host().reinitControl(0x416);
    host().reinitControl(0x40F);
    checkMidiDevices((port & 0xFF) != 0);
}

// 0x454250: cfg 2705 "name MIDI instruments after their patch".
void Instrument::autoNameFromPatch()
{
    if (!Config::getValue(2705))
        return;
    if (!midiProgram)
        return;
    const PatchNames* pn = app().patchNames.get();
    if (!pn)
        return;
    const std::string n = pn->getPatchName(outputPort, uint8_t(midiChannel), unsigned(midiBank), midiProgram - 1);
    if (!n.empty())
        setName(n);
}

// 0x434920
Sample* Instrument::sample() const
{
    if (!owner) {
        debugTrace("Trying to get sample for unowned instrument...\n");
        return nullptr;
    }
    if (type == InstrumentType::Midi) {
        debugTrace("Trying to get sample for MIDI instrument...\n");
        return nullptr;
    }
    return owner->samples[size_t(index)].get();
}

// 0x466350
void Instrument::setSynthSound(std::unique_ptr<SynthSound> s)
{
    if (synth == s)
        return;
    const bool has = s != nullptr;
    synth = std::move(s);
    type = has ? InstrumentType::Synth : InstrumentType::Sample;
}

} // namespace med
