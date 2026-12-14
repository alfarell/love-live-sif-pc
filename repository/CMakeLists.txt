cmake_minimum_required(VERSION 3.28)
project(sif_port LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
set(FETCHCONTENT_QUIET ON)
# same pin as pt-pc (cmake/Dependencies.cmake:12); static so the port is one executable
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.4.16 GIT_SHALLOW TRUE)
# same pin and options as pt-pc (cmake/Dependencies.cmake:14-18); cmp\0zlib archives
set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zlib GIT_REPOSITORY https://github.com/madler/zlib.git GIT_TAG v1.3.2 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(sdl3 zlib)

# LZMA SDK decoder (public domain, see THIRD_PARTY.md); cmp\0lzma archives
add_library(lzmadec STATIC third_party/lzma/LzmaDec.c)
target_include_directories(lzmadec PUBLIC third_party/lzma)

# GLSL -> SPIR-V as C word lists (glslc -mfmt=c), included by the renderer
find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin" "C:/VulkanSDK/1.4.363.0/Bin" REQUIRED)
set(SHADER_OUT ${CMAKE_BINARY_DIR}/shaders)
set(SHADER_INCS)
foreach(shader blit.vert blit.frag shape.frag mesh.vert mesh.frag ui.frag)
  add_custom_command(OUTPUT ${SHADER_OUT}/${shader}.inc
    COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT}
    COMMAND ${GLSLC} -mfmt=c -O -o ${SHADER_OUT}/${shader}.inc ${CMAKE_SOURCE_DIR}/shaders/${shader}
    DEPENDS ${CMAKE_SOURCE_DIR}/shaders/${shader} VERBATIM)
  list(APPEND SHADER_INCS ${SHADER_OUT}/${shader}.inc)
endforeach()

# vgmstream clHCA (ISC, see THIRD_PARTY.md); built as-is, so upstream warnings are not ours to fix
add_library(clhca STATIC third_party/clhca/clhca.c)
target_include_directories(clhca PUBLIC third_party/clhca)
if(MSVC)
  target_compile_options(clhca PRIVATE /W0)
endif()

# stb_truetype (public domain / MIT, see THIRD_PARTY.md): UI font rasterizer; upstream warnings are not ours to fix
add_library(stb_truetype STATIC src/engine/ui/stb_truetype_impl.c)
target_include_directories(stb_truetype PUBLIC third_party/stb)
if(MSVC)
  target_compile_options(stb_truetype PRIVATE /W0)
endif()
# stb_image (public domain / MIT, see THIRD_PARTY.md): JPEG only, from memory (the NPC profile cards' pictures)
add_library(stb_image STATIC src/engine/formats/stb_image_impl.c)
target_include_directories(stb_image PUBLIC third_party/stb)
if(MSVC)
  target_compile_options(stb_image PRIVATE /W0)
endif()

# pl_mpeg (MIT, see THIRD_PARTY.md): MPEG-1 video decoder for the game's USM movies; upstream warnings are not ours
add_library(pl_mpeg STATIC src/engine/video/pl_mpeg_impl.c)
target_include_directories(pl_mpeg PUBLIC third_party/pl_mpeg PRIVATE src)
if(MSVC)
  target_compile_options(pl_mpeg PRIVATE /W0)
endif()

add_library(sif_engine STATIC
  src/engine/audio/audio_output.cpp
  src/engine/audio/cri_utf.cpp
  src/engine/audio/cue_sheet.cpp
  src/engine/audio/decode.cpp
  src/engine/audio/sound_bank.cpp
  src/engine/core/log.cpp
  src/engine/core/crash_report.cpp
  src/engine/core/parallel_for.cpp
  src/engine/formats/blbn.cpp
  src/engine/formats/bmar.cpp
  src/engine/formats/bscm.cpp
  src/engine/formats/dyns.cpp
  src/engine/formats/efx.cpp
  src/engine/formats/btx.cpp
  src/engine/formats/jpeg.cpp
  src/engine/formats/png.cpp
  src/engine/formats/fad.cpp
  src/engine/fs/pac.cpp
  src/engine/fs/vfs.cpp
  src/engine/platform/os.cpp
  src/engine/platform/settings.cpp
  src/engine/render/renderer.cpp
  src/engine/render/scene_model.cpp
  src/engine/render/back_mesh.cpp
  src/engine/render/dynamics.cpp
  src/engine/render/leg_mesh.cpp
  src/engine/render/tie_mesh.cpp
  src/engine/ui/ui_screen.cpp
  src/engine/ui/ui_text.cpp
  src/engine/video/movie.cpp
  ${SHADER_INCS})
