cmake_minimum_required(VERSION 3.10)
project(mfsg C)

# ── Compiler settings ──────────────────────────────────────────────────────────
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -pedantic)

# ── Find pthreads ─────────────────────────────────────────────────────────────
find_package(Threads REQUIRED)

# ── Source files ──────────────────────────────────────────────────────────────
set(MFSG_SOURCES
    src/main.c
    src/parse.c
    src/parse_func.c
    src/parse_table.c
    src/mfsg.c
    src/mfsg_static_tree.c
    src/mfsg_distribution.c
    src/mfsg_manager.c
    src/mfsg_worker.c
    src/pcg_basic.c
)

# ── Executable ────────────────────────────────────────────────────────────────
add_executable(mfsg ${MFSG_SOURCES})

target_include_directories(mfsg PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(mfsg PRIVATE Threads::Threads m)

# ── Copy dist.dat next to binary so the default path works ────────────────────
configure_file(
    ${CMAKE_SOURCE_DIR}/src/dist.dat
    ${CMAKE_BINARY_DIR}/dist.dat
    COPYONLY
)
