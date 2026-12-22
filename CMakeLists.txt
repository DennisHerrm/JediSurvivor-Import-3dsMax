cmake_minimum_required(VERSION 3.20)
project(JediSurvivorImport LANGUAGES C CXX)

# ------------------------------------------------------------
#  Aufbau wie beim SWBF2/TFU2 Import: EIN Leser, zwei Ziele.
#    jsdump.exe     braucht KEIN Max-SDK  -> Gegenprobe
#    JSImport.dlu   braucht das Max-SDK   -> das Plugin
# ------------------------------------------------------------

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(MAX_VERSION "0" CACHE STRING "3ds Max Jahrgang, z.B. 2026")
set(3DSMAX_SDK_DIR "" CACHE PATH "3ds Max SDK (maxsdk-Ordner)")
option(JS_BUILD_TOOL   "jsdump.exe bauen" ON)
option(JS_BUILD_PLUGIN "Max-Plugin bauen (braucht das Max SDK)" OFF)

if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "32-Bit-Bau. Es braucht x64:  cmake -S . -B build -A x64")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
if(MSVC)
    add_compile_options(/guard:cf)
    add_link_options(/guard:cf)
    add_compile_definitions(_MSVC_STL_HARDENING=1 _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
endif()

set(JS_LESER
    src/js_io.h src/js_io.cpp
    src/js_zen.h src/js_zen.cpp
    src/js_mesh.h src/js_mesh.cpp
    src/js_anim.h src/js_anim.cpp
    src/js_misch.h src/js_misch.cpp
    src/js_figur.h src/js_figur.cpp
    src/js_katalog.h src/js_katalog.cpp
    src/js_tex.h src/js_tex.cpp
    src/js_bp.h src/js_bp.cpp
    vendor/miniz/miniz.c vendor/miniz/miniz_tinfl.c vendor/miniz/miniz_tdef.c vendor/miniz/miniz_zip.c)

# ACL 1.2.1 fuer Fallen Order (Clip-Version 4): eigene Bibliothek, sieht NUR vendor/acl12 -
# sonst faende "acl/..." die 1.3.5-Header von Survivor. Namensraum acl12 (siehe js_acl12.cpp).
add_library(jsacl12 STATIC src/js_acl12.h src/js_acl12.cpp)
target_include_directories(jsacl12 PRIVATE vendor/acl12/includes)
target_compile_definitions(jsacl12 PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
if(MSVC)
    target_compile_options(jsacl12 PRIVATE /EHsc /utf-8 /W4)
endif()

add_library(jsleser STATIC ${JS_LESER})
target_link_libraries(jsleser PUBLIC jsacl12)
target_include_directories(jsleser PUBLIC src vendor/acl/includes vendor/miniz vendor/bcdec)
target_compile_definitions(jsleser PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
if(MSVC)
    target_compile_options(jsleser PRIVATE /EHsc /utf-8 /W4)
    set_source_files_properties(vendor/miniz/miniz.c vendor/miniz/miniz_tinfl.c
        vendor/miniz/miniz_tdef.c vendor/miniz/miniz_zip.c PROPERTIES COMPILE_FLAGS "/W0")
endif()

if(JS_BUILD_TOOL)
    add_executable(jsdump tools/jsdump.cpp)
    target_link_libraries(jsdump PRIVATE jsleser)
    target_compile_definitions(jsdump PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX UNICODE _UNICODE)
    if(MSVC)
        target_compile_options(jsdump PRIVATE /EHsc /utf-8 /W4)
    endif()
    set_target_properties(jsdump PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin")
endif()

if(JS_BUILD_PLUGIN)
    if(NOT EXISTS "${3DSMAX_SDK_DIR}/include/max.h")
        message(FATAL_ERROR "3ds Max SDK nicht gefunden unter: ${3DSMAX_SDK_DIR}")
    endif()
    add_library(JSImport SHARED
        src/jsimport.h
        src/jsimport_dll.cpp
        src/jsimport_max.cpp
        src/jsimport_fenster.cpp
        src/jsimport_animfenster.cpp
        src/js_ui.h
        src/jsimport_res.h
        src/jsimport.rc
        jsimport.def)
    set_target_properties(JSImport PROPERTIES
        SUFFIX ".dlu" PREFIX "" OUTPUT_NAME "JSImport"
        RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
        LIBRARY_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/bin"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin")
    target_include_directories(JSImport PRIVATE src)
    target_include_directories(JSImport SYSTEM PRIVATE "${3DSMAX_SDK_DIR}/include")
    target_link_directories(JSImport PRIVATE "${3DSMAX_SDK_DIR}/lib/x64/Release")
    target_link_libraries(JSImport PRIVATE jsleser
        core.lib maxutil.lib bmm.lib Geom.lib mesh.lib
        Maxscrpt.lib MNMath.lib Paramblk2.lib comctl32.lib ole32.lib uuid.lib shell32.lib dwmapi.lib uxtheme.lib advapi32.lib)
    target_compile_definitions(JSImport PRIVATE
        _UNICODE UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
        MAX_JAHRGANG=${MAX_VERSION})
    if(MSVC)
        # /Zp8 ist beim Max-SDK Pflicht (Struct-Packing der SDK-Strukturen).
        target_compile_options(JSImport PRIVATE /EHsc /Zp8 /bigobj /utf-8 /Zc:__cplusplus /external:W0 /W4 /wd4100 /wd4458)
        target_link_options(JSImport PRIVATE /DEBUG /OPT:REF /OPT:ICF)
    endif()
endif()

message(STATUS "JSImport: Max ${MAX_VERSION}  Plugin=${JS_BUILD_PLUGIN}  Werkzeug=${JS_BUILD_TOOL}")
