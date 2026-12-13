# The web (Emscripten) build, included by app/CMakeLists.txt inside
# if(EMSCRIPTEN). Adapted from Vortex Tracker 3's app/web/VortexWeb.cmake.
#
#   source ~/emsdk/emsdk_env.sh
#   emcmake cmake -G Ninja -B build-web -DCMAKE_BUILD_TYPE=Release \
#       -DCMAKE_PREFIX_PATH=<Slint built for wasm32-unknown-emscripten>
#   cmake --build build-web   -> build-web/app/MED.html + .js + .wasm
#
# Serve the files from any static web server (python3 -m http.server): no
# special headers are needed. Single-threaded (no pthreads, so no
# COOP/COEP), no ASYNCIFY: main hands the frame to emscripten_set_main_loop.
# WebGL 2 is OpenGL ES 3.0 and the page's canvas is the window. The page is
# web/shell.html; its script, web/med_pre.js, mounts the persistent
# IndexedDB folder (/med) before main, resumes the audio and asks for Web
# MIDI on the first user gesture (src/platform/Web.h).

set(MED_WEB_DIR ${CMAKE_CURRENT_LIST_DIR})

set(MED_WEB_EXPORTS
    _main _malloc _free
    _med_web_open_file _med_web_picked_file _med_web_song_path _med_web_midi_ready
    _rtmidi_onMidiMessageProc)      # RtMidi's Web MIDI input calls it through ccall
list(JOIN MED_WEB_EXPORTS "," _med_web_exports)

set(MED_WEB_RUNTIME
    FS IDBFS ENV ccall cwrap HEAPF32 HEAPU8 UTF8ToString stringToUTF8 lengthBytesUTF8
    addRunDependency removeRunDependency)
list(JOIN MED_WEB_RUNTIME "," _med_web_runtime)

target_link_options(MED PRIVATE
    -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=128MB -sSTACK_SIZE=4MB
    -sFORCE_FILESYSTEM=1 -lidbfs.js
    -sENVIRONMENT=web
    "-sEXPORTED_FUNCTIONS=${_med_web_exports}"
    "-sEXPORTED_RUNTIME_METHODS=${_med_web_runtime}"
    --shell-file ${MED_WEB_DIR}/shell.html
    --pre-js ${MED_WEB_DIR}/med_pre.js)
set_property(TARGET MED APPEND PROPERTY LINK_DEPENDS
    ${MED_WEB_DIR}/shell.html ${MED_WEB_DIR}/med_pre.js)
set_target_properties(MED PROPERTIES SUFFIX ".html")
# the tab's icon beside the page (shell.html also embeds it)
add_custom_command(TARGET MED POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MED_WEB_DIR}/favicon.ico $<TARGET_FILE_DIR:MED>/favicon.ico
    # MED's help, opened in a new tab (served beside the page)
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_CURRENT_SOURCE_DIR}/data/help $<TARGET_FILE_DIR:MED>/help
    VERBATIM)
