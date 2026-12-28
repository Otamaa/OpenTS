# The spread is a header with no engine types, so the harness compiles nothing from code/.

opents_add_test(VeinSpreadTest
    NAME veinspread
    SOURCES veinspreadtest.cpp
    INCLUDES ${CMAKE_SOURCE_DIR}/code
    DOCTEST
)
