# The shared runtime of the Ultima VI engine ports, included by each game's CMakeLists.txt:
#
#   set(SDL2_TARGET ...)                 # the game finds SDL2 first
#   include(${CMAKE_CURRENT_SOURCE_DIR}/../runtime/runtime.cmake)
#   add_executable(game ... $<TARGET_OBJECTS:rt>)
#
# It defines:
#   RT_DIR        this folder
#   RT_INCLUDE    the stand-ins for Borland's headers and compat.h, which the game's C is
#                 compiled with (-include ${RT_INCLUDE}/compat.h); compat.h includes the game's
#                 own gamecompat.h, so the game's include directory must be on the path too
#   rt            an OBJECT library: the DOS arena and file system, Borland's library, the
#                 fixes' parsing, the settings and the settings screen, the SDL2 backend, the
#                 OPL emulator
#   RT_WOU_DIR    wou/, the Worlds of Ultima layer (Savage Empire and Martian Dreams only)
#   RT_WOU_C      its sources, which a game that uses it compiles into its executable with its own
#                 include path (wou/ itself, and the folder of its graphics driver's mcga.h and
#                 vgadac.h): the OSI rewrites, the timer, keyboard, mouse, DOS calls and exec,
#                 STRAX.DRV's AdLib entry, the library's EMS, PIT, file and LZW routines, --video
# The game provides `rt_game` (include/rtgame.h) and the fixes' table (sys/rtfixes.h).
set(RT_DIR ${CMAKE_CURRENT_LIST_DIR})
set(RT_INCLUDE ${RT_DIR}/include)
set(RT_WOU_DIR ${RT_DIR}/wou)
file(GLOB RT_WOU_C ${RT_WOU_DIR}/*.c)

if(NOT SDL2_TARGET)
	message(FATAL_ERROR "runtime.cmake: set SDL2_TARGET (find SDL2) before including it")
endif()

add_library(rt OBJECT
	${RT_DIR}/sys/dosmem.c
	${RT_DIR}/sys/dosfs.c
	${RT_DIR}/sys/savekeep.c
	${RT_DIR}/ui/keymap.c
	${RT_DIR}/sys/borland.c
	${RT_DIR}/sys/rtfixes.c
	${RT_DIR}/ui/settings.c
	${RT_DIR}/ui/overlay.c
	${RT_DIR}/ui/cartographer.c
	${RT_DIR}/platform/hostfs.c
	${RT_DIR}/platform/speaker.c
	${RT_DIR}/platform/sdl2/plat_sdl2.c
	${RT_DIR}/third_party/nuked-opl3/opl3.c)
target_include_directories(rt PRIVATE ${RT_DIR} ${RT_DIR}/platform)
target_compile_options(rt PRIVATE -fsigned-char -fwrapv -fno-strict-aliasing)
target_link_libraries(rt PRIVATE ${SDL2_TARGET})
if(NOT WIN32)
	target_compile_definitions(rt PRIVATE _POSIX_C_SOURCE=200809L _DEFAULT_SOURCE)
endif()
