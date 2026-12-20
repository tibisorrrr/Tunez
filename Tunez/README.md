# TUNEZ: randomize-everything effect plugin (VST3)

Hit **RANDOMIZE!** and Tunez re-rolls which effects are on, every setting, the order the effects run in, and a new gate pattern. Half the time it builds the sound around a curated **combo** (Dreamy, Glitch Lab, Outer Space, Robo Party, Seasick, Backwards Day, Tape Meltdown, Swirly, Crunchy Cloud, Time Warp). The combo name shows under the button.

## 21 effects

Reverse, Reverb, Stretch, Flanger, Flangus, Filter, Crush, Gate, Delay (from ChaosFX), plus new:

| Effect | What it does |
|---|---|
| Granular | cloud of overlapping grains: size, scatter, reverse grains, pitch |
| Pitch | pitch shifter, -12 to +12 semitones |
| Stutter | randomly freezes a tiny loop and repeats it (tempo-synced) |
| Tape Stop | sound slows to a halt and spins back up |
| Scramble | re-plays slices of the recent past in random order, sometimes backwards |
| Rev Verb | reverb tail played backwards, swelling into the next beat |
| Phaser | classic phaser sweep |
| Wobble | tape wow and flutter |
| Ring Mod | metallic, bell-like tones |
| Drive | saturation with a tone control |
| Resonator | tuned comb filter that rings in semitone steps |
| Autopan | auto-pan that blends into tremolo |

## Controls

- **Bonk** (left character) = global **Mix**. **Squig** (right character) = **Power**, a master scale on how strong every effect is. Drag a character up/down to turn its dial.
- **RANDOMIZE!** new sound. **BACK** undoes up to 32 randomizations.
- **LOCK** on each card keeps that effect when you randomize.
- **Density**: how many effects tend to switch on. **Chaos**: how far settings stray from the middle.
- **Shuffle order**: also randomizes the order effects run in.
- Every knob is automatable. A hidden automatable "Randomize" parameter can be linked to a controller or automation clip in FL Studio.
- Effects that are off use no CPU.

Reverse, Gate, Stutter, Tape Stop, Scramble, Rev Verb and Delay follow the host tempo.

## Install (Windows)

1. Upload this whole folder to a new GitHub repository (the hidden `.github` folder must be there; if the upload skips it, add `.github/workflows/build.yml` by hand with "Add file > Create new file").
2. Open **Actions**. "Build Tunez" runs by itself (about 10 minutes). Wait for the green tick.
3. Open the run, scroll to **Artifacts**, download **Tunez-Windows-VST3**, unzip it. You get a folder named `Tunez.vst3` that contains `Contents`.
4. Copy that whole `Tunez.vst3` folder to `C:\Program Files\Common Files\VST3\`.
5. FL Studio: **Options > Manage plugins > Find installed plugins**, then add Tunez on a mixer insert.

You can keep ChaosFX installed too; the two plugins don't conflict.

## Notes

- Built on JUCE 8 (AGPLv3 free for personal use; selling the plugin needs a JUCE commercial license).
- The characters Bonk and Squig are original designs, drawn in code.
- Source layout: `Source/FX.h` all DSP, `Source/Params.h` effect list and combos, `Source/PluginProcessor.cpp` the randomizer, `Source/PluginEditor.cpp` the animated interface.
