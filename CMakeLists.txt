cmake_minimum_required(VERSION 3.21)
project(PlayApparatus LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Play Apparatus requires an MSVC Win32 (x86) build.")
endif()
enable_language(RC)

set(CEF_ROOT "" CACHE PATH "Extracted CEF 87.1.14 Windows x86 SDK")
set(CEF_RUNTIME_DIR "" CACHE PATH "Optional directory containing matching CEF runtime binaries")
set(PEPPER_FLASH_DLL "" CACHE FILEPATH "Adobe Pepper Flash 32.0.0.223 x86 DLL")

if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
    message(FATAL_ERROR "Set CEF_ROOT to the extracted CEF 87.1.14 Windows x86 SDK.")
endif()
file(STRINGS "${CEF_ROOT}/include/cef_version.h" cef_version_line REGEX "^#define CEF_VERSION ")
if(NOT cef_version_line STREQUAL "#define CEF_VERSION \"87.1.14+ga29e9a3+chromium-87.0.4280.141\"")
    message(FATAL_ERROR "CEF_ROOT must contain CEF 87.1.14+ga29e9a3+chromium-87.0.4280.141.")
endif()
if(NOT EXISTS "${PEPPER_FLASH_DLL}" OR IS_DIRECTORY "${PEPPER_FLASH_DLL}")
    message(FATAL_ERROR "Set PEPPER_FLASH_DLL to the Adobe Pepper Flash 32.0.0.223 x86 DLL.")
endif()

list(PREPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")
set(PROJECT_ARCH x86)
find_package(CEF REQUIRED)

# The SDK predates current MSVC warnings and ships only a Release import library.
list(REMOVE_ITEM CEF_COMPILER_FLAGS /WX)
add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" libcef_dll_wrapper)

add_executable(PlayApparatus WIN32
    app.ico
    app.rc
    src/app_constants.h
    src/app_resource.h
    src/browser_app.cpp
    src/browser_app.h
    src/flash_request_context_handler.cpp
    src/flash_request_context_handler.h
    src/launcher.cpp
    src/launcher.h
    src/main.cpp
    src/profile_store.cpp
    src/profile_store.h
    src/profile_window.cpp
    src/profile_window.h
    src/settings_window.cpp
    src/settings_window.h
    src/tray_icon.cpp
    src/tray_icon.h
)
target_compile_features(PlayApparatus PRIVATE cxx_std_17)
target_compile_definitions(PlayApparatus PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_include_directories(PlayApparatus PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(PlayApparatus SYSTEM PRIVATE "${CEF_ROOT}")
target_compile_options(PlayApparatus PRIVATE /W4 /EHsc)
set_property(TARGET PlayApparatus PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_options(PlayApparatus PRIVATE /LARGEADDRESSAWARE)
target_link_libraries(PlayApparatus PRIVATE libcef_dll_wrapper "${CEF_LIB_RELEASE}" ${CEF_STANDARD_LIBS} shell32)

if(USE_SANDBOX)
    target_compile_definitions(PlayApparatus PRIVATE CEF_USE_SANDBOX PSAPI_VERSION=1)
    target_link_libraries(PlayApparatus PRIVATE "${CEF_SANDBOX_LIB_RELEASE}" ${CEF_SANDBOX_STANDARD_LIBS})
endif()

if(NOT CEF_RUNTIME_DIR)
    set(CEF_RUNTIME_DIR "${CEF_BINARY_DIR_RELEASE}")
endif()
set(runtime_files ${CEF_BINARY_FILES})
list(REMOVE_ITEM runtime_files swiftshader)
list(TRANSFORM runtime_files PREPEND "${CEF_RUNTIME_DIR}/")
foreach(runtime_file IN LISTS runtime_files)
    if(NOT EXISTS "${runtime_file}")
        message(FATAL_ERROR "Missing CEF runtime file: ${runtime_file}")
    endif()
endforeach()

get_filename_component(flash_dir "${PEPPER_FLASH_DLL}" DIRECTORY)
foreach(sidecar IN ITEMS manifest.json pepper.vch)
    if(EXISTS "${flash_dir}/${sidecar}")
        list(APPEND flash_sidecars COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${flash_dir}/${sidecar}" "$<TARGET_FILE_DIR:PlayApparatus>/Flash")
    endif()
endforeach()

add_custom_target(stage_runtime
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:PlayApparatus>/Flash"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${runtime_files} "$<TARGET_FILE_DIR:PlayApparatus>"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CEF_RUNTIME_DIR}/swiftshader" "$<TARGET_FILE_DIR:PlayApparatus>/swiftshader"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CEF_RESOURCE_DIR}" "$<TARGET_FILE_DIR:PlayApparatus>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PEPPER_FLASH_DLL}" "$<TARGET_FILE_DIR:PlayApparatus>/Flash/pepflashplayer.dll"
    ${flash_sidecars}
    VERBATIM
)
add_dependencies(PlayApparatus stage_runtime)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT PlayApparatus)
