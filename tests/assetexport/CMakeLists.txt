opents_add_test(AssetExport
    NAME assetexport
    SOURCES assetexporttest.cpp
    ENGINE
        asset/assetexport.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)

# std::expected needs the engine's C++23.
target_compile_features(AssetExport PRIVATE cxx_std_23)
