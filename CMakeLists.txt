cmake_minimum_required(VERSION 3.16)
project(VanguardWing VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(VW_SOURCES
    src/main.cpp
    src/gl_loader.cpp
    src/image_io.cpp
    src/meshes.cpp
    src/renderer.cpp
    src/font_hud.cpp
    src/campaign.cpp
    src/sim.cpp
    src/audio.cpp
    src/tests.cpp
)

if(WIN32)
    list(APPEND VW_SOURCES src/platform_win32.cpp)
    add_executable(VanguardWing WIN32 ${VW_SOURCES})
    target_compile_definitions(VanguardWing PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    if(MSVC)
        # Statically link CRT (/MT) so VanguardWing.exe needs zero runtime DLLs!
        set_property(TARGET VanguardWing PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(VanguardWing PRIVATE /W3 /O2 /permissive- /EHsc)
        target_link_options(VanguardWing PRIVATE /ENTRY:mainCRTStartup /SUBSYSTEM:WINDOWS)
    else()
        target_compile_options(VanguardWing PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
        target_link_options(VanguardWing PRIVATE -static -static-libgcc -static-libstdc++ -mwindows)
    endif()
    target_link_libraries(VanguardWing PRIVATE opengl32 gdi32 user32 winmm)
else()
    list(APPEND VW_SOURCES src/platform_linux.cpp)
    add_executable(VanguardWing ${VW_SOURCES})
    target_compile_options(VanguardWing PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
    find_package(OpenGL REQUIRED)
    find_package(X11 REQUIRED)
    find_package(Threads REQUIRED)
    target_link_libraries(VanguardWing PRIVATE OpenGL::GL X11::X11 Threads::Threads m)
endif()
