# terrainbatch.cpp uses nothing else from code/.

opents_add_test(TerrainBatch
    NAME terrainbatch
    SOURCES terrainbatchtest.cpp
    ENGINE terrainbatch.cpp
    INCLUDES ${CMAKE_SOURCE_DIR}/code
    DOCTEST
)
