# SWELL operator manual

SWELL 0.1.6 for the M‑VAVE FM‑1. A pedal steel for ambient music: six strings, a bender, a volume pedal.

## The idea in one minute

<p align="center"><img src="screenshots/boot.png" width="320" alt="The boot screen"></p>

A pedal steel guitar has three things no other instrument has together. Its **strings are tuned to a chord**, so one
bar laid across them plays a whole chord. Its **pedals pull single strings** up a step, so a chord turns into another
one while it rings. And its **volume pedal** lets a chord rise out of silence with no attack at all: the "crying"
swell.

SWELL gives you all three on the FM‑1:

- **Your right hand plays chords, one key each.**
- **Your left hand holds OCT+ to bend a string** and **OCT− to swell the volume.** Both buttons sit under your left
  hand; no encoder is ever needed for them.

Hold a key. Press OCT− and the chord swells up. Press OCT+ and one string rises a whole step: you see it bend on the
neck, and the chord's name changes. Let go of OCT+ and it falls back. Let go of OCT− and the chord fades, while the
echo, the hall and the shimmer keep ringing after it.

Three colours carry the idea on the screen: **steel** is the strings, **amber** is what your left hand does (the bend,
the swell), and **mist** is the air the effects make.

## On every page

```
Am(add9)                  [battery]     the page (HOME: the chord itself)
IN KEY  C MAJOR        ▬▬▬▬|▬▬          the chord line: the chord (or the mode and key on HOME), the volume pedal
[ the picture ]                          (the amber bar, with FLOOR as the tick)
1 SHAPE        E9 STEEL                  the four knobs, KNOB 1..4
2 GLIDE          192 MS
3 BEND        UP 1 STEP
4 BEND TIME      320 MS
OCT+ BENDS 2   OCT- SWELLS              what a button does here, or what just happened
```

The keys **glow** where the notes of the scale are (STEEL BAR: where the key's root is, like the inlays on a neck),
and the key you hold is **lit**.

## The panel

| Control | What it does |
| --- | --- |
| **Keys** | A **chord**, on six strings. The last key pressed sounds; the chord lets go when no key is held |
| **OCT+ (hold)** | **The B‑bender**: the bent string rises by BEND over BEND TIME, eased like a lever. Let go: it falls back. Lit while it bends |
| **OCT− (hold)** | **The volume pedal**: the strings swell up to full over PEDAL. Let go: they fade back to FLOOR. Lit while held |
| **SELECT** (encoder) | Which **string** bends: 1 (the highest) .. 6 (the lowest). Clockwise: a higher string |
| **ALGORITHM** (encoder) | The **voice**: GLASS, CLOUD, CHOIR |
| **PRESETS** (encoder) | The **sounds**: 8 to start from, then USER 1..8 |
| **SEL** | **Picks the chord again** (strummed; while picking, the pattern from the top on the next step). **Hold SEL**: mutes the strings. While recording: a **rest** |
| **PLAY/STOP** | Plays the **progression** (SEQ). A MIDI clock's START does the same |
| **REC** | Records a **progression**: REC, then play the chords one by one (SEL for a rest), then REC again |
| **HOME, EDIT, ENV, LFO, ARP, SEQ, FX, GLO** | Their page. Pressed again on their own page: **HOME** switches IN KEY / STEEL BAR, **ENV** latches the pedal down (or lets it up), **LFO** turns the LFO on or off, **ARP** starts or stops the picking, **FX** and **GLO** show their second page |
| **EDIT** held on the EDIT page | A **new voice**: a random voice, swell and LFO |
| **SEQ** held on the SEQ page | Clears the progression |
| **SAVE** | Saves the sound into the USER slot you are on (or the last one you used), and the key, scale and MIDI settings |
| **MASTER** | The volume |

## HOME: the neck

<p align="center"><img src="screenshots/home.png" width="320" alt="HOME: the neck, the chord's shape, string 2 bent"> <img src="screenshots/steelbar.png" width="320" alt="HOME in STEEL BAR: the bar across all six strings"></p>

The picture is a **guitar neck**: string 1 (the highest) on top, as in a tab, frets spaced as on a real guitar, the
inlays at 3, 5, 7, 9 and two at 12. The strings are **tuned to the key's own chord** (like a lap steel tuned open), so:

- **IN KEY**: the chord's **shape** shows as finger dots, one on each string. The key's own chord is one straight
  line of dots (a barre); the other chords of the key move only a few strings, as a pedal steel's pedals do.
- **STEEL BAR**: a **chrome bar** lies across all six strings at the fret you play.

The neck follows the chord up and down (the number under the nut is the first fret in view). With GLIDE the dots and
the bar **slide**. The strings that sound **shimmer**. The **bent string** turns amber, curves as it is pulled, and its
note shows bottom right: `C5>D5`. The title is the **chord's name**, amber while it is bent (`Am(add9)` becomes
`Am(add9/11)`).

