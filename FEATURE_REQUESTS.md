# Feature requests

Tracked requests. Nothing here is implemented until it moves to the changelog.

## Portrait orientation (90°/270°)

**Status:** requested, not implemented.

The scope is currently landscape-only (320×240), with an optional 180° flip.
Supporting portrait (240×320) requires parameterizing the renderer's center and
radius — currently hardcoded as `CX=160, CY=120, RADIUS=108` in
`radar_renderer.h` — and reworking the sweep, ring, and aircraft-projection
geometry. A real refactor, not a setting.

## Emergency squawk alert (MAYDAY) + optional sound

**Status:** requested, not implemented.

When an aircraft suddenly declares an emergency, draw a prominent indicator and
optionally sound an audible alert.

- **Trigger:** squawk `7500` (unlawful interference), `7600` (radio failure),
  `7700` (general emergency), or a non-`none` `emergency` field. The feed already
  provides both: `squawk` (4 octal digits) and `emergency`
  (`none|general|lifeguard|minfuel|nordo|unlawful|downed|reserved`).
- **Indicator:** e.g. a flashing border/banner with the callsign and code,
  distinct from the normal scope; must not be mistaken for a normal target.
- **Sound:** the CYD has a 2-pin speaker connector (**P4**, Molex PicoBlade)
  driven by the ESP32 DAC on **IO26**. No speaker is fitted by default, so audio
  must be optional and disabled unless a speaker is connected.
- **Notes for implementation:**
  - `feed_json.h` does not yet parse `squawk`/`emergency`; extend the parser.
  - Debounce/cooldown so the same aircraft does not retrigger every second.
  - The alert must not block the sweep or the network task.
  - Sound via the IO26 DAC needs no extra codec (simple tone), but is untested
    on this board.
