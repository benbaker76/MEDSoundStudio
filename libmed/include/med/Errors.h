// MED's exception hierarchy (OM_Error, 0x45F8C0..0x460290). libmed throws
// these as MED did; whoever catches one calls message() and hands the text
// to the host (Host::messageBox) where MED called report(HWND), which showed
// a MessageBox titled with language string captionId() (282 "MED Error
// Message"; 283 "MED Warning Message" for OM_Error_Multi). An error whose
// showsMessage() is false (OM_Error_Cancel) is not reported at all.
//
// report() was MED's only virtual (one-slot vftables; no virtual dtor). The
// slot each class used, read from the vftables (symbols.json's names of
// 0x45F8C0 / 0x45F8F0 and of 0x45F9E0 / 0x45FAA0 / 0x45FB60 are shifted by
// one class: the vftable assignments in MED.c are the authority):
//   OM_Error, OM_EOF       0x45F8C0  string 285 "An unspecified error occurred."
//   OM_Error_Nomem         0x45F8F0  string 286 "Out of memory!"
//   OM_Error_Cancel        nullsub   nothing shown
//   OM_Error_File          0x45FD60  sprintf(format, fileName) or format alone
//   OM_Error_Misc          0x45FFE0  the stored text
//   OM_Error_Sys           0x45FC40  FormatMessage(code), else string 285
//   OM_Error_DSound        0x45FE30  (slot read from data; string 287 + text)
//   OM_Error_WaveIn/Out    0x45F920  string 287 + waveInGetErrorText, else 288
//   OM_Error_Kottonen      0x45F9E0  string 287 + waveInGetErrorText, else 288
//   OM_Error_MIDIOut       0x45FAA0  string 287 + MIDI error text, else 288
//   OM_Error_MIDIIn        0x45FB60  string 287 + midiInGetErrorText, else 288
//   OM_Error_Multi         0x460290  one message, or "- msg\n" lines (caption 283)
//
// Device errors keep their numeric code; deviceErrorText() is the host's
// text for it (MED appended waveInGetErrorText / midiOutGetErrorText /
// FormatMessage); without one the message is string 288.
//
// Copy constructors (0x42B260, 0x42B270, 0x431C10, 0x4332C0, 0x4332E0,
// 0x433300, 0x4518E0, 0x4628A0, 0x4747D0, 0x476B00, 0x49AF50) and
// ~OM_Error_File (0x42B240) are the implicit ones.
#pragma once

#include <exception>
#include <string>
#include <vector>

namespace med {

class OM_Error : public std::exception {
public:
    // 0x430560
    OM_Error() = default;
    explicit OM_Error(int code) : code_(code) {}
    ~OM_Error() override = default;

    int getCode() const { return code_; }       // 0x4601E0
    void setCode(int code) { code_ = code; }    // 0x44EA30 / 0x460190

    // The text MED's report() showed (language strings already resolved).
    // 0x45F8C0 (base: string 285)
    virtual std::string message() const;
    // Caption string id of MED's MessageBox: 282, 283 for OM_Error_Multi.
    virtual int captionId() const { return 282; }
    // False when MED's report() showed nothing (OM_Error_Cancel).
    virtual bool showsMessage() const { return true; }

    const char* what() const noexcept override;

protected:
    int code_ = 0;                              // +4
    mutable std::string what_;                  // what()'s buffer (not in MED)
};

// Out of memory: language string 286. The code is the size that failed.
class OM_Error_Nomem : public OM_Error {
public:
    // 0x4313A0
    explicit OM_Error_Nomem(int code = 0) : OM_Error(code) {}
    // 0x45F8F0
    std::string message() const override;
};

// The user cancelled. Also thrown by MDialog's constructor while dialogs
// are not allowed (g_app+580). report() was a nullsub: nothing is shown.
class OM_Error_Cancel : public OM_Error {
public:
    // 0x44EC50
    OM_Error_Cancel() = default;
    std::string message() const override { return {}; }
    bool showsMessage() const override { return false; }
};

// End of file while reading (MFile). Uses the base report (string 285).
class OM_EOF : public OM_Error {
public:
    // 0x461F10
    OM_EOF() = default;
};

// A file error: a format (usually a language string, ids 234-265 for load
// errors) with "%s" for the file name. MED: +4 fileName (strdup'd, may be
// null: then the format is shown alone), +8 format (not owned). The text
// was formatted into a 500-byte buffer.
class OM_Error_File : public OM_Error {
public:
    // 0x45FD00
    OM_Error_File(std::string format, std::string fileName)
        : format_(std::move(format)), fileName_(std::move(fileName)) {}
    // 0x45FD60
    std::string message() const override;
    const std::string& fileName() const { return fileName_; }   // +4
    const std::string& format() const { return format_; }       // +8

private:
    std::string format_;                        // +8
    std::string fileName_;                      // +4
};

// A message given as text (+4, not owned in MED).
class OM_Error_Misc : public OM_Error {
public:
    // 0x45FFC0
    explicit OM_Error_Misc(std::string msg) : msg_(std::move(msg)) {}
    // 0x45FFE0
    std::string message() const override { return msg_; }

private:
    std::string msg_;                           // +4
};

// A system error code (MED: GetLastError() in the default constructor,
// 0x45FC20; here the porter passes errno / the std::error_code value);
// string 285 when the system has no text for it.
class OM_Error_Sys : public OM_Error {
public:
    using OM_Error::OM_Error;
    // 0x45FC40
    std::string message() const override;
};

// Audio / MIDI device errors: string 287 followed by the device's error text
// (host().deviceErrorText), string 288 when there is none. The code is
// MED's HRESULT / MMRESULT.
class OM_Error_DSound : public OM_Error {
public:
    // 0x45FE10
    explicit OM_Error_DSound(int hr) : OM_Error(hr) {}
    // 0x45FE30
    std::string message() const override;
};
class OM_Error_WaveIn : public OM_Error {
public:
    using OM_Error::OM_Error;
    // 0x45F920
    std::string message() const override;
};
class OM_Error_WaveOut : public OM_Error {
public:
    using OM_Error::OM_Error;
    // 0x45F920 (folded with WaveIn)
    std::string message() const override;
};
class OM_Error_MIDIIn : public OM_Error {
public:
    // 0x4744B0
    explicit OM_Error_MIDIIn(int code) : OM_Error(code) {}
    // 0x45FB60
    std::string message() const override;
};
class OM_Error_MIDIOut : public OM_Error {
public:
    // 0x474970
    explicit OM_Error_MIDIOut(int code) : OM_Error(code) {}
    // 0x45FAA0
    std::string message() const override;
};
// The sample recorder's waveIn error.
class OM_Error_Kottonen : public OM_Error {
public:
    // 0x491A50
    explicit OM_Error_Kottonen(int code) : OM_Error(code) {}
    // 0x45F9E0
    std::string message() const override;
};

// Several messages collected (MED's MsgLog / OM_ErrorList: warnings while
// loading; vector<char*> at +0, first/last +12/+16), shown as one message
// when there is one, else as "- msg\n" lines. Nothing is shown when empty.
class OM_Error_Multi : public OM_Error {
public:
    std::vector<std::string> messages;
    // 0x460290
    std::string message() const override;
    int captionId() const override { return 283; }
    bool showsMessage() const override { return !messages.empty(); }
};

// 0x460260: throw OM_Error_Nomem(size).
[[noreturn]] void throwNomem(int size);

} // namespace med
