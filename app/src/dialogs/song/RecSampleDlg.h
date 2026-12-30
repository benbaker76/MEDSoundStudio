// RecSampleDlg (vftable B5F27C): MED's DIALOG 147 "Record Song As Sample
// (.WAV)" (modal): the song rendered offline to a file (libmed's
// recordSongToDisk, 0x4911C0's rendering half) in the format of MED.cfg
// 2300 at the speed of 2301, with the file chooser, the sample properties,
// the duration and size so far, and Stop.
//
// MED rendered on the UI thread, pumping the dialog's messages between
// blocks; here the render runs on a worker thread (the audio device paused
// meanwhile) and a timer shows its progress.
#pragma once

#include "dialogs/song/CtrlDescDialog.h"

namespace song {

class RecSampleDlg : public CtrlDescDialog {
public:
    RecSampleDlg();   // 0x4908C0
    ~RecSampleDlg() override;

    static void OnStop();   // 0x490920 / 0x490B40 (onStop2): g_recStopRequested = 1

protected:
    void OnInit() override;   // 0x4908E0
    void OnCommand(int id, int code) override;

private:
    std::vector<CtrlDesc> Table();   // 0xD55578 (getCommandTable 0x4919C0)
    // 0x4909C0 RecSampleDlg::chooseFile; `then` runs after a file was chosen.
    void ChooseFile(std::function<void()> then);
    // 0x491900 / 0x491930 / 0x491960 / 0x491990 -> 0x4911C0 recordToDisk(song, fromCursor)
    void Record(bool song, int fromCursor);
    void StartRecording(bool song, int fromCursor, bool stems = false);
    // The port's: every track to a file of its own (med::StemRecording),
    // named after the destination file; a .zip of them on the web.
    void RecordStems();
    void ReportStems(size_t count);
    void Finished();
    // DialogManager::enableDialogControls (0x452640) for this dialog.
    void EnableControls(bool on);
};

} // namespace song
