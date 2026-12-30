# The helper is compiled straight into the harness. It lives outside code/ so that the
# recursive glob building OpenTS cannot pick this target's entry point up.

opents_add_test(StringTableContract
    NAME stringtablecontract
    SOURCES stringtablecontract.cpp
    ENGINE
        stringtable.cpp
        utf8.cpp
    DEFINITIONS WIN32 _WINDOWS NOMINMAX
    UTF8
    DOCTEST
)
