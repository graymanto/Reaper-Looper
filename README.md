# ReaperLooper

A REAPER-native, Ableton Session View / Logic Live Loops-style clip-launching
looper, with hardware grid controller support (starting with the Akai APC
mini mk2). Built as a JUCE VST3 plugin that talks to REAPER through its
full C++ extension API — not a sandboxed subset — so instruments and
effects stay on real REAPER tracks and the looper routes MIDI into them,
rather than maintaining its own shadow mixer.

**Status: early, active development.** The engine, REAPER integration,
hardware control, grid UI, and cell editing (both built-in and
REAPER-native) all exist and are tested — audio clips and Record
Performance aren't built yet (see [Roadmap](#roadmap)). Not ready for end
users.

## Why

Most looper plugins feel like a world apart from the DAW they're loaded
into: their own mixer, their own transport, no awareness of your actual
track names or colours. ReaperLooper is built the other way around —
column routing creates real REAPER track sends, launches are quantized to
REAPER's own tempo map and bar grid, and everything (routing changes, track
creation) lands in REAPER's own undo history.

## Features so far

- **Full REAPER API access from a VST3.** Acquires REAPER's complete C++
  extension API via `IReaperHostApplication::getReaperApi` — the same
  mechanism REAPER's own native extensions use — rather than being limited
  to generic plugin parameters.
- **A dynamic clip grid engine.** Tracks and scenes grow as needed, not a
  fixed 8×8. Independent per-clip loop length and phase (no "master loop"
  forcing shorter clips silent). Host-bar-grid-relative launch
  quantization, resolved sample-accurately within an audio block.
