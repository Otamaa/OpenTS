# The formulas are all in radmath.h, which needs no engine code.

opents_add_test(RadiationTest
    NAME radiation
    SOURCES radiationtest.cpp
    DOCTEST
)

# radsite.cpp runs against the stand-in engine in engine.h. Its engine includes are answered by
# generated headers, and the sources are copied so that they can't find the real ones beside them.

set(RADSITE_DIR "${CMAKE_CURRENT_BINARY_DIR}/radsite")

foreach(source radsite.cpp radsite.h radmath.h radlevel.h)
    configure_file("${CMAKE_SOURCE_DIR}/code/${source}" "${RADSITE_DIR}/${source}" COPYONLY)
endforeach()

foreach(header abstract always _map _rules anim building builtype cell classids combat crc foot
        ftimer globals house light mempool mouse radtype rules savestream scenario techtype
        theater timer tracker warhead weapon)
    file(CONFIGURE OUTPUT "${RADSITE_DIR}/${header}.h" CONTENT "#pragma once\n#include \"engine.h\"\n")
endforeach()

add_executable(RadSiteTest sitetest.cpp "${RADSITE_DIR}/radsite.cpp")
opents_test_compile_options(RadSiteTest)
target_include_directories(RadSiteTest PRIVATE
    "${RADSITE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/thirdparty/doctest"
)
target_link_libraries(RadSiteTest PRIVATE OpenTSDoctestMain)
add_test(NAME radsite COMMAND RadSiteTest)
