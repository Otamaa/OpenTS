# The sound parser, the sample cache and the event pool are compiled straight into the
# harness. It lives outside code/ so that the recursive glob building OpenTS cannot pick
# this target's entry point up.

opents_add_test(AudioLoad
    NAME audioload
    SOURCES audioload.cpp
    ENGINE
        vocini.cpp
        audio/audioevent.cpp
        audio/audiomixer.cpp
        audio/audioeffects.cpp
        audio/audiolevel.cpp
        audio/audiosample.cpp
        audio/audiobag.cpp
        audio/audiostream.cpp
        audio/audiodecode.cpp
        audio/audiodevice_null.cpp
        soscodec.cpp
        ini.cpp
        utf8.cpp
        dbgprint.cpp
        b64pipe.cpp
        b64straw.cpp
        base64.cpp
        buff.cpp
        crc.cpp
        cstraw.cpp
        int.cpp
        mpmath.cpp
        pipe.cpp
        pk.cpp
        straw.cpp
        trim.cpp
        xpipe.cpp
        xstraw.cpp
    INCLUDES ${OPENTS_GENERATED_DIR}
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    LIBRARIES miniaudio
    FLOAT
    UTF8
    STAMP
    DOCTEST
)
