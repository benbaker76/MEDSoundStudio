// OM_Error's report() texts (0x45F8C0..0x460290) as message(), and
// throwNomem (0x460260). MED showed each in a MessageBox captioned with
// language string captionId(); the code catching the error now hands
// message() to host().messageBox.
#include "med/Errors.h"
#include "med/Host.h"

#include <cstdio>

namespace med {

namespace {

// The device-error pattern of 0x45F920 / 0x45F9E0 / 0x45FAA0 / 0x45FB60:
// string 287 with the device's text appended (wave/midiInGetErrorText into
// 256 bytes after it); when the device has no text for the code, string
// 288 alone.
std::string deviceMessage(DeviceErrorKind kind, int code)
{
    std::string text = host().deviceErrorText(kind, code);
    if (text.empty())
        return loadStr(288);
    return loadStr(287) + text;
}

} // namespace

// 0x45F8C0
std::string OM_Error::message() const
{
    return loadStr(285);
}

const char* OM_Error::what() const noexcept
{
    try {
        what_ = message();
    } catch (...) {
        return "OM_Error";
    }
    return what_.c_str();
}

// 0x45F8F0
std::string OM_Error_Nomem::message() const
{
    return loadStr(286);
}

// 0x45FD60: with a file name, _snprintf(buf, 500, format, fileName);
// without one (MED: null pointer) the format itself.
std::string OM_Error_File::message() const
{
    if (fileName_.empty())
        return format_;
    char buf[500] = {};
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#endif
    std::snprintf(buf, sizeof buf, format_.c_str(), fileName_.c_str());
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
    return buf;
}

// 0x45FC40: FormatMessage(FORMAT_MESSAGE_FROM_SYSTEM, code) into 300 bytes,
// else string 285.
std::string OM_Error_Sys::message() const
{
    std::string text = host().deviceErrorText(DeviceErrorKind::System, code_);
    if (text.empty())
        return loadStr(285);
    return text;
}

// 0x45FE30: the slot's code is not in the decompilation (int3 after the
// prologue in the dump); assumed to follow the other device errors.
std::string OM_Error_DSound::message() const
{
    return deviceMessage(DeviceErrorKind::DSound, code_);
}

// 0x45F920 (waveInGetErrorText)
std::string OM_Error_WaveIn::message() const
{
    return deviceMessage(DeviceErrorKind::WaveIn, code_);
}

// 0x45F920 as well: MED's folded code asked waveInGetErrorText for wave-out
// codes too (the MMSYSERR / WAVERR texts are the same).
std::string OM_Error_WaveOut::message() const
{
    return deviceMessage(DeviceErrorKind::WaveOut, code_);
}

// 0x45FB60
std::string OM_Error_MIDIIn::message() const
{
    return deviceMessage(DeviceErrorKind::MidiIn, code_);
}

// 0x45FAA0: MED used midiInGetErrorText here too (same MMSYSERR / MIDIERR texts).
std::string OM_Error_MIDIOut::message() const
{
    return deviceMessage(DeviceErrorKind::MidiOut, code_);
}

// 0x45F9E0 (waveInGetErrorText: the sample recorder's device)
std::string OM_Error_Kottonen::message() const
{
    return deviceMessage(DeviceErrorKind::WaveIn, code_);
}

// 0x460290: nothing for no messages, the message itself for one, else
// "- " msg "\n" for each.
std::string OM_Error_Multi::message() const
{
    if (messages.empty())
        return {};
    if (messages.size() == 1)
        return messages[0];
    std::string text;
    for (const std::string& m : messages) {
        text += "- ";
        text += m;
        text += '\n';
    }
    return text;
}

// 0x460260
void throwNomem(int size)
{
    throw OM_Error_Nomem(size);
}

} // namespace med
