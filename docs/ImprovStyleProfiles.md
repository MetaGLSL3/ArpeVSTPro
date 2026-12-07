# Improvisation Style Profiles

The twelve profiles combine rhythm-cell vocabularies with phrase, pitch, and expression preferences. Settings remain user-controllable; each profile is a starting grammar, not a hard-coded performance.

| Style | Rhythm and phrase identity | Pitch and ornament identity | Expression identity |
| --- | --- | --- | --- |
| Bebop | Busy swing and bebop cells, frequent pickups, eighth-note motion | Chromatic approaches, guide-tone destinations, medium-wide register | Dynamic accents and moderate swing |
| Ballad | Sparse ballad cells, long phrases, restrained pickups | Stable chord tones and broad phrase contours | Legato, sustained notes, softer dynamics |
| Blues | Swing, funk, and ballad cells with recurring phrase material | Blue notes over dominant and minor harmony, repeated pitches | Swing and relaxed phrase motion |
| Modal | Modal, ballad, and swing cells; phrases tend longer | Modal scale colours and rewarded fourths | Open, even dynamics |
| Latin | Latin cells, frequent anticipations, steady medium-high density | Chord-scale lines with restrained chromatic colour | Clear accents and forward motion |
| Funk | Dense funk cells, high syncopation, short subdivisions | Minor-pentatonic preference and intentional repeated notes | Staccato articulation, ghost notes, wide dynamics |
| Pop | Pop cells and compact, repeatable phrases | Major-pentatonic preference, key restriction, and a 12-semitone band | Moderate density and restrained chromaticism |
| Rock | Pop and modal cells with a steady pulse | Minor-pentatonic preference and intentional repeated pitches | Firm dynamics and occasional chromatic colour |
| Ambient | Very sparse ambient cells and long gaps | Lydian colour, wide register, minimal ornaments | Legato and a narrow dynamic range |
| Classical | Pop and bebop cells with varied phrase contours | Key-scale language and a broad device vocabulary | Balanced dynamics and measured articulation |
| Cinematic | Sparse ballad and ambient cells with large phrase arcs | Wide register and intentional octave-leap availability | Legato and a broad dynamic arc |
| Lo-Fi | Relaxed swing, ballad, and funk cells; phrases one bar shorter by default | Ninth-colour preference and varied phrase material | Soft dynamics, swing, and an 8 ms laid-back default |

Rhythm cells in `RhythmVocabulary.cpp` are authored in this repository. The phrase generator creates motifs from bounded scale-step sequences and develops them with the operations in `MotifEngine`; it does not use external training data or copied licks.

The profile fields are applied at the corresponding decision points: rhythm masks and weights select cells; density and syncopation shape cell scores; phrase and contour settings place structural events; scale, band, and device settings guide pitches; articulation and dynamic-range settings shape duration and velocity. User settings override style defaults where supported.