target_include_directories(sif_engine PUBLIC src PRIVATE ${SHADER_OUT})
target_link_libraries(sif_engine PUBLIC SDL3::SDL3-static zlibstatic lzmadec clhca stb_truetype stb_image pl_mpeg)
target_compile_definitions(sif_engine PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
if(WIN32)
  target_link_libraries(sif_engine PUBLIC dbghelp)
endif()
if(MSVC)
  target_compile_options(sif_engine PRIVATE /W3 /utf-8 /EHsc)
endif()

# SIF game rules (live play), kept apart from the generic engine
add_library(sif_game STATIC
  src/game/card/card.cpp
  src/game/costume/costume.cpp
  src/game/dlc/dlc.cpp
  src/game/event/event.cpp
  src/game/friendship/friendship.cpp
  src/game/live/chart.cpp
  src/game/live/effect.cpp
  src/game/live/face.cpp
  src/game/live/judge.cpp
  src/game/live/song.cpp
  src/game/medley/medley.cpp
  src/game/member/member.cpp
  src/game/mission/mission.cpp
  src/game/profile/profile.cpp
  src/game/save/save.cpp
  src/game/talk/talk.cpp
  src/game/tips/tips.cpp
  src/game/text/messages.cpp)
target_link_libraries(sif_game PUBLIC sif_engine)
if(MSVC)
  target_compile_options(sif_game PRIVATE /W3 /utf-8 /EHsc)
endif()

add_executable(sif WIN32 src/app/main.cpp src/app/member_popup.cpp src/app/menu_sound.cpp src/app/event_screen.cpp src/app/collection_screen.cpp src/app/costume_screen.cpp src/app/first_run.cpp src/app/first_start.cpp src/app/input.cpp src/app/live_intro.cpp src/app/navigator.cpp src/app/live_screen.cpp src/app/medley_live.cpp src/app/medley_screen.cpp src/app/popup.cpp src/app/route.cpp src/app/mission_screen.cpp src/app/options_screen.cpp src/app/profile_card.cpp src/app/profile_edit.cpp src/app/profile_screen.cpp src/app/result_screen.cpp src/app/skill_screen.cpp src/app/song_select.cpp src/app/sort_popup.cpp src/app/title_screen.cpp src/app/top_menu.cpp src/app/ui_viewer.cpp)
target_link_libraries(sif PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_log_test tests/unit/log_test.cpp)
target_link_libraries(sif_log_test PRIVATE sif_engine)

add_executable(sif_vfs_test tests/unit/vfs_test.cpp)
target_link_libraries(sif_vfs_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_vfs_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_bmar_test tests/unit/bmar_test.cpp)
target_link_libraries(sif_bmar_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_bmar_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_live_test tests/unit/live_test.cpp)
target_link_libraries(sif_live_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_live_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_costume_test tests/unit/costume_test.cpp)
target_link_libraries(sif_costume_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_costume_test PRIVATE /utf-8 /EHsc)
endif()
add_executable(sif_card_test tests/unit/card_test.cpp)
target_link_libraries(sif_card_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_card_test PRIVATE /utf-8 /EHsc)
endif()
add_executable(sif_profile_test tests/unit/profile_test.cpp)
target_link_libraries(sif_profile_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_profile_test PRIVATE /utf-8 /EHsc)
endif()
add_executable(sif_dlc_test tests/unit/dlc_test.cpp)
target_link_libraries(sif_dlc_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_dlc_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_mission_test tests/unit/mission_test.cpp)
target_link_libraries(sif_mission_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_mission_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_medley_test tests/unit/medley_test.cpp)
target_link_libraries(sif_medley_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_medley_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_talk_test tests/unit/talk_test.cpp)
target_link_libraries(sif_talk_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_talk_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_friendship_test tests/unit/friendship_test.cpp)
target_link_libraries(sif_friendship_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_friendship_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_member_test tests/unit/member_test.cpp)
target_link_libraries(sif_member_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_member_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_message_test tests/unit/message_test.cpp)
target_link_libraries(sif_message_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_message_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_save_test tests/unit/save_test.cpp)
target_link_libraries(sif_save_test PRIVATE sif_game)
if(MSVC)
  target_compile_options(sif_save_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_fad_test tests/unit/fad_test.cpp)
target_link_libraries(sif_fad_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_fad_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_input_test tests/unit/input_test.cpp src/app/input.cpp src/app/menu_sound.cpp src/app/route.cpp)
target_link_libraries(sif_input_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_input_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_audio_test tests/unit/audio_test.cpp)
target_link_libraries(sif_audio_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_audio_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_first_run_test tests/unit/first_run_test.cpp src/app/first_run.cpp)
target_link_libraries(sif_first_run_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_first_run_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_route_test tests/unit/route_test.cpp src/app/route.cpp)
target_link_libraries(sif_route_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_route_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(sif_video_test tests/unit/video_test.cpp)
target_link_libraries(sif_video_test PRIVATE sif_engine)
if(MSVC)
  target_compile_options(sif_video_test PRIVATE /utf-8 /EHsc)
endif()

if(WIN32)
  # judgement-timing probe: WASAPI loopback sync + scripted key presses (M4 timing parity)
  add_executable(sif_sweep src/tools/sweep.cpp)
  target_link_libraries(sif_sweep PRIVATE sif_game ole32 winmm)
  if(MSVC)
    target_compile_options(sif_sweep PRIVATE /W3 /utf-8 /EHsc)
  endif()
endif()

add_executable(sif_hca2wav src/tools/hca2wav.cpp)
target_link_libraries(sif_hca2wav PRIVATE clhca)
if(MSVC)
  target_compile_options(sif_hca2wav PRIVATE /W3 /utf-8 /EHsc)
endif()
