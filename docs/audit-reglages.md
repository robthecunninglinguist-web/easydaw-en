# Settings audit (first pass)

Stages: **MIDI** (synthesis + sequencer + per-note settings) → **audio track** (console channel: volume, pan, low, high, sends) → **global** (reverb, echo, DUB, effects, mastering).

## Fixed
- Track VELO = multiplier of the notes' velocity (1 = as before), no more double reading.
- Global DUB: independent cassette delay (smoothed time, saturated feedback), no longer mixed with the tempo-synced echo.
- Mute / solo: sequencer only. Track pause removed.
- STEP: short press places / removes the note, long press opens its settings without changing it.
- FUNC + A-D: copies the last turned setting onto that knob of the base screen (one per knob).

## To do
- Settings duplicated between synthesis and channel (A-D): remove group by group.
- SCALE: check display and effect on the unit.
- Drums: redo the engine analog-style (tone, decay), fewer duplicate sounds.
- VALUE: move copy / paste before giving it another role.
- Two-word setting names.
