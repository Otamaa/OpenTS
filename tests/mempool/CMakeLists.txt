# The pool depends on nothing but the standard library, so the harness links it alone.

opents_add_test(MemoryPoolTest
    NAME mempool
    SOURCES mempooltest.cpp
    ENGINE
        mempool.cpp
    DOCTEST
)
