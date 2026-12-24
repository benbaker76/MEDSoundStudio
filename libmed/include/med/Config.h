// The numeric option set (config.cpp, 0x487810..0x487F00) and its text file
// MED.cfg:
//
//   #OctaMED_options
//   Transpose: Out of Range Notes = 0x0
//   Sample Editor: Adjust DC / Level = 0
//   MIDI Remap = 0:0 1:1 2:2 3:3
//   DialogPosition = "Display settings",409,154,0,0
//   Display Options: Tracker Font = Courier/12/-16
//   #End
//
// Every option is a ConfigEntry with a numeric id (Config::getValue(1504))
// and the name it has in the file. MED's modules each registered a static
// table of entries (ConfigTable, 31 tables from the static initializers
// 0xB557BA..0xB55DFA, in this order); the file lists them in registration
// order. The port keeps the whole schema in libmed (src/Config/
// ConfigSchema.cpp, data in analysis/port/config-midi_schema.txt): names,
// defaults, ranges and flags as MED.exe has them. The entries' callbacks
// are mostly UI code (tracker redraw, sample-editor fields); the program
// binds them at startup with Config::setOnChange / Config::setHandler.
//
// Writing (0x487F00): "#OctaMED_options\r\n"; per entry without
// ConfigNoSave: a handler entry writes "<name> = " + handler(nullptr, out)
// + "\r\n" (a ConfigLines handler writes its own whole lines instead), an
// entry with min < 0 "<name> = %ld\r\n", any other "<name> = 0x%lX\r\n";
// then "#End\r\n". (Read from 0x487F00's disassembly across its
// nanomites: min < 0 jumps to the decimal format.)
//
// The tables are written in MED.exe's registration order (its .CRT$XCU
// list), which puts "MIDI File Load settings" before "Synth Editor" and
// "MIDI Message Editor". The MED.cfg shipped in 2008 beside MED.exe lists
// those two blocks first: it was written by an earlier build. Everything
// else in it loads and saves back byte for byte.
#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace med {

class MFile;   // io.formats (med/MFile.h)

