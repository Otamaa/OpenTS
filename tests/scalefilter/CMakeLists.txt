# The header is self-contained, so the harness compiles nothing from code/.

opents_add_test(ScaleFilter
    NAME scalefilter
    SOURCES scalefiltertest.cpp
    DOCTEST
)
target_compile_features(ScaleFilter PRIVATE cxx_std_23)