- **Four launch modes** — Toggle, Trigger, Gate, Repeat — plus Ableton-style
  whole-row scene launch, **Legato** (a replacing clip continues from the
  old one's playback position instead of restarting), per-clip **Follow
  Actions** (auto-advance to another clip after N bars), and **Capture**
  (turn what was just played into a clip, retroactively).
- **Real REAPER track routing.** Pointing a grid column at a track creates
  an actual REAPER MIDI send, filtered to that column's channel — not an
  internal routing table.
- **APC mini mk2 support.** Full pad/scene/track-button mapping and
  diff-cached LED feedback reflecting live clip state (off / occupied /
  queued / playing / stop-queued), with correct note-on *and* note-off
  handling so Gate and Repeat launch modes work from real hardware.
- **Saved with your REAPER project.** The whole grid (clips, settings,
  editing mode) is stored in the plugin's state, so it comes back when the
  project is reopened.
- **MIDI out on per-column channels.** Each grid column plays on its own
  MIDI channel (column 1 = channel 1, ...), which is exactly what that
  column's REAPER send filters on.
- **A real grid UI.** The clip grid, track headers with a REAPER-track
  routing picker (read back from REAPER's actual sends) and stop button, the scene-launch rail, paging/add
  controls for growing past the visible window, and a transport strip
  showing REAPER's live position/tempo. Mouse clicks and APC mini mk2 pad
  presses are fully equivalent inputs — both go through the same engine
  calls.
- **Dual-mode cell editing.** Double-click a clip to open a built-in piano
  roll (draw/move/resize/delete notes, set the clip's length), or hand it
  off to REAPER's own MIDI editor instead — a toggle in the transport bar
  switches between the two. REAPER-native mode backs each cell with a real
  MIDI item on a hidden holding track; shift+double-click pulls edits made
  there back into the grid. Those items are tagged with their cell, so
  they're found again after a project reload.
- **Audio clips.** Drop a WAV/AIFF/FLAC/MP3/OGG loop on a cell (or use
  its right-click menu). It follows REAPER's tempo using REAPER's own
  time-stretch engine, so pitch is kept, and launches/loops/follows
  actions on the same bar grid as MIDI clips. The loop's original tempo
  comes from the file's ACID metadata, a tempo in its name ("drums 92
  bpm"), or else its length (assumed to be a whole number of bars);
  double-click the clip to correct it. Each of the first 16 columns has
  its own stereo output, carried to its routed track by the same send as
  its MIDI; unrouted columns play from the looper's own track.
- **Record Performance.** Arm "REC GRID" in the transport bar and play:
  everything the grid plays - including follow actions, legato, gate and
  repeat - is written to the timeline when you stop, as one item per
  clip played (MIDI items for MIDI clips, looped audio items for audio
  clips), on that column's routed track, starting and ending exactly
  where the clip launched and stopped, and named after the clip. One
  undo step removes the whole take.
- **Creating clips.** Double-click an empty cell for a blank one-bar clip
  (opened straight in the editor), or right-click for a menu: new blank
  clip, import a `.mid` file, edit, delete. Dropping a `.mid` file onto a
  cell imports it there too.

## Roadmap

- [x] REAPER-native plugin shell (VST3 + full C++ API access)
- [x] Core looper engine (dynamic grid, quantized launch, scene launch,
      legato, follow actions, capture)
- [x] REAPER adapter (track creation, MIDI routing, transport/tempo sync,
      undo integration)
- [x] APC mini mk2 hardware control
- [x] The grid UI
- [x] Cell MIDI editing — a built-in piano roll, or REAPER's own MIDI
      editor via a hidden holding track, switchable
- [x] Audio clips (tempo-synced file playback)
- [x] Record Performance — capture a live grid performance as real MIDI
      items on the timeline, for song arrangement/prototyping
- [ ] Launchpad Mini Mk3 support
- [ ] Companion extension for a REAPER Action List entry / global hotkey

## Building

Requirements: CMake ≥ 3.22, Xcode 15+ / Clang 14+ (macOS), C++20.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target ReaperLooper_VST3 -j 8
```

The VST3 is installed to `~/Library/Audio/Plug-Ins/VST3/ReaperLooper.vst3`
automatically. Restart REAPER (or rescan plugins) to pick up a new build.

### Testing

```bash
cmake --build build --target ReaperLooperTests -j 8
ctest --test-dir build --output-on-failure
```

The engine and REAPER-adapter logic are both fully unit-tested without
needing a running REAPER instance — the adapter layer is built around a
`ReaperFunctions` function-pointer table that tests substitute with a fake
REAPER project (`tests/reaper/FakeReaper.h`).

### Trying it out

Insert `ReaperLooper` as an FX on any track in REAPER (or run the
Standalone build to try the UI without REAPER - it'll just show
"not connected" where REAPER data would appear). A new instance starts
with an 8×8 grid: double-click an empty cell to create a blank clip and
edit it - in "Built-in editor" mode (the transport bar's dropdown) that
opens a piano roll; in "Edit in REAPER" mode it opens the clip in REAPER's
own MIDI editor instead (shift+double-click the same cell afterwards to
pull those edits back into the grid). Or drop a `.mid` file on a cell.
To hear it, route a column to an instrument track with the column
header's routing picker.
Click a clip to launch it; press Play in REAPER first if launches don't
seem to resolve - quantized launches only resolve while the transport is
running. "+ Track"/"+ Scene" grow the grid past 8×8; the paging arrows
(`<` `>` `^` `v`) move the visible window.

## Architecture

- `source/core/` — the framework-agnostic looper engine (`Session`,
  `Track`, `Clip`) and the hardware grid-controller abstraction
  (`LaunchpadProfile`, `GridViewport`). No REAPER or GUI dependency; fully
  unit-testable in isolation.
- `source/reaper/` — the REAPER integration layer: acquiring the API,
  transport/tempo-map bridging, track creation, MIDI routing, and
  `ReaperCellSync` (the REAPER-native half of cell editing - shadow MIDI
  items, and the project-time/take-ppq unit conversions that need).
- `source/plugin/` — the JUCE VST3 plugin itself, `LaunchpadController`
  (opens a controller's MIDI ports, translates pad/button presses into
  engine calls, drives its LEDs), `UiEventQueue` (the equivalent path for
  mouse input), and `ClipEditCommitQueue` (how a finished clip edit -
  from either editing mode - reaches Session; see its doc comment for why
  this is a second, separate queue rather than reusing `UiEventQueue`).
  Everything that mutates the grid is applied on the audio thread, however
  it originated.
- `source/ui/` — the grid UI: `Theme`/`ReaperLooperLookAndFeel` (the
  visual language), `GridView`/`ClipCell` (the grid itself), `TransportBar`,
  `PianoRollEditor` (the built-in cell editor).
- `tests/` — Catch2, mirroring `source/`.

### Known limitations

- Record Performance: each pass of a REAPER loop (or a seek) becomes a
  separate take, so loop recording stacks overlapping items rather than
  replacing them. Clips played in an unrouted column are skipped (the
  status bar says how many).
- Audio clips: only the first 16 columns have audio outputs; starting or
  stopping a clip mid-waveform can click (no fades yet); clips refer to
  their file by path, so moving the file breaks the clip (the status bar
  reports files that couldn't be loaded). REAPER loops a recorded audio
  item over the whole file, so a clip whose loop length was set
  differently from its file loops differently on the timeline.
- The cell-editing mode (built-in vs REAPER-native) is a single global
  setting per plugin instance - not a per-cell override.
- Only 16 MIDI channels exist, so grid columns 17+ share a channel (and
  so a send) with column N-16. Lifting this needs REAPER's MIDI bus
  routing, not done yet.
- The host track's own MIDI input feeds Capture but is not passed
  through to the output.
- Deleting a clip doesn't remove its hidden REAPER item (re-creating a
  clip in that cell reuses the slot).
- The built-in piano roll is deliberately minimal: a fixed C2-C6 range, a
  sixteenth-note snap grid, no velocity editing or zoom controls.
- No density-weighted visualization on a clip's circular badge (an evenly
  spaced tick ring instead) and no bundled custom typeface (system fonts) -
  both cosmetic, deferred rather than essential.
- If two grid columns are routed to the same REAPER track, they currently
  share one REAPER send (matched by destination track, not by channel) -
  the most recently set channel wins for it. Narrow edge case, not yet
  fixed.
- A Gate-mode pad press's immediate note-off lands at the start of the
  audio block it's processed in, not its exact input sample — a minor,
  acknowledged timing approximation (quantized launches, by contrast, are
  resolved sample-accurately).
- Launchpad Mini Mk3 mapping exists in code but is unverified against real
  hardware, and its queued/stop-queued states use static colour rather
  than the Mk3's native flash/pulse modes.

## License

TBD.