// The option ids MED's code uses (Config::getValue(id)). Names follow the
// MED.cfg names; ids without an entry in any table are listed at the end.
namespace cfg {
enum Id : int32_t {
    TransposeOutOfRangeNotes = 2400,
    VolumeEchoDistance = 2600,
    VolumeEchoMinimumVolume = 2601,
    PlaybackFrequency = 1504,
    PlaybackResolution = 1505,
    PlaybackAudioDevice = 1506,
    PlaybackSmoothing = 1500,
    PlaybackClippingMode = 1509,
    PlaybackFull16BitSampleVolume = 1510,
    PlaybackBufferSize = 1501,
    PlaybackFillSizeSolid = 1502,
    PlaybackFillSizeResponsive = 1503,
    PlaybackUpdateInterval = 1508,
    PlaybackInitialFillSize = 1511,
    PlaybackPriority = 1512,
    PlaybackSwitchToSolidModeWhenInactive = 1513,
    PlaybackAudioFocusMode = 1515,
    KeyboardAdvanceDownNotes = 1704,
    KeyboardAdvanceDownCmds = 1705,
    KeyboardAdvanceRightCmds = 1706,
    KeyboardAdvanceWithSound = 1707,
    KeyboardSpacingValue = 1708,
    KeyboardClearSkippedNotesSpacing = 1709,
    KeyboardAutoRoundSpacing = 1710,
    KeyboardPolyphonicPlay = 1711,
    KeyboardF610JumpToHighlightedLines = 1712,
    MiscOptionsWarnBeforeOverwritingFiles = 2500,
    MiscOptionsLoadInstrumentsFromMainWindow = 2502,
    MiscOptionsFreezeScrollingWhenInactive = 2211,
    MiscOptionsSplashWindowDuringStart = 2504,
    DisplayOptionsLineNumberingStartsAt1 = 2501,
    DisplayOptionsNoLeading0sInLineNumbers = 2503,
    DisplayOptionsGapInstrNumCommand = 2201,
    DisplayOptionsGapCommandLevel = 2202,
    DisplayOptionsGapLevelBytes = 2203,
    DisplayOptionsColorBackground = 2204,
    DisplayOptionsColorNote = 2205,
    DisplayOptionsColorInstrNum = 2206,
    DisplayOptionsColorCommand = 2207,
    DisplayOptionsColorLevel1 = 2208,
    DisplayOptionsColorLevel2 = 2209,
    DisplayOptionsColorSelection = 2210,
    ExpandShrinkBlockFactor = 2800,
    InstrumentPoolViewDetails = 2350,
    InstrumentPoolSaveFormat8Bit = 2351,
    InstrumentPoolSaveFormat16Bit = 2352,
    InstrumentPoolAppendFileExtension = 2353,
    KeyboardDefaultOctave = 1700,
    MIDISettingsGMPort = 2700,
    MIDISettingsOldPort = 2701,
    MIDISettingsInputPort = 2710,
    MIDISettingsThru = 2711,
    MIDISettingsThruPort = 2712,
    MIDISettingsRunningStatus = 2702,
    MIDISettingsActiveSensing = 2703,
    MIDISettingsKillNotesByAllNotesOff = 2704,
    MIDISettingsSendSync = 2706,
    MIDISettingsFollowClock = 2713,   // the port's: MidiSync
    MIDISettingsAutomaticGMSystemOn = 2709,
    MIDISettingsSetInstrumentNameToPatchName = 2705,
    RecordAsSampleFileFormat = 2300,
    RecordAsSampleRecordingSpeed = 2301,
    SampleEditorAdjustDCLevel = 1900,
    SampleEditorAddWorkspaceFactor = 1922,
    SampleEditorAddWorkspaceAdjust = 1923,
    SampleEditorAddWorkspaceSamples = 1921,
    SampleEditorAddWorkspaceAddToEnd = 1924,
    SampleEditorVolumeStartLevel = 1901,
    SampleEditorVolumeEndLevel = 1902,
    SampleEditorVolumeCheckClipping = 1903,
    SampleEditorVolumeMaxClip = 1904,
    SampleEditorChangePitchSourceFrequency = 1905,
    SampleEditorChangePitchDestinationFrequency = 1906,
    SampleEditorChangePitchNoInterpolation = 1948,
    SampleEditorMixSourceLevel = 1912,
    SampleEditorMixDestinationLevel = 1913,
    SampleEditorFilterType = 1914,
    SampleEditorFilterLowerFrequency = 1915,
    SampleEditorFilterUpperFrequency = 1916,
    SampleEditorFilterGain = 1917,
    SampleEditorEchoTimeBetweenEchoes = 1918,
    SampleEditorEchoVolumeLevel = 1919,
    SampleEditorEchoCrossEcho = 1920,
    SampleEditorCreateNoiseLevel = 1907,
    SampleEditorCompandLevel = 1947,
    SampleEditorChordsNote1 = 1925,
    SampleEditorChordsNote2 = 1926,
    SampleEditorChordsNote3 = 1927,
    SampleEditorChordsNote4 = 1928,
    SampleEditorChordsBasic = 1929,
    SampleEditorChordsThird = 1930,
    SampleEditorChordsFourth = 1931,
    SampleEditorChordsInversion = 1932,
    SampleEditorChordsEraseTrailingNotes = 1933,
    SampleEditorChordsFullVolume = 1934,
    SampleEditorTimeStretchStretchBy = 1945,
    SampleEditorTimeStretchBlockSize = 1946,
    SampleEditorDisplayType = 1908,
    SampleEditorPixelDensity = 1909,
    SampleEditorMinimumZoom = 1910,
    SampleEditorCenterZoomSlideOnRange = 1911,
    SampleEditorRecordBufferSize = 1944,
    SampleEditorNewLength = 1935,
    SampleEditorNewStereo = 1936,
    SampleEditorNew16Bit = 1937,
    SampleEditorRecordDevice = 1938,
    SampleEditorRecordRate = 1939,
    SampleEditorRecordOtherRate = 1940,
    SampleEditorRecordDuration = 1941,
    SampleEditorRecordStereo = 1942,
    SampleEditorRecord16Bit = 1943,
    MIDIFileLoadSettingsMaxTracks = 2901,
    MIDIFileLoadSettingsResolution = 2911,
    MIDIFileLoadSettingsLinesBlock = 2910,
    MIDIFileLoadSettingsOffsetAdjust = 2900,
    MIDIFileLoadSettingsTempoPage = 2903,
    MIDIFileLoadSettingsNoteVelocityPage = 2902,
    MIDIFileLoadSettingsPresetPage = 2906,
    MIDIFileLoadSettingsPitchBendPage = 2909,
    MIDIFileLoadSettingsModWheelPage = 2904,
    MIDIFileLoadSettingsOtherCtrlPage = 2913,
    MIDIFileLoadSettingsPanPage = 2905,
    MIDIFileLoadSettingsChannelVolPage = 2907,
    MIDIFileLoadSettingsChAftertouchPage = 2908,
    MIDIFileLoadSettingsDontIntermixType1Tracks = 2912,
    SynthEditorMix = 2100,
    SynthEditorDrawMode = 2101,
    SynthEditorChangeVolumeLevel = 2102,
    SynthEditorStretchStretchBy = 2103,
    MIDIMessageEditorAutoTerminateCapture = 2707,
    MIDIMessageEditorOutputPort = 2708,
    DisplaySettingsShowTrackNames = 2200,
    PlaybackResponsive = 1507,
    EditMode = 1701,              // "Edit" (not saved)
    EditSpacing = 1702,           // "Spacing" (not saved)
    EditChord = 1703,             // "Chord" (not saved)
    EditAffectAllCommandPages = 2450,};
} // namespace cfg