| Knob | | |
| --- | --- | --- |
| 1 | **SHAPE** | How the six strings are voiced: OPEN, ADD NINE, SUS TWO, SUS FOUR, SEVENTH, NINTH, SIX NINE, E9 STEEL (the pedal steel's own tuning), FIFTHS, QUARTAL, OCTAVES, **OPEN G** (the slide guitar's open G tuning, D G D G B D: the fifth under the root; on a G it is exactly those notes, on any other root the same shape) |
| 2 | **GLIDE** | OFF: a new chord is struck. Otherwise each string slides to its new note, in 26 ms .. 3.8 s |
| 3 | **BEND** | How far OCT+ pulls the string: DOWN 1 STEP, DOWN 1/2, UP 1/2, **UP 1 STEP** (a whole step, the B‑bender), UP 1 1/2, UP 2 STEPS, or **NEXT NOTE** (up to the next note of the scale: never out of key) |
| 4 | **BEND TIME** | How long the lever takes to travel: 20 ms (a snap) .. 2 s (a slow cry) |

## EDIT: the voice

<p align="center"><img src="screenshots/edit.png" width="320" alt="EDIT: the GLASS voice, its sound drawn live, TONE, SHINE, DRIFT and STRUM"></p>

None of the three voices models a string. They are made for air.

| Voice | | 1 | 2 |
| --- | --- | --- | --- |
| **GLASS** | Two‑operator FM: a sine bent by another sine. A bright touch at the pick that melts into a clear tone | **TONE**: how bright it stays | **SHINE**: the ratio, 1:1 .. 4:1. Between the whole numbers it turns to bells and glass |
| **CLOUD** | Two saws, slightly apart, through a soft low‑pass that follows the note | **TONE**: the filter | **WIDTH**: how far apart the two saws are |
| **CHOIR** | A voice through three formant filters | **AIR**: breath in the voice | **VOWEL**: U, O, A, E, I |

| Knob | | |
| --- | --- | --- |
| 3 | **DRIFT** | Each of the six strings drifts slowly, on its own, up to 20 cents: chords that breathe |
| 4 | **STRUM** | ALL AT ONCE, or the strings land one after another, low to high, over up to 600 ms |

The picture is the sound itself, live.

## ENV: the swell

<p align="center"><img src="screenshots/env.png" width="320" alt="ENV: the swell's shape, the volume pedal as an amber bar and its FLOOR as a dotted line"></p>

| Knob | | |
| --- | --- | --- |
| 1 | **ATTACK** | Each new chord swells in by itself over 5 ms .. 20 s |
| 2 | **RELEASE** | After you let go of the key: 5 ms .. 20 s, or **FOREVER** (the chord rings until the next one; hold SEL to mute it) |
| 3 | **PEDAL** | How fast the volume pedal (OCT−) travels, up and down |
| 4 | **FLOOR** | Where the pedal rests when you do not hold it. **0 %**: nothing sounds until you swell it in (the true volume‑pedal way). **100 %**: the pedal is never needed |

