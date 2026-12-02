cmake_minimum_required(VERSION 3.20)
project(waku-ctl-manager VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
include(CTest)

# --- Dependencies via FetchContent ---
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.8
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(nlohmann_json glfw imgui stb)

# --- ImGui library target ---
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC glfw)

# --- Core library (models, protocol, state, serial monitor, platform) ---
set(WAKU_CORE_SOURCES
    src/protocol.cpp
    src/serial_monitor.cpp
    src/platform/prefs.cpp
)

if(WIN32)
    list(APPEND WAKU_CORE_SOURCES
        src/platform/serial_windows.cpp
        src/platform/registry_windows.cpp
        src/platform/single_instance_windows.cpp
        src/platform/tray_windows.cpp
        src/platform/file_dialog_windows.cpp
    )
else()
    list(APPEND WAKU_CORE_SOURCES
        src/platform/serial_linux.cpp
        src/platform/registry_linux.cpp
        src/platform/single_instance_linux.cpp
        src/platform/tray_linux.cpp
        src/platform/file_dialog_linux.cpp
    )
endif()

add_library(waku_core STATIC ${WAKU_CORE_SOURCES})
target_include_directories(waku_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${stb_SOURCE_DIR}
)
target_link_libraries(waku_core PUBLIC nlohmann_json::nlohmann_json)

if(WIN32)
    target_link_libraries(waku_core PUBLIC setupapi advapi32 shell32 comdlg32)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(waku_core PUBLIC Threads::Threads)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(GIO QUIET gio-2.0)
        if(GIO_FOUND)
            target_compile_definitions(waku_core PUBLIC WAKU_HAS_GIO=1)
            target_include_directories(waku_core PUBLIC ${GIO_INCLUDE_DIRS})
            target_link_libraries(waku_core PUBLIC ${GIO_LIBRARIES})
        endif()
    endif()
endif()

# --- Main GUI Application ---
set(WAKU_UI_SOURCES
    src/main.cpp
    src/ui/ui_main.cpp
    src/ui/tab_home.cpp
    src/ui/tab_curves.cpp
    src/ui/tab_rgb.cpp
    src/ui/tab_settings.cpp
)

if(WIN32)
    list(APPEND WAKU_UI_SOURCES assets/app.rc)
    add_executable(waku-ctl-manager WIN32 ${WAKU_UI_SOURCES})
    target_link_libraries(waku-ctl-manager PRIVATE waku_core imgui_lib opengl32)
    if(MSVC)
        target_link_options(waku-ctl-manager PRIVATE /ENTRY:mainCRTStartup)
    endif()
else()
    add_executable(waku-ctl-manager ${WAKU_UI_SOURCES})
    find_package(OpenGL REQUIRED)
    target_link_libraries(waku-ctl-manager PRIVATE waku_core imgui_lib OpenGL::GL)
endif()

# --- Unit Tests ---
if(BUILD_TESTING)
    add_executable(waku_ctl_tests tests/test_protocol.cpp)
    target_link_libraries(waku_ctl_tests PRIVATE waku_core)
    add_test(NAME waku_ctl_tests COMMAND waku_ctl_tests)
endif()

# --- Install & CPack Packaging (.deb / .rpm) ---
install(TARGETS waku-ctl-manager RUNTIME DESTINATION bin)

if(UNIX AND NOT APPLE)
    install(FILES assets/com.kennyslabs.wakuctl.desktop
            DESTINATION share/applications)
    install(FILES assets/tray.png
            DESTINATION share/icons/hicolor/256x256/apps
            RENAME com.kennyslabs.wakuctl.png)
endif()

set(CPACK_PACKAGE_NAME "waku-ctl-manager")
set(CPACK_PACKAGE_VENDOR "Kenny's Labs")
set(CPACK_PACKAGE_CONTACT "Kenny's Labs <noreply@kennyslabs.com>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "WaKu Controller USB CDC Daemon & Manager")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
include(CPack)
