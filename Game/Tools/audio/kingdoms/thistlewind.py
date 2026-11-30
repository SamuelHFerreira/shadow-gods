"""Thistlewind's music and ambience (package P1-AU).

The GDD describes them in GDD/continents/continent-04-thistlewind.md, "Music and ambience".

Empty for now. generate_audio.py imports this module after its built-in catalogue. Register a sound
with a render function and the fields of a CATALOG entry (see the comment above CATALOG); name the
music set Music_TW_Explore, Music_TW_Combat and Music_TW_Boss and the beds Amb_<Zone>:

    from generate_audio import Track, register_sound, stereo_noise, to_stereo

    def amb_example(c):
        ...  # c is a Ctx (c.rng, c.seed); return a (2, n) array for a stereo sound

    register_sound('Amb_Example', 'Ambience', 2, True, 1, ('I', -28.0), amb_example,
                   'What it sounds like and where (60 s loop).', cost=30)

Names may not repeat a built-in sound or another module's sound.
"""
