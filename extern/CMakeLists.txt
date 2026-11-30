# Enable FetchContent.
include(FetchContent)

# Fetch boost.
if (COLUMNGENERATIONSOLVER_BUILD_TEST OR COLUMNGENERATIONSOLVER_BUILD_EXAMPLES)
    set(BOOST_INCLUDE_LIBRARIES thread filesystem system program_options dynamic_bitset)
    set(BOOST_ENABLE_CMAKE ON)
    FetchContent_Declare(
        Boost
        URL https://github.com/boostorg/boost/releases/download/boost-1.84.0/boost-1.84.0.tar.xz
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(Boost)
endif()

# Fetch googletest.
if(COLUMNGENERATIONSOLVER_BUILD_TEST)
    FetchContent_Declare(
            googletest
            URL https://github.com/google/googletest/archive/03597a01ee50ed33e9dfd640b249b4be3799d395.zip)
    # For Windows: Prevent overriding the parent project's compiler/linker settings
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF)
    FetchContent_MakeAvailable(googletest)
endif()

# Fetch fontanf/optimizationtools.
set(OPTIMIZATIONTOOLS_BUILD_TEST OFF)
FetchContent_Declare(
    optimizationtools
    GIT_REPOSITORY https://github.com/fontanf/optimizationtools.git
    GIT_TAG e086ec4cfcc9a885cd63f579a99ea5e8f4737005
    #SOURCE_DIR "${PROJECT_SOURCE_DIR}/../optimizationtools/"
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(optimizationtools)

# Fetch fontanf/orproblems.
if(COLUMNGENERATIONSOLVER_BUILD_EXAMPLES)
    FetchContent_Declare(
        orproblems
        GIT_REPOSITORY https://github.com/fontanf/orproblems.git
        GIT_TAG db86a3563c7810b90e6d54192c487d35efeda0ca
        #SOURCE_DIR "${PROJECT_SOURCE_DIR}/../orproblems/"
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(orproblems)
endif()

# Fetch fontanf/mathoptsolverscmake.
if(COLUMNGENERATIONSOLVER_USE_CLP)
    set(MATHOPTSOLVERSCMAKE_USE_CLP ON)
endif()
if(COLUMNGENERATIONSOLVER_USE_CPLEX)
    set(MATHOPTSOLVERSCMAKE_USE_CPLEX ON)
endif()
if(COLUMNGENERATIONSOLVER_USE_XPRESS)
    set(MATHOPTSOLVERSCMAKE_USE_XPRESS ON)
endif()
if(COLUMNGENERATIONSOLVER_USE_KNITRO)
    set(MATHOPTSOLVERSCMAKE_USE_KNITRO ON)
endif()
set(MATHOPTSOLVERSCMAKE_BUILD_TESTS OFF)
set(MATHOPTSOLVERSCMAKE_BUILD_APP OFF)
FetchContent_Declare(
    mathoptsolverscmake
    GIT_REPOSITORY https://github.com/fontanf/mathoptsolverscmake.git
    GIT_TAG 70f93928c176a87f715744965c9d61843d3e9fcc
    #SOURCE_DIR "${PROJECT_SOURCE_DIR}/../mathoptsolverscmake/"
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(mathoptsolverscmake)

# Fetch Highs.
if(COLUMNGENERATIONSOLVER_USE_HIGHS)
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_Declare(
        highs
        URL https://github.com/ERGO-Code/HiGHS/archive/refs/tags/v1.7.2.zip
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(highs)
endif()

# Fetch fontanf/knapsacksolver.
if(COLUMNGENERATIONSOLVER_BUILD_EXAMPLES)
    set(KNAPSACKSOLVER_BUILD_MAIN OFF)
    set(KNAPSACKSOLVER_BUILD_TEST OFF)
    FetchContent_Declare(
        knapsacksolver
        GIT_REPOSITORY https://github.com/fontanf/knapsacksolver.git
        GIT_TAG 1d7a689f88e953c099087a31f174cb6646002f9f
        #SOURCE_DIR "${PROJECT_SOURCE_DIR}/../knapsacksolver/"
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(knapsacksolver)
endif()

# Fetch fontanf/treesearchsolver.
set(TREESEARCHSOLVER_BUILD_TEST OFF)
set(TREESEARCHSOLVER_BUILD_EXAMPLES OFF)
FetchContent_Declare(
    treesearchsolver
    GIT_REPOSITORY https://github.com/fontanf/treesearchsolver.git
    GIT_TAG 8cf4a179d103efb9d4e0a94bc2f6f669105cd45a
    #SOURCE_DIR "${PROJECT_SOURCE_DIR}/../treesearchsolver/"
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(treesearchsolver)
