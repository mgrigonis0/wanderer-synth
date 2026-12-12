# Conventions (wanderer-synth)

The top-level `RULEBOOK.md` in `mgrigonis0/Sshaper` applies in full (adopted 2026-12-12; it replaces the rules this
file used to hold). This file adds only what is specific to this repo. Device state lives in
`devices/wanderer/HANDOFF.md`.

- **The Drumgen ↔ Wanderer bus** (`drumgen_wanderer_bus`) is the one name shared between devices on purpose: every
  Drumgen and Wanderer in Live uses it, and every message on it names its sender and target by device id (each
  device's `---` prefix, compared as text). All other shared names start with `---`.
- **Accent:** Wanderer's violet is `#9584d2` in the code (the rulebook's table lists `#9586d0`, measured from a Live
  screenshot: the same colour).
- **Layout preview:** `devices/wanderer/tools/preview/render.mjs` draws the generated patch with every jsui's real code.
  Its live.dial drawing is an approximation: Live draws a live.dial's ring at a fixed size (about 24 px, measured from
  the user's 12-12a screenshot) whatever its box, so the preview must not be trusted for knob sizes.
