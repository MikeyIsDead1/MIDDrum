MIDDrum - crayon-drawn sample drum VST3 (JUCE 8)
=================================================

WHAT IT DOES
- 8 hand-drawn drums: Crash, Tom 1, Tom 2, Ride / Closed Hat, Open Hat, Snare, Kick.
- Drag a WAV/AIFF/FLAC/OGG/MP3 onto a drum. Click a drum = hear it. Double-click = browse.
  Right-click = Load / Clear sample / Clear MIDI notes.
- Per drum: Volume (dB), Pan, Pitch (+/-12 semitones), Mute, Solo. All automatable in REAPER.
- Velocity-sensitive one-shots, unlimited overlap (48 voices). Closed/pedal hat chokes the open hat.
- MIDI map: several notes can trigger one drum (e.g. sidestick + snare + rimshot -> Snare).
  LEARN button: click it, hit a key/pad (or play a note from a MIDI item) and that note is ADDED to the drum
  (and taken off any other drum). "Reset MIDI" restores the starting map. Footer shows the last note received.
- Kits (.midkit): Save / Save As / Open / Delete + a drop-down of everything in
  Documents\MIDDrum\Kits. A kit stores every sample's file path, volume/pan/pitch/mute/solo and the MIDI map.
- Missing samples are flagged MISSING on the drum (path is remembered). "Fix missing samples" lets you pick
  a folder; MIDDrum searches it and sub-folders by file name.
- Collect: copies all samples into <folder>\Samples, re-points the kit and saves <folder>\<name>.midkit.
  Kits also find samples relative to the .midkit file, so a collected folder works after moving computers.
- Everything is also stored inside your REAPER project.

MIDI MAP (generic General MIDI drum map)
  Kick 35, 36 | Snare 37, 38, 40 | Closed hat 42, 44 | Open hat 46
  Tom 1 50, 48, 47 | Tom 2 45, 43, 41 | Crash 49, 57 | Ride 51, 53, 59
Any other note your MIDI uses: click LEARN on a drum and play it, or watch the "last MIDI note" readout at the bottom.

SEPARATE OUTPUTS (one channel pair per drum)
MIDDrum has 9 stereo outputs = 18 channels: Main Mix (1/2), Kick (3/4), Snare (5/6), Closed Hat (7/8),
Open Hat (9/10), Tom 1 (11/12), Tom 2 (13/14), Crash (15/16), Ride (17/18).
Each drum output carries that drum after its own volume / pan / pitch / mute / solo.
In REAPER:
 1. Set the MIDDrum track to 18 channels (track Routing button > "Track channels": 18).
 2. Add a new track per drum and, on the MIDDrum track, add a send per drum:
    e.g. Kick: send audio from channels 3/4 to the kick track's 1/2; Snare: 5/6 -> 1/2; and so on.
    (Or use the plugin's I/O button > Pin Connector.)
 3. Flip the MAIN MIX switch (top right) OFF so the drums aren't heard twice (once via the main track
    output, once via the sends). With it ON, Main Mix carries every drum, so you can still use it as a
    normal single-track drum kit.

GET THE .vst3 (no coding) - GitHub Actions builds it for free
1. Make a free GitHub account, create a new repository, upload everything in this folder
   (including the hidden .github folder).
2. Open the repo's "Actions" tab > "Build MIDDrum (Windows VST3)" > wait ~10 min.
3. Download the artifact "MIDDrum-VST3-Windows", unzip, and copy the MIDDrum.vst3 FOLDER to
   C:\Program Files\Common Files\VST3
4. REAPER: Options > Preferences > Plug-ins > VST > Re-scan. Insert "MIDDrum" as an instrument.

OR BUILD ON YOUR PC
1. Install Visual Studio 2022 Community ("Desktop development with C++") and CMake. Git is also needed.
2. In a "Developer PowerShell for VS 2022" inside this folder:
     cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
     cmake --build build --config Release --target MIDDrum_VST3
3. Result: build\MIDDrum_artefacts\Release\VST3\MIDDrum.vst3  -> copy to the VST3 folder above.
(The first configure downloads JUCE 8.0.8 automatically.)

TESTED
Engine, kit files and UI build were tested on Linux (see Tests/EngineTest.cpp). The Windows build itself has
not been compiled by the author - if the build prints an error, send it over.
