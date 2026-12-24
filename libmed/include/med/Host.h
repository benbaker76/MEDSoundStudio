// What libmed asks of the program around it, in place of what MED.exe did
// to its windows directly (as libvt's AppEvents::Dispatcher).
//
// * SendMessageA / PostMessageA(g_app->mainWnd, 0x81xx, wParam, lParam) ->
//   host().notify(MainMsg::..., wParam, lParam). The ids are MED's own, so
//   a ported line keeps its number.
// * Messages MED sent to the instrument windows it kept in Song+10376..+10384
//   (sample editor, synth editor, instrument list) -> host().notifyInstrWindow.
// * DialogManager::refreshControl(id) (sub_451E00, g_app+552) and the
//   status-bar refreshes -> host().refreshControl(id).
// * loadStr(id) (sub_4B35A0) -> host().string(id): the language string
//   table (MED.exe's STRINGTABLE, or oct_de.dll / oct_fr.dll's).
// * MessageBoxA / OM_Error::report -> host().messageBox.
//
// notify / notifyInstrWindow / refreshControl may be called from any thread
// (the player's notifications come from the audio callback): the host
// queues them to its UI thread, as MED posted 0x810C/0x810E when not on the
// UI thread. messageBox is only called from the UI thread.
#pragma once

#include <cstdint>
#include <string>

namespace med {

// WM_USER-range messages MED sent to its main window (OctaMEDWin::onUserMessage 0x4B7960).
enum class MainMsg : uint32_t {
    RefreshPosition = 0x8100,    // view / cursor / play position moved (coalesced)
    SongChanged = 0x8101,        // full refresh; lParam 1 = also mark modified
    DebugText = 0x8102,
    TitleChanged = 0x8103,       // sub-song name
    InstrumentsChanged = 0x8104, // instrument list / MIDI parameters
    InstrumentChanged = 0x8105,  // wParam = instrument
    InstrumentNameEdited = 0x8106,
    TrackMute = 0x8107,          // wParam = track, lParam = on
    StatusRefresh = 0x8108,      // current track / cmd page / sub-song list
    SetCursor = 0x8109,          // wParam, lParam
    EditCommitted = 0x810A,      // MDialog edit subclass: Enter / Tab / focus lost
    EditCancelled = 0x810B,      // Esc
    RefreshControl = 0x810C,     // lParam = control id (from another thread)
    TrackHeader = 0x810D,        // wParam = track (name / mix group)
    TrackProps = 0x810E,         // lParam = track (volume / pan)
    ErrorText = 0x810F,          // lParam = text
    PlayState = 0x8110,          // lParam 0 stopped, 1 song, 2 block
    TrackerDisplay = 0x8111,     // re-apply display settings
    LoadSong = 0x8112,           // lParam = path
    MidiNoteInput = 0x8113,
    LoadDefaultSong = 0x8114,
    MidiTransport = 0x8115,      // port: MIDI clock in (MidiSync): wParam a MidiSync::Transport, lParam the song position
};

// Messages MED sent to the instrument windows (Song+10376 sample editor,
// +10380 synth editor, +10384 instrument list).
enum class InstrWindow { SampleEditor, SynthEditor, InstrumentList };
enum class InstrMsg : uint32_t {
    SelectInstrument = 0x500,
    LoopChanged = 0x501,         // wParam start, lParam length
    SampleReplaced = 0x502,
    DefaultFreqChanged = 0x507,  // lParam = freq (Instrument::setDefaultFreq 0x434540)
    PlayMarker = 0x508,          // wParam SampleData*, lParam position; (0,0) = stop
    ParamsChanged = 0x8101,      // added by core-song: lParam = instrument; volume / transpose / finetune / loop (OctaMEDApp::notifyWindow6001 0x4B3900, instrument list g_app+24004)
    Refresh = 0x8100,
};

// Which device API an error code came from (OM_Error_DSound .. _MIDIOut,
// OM_Error_Sys): the host turns the code into text, as MED called
// waveInGetErrorText / midiInGetErrorText / FormatMessage (0x4BC560).
enum class DeviceErrorKind { System, DSound, WaveIn, WaveOut, MidiIn, MidiOut };

enum class MsgBoxButtons { Ok, OkCancel, YesNo, YesNoCancel };
enum class MsgBoxResult { Ok = 1, Cancel = 2, Yes = 6, No = 7 };

class Host {
public:
    virtual ~Host() = default;
    virtual void notify(MainMsg /*msg*/, uintptr_t /*wParam*/ = 0, intptr_t /*lParam*/ = 0) {}
    virtual void notifyInstrWindow(InstrWindow /*w*/, InstrMsg /*msg*/, uintptr_t /*wParam*/ = 0, intptr_t /*lParam*/ = 0) {}
    virtual void refreshControl(int /*id*/) {}
    virtual std::string string(int id) { return "#" + std::to_string(id); }
    virtual MsgBoxResult messageBox(const std::string& /*text*/, const std::string& /*caption*/,
                                    MsgBoxButtons /*buttons*/ = MsgBoxButtons::Ok) { return MsgBoxResult::Ok; }
    // MED's debugTrace (0x409EB0): OutputDebugString + optional log file
    // (g_traceLogFile, 0xD65AB0).
    virtual void log(const std::string& /*text*/) {}
    // The device's own text for an error code; empty when it has none (the
    // error then shows string 288, or 285 for System).
    virtual std::string deviceErrorText(DeviceErrorKind /*kind*/, int /*code*/) { return {}; }

