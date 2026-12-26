# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# PicoDrive for the badge, as an ESP-IDF component.
#
# The core is the unchanged submodule picodrive/ (irixxxx/picodrive), built
# with its plain C parts: FAME/C for the 68000, CZ80 for the Z80, no
# assembly, no recompiler. sources.txt has the file list, which the host test
# (tools/host/build.sh) reads too; defines.txt has the same defines as below
# in the shell's spelling. port/ is the glue: the platform functions the core
# asks for, and load, frame, pad, battery RAM and state behind pd_core.h.
#
# The Sega CD and 32X files are in the build because the core does not link
# without them (its NO_32X switch no longer compiles); the port refuses those
# media in pd_core_load().
set(PD ${CMAKE_CURRENT_LIST_DIR}/picodrive)
if(NOT EXISTS ${PD}/pico/pico.c)
    message(FATAL_ERROR "The PicoDrive submodule is missing. Run: git submodule update --init --recursive")
endif()
if(NOT EXISTS ${PD}/pico/sound/emu2413/emu2413.c)
    message(FATAL_ERROR "PicoDrive's emu2413 submodule is missing. Run: git submodule update --init --recursive")
endif()

# PD_MD=0 (make MD=0): no 68000 core, Master System and Game Gear only.
file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/sources.txt core_list)
set(core_srcs "")
set(port_srcs port/pd_core.c port/pd_stubs.c port/pd_fm.c port/pd_fm1.c)
foreach(f ${core_list})
    if(DEFINED PD_MD AND NOT PD_MD AND f STREQUAL "cpu/fame/famec.c")
        list(APPEND port_srcs port/pd_no68k.c)
    else()
        list(APPEND core_srcs ${PD}/${f})
    endif()
endforeach()

idf_component_register(
    SRCS ${core_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS ${PD} ${PD}/zlib
    PRIV_REQUIRES esp_timer log heap
    LDFRAGMENTS linker.lf
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    EMU_F68K _USE_CZ80 HAVE_ZLIB NDEBUG REVISION="ea492ccd")

if(DEFINED PD_MD AND NOT PD_MD)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PD_NO_68K=1)
endif()

# The core is old C and has its own idea of warnings.
set_property(SOURCE ${core_srcs} port/pd_fm1.c APPEND PROPERTY COMPILE_OPTIONS "-w;-O2;-fno-strict-aliasing")

# port/pd_core.c times the parts of a frame through these, and sends the
# YM2612's work to the other core (wraps.txt, one
# name a line).
file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/wraps.txt wrap_list)
set(wrap_flags "")
foreach(w ${wrap_list})
    list(APPEND wrap_flags "-Wl,--wrap=${w}")
endforeach()
target_link_libraries(${COMPONENT_LIB} INTERFACE ${wrap_flags})
