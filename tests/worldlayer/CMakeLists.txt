# worldlayer.cpp uses nothing else from code/.

opents_add_test(WorldLayer
    NAME worldlayer
    SOURCES worldlayertest.cpp
    ENGINE worldlayer.cpp
    INCLUDES ${CMAKE_SOURCE_DIR}/code
    DOCTEST
)
