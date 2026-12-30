opents_add_test(PaletteStore
    NAME palettestore
    SOURCES palettestoretest.cpp
    ENGINE
        palette.cpp
        rgb.cpp
        hsv.cpp
        palettestore.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS
    DOCTEST
)

# The shared option function asks for C++20; this harness is held to the engine's C++23.
target_compile_features(PaletteStore PRIVATE cxx_std_23)
