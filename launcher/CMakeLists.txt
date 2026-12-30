cmake_minimum_required(VERSION 3.24)
project(nyrace_launcher C RC)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# NYRaceRevived.exe: asks the language and the display mode, then starts NYR.exe from its own folder.
# The icon is the game's (tools/icon.py takes it from NYR.exe); the release is built with USE_GAME_ICON=OFF.
option(USE_GAME_ICON "Use the game's icon, if build/nyrace.ico is there" ON)
add_executable(launcher WIN32 launcher.c launcher.rc launcher.manifest)
if(USE_GAME_ICON AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/build/nyrace.ico)
  target_compile_definitions(launcher PRIVATE GAME_ICON)
endif()
set_target_properties(launcher PROPERTIES OUTPUT_NAME NYRaceRevived)
target_compile_definitions(launcher PRIVATE UNICODE _UNICODE)
target_compile_options(launcher PRIVATE /W3 /utf-8)
target_link_libraries(launcher PRIVATE shell32 user32)
