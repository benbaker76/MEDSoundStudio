# Third-party components

| Component | Where | Licence |
|---|---|---|
| Tabler Icons (toolbar, menu and dialog icons) | `app/ui/icons/` (made by `make_icons.py`) | MIT, Copyright (c) 2020-2024 Paweł Kuna |
| SDL 3 | `third_party/SDL` or fetched | zlib |
| RtMidi | `third_party/rtmidi` or fetched | MIT-style (RtMidi licence) |
| Slint | fetched or installed package | used under the Slint Royalty-free Desktop, Mobile, and Web Applications License 2.0 (the "Made with Slint" credit is in Help > Credits & Thanks) |
| MSDF text rendering, SDL/Slint platform glue | `app/src/gfx`, `app/src/platform` | from Vortex Tracker 3 (same author) |
| discoDSP HighLife (sampler engine for MED's HighLife instruments; engine sources only, staged by `cmake/HighLifePatch.cmake`, missing pieces reconstructed in `libmed/src/HighLife`) | `third_party/highlife` (github.com/AlbertJean/highlife @ f5bc66b) | BSD with an advertising clause (4 clauses: binary distributions and advertising must credit "This product includes software developed by discoDSP http://www.discodsp.com/ and contributors."), Copyright (c) discoDSP. Includes Freeverb (public domain, Jezar at Dreampoint). Combined with this project's GPLv3 code under `LICENSE-EXCEPTION.md`; its full licence is shown in Help > Credits & Thanks |
| minimp3 (MP3 decoding for HighLife's .mp3 import) | `third_party/minimp3` (github.com/lieff/minimp3 @ 4d4fc5c) | CC0 1.0 |
| W1 Limiter's limiter (`w1fastlimiter.h`, in the rebuilt "George Yohng's W1 Limiter" VST plugin) | `plugins/w1limiter` (github.com/gyohng/w1limiter @ dae3413, vendored unchanged with its `LICENSE`) | MIT, Copyright (c) 2002-2026 George Yohng |
| Freeverb (the rebuilt Freeverb2 VST plugin: Freeverb 2.02 reconstructed from MED's Freeverb2.dll) | `plugins/freeverb2` | Freeverb's algorithm and source: public domain, Jezar at Dreampoint |

## ancient

`third_party/ancient` (https://github.com/temisu/ancient, v2.3.0), BSD-2-Clause,
Copyright (c) 2017-2025 Teemu Suutari; its bzip2 code under bzip2's licence
(`third_party/ancient/LICENSE.bzip2`). Used by libmed's song loader to unpack
Amiga-packed songs (XPK, PowerPacker, SFHD/SFCD), which MED itself refused.

## Demo songs

`app/data/demos/Allister1.med`, `Allister2.med` and `Allister3.med` are
Allister Brimble's OctaMED demo songs (© 1998 A. M. Brimble), included in
MED SoundStudio with his permission. They are not covered by this
project's licence.
