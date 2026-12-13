# Golden checks: libmed against MED.exe

MED.exe (Windows, or Wine) is the reference. For each test song it gives a
re-save and a render; `medcli` must produce the same.

## Making the references (in MED.exe)

For every file in `MED Soundstudio/Mods/*.med` and `MED Soundstudio/MIDI/*.mid`:

1. Open it (File > Open).
2. File > Save As... `golden/<name>.med` (MMD3; samples saved, as MED's default).
3. File > Record as Sample... `golden/<name>.wav`: WAV, 16-bit, 44100 Hz
   (Settings > Playback: mixing frequency 44100; MED.cfg as shipped).
   Let it run 30 seconds (or to the song's end if sooner) and stop.

Put the files in `MEDPort/golden/`.

## Comparing

    medcli save   <song> out/<name>.med       -> cmp with golden/<name>.med (byte for byte)
    medcli render <song> out/<name>.wav --cfg "MED Soundstudio/MED.cfg" --max-seconds 30
                                              -> compare samples with golden/<name>.wav
                                                 over the shorter of the two

A render that stopped by hand is a little longer or shorter: compare the
common length. Any difference in the common part is a bug (the mixer is
integer and deterministic).

## Status (2026-12-13, first run)

* All 9 modules and 5 MIDI files load, dump, render, save and reload with no
  AddressSanitizer / UBSan reports; load -> save -> load keeps every cell.
* Re-save vs. the shipped files: Flute_Potion and PRELUDE-1 are byte
  identical. GSLINGER, Happy_Hippos, Justice, Merry_Xmas, OnStage_Act1 differ
  only in MMD0sample `svol` of empty instrument slots (shipped 0, port 64,
  which is what 0x49E460 writes for an unused slot): either those files were
  written by an older MED, or MED counts more slots as used. MED.exe's own
  re-save decides.
* Fletch_Theme and Yodel_Waltz are ProTracker MODs named .med; MED imports
  them (16-bit samples, as MED's 0x463270 does) and re-saves as MMD3, so no
  byte comparison against the original applies.
* Renders sound plausible by level and structure but have not been compared
  with MED.exe yet. Songs without an FFE command or a STOP play-sequence
  entry loop forever, as in MED (its recorder runs until Stop).