// ConfigEntry::flags. The low byte is the kind of control the option
// has in the dialogs (MED's DialogManager reads it); bits 16/17 are the
// file flags (byte +10 of the entry).
enum ConfigFlags : uint32_t {
    ConfigKindMask = 0xFF,   // 1 checkbox, 2 number, 3 radio group, 4 other,
                             // 5 list / device, 6 slider, 7 note, 8 frequency,
                             // 9 colour (meaning from the tables; unverified)
    ConfigNoSave = 0x10000,  // not written to MED.cfg (Edit, Spacing, Chord)
    ConfigLines = 0x20000,   // handler reads the raw text after '=' (no
                             // quote stripping) and writes whole lines
                             // itself (DialogPosition, WindowPosition)
};

struct ConfigEntry;
// Thrown by an onChange callback to reject the new value (RTTI name
// OptFuncInvalidValue, TI CC744C; MED threw a 1-byte object). Config::set
// catches it and puts the previous value back.
struct OptFuncInvalidValue {};

// +24: called after the value changed (Config::set) and by applyAll.
using ConfigOnChange = void (*)(ConfigEntry* entry);
// +32: an option that is not a number. With `value` it parses the text
// after "name =" (quotes stripped unless ConfigLines); with value nullptr
// it writes the option's text to `out`.
using ConfigHandler = void (*)(const char* value, MFile* out);

// 36 bytes; a table ends with an entry of id 0.
struct ConfigEntry {
    int32_t id = 0;                     // +0  (1 for handler-only entries)
    const char* name = nullptr;         // +4  MED.cfg name
    uint32_t flags = 0;                 // +8  ConfigFlags
    int32_t value = 0;                  // +12 current value (initialised to the default)
    int32_t min = 0;                    // +16 min == max: no clamping
    int32_t max = 0;                    // +20
    ConfigOnChange onChange = nullptr;  // +24
    int32_t ctrlId = 0;                 // +28 dialog control refreshed on change
    ConfigHandler handler = nullptr;    // +32
};

