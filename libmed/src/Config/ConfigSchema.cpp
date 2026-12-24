// MED.cfg's schema: the 31 ConfigTables of MED.exe (.data 0xD4FD28..
// 0xD5A8A0), in registration order (static initializers 0xB557BA..
// 0xB55DFA), which is the order MED.cfg lists them in. Dumped from the
// executable (analysis/port/config-midi_schema.txt).
//
// {id, name, flags, default value, min, max, onChange, ctrlId, handler}.
// libmed binds its own callbacks here (MIDI settings, the file handlers);
// the UI callbacks (onChange addresses in the comments) and the dialog
// control ids are bound by the program at startup (Config::setOnChange /
// setCtrlId).
#include "med/Config.h"

#include "med/MidiOut.h"
#include "med/MidiSync.h"

#include <array>
#include <cstdint>

namespace med {

namespace {

// 0xD4FD28
ConfigEntry g_cfgTable_D4FD28[] = {
    {2400, "Transpose: Out of Range Notes", 0x5, 0, 0, 0, nullptr, 0, nullptr},
    {2600, "Volume Echo: Distance", 0x2, 4, 1, 16, nullptr, 0, nullptr},
    {2601, "Volume Echo: Minimum Volume", 0x2, 2, 1, 63, nullptr, 0, nullptr},
    {},
};
// 0xD508B8
ConfigEntry g_cfgTable_D508B8[] = {
    {1, "DialogPosition", ConfigLines | 4, 0, 0, 0, nullptr, 0, dialogPos_loadSaveLine},
    {},
};
// 0xD50950
ConfigEntry g_cfgTable_D50950[] = {
    {1504, "Playback: Frequency", 0x3, 2, 0, 0, nullptr, 0, nullptr},
    {1505, "Playback: Resolution", 0x3, 1, 0, 0, nullptr, 0, nullptr},
    {1506, "Playback: Audio Device", 0x5, 0, 0, 0, nullptr, 0, nullptr},
    {1500, "Playback: Smoothing", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1509, "Playback: Clipping Mode", 0x5, 1, 0, 0, nullptr, 0, nullptr},
    {1510, "Playback: Full 16-bit Sample Volume", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1501, "Playback: Buffer Size", 0x2, 32768, 4096, 1048576, nullptr, 0, nullptr},
    {1502, "Playback: Fill Size Solid", 0x2, 2048, 128, 65536, nullptr, 0, nullptr},
    {1503, "Playback: Fill Size Responsive", 0x2, 768, 128, 65536, nullptr, 0, nullptr},
    {1508, "Playback: Update Interval", 0x2, 2, 1, 65536, nullptr, 0, nullptr},
    {1511, "Playback: Initial Fill Size", 0x2, 3, 1, 6, nullptr, 0, nullptr},
    {1512, "Playback: Priority", 0x5, 1, 0, 0, nullptr, 0, nullptr},
    {1513, "Playback: Switch to Solid Mode when Inactive", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1515, "Playback: Audio Focus Mode", 0x5, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD51AB8
ConfigEntry g_cfgTable_D51AB8[] = {
    {1704, "Keyboard: Advance Down (Notes)", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1705, "Keyboard: Advance Down (Cmds)", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1706, "Keyboard: Advance Right (Cmds)", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1707, "Keyboard: Advance With Sound", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1708, "Keyboard: Spacing Value", 0x4, 2, 0, 0, nullptr, 0, nullptr},
    {1709, "Keyboard: Clear Skipped Notes (Spacing)", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1710, "Keyboard: Auto-Round (Spacing)", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {1711, "Keyboard: Polyphonic Play", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1712, "Keyboard: F6-10 Jump to Highlighted Lines", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {2500, "Misc Options: Warn Before Overwriting Files", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {2502, "Misc Options: Load Instruments from Main Window", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {2211, "Misc Options: Freeze Scrolling when Inactive", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {2504, "Misc Options: Splash Window during Start", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {2501, "Display Options: Line Numbering Starts at 1", 0x1, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x456990 (program)
    {2503, "Display Options: No Leading 0s in Line Numbers", 0x1, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x456990 (program)
    // Port: the tracker's colours (2204..2210, COLORREFs 0x00BBGGRR) default
    // to Vortex Tracker 3's FruityLoops theme instead of MED's black on white
    // (background 0xFFFFFF, text 0, selection 0x808080): its Background,
    // Note, SelLineNum, SelNoteParams, SelNoteCommands and
    // SamOrnSelBackground roles.
    {2201, "Display Options: Gap/Instr. Num - Command", 0x2, 0, 0, 20, nullptr, 0, nullptr}, // onChange 0x4569F0 (program)
    {2202, "Display Options: Gap/Command - Level", 0x2, 0, 0, 20, nullptr, 0, nullptr}, // onChange 0x4569F0 (program)
    {2203, "Display Options: Gap/Level Bytes", 0x2, 0, 0, 20, nullptr, 0, nullptr}, // onChange 0x4569F0 (program)
    {2204, "Display Options: Color/Background", 0x9, 0x4E4434, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2205, "Display Options: Color/Note", 0x9, 0xCBC8C6, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2206, "Display Options: Color/Instr. Num", 0x9, 0xBCB498, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2207, "Display Options: Color/Command", 0x9, 0xAC97B9, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2208, "Display Options: Color/Level1", 0x9, 0xB2CBA1, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2209, "Display Options: Color/Level2", 0x9, 0xB2CBA1, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2210, "Display Options: Color/Selection", 0x9, 0x786852, 0, 0, nullptr, 0, nullptr},
    // Port additions: the first line of each beat (the song's Lines/Beat)
    // highlighted, as Vortex Tracker 3 highlights its lines; FruityLoops'
    // HighlBackground. (MED for Windows had no highlighting; config 1712
    // "F6-10 Jump to Highlighted Lines" is the Amiga's, never read.)
    {2290, "Display Options: Highlight Beat Lines", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {2291, "Display Options: Color/Highlight", 0x9, 0x594E3D, 0, 0, nullptr, 0, nullptr}, // onChange 0x456A20 (program)
    {2800, "Expand/Shrink Block: Factor", 0x2, 2, 2, 32, nullptr, 0, nullptr},
    {},
};
// 0xD532D8
ConfigEntry g_cfgTable_D532D8[] = {
    {1, "Misc Options: Default Module Directory", 0x4, 0, 0, 0, nullptr, 0, config_defaultModuleDir},
    {1, "Misc Options: Default Instrument Directory", 0x4, 0, 0, 0, nullptr, 0, config_defaultInstrumentDir},
    {},
};
// 0xD53380
ConfigEntry g_cfgTable_D53380[] = {
    {2350, "Instrument Pool: View Details", 0x4, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x467FB0 (program)
    {2351, "Instrument Pool: Save Format 8-bit", 0x4, 0, 0, 4, nullptr, 0, nullptr}, // onChange 0x468000 (program)
    {2352, "Instrument Pool: Save Format 16-bit", 0x4, 0, 0, 3, nullptr, 0, nullptr}, // onChange 0x468330 (program)
    {2353, "Instrument Pool: Append File Extension", 0x4, 1, 0, 1, nullptr, 0, nullptr}, // onChange 0x468380 (program)
    {},
};
// 0xD53D88
ConfigEntry g_cfgTable_D53D88[] = {
    {1700, "Keyboard: Default Octave", 0x2, 5, 0, 9, nullptr, 0, nullptr}, // onChange 0x46F6D0 (program)
    {},
};
// 0xD53F98
ConfigEntry g_cfgTable_D53F98[] = {
    {2700, "MIDI settings: GM Port", 0x5, 0, 0, 0, cfgMidiCheckOutPort, 0, nullptr},
    {2701, "MIDI settings: Old Port", 0x5, 0, 0, 0, cfgMidiCheckOutPort, 0, nullptr},
    {2710, "MIDI settings: Input Port", 0x5, 0, 0, 0, cfgMidiCheckInPort, 0, nullptr},
    {2711, "MIDI settings: Thru", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {2712, "MIDI settings: Thru Port", 0x5, 0, 0, 0, cfgMidiCheckOutPort, 0, nullptr},
    {2702, "MIDI settings: Running Status", 0x1, 1, 0, 0, cfgMidiRunningStatus, 0, nullptr},
    {2703, "MIDI settings: Active Sensing", 0x1, 0, 0, 0, cfgMidiActiveSensing, 0, nullptr},
    {2704, "MIDI settings: Kill Notes by All Notes Off", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {2706, "MIDI settings: Send Sync", 0x5, 0, 0, 0, cfgMidiSendSync, 0, nullptr},
    {2713, "MIDI settings: Follow Clock In", 0x1, 0, 0, 0, cfgMidiFollowClock, 0, nullptr},   // the port's (MidiSync)
    {2709, "MIDI settings: Automatic GM System On", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {2705, "MIDI settings: set Instrument Name to Patch Name", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1, "MIDI Remap", 0x4, 0, 0, 0, nullptr, 0, cfgMidiRemap},
    {},
};
// 0xD55450
ConfigEntry g_cfgTable_D55450[] = {
    {2300, "Record As Sample: File Format", 0x5, 0, 0, 0, nullptr, 0, nullptr},
    {2301, "Record As Sample: Recording Speed", 0x2, 100, 10, 1000, nullptr, 0, nullptr},
    {},
};
// 0xD557B0
ConfigEntry g_cfgTable_D557B0[] = {
    {1900, "Sample Editor: Adjust DC / Level", 0x2, 0, -128, 127, nullptr, 0, nullptr},
    {},
};
// 0xD557F8
ConfigEntry g_cfgTable_D557F8[] = {
    {1922, "Sample Editor: Add Workspace / Factor", 0x6, 0, 0, 20, nullptr, 0, nullptr}, // onChange 0x492F50 (program)
    {1923, "Sample Editor: Add Workspace / Adjust", 0x6, 50, 0, 100, nullptr, 0, nullptr}, // onChange 0x492FB0 (program)
    {1921, "Sample Editor: Add Workspace / Samples", 0x2, 0, 1, INT32_MAX, nullptr, 0, nullptr}, // onChange 0x493010 (program)
    {1924, "Sample Editor: Add Workspace / Add to End", 0x3, 1, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD558B0
ConfigEntry g_cfgTable_D558B0[] = {
    {1901, "Sample Editor: Volume / Start Level", 0x6, 100, 0, 1000, nullptr, 0, nullptr}, // onChange 0x493080 (program)
    {1902, "Sample Editor: Volume / End Level", 0x6, 100, 0, 1000, nullptr, 0, nullptr}, // onChange 0x4930A0 (program)
    {1903, "Sample Editor: Volume / Check Clipping", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1904, "Sample Editor: Volume / Max Clip", 0x2, 0, 0, 500, nullptr, 0, nullptr},
    {},
};
// 0xD55968
ConfigEntry g_cfgTable_D55968[] = {
    {1905, "Sample Editor: Change Pitch / Source Frequency", 0x8, 0, 0, 65535, nullptr, 0, nullptr},
    {1906, "Sample Editor: Change Pitch / Destination Frequency", 0x8, 0, 0, 65535, nullptr, 0, nullptr},
    {1948, "Sample Editor: Change Pitch / No Interpolation", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD559F8
ConfigEntry g_cfgTable_D559F8[] = {
    {1912, "Sample Editor: Mix / Source Level", 0x6, 50, 1, 500, nullptr, 0, nullptr},
    {1913, "Sample Editor: Mix / Destination Level", 0x6, 50, 1, 500, nullptr, 0, nullptr},
    {},
};
// 0xD55A68
ConfigEntry g_cfgTable_D55A68[] = {
    {1914, "Sample Editor: Filter / Type", 0x3, 0, 0, 0, nullptr, 0, nullptr},
    {1915, "Sample Editor: Filter / Lower Frequency", 0x2, 2000, 20, 60000, nullptr, 0, nullptr},
    {1916, "Sample Editor: Filter / Upper Frequency", 0x2, 4000, 20, 60000, nullptr, 0, nullptr},
    {1917, "Sample Editor: Filter / Gain", 0x2, 0, -100, 100, nullptr, 0, nullptr},
    {},
};
// 0xD55B20
ConfigEntry g_cfgTable_D55B20[] = {
    {1918, "Sample Editor: Echo / Time Between Echoes", 0x2, 300, 1, 10000, nullptr, 0, nullptr},
    {1919, "Sample Editor: Echo / Volume Level", 0x2, 50, 1, 1000, nullptr, 0, nullptr},
    {1920, "Sample Editor: Echo / Cross Echo", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD55BB0
ConfigEntry g_cfgTable_D55BB0[] = {
    {1907, "Sample Editor: Create Noise / Level", 0x2, 10, 0, 128, nullptr, 0, nullptr},
    {},
};
// 0xD55BF8
ConfigEntry g_cfgTable_D55BF8[] = {
    {1947, "Sample Editor: Compand / Level", 0x2, 0, -1000, 1000, nullptr, 0, nullptr}, // onChange 0x493280 (program)
    {},
};
// 0xD55C40
ConfigEntry g_cfgTable_D55C40[] = {
    {1925, "Sample Editor: Chords / Note1", 0x7, 0, 0, 72, nullptr, 0, nullptr},
    {1926, "Sample Editor: Chords / Note2", 0x7, 0, 0, 72, nullptr, 0, nullptr},
    {1927, "Sample Editor: Chords / Note3", 0x7, 0, 0, 72, nullptr, 0, nullptr},
    {1928, "Sample Editor: Chords / Note4", 0x7, 0, 0, 72, nullptr, 0, nullptr},
    {1929, "Sample Editor: Chords / Basic", 0x5, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4932E0 (program)
    {1930, "Sample Editor: Chords / Third", 0x5, 2, 0, 0, nullptr, 0, nullptr}, // onChange 0x4932E0 (program)
    {1931, "Sample Editor: Chords / Fourth", 0x5, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4932E0 (program)
    {1932, "Sample Editor: Chords / Inversion", 0x5, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4932E0 (program)
    {1933, "Sample Editor: Chords / Erase Trailing Notes", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1934, "Sample Editor: Chords / Full Volume", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD55DD0
ConfigEntry g_cfgTable_D55DD0[] = {
    {1945, "Sample Editor: Time Stretch / Stretch by", 0x2, 110, 100, 200, nullptr, 0, nullptr},
    {1946, "Sample Editor: Time Stretch / Block Size", 0x2, 32, 2, 2048, nullptr, 0, nullptr},
    {},
};
// 0xD55E40
ConfigEntry g_cfgTable_D55E40[] = {
    {1908, "Sample Editor: Display Type", 0x3, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4938F0 (program)
    {1909, "Sample Editor: Pixel Density", 0x6, 1, 1, 50, nullptr, 0, nullptr}, // onChange 0x4938F0 (program)
    {1910, "Sample Editor: Minimum Zoom", 0x2, 2, 2, 1000, nullptr, 0, nullptr},
    {1911, "Sample Editor: Center Zoom Slide on Range", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1944, "Sample Editor: Record Buffer Size", 0x2, 8192, 512, 32768, nullptr, 0, nullptr},
    {},
};
// 0xD55F18
ConfigEntry g_cfgTable_D55F18[] = {
    {1935, "Sample Editor: New / Length", 0x2, 10000, 4, INT32_MAX, nullptr, 0, nullptr},
    {1936, "Sample Editor: New / Stereo", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {1937, "Sample Editor: New / 16-bit", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD55FA8
ConfigEntry g_cfgTable_D55FA8[] = {
    {1938, "Sample Editor: Record / Device", 0x5, 0, 0, 0, nullptr, 0, nullptr},
    {1939, "Sample Editor: Record / Rate", 0x3, 1, 0, 0, nullptr, 0, nullptr}, // onChange 0x4939E0 (program)
    {1940, "Sample Editor: Record / Other Rate", 0x2, 8000, 200, 65535, nullptr, 0, nullptr}, // onChange 0x4939E0 (program)
    {1941, "Sample Editor: Record / Duration", 0x2, 100000, 512, INT32_MAX, nullptr, 0, nullptr}, // onChange 0x4939E0 (program)
    {1942, "Sample Editor: Record / Stereo", 0x3, 0, 0, 0, nullptr, 0, nullptr},
    {1943, "Sample Editor: Record / 16-bit", 0x3, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD57B50
ConfigEntry g_cfgTable_D57B50[] = {
    {2901, "MIDI File Load settings: Max Tracks", 0x2, 64, 1, 64, nullptr, 0, nullptr},
    {2911, "MIDI File Load settings: Resolution", 0x2, 8, 1, 64, nullptr, 0, nullptr},
    {2910, "MIDI File Load settings: Lines/Block", 0x2, 64, 1, 9999, nullptr, 0, nullptr},
    {2900, "MIDI File Load settings: Offset Adjust", 0x2, 0, -64, 64, nullptr, 0, nullptr},
    {2903, "MIDI File Load settings: Tempo Page", 0x2, 1, 0, 16, nullptr, 0, nullptr},
    {2902, "MIDI File Load settings: Note Velocity Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2906, "MIDI File Load settings: Preset Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2909, "MIDI File Load settings: Pitch Bend Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2904, "MIDI File Load settings: Mod Wheel Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2913, "MIDI File Load settings: Other Ctrl Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2905, "MIDI File Load settings: Pan Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2907, "MIDI File Load settings: Channel Vol Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2908, "MIDI File Load settings: Ch Aftertouch Page", 0x2, 0, 0, 16, nullptr, 0, nullptr},
    {2912, "MIDI File Load settings: Don't Intermix Type 1 Tracks", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD581D0
ConfigEntry g_cfgTable_D581D0[] = {
    {2100, "Synth Editor: Mix", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {2101, "Synth Editor: Draw Mode", 0x3, 0, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD58240
ConfigEntry g_cfgTable_D58240[] = {
    {2102, "Synth Editor: Change Volume / Level", 0x2, 200, 1, 1000, nullptr, 0, nullptr},
    {},
};
// 0xD58288
ConfigEntry g_cfgTable_D58288[] = {
    {2103, "Synth Editor: Stretch / Stretch by", 0x2, 0, -128, 127, nullptr, 0, nullptr},
    {},
};
// 0xD58D70
ConfigEntry g_cfgTable_D58D70[] = {
    {2707, "MIDI Message Editor: Auto-terminate Capture", 0x1, 0, 0, 0, nullptr, 0, nullptr},
    {2708, "MIDI Message Editor: Output Port", 0x5, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4A7FB0 (program)
    {},
};
// 0xD59A80
ConfigEntry g_cfgTable_D59A80[] = {
    {2200, "Display settings: Show Track Names", 0x1, 1, 0, 0, nullptr, 0, nullptr},
    {},
};
// 0xD59E48
ConfigEntry g_cfgTable_D59E48[] = {
    {1, "WindowPosition", ConfigLines | 4, 0, 0, 0, nullptr, 0, windowPos_parseOrSave},
    {},
};
// 0xD5A8A0
ConfigEntry g_cfgTable_D5A8A0[] = {
    {1507, "Playback: Responsive", 0x4, 1, 0, 0, nullptr, 0, nullptr}, // onChange 0x4B39D0 (program)
    {1701, "Edit", ConfigNoSave | 4, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4B3A60 (program)
    {1702, "Spacing", ConfigNoSave | 4, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4B3A90 (program)
    {1703, "Chord", ConfigNoSave | 4, 0, 0, 0, nullptr, 0, nullptr}, // onChange 0x4B3AC0 (program)
    {2450, "Edit: Affect All Command Pages", 0x4, 1, 0, 0, nullptr, 0, nullptr}, // onChange 0x4B3A20 (program)
    {1, "Display Options: Tracker Font", 0x4, 0, 0, 0, nullptr, 0, config_trackerFont},
    {},
};

const std::array<ConfigEntry*, 31> g_schemaTables = {
    g_cfgTable_D4FD28,
    g_cfgTable_D508B8,
    g_cfgTable_D50950,
    g_cfgTable_D51AB8,
    g_cfgTable_D532D8,
    g_cfgTable_D53380,
    g_cfgTable_D53D88,
    g_cfgTable_D53F98,
    g_cfgTable_D55450,
    g_cfgTable_D557B0,
    g_cfgTable_D557F8,
    g_cfgTable_D558B0,
    g_cfgTable_D55968,
    g_cfgTable_D559F8,
    g_cfgTable_D55A68,
    g_cfgTable_D55B20,
    g_cfgTable_D55BB0,
    g_cfgTable_D55BF8,
    g_cfgTable_D55C40,
    g_cfgTable_D55DD0,
    g_cfgTable_D55E40,
    g_cfgTable_D55F18,
    g_cfgTable_D55FA8,
    g_cfgTable_D57B50,
    g_cfgTable_D581D0,
    g_cfgTable_D58240,
    g_cfgTable_D58288,
    g_cfgTable_D58D70,
    g_cfgTable_D59A80,
    g_cfgTable_D59E48,
    g_cfgTable_D5A8A0
};

} // namespace

std::span<ConfigEntry* const> configSchemaTables()
{
    return {g_schemaTables.data(), g_schemaTables.size()};
}

} // namespace med
