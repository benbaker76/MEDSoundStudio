// Start-up of MIDI: the RtMidi devices go to libmed before MED's MidiOut
// and MidiIn are made (OctaMEDApp's constructor 0x4B9DE0 built them at
// g_app+2612 and +23020, after the WinMM devices were there to count).
#include "midi/RtMidiDevices.h"

#include "ui/Startup.h"

#include <med/AppState.h>
#include <med/MidiIn.h>
#include <med/MidiOut.h>
#include <med/Song.h>

#include <SDL3/SDL.h>
#include <slint.h>

#include <chrono>
#include <cstdlib>

namespace midi {

namespace {

// MED closed its MIDI input when OctaMEDApp went (0x4B8920: the sinks
// popped, MidiIn::close2): RtMidi's thread must stop delivering before the
// process tears down. The outputs stay open, as g_app (immortal here)
// keeps them: MidiOut::closeAll reports on the status bar, which is gone
// by then; the player already sent its notes off in med::shutdown.
void CloseAtExit()
{
    if (med::MidiIn* in = med::app().midiIn.get())
        in->close();
}

} // namespace

// Order 9: the last of the framework's, before any window's port.
MED_UI_STARTUP(9)
{
    RtMidiDevices& devs = Devices();
    med::setMidiDevices(&devs);
    if (devs.OutNames().empty() && devs.InNames().empty())
        SDL_Log("MIDI: no devices (API: %s)", devs.ApiName().empty() ? "none" : devs.ApiName().c_str());
    for (size_t i = 0; i < devs.OutNames().size(); i++)
        SDL_Log("MIDI out %zu: %s", i, devs.OutNames()[i].c_str());
    for (size_t i = 0; i < devs.InNames().size(); i++)
        SDL_Log("MIDI in %zu: %s", i, devs.InNames()[i].c_str());

    med::AppState& a = med::app();
    if (!a.midiOut)
        a.midiOut = std::make_unique<med::MidiOut>();   // 0x476980
    if (!a.midiIn)
        a.midiIn = std::make_unique<med::MidiIn>();     // 0x4744E0
    std::atexit(&CloseAtExit);

    // The song given on the command line: MED's open path (cmd_openSong ->
    // OctaMEDApp::setSong) ended with MidiOut::openForCurrentSong (0x476CA0),
    // which turns MIDI on for a song with MIDI instruments. The song loads
    // after the start-up hooks, so this runs once the loop does.
    slint::Timer::single_shot(std::chrono::milliseconds(0), [] {
        if (med::MidiOut* out = med::app().midiOut.get())
            out->openForCurrentSong();
    });
}

} // namespace midi
