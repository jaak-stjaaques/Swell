# SWELL

<p align="center">
  <img src="docs/screenshots/boot.png" width="320" alt="SWELL boot screen: six strings rising and falling like a sea swell, a steel bar across them, the second string bent up in amber, a low dawn behind">
  <img src="docs/screenshots/home.png" width="320" alt="HOME page: a guitar neck, the chord's shape as finger dots, string 2 bent up in amber, the chord name Am(add9/11) on top">
</p>
<p align="center">
  <img src="docs/screenshots/steelbar.png" width="320" alt="HOME page in STEEL BAR mode: a chrome bar across all six strings at the 12th fret">
  <img src="docs/screenshots/fx.png" width="320" alt="FX page: the pedal splits into DRY, ECHO, HALL and SHIMMER, side by side, meeting at the output">
</p>

> [!WARNING]
> **Not tested on a real FM‑1 yet.** SWELL has only been tested on a computer. Install it on your FM‑1 at your own
> risk, and keep the stock firmware or another firmware ready to flash back.

SWELL is a **pedal steel for ambient music** on the **M‑VAVE FM‑1**. It is made for ethereal soundscapes, and it
is not a guitar model: its three voices are glass, cloud and choir.

- **One finger, one chord.** Every key plays a chord on **six strings**. **IN KEY**: every chord belongs to the key
  (48 scales). **STEEL BAR**: one shape slides to any key you press, as a steel bar on a tuned guitar.
- **The B-bender: hold OCT+.** One string rises **a whole step** (or a half, a minor third, down, or to the next note
  of the scale). It is eased like a real lever. SELECT picks the string; the chord's name changes as it bends.
- **The volume pedal: hold OCT−.** The chord **swells** up, and fades back to the FLOOR when you let go. No encoder is
  used for it. ENV pressed again latches it down. A MIDI expression pedal (CC 11) works too.
- **GLIDE.** A new chord **slides** each string from its old note to its new one, as the bar does.
- **The effects come after the pedal, in parallel**: ECHO, HALL and **SHIMMER** (every repeat an octave, or a fifth,
  higher). Their tails go on as the pedal comes back.
- **The neck on the HOME page**: the chord's shape as finger dots (or the steel bar), the bent string glowing amber and
  curving, the strings shimmering as they sound, the inlays, the name of the chord.
- **Finger picking (ARP)**: the thumb on the bass strings, the fingers on the treble ones: TRAVIS, FORWARD and BACKWARD
  ROLL, P‑I‑M‑A, PINCH, CASCADE, WANDER, with a human FEEL.
- **A progression (SEQ)**: REC, play your chords, PLAY. AUTO SWELL breathes the pedal on every chord, AUTO BEND pulls
  the string for you.
- **Three voices, no string models**: GLASS (two‑operator FM), CLOUD (detuned saws through a low‑pass), CHOIR
  (a voice through three formant filters). DRIFT keeps the six strings slightly apart, as real ones are.
- **8 sounds and 8 USER slots** that SAVE keeps. Every button has one job, one page each, no menus inside menus.
- **Dinghy inside**: MIDI clock sync, MIDI in (notes play chords, the pitch wheel bends) and out (the chord's six
  notes), USB audio, FM‑1 Mirror, the backup page.

[Read the operator manual](docs/OPERATOR-MANUAL.md) · [Credits and licenses](LICENSING.md) · [Changelog](CHANGELOG.md)

**Version 0.1.1** builds as `swell_0.1.1.fwsc` (on the `build` branch; a tagged release: `swell-0.1.1.fwsc`). The host
tests pass, and `tests/sound_check.py` plays every voice and effect at its loudest and checks that nothing distorts.
Version 0.1 was played on a real FM‑1; 0.1.1 fixes what it found there (the levels, the effects, the choir).

## Build

SWELL builds like [Dinghy](https://github.com/zvenson/dinghy), the platform it is written on: Python 3 with Pillow,
the JieLi toolchain (`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK, then `sh build.sh` (macOS:
through Docker). `sh tests/run_host.sh` runs SWELL on your computer: the screens as PNG, the sound as WAV. Every push to
`main` builds the package on GitHub and leaves it on the `build` branch.

## Credits

SWELL is written on [Dinghy](https://github.com/zvenson/dinghy) by zvenson (its platform, MIDI clock sync, MIDI, mirror
and backup kit), which carries the [Felucca](https://github.com/hugelton/Felucca) and
[SLOOP](https://github.com/isod89/sloop-fm1) platform work. The hall, the scales and the look of the pages
come from [LOOPHEADS](https://github.com/jaak-stjaaques/LOOPHEADS-public), [BUOY](https://github.com/jaak-stjaaques/BUOY),
[PLUMB](https://github.com/jaak-stjaaques/Plumb) and [CLEPSYDRA](https://github.com/jaak-stjaaques/Clepsydra). The
screen font is [IBM Plex Mono](https://github.com/IBM/plex). The B‑bender is Gene Parsons' and Clarence White's; the
pedal steel's pedals and the volume pedal belong to the players who made the sound.

The firmware is distributed under [GPL-3.0-only](LICENSE). The [full credits](LICENSING.md) keep the upstream notices
and list the separately licensed assets.
