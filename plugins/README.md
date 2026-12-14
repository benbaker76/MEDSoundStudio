# The VST plugins MED shipped, rebuilt

MED SoundStudio installed a few free VST 2 plugins in its `vst` folder. They are
32-bit Windows DLLs, which a 64-bit MED (or macOS, or Linux) cannot load. Those whose
source is free to rebuild are rebuilt here as 64-bit plugins for Windows (`.dll`),
Linux (`.so`) and macOS (`.vst` bundles), on libmed's own VST 2 declarations
(`common/Vst2Plugin.h`; Steinberg's SDK is not used). The build puts them in the `VST`
folder beside the program, which MED always scans (`MED_BUILD_PLUGINS`, on by default;
not built for the web).

Each keeps the original's file name (MED keeps a mix group's plugin by it), unique id,
parameters (order, scaling, displays, defaults) and saved state, so songs that used
the originals load unchanged.

| Plugin | Original | Rebuilt from |
|---|---|---|
| `Freeverb2` | Freeverb 2.02, Jezar at Dreampoint (2000) | Freeverb is public domain; 2.02 was released as a binary only, so its extra controls (predelay, lowpass, highpass) and its exact processing were reconstructed from `Freeverb2.dll`. |
| `George Yohng's W1 Limiter` | W1 Limiter 1.3, George Yohng (2004-2005) | George Yohng's MIT-licensed limiter (`w1limiter/w1fastlimiter.h`, github.com/gyohng/w1limiter), in a plugin with 1.3's parameters and its state chunk, byte for byte. 1.3's own editor is not rebuilt: MED shows its generic one. |

Checked against the originals on Windows (the 32-bit DLLs in a 32-bit test host, the
rebuilds in a 64-bit one, the same input and settings): ids, flags, parameter names,
values and displays identical; W1's chunk identical (but for the last bit of a float
1.3 computed with the x87's extra precision); Freeverb2's output within float rounding
(< 3e-7), W1's within 5e-4 (the newer limiter clips at 0.99996 where 1.3 clipped at 1.0).

Not rebuildable (no source published): DSK AkoustiK GuitarZ and DSK Elektrik Keyz
(SynthEdit instruments), Amoeba, BlockFish (Digital Fish Phones).