// Registration node {next, entries}, linked into g_configTables (DC86B8).
struct ConfigTable {
    ConfigTable* next = nullptr;        // +0
    ConfigEntry* entries = nullptr;     // +4
    // 0x487810: appends itself to the end of the list.
    explicit ConfigTable(ConfigEntry* entries);
};

class Config {
public:
    // Port: registers MED's 31 tables (ConfigSchema.cpp) once; the
    // ConfigTable constructors did this from static initializers.
    static void registerSchema();

    // 0x487850: first entry with this id over all tables (nullptr if none).
    static ConfigEntry* findById(int32_t id);
    // 0x487890: by MED.cfg name (lstrcmp: case-sensitive).
    static ConfigEntry* findByName(const char* name);
    // 0x4878E0: id of the named entry, 0 if unknown.
    static int32_t idFromName(const char* name);
    // 0x487A10: clamps to [min, max] unless min == max, stores, and unless
    // `quiet` refreshes the entry's dialog control (ctrlId) through the
    // host. Does not call onChange.
    static ConfigEntry* setValue(int32_t id, int32_t value, bool quiet);
    // 0x487930 (not a Hex-Rays function; nanomite-protected past
    // 0x487974): findById, clamp as setValue, store, then the entry's
    // onChange; an onChange that throws OptFuncInvalidValue gets the old
    // value restored (MED's catch at 0x4879BA). Unless `quiet`, refreshes
    // ctrlId. Every setter in MED's dialogs and the file loader goes
    // through it.
    static void set(int32_t id, int32_t value, bool quiet);
    // 0x487A70: the value, 0 if the id is unknown.
    static int32_t getValue(int32_t id);
    // 0x487A90: value != 0.
    static bool isEnabled(int32_t id);
    // 0x487AB0: set(id, !value, false).
    static void toggle(int32_t id);
    // 0x487AE0: every entry's onChange, all tables.
    static void applyAll();
    // 0x487BD0: the entry's onChange.
    static void apply(int32_t id);

    // 0x487CA0: loads a settings file. A file starting with 'OMK1'
    // (0x4F4D4B31) is a programmable-keys file: ProgKeys::load on
    // app().progKeys, then control 1394 refreshed. Otherwise text: lines up to
    // 298 chars (CR dropped); '#' lines are directives, "#OCTAMED_OPTIONS"
    // starts the section and "#END" ends it (case-insensitive); in the
    // section "name = value" lines: the name (trailing blanks cut) is
    // looked up with findByName, handler entries get the text (quotes
    // stripped unless ConfigLines), others parseIntDecOrHex + set(id, v,
    // false). The end of the file (OM_EOF) ends the loop like "#END".
    // Throws OM_Error_File(loadStr(244), path) when no section was found.
    static void loadFile(const std::string& path);
    // 0x487F00 (not a Hex-Rays function; see the file comment).
    static void saveFile(const std::string& path);
    // 0x44B3B0 cmd_saveDefaultConfig: saveFile(<exe dir>MED.cfg).
    static void saveDefault();

    // 0x490930 getConfiguredMixRate: cfg 1504 index 0..3 ->
    // 11025 / 22050 / 44100 / 48000; 1 for anything else (sic).
    static int32_t getMixRateHz();

    // Port: bind the program's callbacks to MED's entries.
    static bool setOnChange(int32_t id, ConfigOnChange fn);
    static bool setHandler(const char* name, ConfigHandler fn);
    static bool setCtrlId(int32_t id, int32_t ctrlId);

    // The registered tables (g_configTables).
    static ConfigTable* tables();
};

// The MED.cfg tables, in registration order (ConfigSchema.cpp).
std::span<ConfigEntry* const> configSchemaTables();

// ---------------------------------------------------------------------------
// Handlers of io.config.