**ENV pressed again** latches the pedal down (ENV glows); again lets it up. The amber bar on the right of the picture is
the pedal now, the dotted line its FLOOR.

## LFO

<p align="center"><img src="screenshots/lfo.png" width="320" alt="LFO: the six strings riding the vibrato wave, the bent one in amber"></p>

| Knob | | |
| --- | --- | --- |
| 1 | **TARGET** | **VIBRATO** (a shaking bar), **TREMOLO**, **TONE**, **SWELLS** (slow waves on the volume pedal), or, with the CHOIR, **VOWEL**: the choir's mouth opens and closes, up to two vowels either way of VOWEL (one vowel for all six strings, so SPREAD does not apply). Another voice turns a VOWEL LFO into TONE |
| 2 | **RATE** | 0.02 .. 10 Hz |
| 3 | **DEPTH** | How much |
| 4 | **SPREAD** | TOGETHER (all six strings in step), up to a wave running across the strings |

**LFO pressed again** turns it on or off. The picture shows the six strings riding the wave; the bent one in amber.

## ARP: finger picking

<p align="center"><img src="screenshots/arp.png" width="320" alt="ARP: the six strings and the TRAVIS pattern on them"></p>

The ARP is a **right hand**: the **thumb** picks the three bass strings (6, 5, 4: amber), the **fingers** the three
treble ones (3, 2, 1). It picks the chord you hold (or the progression's), and each picked string rings for RING.

| Pattern | |
| --- | --- |
| **TRAVIS** | The alternating bass: the thumb walks 6‑4‑5‑4, the fingers fill between (a pinch on the one) |
| **FORWARD ROLL** | Thumb, index, middle, again and again (4‑2‑1) |
| **BACKWARD ROLL** | The other way (1‑2‑4) |
| **P‑I‑M‑A** | The classical arpeggio: 6‑3‑2‑1‑2‑3 |
| **PINCH** | Thumb and a finger together, then a finger between |
| **CASCADE** | Low to high, like a harp |
| **WANDER** | The thumb on a bass string, the fingers wherever they like |

| Knob | | |
| --- | --- | --- |
| 1 | **PATTERN** | as above |
| 2 | **RATE** | 1/4 .. 1/16 T, at the TEMPO |
| 3 | **RING** | How long each picked string rings |
| 4 | **FEEL** | MACHINE, or a human hand: each pick a little behind the beat, a little lighter or heavier (the thumb is always heavier); the beat itself never drifts |

**ARP pressed again** starts or stops the picking (ARP glows while it picks).

**It keeps time for you.** The picking hand follows a steady grid at the TEMPO (a MIDI clock's, or the progression's
while PLAY runs), and a string is only ever picked on the grid. Change chords whenever you like: the new chord's strings
are picked on the next step, and the rhythm never moves. The pattern **carries on** through a chord change, as a real
player's right hand keeps rolling; it starts from the top when you begin to play. A chord pressed **just after** a step
(up to about 45 ms late) is forgiven: its strings are picked at once, as if you had been on time. **SEL** starts the
pattern from the top again, on the next step. FEEL lays each pick a little behind the grid, never moving the grid.

## SEQ: the progression

<p align="center"><img src="screenshots/seq.png" width="320" alt="SEQ: the chords of the progression, the one playing in amber"></p>

1. Press **REC** (it blinks; the SEQ page opens).
2. Play your chords, one key each. **SEL** adds a rest.
3. Press **REC** again. Press **PLAY**.

While it plays you can still play chords yourself: the progression waits while you hold a key, then goes on.

| Knob | | |
| --- | --- | --- |
| 1 | **LENGTH** | How long each chord lasts: 1 beat .. 4 bars |
| 2 | **STEPS** | How many chords (turn it down to trim the end) |
| 3 | **AUTO SWELL** | ON: the volume pedal swells in on every chord and fades before the next, by itself |
| 4 | **AUTO BEND** | The bender, by itself: **HALF WAY** through each chord, on its **LAST BEAT**, or on **EVERY 2ND** chord |

**Hold SEQ** on its page to clear it. The progression keeps its chords as keys, so a new KEY, SCALE or SHAPE plays it
in the new way.

## FX

<p align="center"><img src="screenshots/fx.png" width="320" alt="FX: the signal path"> <img src="screenshots/fx2.png" width="320" alt="FX 2: FEEDBACK, HALL SIZE, DRY and RISE"></p>

The effects come **after the volume pedal** and run **in parallel**: each hears the pedalled strings on its own, none
feeds another. The picture shows the path. The more effects you turn up, the more SWELL turns everything down a little,
so the loudness stays the same and nothing distorts, even with every effect at its most. (To spare the FM‑1's
processor, the ECHO and the SHIMMER listen at 22 kHz and the HALL at 11 kHz, all 16‑bit; the strings themselves sound
at 22 kHz: none of the three voices reaches higher than 10 kHz.)

| Knob | FX | FX 2 (FX pressed again) |
| --- | --- | --- |
| 1 | **ECHO** | **FEEDBACK**: how long the echoes go on |
| 2 | **TIME**: the echo, 1/32 .. 1/4 D, at the TEMPO | **HALL SIZE** |
| 3 | **HALL** | **DRY**: the strings themselves (0 %: only the effects) |
| 4 | **SHIMMER**: every repeat **rises**, and fades up there | **RISE**: AN OCTAVE or A FIFTH |

## GLO

<p align="center"><img src="screenshots/glo.png" width="320" alt="GLO: the key and scale on a keyboard, KEY, SCALE, HARMONY and TEMPO"> <img src="screenshots/glo2.png" width="320" alt="GLO 2: OCTAVE, MIDI CH and SYNC"></p>

| Knob | GLO | GLO 2 (GLO pressed again) |
| --- | --- | --- |
| 1 | **KEY** | **OCTAVE** of the keys (−2 .. +2; −1 at first: the lowest key is F2) |
| 2 | **SCALE**: 48 scales, from MAJOR and MINOR to the pentatonics, the modes, Japanese, ragas, Slendro, just intonation | **MIDI CH** (OMNI, 1..16) |
| 3 | **HARMONY**: IN KEY or STEEL BAR (HOME pressed again does the same) | **SYNC**: AUTO (a MIDI clock leads) or INTERNAL |
| 4 | **TEMPO** | |

The key, the scale, the harmony and the octave are the music, not the sound: they stay when you load another sound.

## The sounds

| | |
| --- | --- |
| **SLOW DAWN** | GLASS in the E9 STEEL tuning, a slow swell, the shimmer |
| **NASHVILLE MIST** | GLASS, quick and close to a real steel: hold OCT− for the swells |
| **CLOUD PRAIRIE** | CLOUD, six‑nine chords, a long hall |
| **CHOIR OF WIRES** | CHOIR, sus chords, the LFO slowly moving the vowel |
| **FINGERPICKER** | GLASS, picked: TRAVIS at 1/8 |
| **NORTHERN LIGHTS** | CLOUD in FIFTHS, the LFO on the pedal, bends to the next note, a lot of shimmer |
| **EMPTY MOTEL** | GLASS bells, the FLOOR at 0 %: nothing sounds until you swell it in with OCT− |
| **TIDE POOL** | CLOUD, sevenths, a CASCADE rolling into a shimmer a fifth up |

## MIDI

- **In**: notes play chords (their note is the root), the **pitch wheel up** bends the string, **CC 11** (an
  expression pedal) is the volume pedal, CC 7 the volume, program changes the sound, the sustain pedal, all notes off,
  the clock and transport.
- **Out**: the chord's six notes, on the MIDI channel (OMNI: channel 1).
- USB audio, FM‑1 Mirror and the backup page are Dinghy's.

## Installing, and getting back

SWELL installs like any FM‑1 firmware (the Firmware Hub, or `tools/fm1_install.py`). **Hold OCT−** while switching on
for the USB rescue, where any firmware can be installed again.
