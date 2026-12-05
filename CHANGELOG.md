# Changelog

## 0.1.6

- The picking hand (ARP) **keeps time**: a steady grid at the TEMPO (a MIDI clock's, or PLAY's), and a string is only
  ever picked on it. A chord change no longer restarts the rhythm from the moment the key lands: its strings are picked
  on the next step, and the pattern carries on where it was (it starts from the top when you begin to play, or press
  SEL). A chord pressed up to ~45 ms after a step is picked at once, as if on time. FEEL now lays picks behind the grid
  instead of moving it (before, each human nudge shifted every pick after it, and the rhythm drifted).
- The sound check plays chords changed off the beat and checks that every pick lands on the grid.

## 0.1.5

- HOME: a new SHAPE, **OPEN G**: the open G tuning, D G D G B D (the fifth under the root). On a G it plays exactly
  those notes, on any other key the same shape. The chord's name takes its root from the string on the root, not from
  the lowest one, so OPEN G on G reads G (not G/D).

## 0.1.4

- HOME: the inlay dots back to their first size, with 0.1.3's brightness.

## 0.1.3

- HOME: the neck's inlay dots (3, 5, 7, 9, 12) are larger and brighter, clear on the wood, still under the finger dots.

## 0.1.2

- With the CHOIR, the LFO's TARGET has **VOWEL**: the LFO moves the choir's vowel, up to two vowels either way (one vowel
  for all six strings; the LFO page shows a single dot, SPREAD reads ONE VOWEL). Switching to another voice turns it
  into TONE. CHOIR OF WIRES uses it.

## 0.1.1

What the first test on a real FM-1 found: the sound distorted, and the CHOIR glitched.

- The levels, measured (`tests/sound_check.py`: every voice, every shape, the bends, the picking, every effect at its
  most, the 8 sounds): about 9 dB quieter, as loud as PLUMB. Six strings at their loudest stay far under the FM-1's
  ceiling; the soft limiter is never reached in any of them.
- The CHOIR is rebuilt: its formant filters overloaded and cut the voice (the glitch). Now the three formants shape all
  six strings together, at a level they cannot overload, and the vowels move cleanly.
- The effects are 16-bit (they were 12-bit, LOOPHEADS' sampler grain) and bend softly instead of clipping; the echo's
  repeats grow a little darker, its feedback stops at 80 %, the hall is a little shorter at its longest. The more
  effects are turned up, the more everything is trimmed, so the loudness stays the same.
- Lighter on the FM-1's processor (about 40 % less work with every effect on): the strings sound at 22 kHz, the echo
  and the shimmer at 22 kHz, the hall at 11 kHz, no division a sample; CLOUD has two saws a string instead of three.
- GLASS is gentler high up (no folded-back tones); picking is a little louder, as loud as a chord.
- The sounds rebalanced: CLOUD PRAIRIE, FINGERPICKER, NORTHERN LIGHTS and TIDE POOL are as loud as the others.

## 0.1

The first SWELL: a pedal steel for ambient music.

- One finger, one chord, on six strings: IN KEY (every chord of the key, 48 scales) or STEEL BAR (one shape slides).
  Eleven SHAPES, from OPEN to E9 STEEL, FIFTHS and QUARTAL.
- The B-bender on OCT+: one string (SELECT) rises a whole step, or as BEND says (down, a half, a minor third, the next
  note of the scale), eased like a lever over BEND TIME. The MIDI pitch wheel bends it too.
- The volume pedal on OCT-: the chord swells up over PEDAL and fades back to FLOOR; ENV latches it. MIDI CC 11 too.
- GLIDE slides every string from chord to chord.
- HOME is a guitar neck: the chord's shape (or the steel bar), the bent string curving in amber, the chord's name.
- Three voices, no string models: GLASS (FM), CLOUD (detuned saws, low-pass), CHOIR (formants); DRIFT, STRUM.
- Finger picking (ARP): TRAVIS, FORWARD ROLL, BACKWARD ROLL, P-I-M-A, PINCH, CASCADE, WANDER; RING, FEEL.
- A progression (SEQ): REC the chords, PLAY; AUTO SWELL and AUTO BEND.
- ECHO, HALL and SHIMMER (repeats an octave or a fifth higher), in parallel, after the pedal; DRY.
- 8 sounds and 8 USER slots. Dinghy inside: MIDI clock sync, MIDI in and out, USB audio, FM-1 Mirror, backup.