// The main window positions ("WindowPosition" lines), table
// g_windowPosTable (D59DA0), 24-byte entries ending with name nullptr:
// Main (id 5), Track Properties (1), Sample Editor (2), MIDI Message
// Editor (3), Instrument Pool (4), Instrument List (6).
// 0x7FFFFFFF in x / y = default position.
struct WindowPosEntry {
    const char* name = nullptr;  // +0
    int32_t id = 0;              // +4  window id the windows look up by
    int32_t x = 0x7FFFFFFF;      // +8
    int32_t y = 0x7FFFFFFF;      // +12
    int16_t width = 0;           // +16
    int16_t height = 0;          // +18
    bool maximized = false;      // +20 (MED: "visible"/maximized flag)
};
// The table (g_windowPosTable), terminated by an entry with name nullptr.
WindowPosEntry* windowPositions();
// 0x4AFDA0: entry for a window id, nullptr if none.
WindowPosEntry* windowPos_find(int32_t id);
// 0x4AFDD0 (ConfigLines handler of "WindowPosition"): with `line` parses
// "\"name\",x,y,w,h,max" into the table (_stricmp); with nullptr writes
// "WindowPosition = \"%s\",%ld,%ld,%ld,%ld,%ld\r\n" for every entry not at
// its default (x or y set, or maximized; unset x / y written as 0).
void windowPos_parseOrSave(const char* line, MFile* out);

// The dialog positions ("DialogPosition" lines), DialogPositions'
// table g_dialogPositions (D504D0), 20-byte entries ending with name
// nullptr: 49 dialogs ("About" .. "Volume Echo"), each with its dialog
// resource id. MED marks an unset position with 0x7FFFFFF (seven Fs, unlike
// the window table's 0x7FFFFFFF). The table is DialogPositions'
// (ui.framework); its file handler is io.config's.
struct DialogPosEntry {
    const char* name = nullptr;  // +0
    int32_t dialogId = 0;        // +4  dialog resource id
    int32_t x = 0x7FFFFFF;       // +8
    int32_t y = 0x7FFFFFF;       // +12
    int16_t width = 0;           // +16
    int16_t height = 0;          // +18
};
// The table (g_dialogPositions), terminated by an entry with name nullptr.
DialogPosEntry* dialogPositions();
// 0x44EA80 (symbols: DialogPositions::loadSaveLine; ConfigLines handler of
// "DialogPosition"): with `line` parses "\"name\",x,y,w,h" (_stricmp on the
// name); with nullptr writes "DialogPosition = \"%s\",%ld,%ld,%ld,%ld\r\n"
// for every entry whose x and y are both set.
void dialogPos_loadSaveLine(const char* line, MFile* out);

// "Misc Options: Default Module Directory" / "... Instrument Directory"
// (handlers 0x460E90 / 0x460F20, unnamed in symbols.json): the text,
// at most 260 chars, written back quoted. MED also copied a non-empty value
// into the file requesters' directory (SongFileState DC5608+345 /
// DC5A88+345, the program's) and refreshed control 1360 / 1361.
std::string& defaultModuleDir();      // DC4C30
std::string& defaultInstrumentDir();  // DC4A20
// 0x460E90
void config_defaultModuleDir(const char* value, MFile* out);
// 0x460F20
void config_defaultInstrumentDir(const char* value, MFile* out);

// "Display Options: Tracker Font" = "face/lineHeight/fontHeight" or
// "Default" (the tracker's own font). MED applied it to the TrackerWin at
// g_app+676; libmed keeps the value and notifies the host
// (MainMsg::TrackerDisplay) when it is loaded.
struct TrackerFont {
    std::string face;            // up to 32 chars ("%32[^/]"); "" = Default
    int32_t lineHeight = 0;
    int32_t fontHeight = 0;
};
TrackerFont& trackerFont();
// 0x4B3AF0: parses "%32[^/]/%ld/%ld" or "Default"; writes "%s/%ld/%ld" or
// "Default".
void config_trackerFont(const char* value, MFile* out);

// 0x41F990: reads a two-character code at *p, an optional ':' and a signed
// decimal into *outVal, skips spaces; returns (c0 << 8) | c1, 0 at the end.
// (Hex-Rays' __usercall p@<ecx>, outVal@<esi>.)
uint16_t parseKeyToken(const char** p, int32_t* outVal);

} // namespace med
