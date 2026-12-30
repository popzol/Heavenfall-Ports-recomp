# libheavenfall.so: the patch set's applier (../c, exported from Heavenfall's repository) with this folder's layer and its
# JNI, built by Gradle's externalNativeBuild for arm64-v8a. The shared C is built as the host tests build it (C99,
# -Wall -Wextra); the layer and the JNI add -Werror.
cmake_minimum_required(VERSION 3.22.1)
project(heavenfall C CXX)

set(HF_SHARED "${CMAKE_CURRENT_LIST_DIR}/../c")

set(HF_APPLIER
    ${HF_SHARED}/sha256.c
    ${HF_SHARED}/romfs.c
    ${HF_SHARED}/ncch.c
    ${HF_SHARED}/dump.c
    ${HF_SHARED}/blz.c
    ${HF_SHARED}/patchset.c)

# The vendored deflate (miniz) is compiled with its own warnings off, as the tests compile it.
set_source_files_properties(${HF_SHARED}/zlib_mini.c PROPERTIES COMPILE_FLAGS "-w")
set_source_files_properties(${HF_APPLIER} PROPERTIES COMPILE_FLAGS "-std=c99 -Wall -Wextra")
set_source_files_properties(hf_core.c hf_jni.c PROPERTIES COMPILE_FLAGS "-std=gnu99 -Wall -Wextra -Werror")

# The player's own songs: the kernel (the same bytes as the PC's program only with these flags: no joined product and sum,
# no fast math), its file layer and its JNI.
set(HF_SONG
    ${HF_SHARED}/song.c
    ${HF_SHARED}/song_adpcm.c
    ${HF_SHARED}/song_fft.c
    ${HF_SHARED}/song_loop.c
    ${HF_SHARED}/song_resample.c)
set_source_files_properties(${HF_SONG} PROPERTIES COMPILE_FLAGS
    "-std=c11 -Wall -Wextra -ffp-contract=off -fno-fast-math -fno-math-errno")
set_source_files_properties(hf_song_file.c hf_song_jni.c PROPERTIES COMPILE_FLAGS "-std=gnu11 -Wall -Wextra -Werror")

add_library(heavenfall SHARED save.cpp hf_core.c hf_jni.c ${HF_APPLIER} ${HF_SHARED}/zlib_mini.c
    hf_song_file.c hf_song_jni.c ${HF_SONG})
target_compile_features(heavenfall PRIVATE cxx_std_20)
target_include_directories(heavenfall PRIVATE ${HF_SHARED} ${CMAKE_CURRENT_LIST_DIR})
target_compile_options(heavenfall PRIVATE -O2 -fvisibility=hidden)
target_link_libraries(heavenfall PRIVATE m)

# 16 KB pages: every load segment aligned to 16384 (Android 15's devices with a 16 KB page size load only such libraries)
target_link_options(heavenfall PRIVATE -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384)
