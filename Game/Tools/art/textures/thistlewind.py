"""Thistlewind's texture sets (package TW-K).

The GDD lists the materials in GDD/continents/continent-04-thistlewind.md, "Art direction".

Empty for now. generate_textures.py imports this module after its built-in catalogue. Register a
set with a material function and a Spec, written the way the built-in m_* functions and CATALOG
entries are:

    from generate_textures import Spec, register_set, ramp, sstep

    def m_ground_example(c):
        ...  # c is a Ctx; return {'albedo': ..., 'height': ..., 'rough': ...}

    register_set(Spec('Ground_Example', 300, 'ground', m_ground_example, 'What it is and where.',
                      lum=(55, 98, 150), band=(88, 110), rough=(0.7, 0.93), slope=(25, 45)))

Names are Category_Variant and may not repeat a built-in set or another module's set.
"""