    // ---- Dialog controls (DialogManager, g_app+552) -------------------------
    // 0x451E80 DialogManager::reinitControl: re-read a control's range and
    // value (refreshControls lists call it per id).
    virtual void reinitControl(int /*id*/) {}
    // 0x452010: set a spin control's position.
    virtual void setSpinPos(int /*id*/, int /*pos*/) {}

    // ---- Status bar (StatusMsg 0x4B4360 / 0x4B4420, statusbar_showTimed 0x4B44E0)
    // A stack of messages: push shows text until the matching pop (use
    // ScopedStatus); showTimed shows it for a while.
    virtual void pushStatus(const std::string& /*text*/) {}
    virtual void popStatus() {}
    virtual void showStatusTimed(const std::string& /*text*/) {}

    // ---- Commands -----------------------------------------------------------
    // MED posted WM_COMMAND ids to its main window (40029 = stop at the end of
    // the song, from the audio thread). Any thread; the host queues it.
    virtual void postCommand(int /*commandId*/) {}
    // WindowList::sendToId (0x4B2200, g_app+588): a message to the child
    // window with this id (WindowPosEntry ids: 4 = Instrument Pool). Any thread.
    virtual void notifyWindow(int /*windowId*/, uint32_t /*msg*/, uintptr_t /*wParam*/ = 0,
                              intptr_t /*lParam*/ = 0) {}  // added by config-midi

    // ---- The tracker (TrackerWin, g_app+676), for edit operations ------------
    virtual void clearSelection() {}                                   // 0x4AC7A0
    virtual void invalidateCells(int /*track0*/, int /*line0*/, int /*track1*/, int /*line1*/) {}  // 0x4AA430
    virtual void setCurrentTrack(int /*track*/) {}                     // 0x4AA350
    virtual void setCmdPage(int /*page*/) {}                           // 0x4ADDB0
    virtual void advanceAfterNoteEntry(int /*line*/, int /*track*/, uint8_t /*instr*/) {}  // 0x4AE3B0 (added by core-song)
};

// StatusMsg as RAII: shows `text` while alive.
class ScopedStatus {
public:
    explicit ScopedStatus(const std::string& text);
    ~ScopedStatus();
    ScopedStatus(const ScopedStatus&) = delete;
    ScopedStatus& operator=(const ScopedStatus&) = delete;
};

// The host libmed talks to: a do-nothing one until the program sets its own
// (medcli and the tests keep the default).
Host& host();
void setHost(Host* h);

// loadStr / debugTrace shorthands.
// 0x4B35A0: MED cached LoadString results in g_strCache[1000] (0xDC8BD0);
// an id >= 1000 gave a fixed placeholder (0xD5A9C4) and a missing string
// g_strMissing[0] (0xD5A9C0). The host's string table does that now.
inline std::string loadStr(int id) { return host().string(id); }
// 0x409EB0: vsnprintf into 512 bytes (longer text is truncated), then
// host().log().
void debugTrace(const char* fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

} // namespace med
