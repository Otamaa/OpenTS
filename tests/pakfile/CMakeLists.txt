opents_add_test(PakFileTest
    NAME pakfile
    SOURCES pakfiletest.cpp
    ENGINE
        pakfile.cpp
        pakmanifest.cpp
        pngart.cpp
        pakrecord.cpp
    LIBRARIES
        opents_miniz
    DOCTEST
)
