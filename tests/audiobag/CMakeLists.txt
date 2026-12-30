opents_add_test(AudioBag
    NAME audiobag
    SOURCES audiobag.cpp
    ENGINE
        audio/audiobag.cpp
        audio/audiofilecache.cpp
        audio/audiosample.cpp
        audio/audiodecode.cpp
        soscodec.cpp
    INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}
    DEFINITIONS WIN32 _WINDOWS _MBCS
    LIBRARIES miniaudio
    FLOAT
    DOCTEST
)
