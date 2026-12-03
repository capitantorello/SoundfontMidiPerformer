cmake_minimum_required(VERSION 3.16)
project(SoundfontMidiPerformer VERSION 1.0.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Windows 7 SP1: niente API MinCore, solo kernel32/user32/gdi32 classici.
add_compile_definitions(_WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
                        NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)

# MSVC interpreta i sorgenti UTF-8 come codepage ANSI locale senza questa opzione:
# era la causa dei caratteri corrotti nelle etichette dell'interfaccia.
if(MSVC)
    add_compile_options(/utf-8)
endif()

option(SINT_BUILD_TESTS "Costruisci i test del core" ON)

find_package(Qt5 5.15 REQUIRED COMPONENTS Core Gui Widgets)
find_package(FluidSynth CONFIG REQUIRED)
find_package(RtAudio CONFIG REQUIRED)
find_package(rtmidi CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

# QtPdf 5.15 non espone un pacchetto CMake nell'installazione aqt:
# header prelevati dalla stessa serie 5.15.x, DLL Qt5Pdf.dll inclusa nel Qt installato.
get_filename_component(_qt_root "${Qt5Core_DIR}/../../.." ABSOLUTE)
find_library(SINT_QT5PDF_LIBRARY NAMES Qt5Pdf Qt5Pdfd
             HINTS "${_qt_root}/lib" REQUIRED)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/QtPdf/QtPdf/qpdfdocument.h")
    message(FATAL_ERROR "Header QtPdf mancanti in third_party/QtPdf/QtPdf")
endif()

set(SINT_CORE_SOURCES
    src/core/Types.cpp
    src/core/Types.h
    src/core/Zip.cpp
    src/core/Zip.h
    src/core/Library.cpp
    src/core/Library.h
    src/core/Pack.cpp
    src/core/Pack.h
    src/core/MidiFile.cpp
    src/core/MidiFile.h
    src/core/MidiImport.cpp
    src/core/MidiImport.h
    src/core/KaraokeTimeline.cpp
    src/core/KaraokeTimeline.h
    src/core/ChordTranspose.cpp
    src/core/ChordTranspose.h
)

set(SINT_AUDIO_SOURCES
    src/audio/MpscQueue.h
    src/audio/SpscQueue.h
    src/audio/AudioEngine.cpp
    src/audio/AudioEngine.h
)

set(SINT_UI_SOURCES
    src/ui/MidiNames.cpp
    src/ui/MidiNames.h
    src/ui/ScorePane.cpp
    src/ui/ScorePane.h
    src/ui/TracksPane.cpp
    src/ui/TracksPane.h
    src/ui/ControlsPane.cpp
    src/ui/ControlsPane.h
    src/ui/KaraokePlayerPane.cpp
    src/ui/KaraokePlayerPane.h
    src/ui/SettingsPane.cpp
    src/ui/SettingsPane.h
    src/ui/MainWindow.cpp
    src/ui/MainWindow.h
)

set(SINT_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/resources/soundfontmidiperformer.ico")
if(NOT EXISTS "${SINT_ICON_FILE}")
    message(FATAL_ERROR "Icona mancante: ${SINT_ICON_FILE}")
endif()
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/app.rc.in"
               "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)

# L'applicazione vera: viene poi incorporata nel bundle a file unico.
add_executable(soundfontmidiperformer_core WIN32
    src/main.cpp
    ${SINT_CORE_SOURCES}
    ${SINT_AUDIO_SOURCES}
    ${SINT_UI_SOURCES}
    "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
)
set_target_properties(soundfontmidiperformer_core PROPERTIES OUTPUT_NAME "SoundfontMidiPerformer_Core")

target_include_directories(soundfontmidiperformer_core PRIVATE
    src
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/QtPdf"
)

target_link_libraries(soundfontmidiperformer_core PRIVATE
    Qt5::Core
    Qt5::Gui
    Qt5::Widgets
    "${SINT_QT5PDF_LIBRARY}"
    FluidSynth::libfluidsynth
    RtAudio::rtaudio
    RtMidi::rtmidi
    ZLIB::ZLIB
)

# Distribuzione: copia le DLL dei pacchetti vcpkg accanto all'eseguibile.
if(WIN32)
    file(GLOB _sint_vcpkg_dlls "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin/*.dll")
    foreach(_dll IN LISTS _sint_vcpkg_dlls)
        add_custom_command(TARGET soundfontmidiperformer_core POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_dll}" "$<TARGET_FILE_DIR:soundfontmidiperformer_core>"
            COMMENT "Copia DLL: ${_dll}")
    endforeach()
    find_program(SINT_WINDEPLOYQT windeployqt HINTS "${_qt_root}/bin")
    if(SINT_WINDEPLOYQT)
        add_custom_command(TARGET soundfontmidiperformer_core POST_BUILD
            COMMAND "${SINT_WINDEPLOYQT}" --no-translations --no-compiler-runtime
                    "$<TARGET_FILE:soundfontmidiperformer_core>"
            COMMENT "Distribuzione dipendenze Qt")
    endif()
endif()

# ---------------------------------------------------------------------------
# Sorgente corrispondente (GPLv3): archivio incluso nel bundle insieme al
# binario, così chi riceve SoundfontMidiPerformer riceve anche il sorgente del programma.
# Le dipendenze non modificate restano quelle upstream (vedi README).
find_program(SINT_POWERSHELL NAMES powershell pwsh REQUIRED)
set(SINT_SOURCE_ZIP "${CMAKE_CURRENT_BINARY_DIR}/SoundfontMidiPerformer-src.zip")
set(SINT_SOURCE_ZIP_INPUTS
    "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
foreach(_dir src tests cmake docs resources tools third_party/QtPdf assets)
    file(GLOB_RECURSE _zip_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${_dir}/*")
    list(APPEND SINT_SOURCE_ZIP_INPUTS ${_zip_files})
endforeach()
list(FILTER SINT_SOURCE_ZIP_INPUTS EXCLUDE REGEX "[\\\\/]soundfonts[\\\\/]")
add_custom_command(
    OUTPUT "${SINT_SOURCE_ZIP}"
    COMMAND "${SINT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MakeSourceZip.ps1"
            -Output "${SINT_SOURCE_ZIP}"
    DEPENDS ${SINT_SOURCE_ZIP_INPUTS} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MakeSourceZip.ps1"
    COMMENT "Creazione archivio sorgente SoundfontMidiPerformer (GPLv3)"
    VERBATIM
)
add_custom_target(sint_source_zip DEPENDS "${SINT_SOURCE_ZIP}")

# ---------------------------------------------------------------------------
# Bundle a file unico: un launchpad Win32 incorpora come risorsa binaria
# l'applicazione, le DLL e cinque SoundFont GM di diverse dimensioni.
# A ogni avvio estrae tutto in %LOCALAPPDATA%\SoundfontMidiPerformer\App (solo se cambiato)
# e avvia SoundfontMidiPerformer_Core.exe.
# ---------------------------------------------------------------------------
if(WIN32)
    set(SINT_SOUNDFONT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/soundfonts")
    file(GLOB SINT_SOUNDFONT_FILES "${SINT_SOUNDFONT_DIR}/*.sf2" "${SINT_SOUNDFONT_DIR}/*.sf3")
    if(NOT SINT_SOUNDFONT_FILES)
        message(FATAL_ERROR "SoundFont mancanti in ${SINT_SOUNDFONT_DIR}")
    endif()

    set(SINT_PAYLOAD "${CMAKE_CURRENT_BINARY_DIR}/payload.bin")
    find_program(SINT_POWERSHELL NAMES powershell pwsh REQUIRED)
    add_custom_command(
        OUTPUT "${SINT_PAYLOAD}"
        COMMAND "${SINT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MakePayload.ps1"
                -Stage "$<TARGET_FILE_DIR:soundfontmidiperformer_core>"
                -Payload "${SINT_PAYLOAD}"
                -SoundFontDir "${SINT_SOUNDFONT_DIR}"
                -LicenseDir "${CMAKE_CURRENT_SOURCE_DIR}/assets"
                -ProjectLicense "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
                -SourceZip "${SINT_SOURCE_ZIP}"
        DEPENDS soundfontmidiperformer_core ${SINT_SOUNDFONT_FILES} "${SINT_SOURCE_ZIP}"
                "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
                "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MakePayload.ps1"
        COMMENT "Creazione payload del bundle SoundfontMidiPerformer"
        VERBATIM
    )

    add_custom_target(sint_payload DEPENDS "${SINT_PAYLOAD}")
    add_dependencies(sint_payload sint_source_zip)

    set(SINT_PAYLOAD_FILE "${SINT_PAYLOAD}")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/payload.rc.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/payload.rc" @ONLY)

    add_executable(soundfontmidiperformer WIN32
        src/launcher/main.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/payload.rc"
    )
    set_target_properties(soundfontmidiperformer PROPERTIES OUTPUT_NAME "SoundfontMidiPerformer")
    add_dependencies(soundfontmidiperformer soundfontmidiperformer_core sint_payload)
    target_link_libraries(soundfontmidiperformer PRIVATE kernel32 user32 shell32)
endif()

if(SINT_BUILD_TESTS)
    enable_testing()
    add_executable(test_core tests/test_core.cpp ${SINT_CORE_SOURCES})
    target_include_directories(test_core PRIVATE src)
    target_link_libraries(test_core PRIVATE Qt5::Core ZLIB::ZLIB)
    add_test(NAME core COMMAND test_core)

    # Guardia: WASAPI presente e backend ASIO definitivamente assente.
    add_executable(test_audio_apis tests/test_audio_apis.cpp)
    target_link_libraries(test_audio_apis PRIVATE RtAudio::rtaudio)
    if(WIN32)
        add_custom_command(TARGET test_audio_apis POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin/rtaudio.dll"
                    "$<TARGET_FILE_DIR:test_audio_apis>"
            COMMENT "Copia rtaudio.dll per il test dei backend audio")
    endif()
    add_test(NAME audio_apis COMMAND test_audio_apis)

    add_executable(test_midi tests/test_midi.cpp)
    target_include_directories(test_midi PRIVATE src)
    add_test(NAME midi COMMAND test_midi)
endif()
