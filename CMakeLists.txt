cmake_minimum_required(VERSION 3.21)

project(ffmedia-toolbox
    VERSION 1.0.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    # Passing /utf-8 switches cl.exe's /showIncludes output from the host ANSI
    # codepage (e.g. GBK on Chinese Windows) to UTF-8, which mismatches the
    # prefix CMake probed before /utf-8 was added. Re-probe cl.exe WITH /utf-8
    # so Ninja gets the exact UTF-8 byte prefix on ANY locale (English, Chinese,
    # Japanese, etc.) without hardcoding a single language.
    set(_showincludes_probe_dir "${CMAKE_BINARY_DIR}/CMakeFiles/showincludes_probe")
    file(MAKE_DIRECTORY "${_showincludes_probe_dir}")
    file(WRITE "${_showincludes_probe_dir}/probe_hdr.h" "")
    file(WRITE "${_showincludes_probe_dir}/probe_src.cpp" "#include \"probe_hdr.h\"\n")
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" /nologo /utf-8 /showIncludes /c
            "${_showincludes_probe_dir}/probe_src.cpp"
            "/Fo${_showincludes_probe_dir}/probe_src.obj"
        WORKING_DIRECTORY "${_showincludes_probe_dir}"
        OUTPUT_VARIABLE _showincludes_out
        ENCODING UTF-8
        ERROR_QUIET
    )
    if(_showincludes_out MATCHES "([^\r\n]+)[A-Za-z]:[/\\\\][^\r\n]*probe_hdr\\.h")
        set(CMAKE_CXX_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_1}")
        set(CMAKE_CL_SHOWINCLUDES_PREFIX "${CMAKE_MATCH_1}")
    endif()
endif()

if(NOT DEFINED CMAKE_PREFIX_PATH)
    if(DEFINED ENV{Qt6_DIR})
        set(CMAKE_PREFIX_PATH "$ENV{Qt6_DIR}")
    elseif(DEFINED ENV{QT_DIR})
        set(CMAKE_PREFIX_PATH "$ENV{QT_DIR}")
    elseif(EXISTS "C:/Qt/6.12.0/msvc2022_64")
        set(CMAKE_PREFIX_PATH "C:/Qt/6.12.0/msvc2022_64")
    elseif(EXISTS "C:/Qt/6.11.1/msvc2022_64")
        set(CMAKE_PREFIX_PATH "C:/Qt/6.11.1/msvc2022_64")
    endif()
endif()

find_package(QT NAMES Qt6 REQUIRED COMPONENTS Widgets)
find_package(Qt6 REQUIRED COMPONENTS
    Concurrent
    Multimedia
    MultimediaWidgets
    Test
    Widgets
    WidgetsPrivate
    LinguistTools
)

add_subdirectory(ElaWidgetTools)

set(FFMEDIA_CORE_SOURCES
    src/app/RecentFiles.h
    src/app/RecentFiles.cpp
    src/conversion/RemuxPolicy.h
    src/conversion/RemuxPolicy.cpp
    src/output/OutputEstimate.h
    src/output/OutputEstimate.cpp
    src/ffmpeg/FFmpegLocator.h
    src/ffmpeg/FFmpegLocator.cpp
    src/ffmpeg/FFmpegCapabilities.h
    src/ffmpeg/FFmpegCapabilities.cpp
    src/ffmpeg/FFmpegCommand.h
    src/ffmpeg/FFmpegCommandBuilder.h
    src/ffmpeg/FFmpegCommandBuilder.cpp
    src/ffmpeg/FFmpegProcess.h
    src/ffmpeg/FFmpegProcess.cpp
    src/media/MediaFile.h
    src/media/MediaProbeService.h
    src/media/MediaProbeService.cpp
    src/media/CorruptedVideoScanner.h
    src/media/CorruptedVideoScanner.cpp
    src/media/PlayerNavigationHelper.h
    src/media/PlayerNavigationHelper.cpp
    src/repair/UntruncLocator.h
    src/repair/UntruncLocator.cpp
    src/repair/UntruncProcess.h
    src/repair/UntruncProcess.cpp
    src/repair/MediaSalvageEngine.h
    src/repair/MediaSalvageEngine.cpp
    src/jobs/Job.h
    src/jobs/Job.cpp
    src/jobs/JobListModel.h
    src/jobs/JobListModel.cpp
    src/jobs/JobQueue.h
    src/jobs/JobQueue.cpp
    src/i18n/LanguageManager.h
    src/i18n/LanguageManager.cpp
    src/i18n/TrId.h
    src/output/OutputNaming.h
    src/output/OutputNaming.cpp
    src/presets/PresetManager.h
    src/presets/PresetManager.cpp
    src/pipeline/BatchPipeline.h
    src/pipeline/BatchPipeline.cpp
    src/pipeline/PipelineManager.h
    src/pipeline/PipelineManager.cpp
    src/quality/VideoQualityEvaluator.h
    src/quality/VideoQualityEvaluator.cpp
    src/cut/SmartCutEngine.h
    src/cut/SmartCutEngine.cpp
    src/cut/CutExportBuilder.h
    src/cut/CutExportBuilder.cpp
    src/filters/MediaFilterStudio.h
    src/filters/MediaFilterStudio.cpp
    src/batch/BatchExportMatrix.h
    src/batch/BatchExportMatrix.cpp
    src/batch/FolderWatcherService.h
    src/batch/FolderWatcherService.cpp
    src/subtitles/SubtitleEngine.h
    src/subtitles/SubtitleEngine.cpp
    src/subtitles/WhisperPipeline.h
    src/subtitles/WhisperPipeline.cpp
    src/compositor/MultiTrackCompositor.h
    src/compositor/MultiTrackCompositor.cpp
    src/animation/AnimatedImageEngine.h
    src/animation/AnimatedImageEngine.cpp
    src/audio/AudioTagEngine.h
    src/audio/AudioTagEngine.cpp
    src/magick/MagickLocator.h
    src/magick/MagickLocator.cpp
    src/magick/MagickCommandBuilder.h
    src/magick/MagickCommandBuilder.cpp
    src/synergy/MediaSynergyBuilder.h
    src/synergy/MediaSynergyBuilder.cpp
)

set(APP_SOURCES
    src/main.cpp
    src/app/MainWindow.h
    src/app/MainWindow.cpp
    src/app/widgets/DamageTimelineSlider.h
    src/app/widgets/DamageTimelineSlider.cpp
    src/app/widgets/VideoPlayerWidget.h
    src/app/widgets/VideoPlayerWidget.cpp
    src/app/pages/HomePage.h
    src/app/pages/HomePage.cpp
    src/app/pages/ConvertPage.h
    src/app/pages/ConvertPage.cpp
    src/app/pages/convert/ConvertSourceCard.h
    src/app/pages/convert/ConvertSourceCard.cpp
    src/app/pages/convert/ConvertCodecCard.h
    src/app/pages/convert/ConvertCodecCard.cpp
    src/app/pages/convert/ConvertAdvancedCard.h
    src/app/pages/convert/ConvertAdvancedCard.cpp
    src/app/pages/convert/ConvertPreviewCard.h
    src/app/pages/convert/ConvertPreviewCard.cpp
    src/app/pages/ImagePage.h
    src/app/pages/ImagePage.cpp
    src/app/pages/image/ImageConvertTab.h
    src/app/pages/image/ImageConvertTab.cpp
    src/app/pages/image/ImageBatchTab.h
    src/app/pages/image/ImageBatchTab.cpp
    src/app/pages/image/ImageEffectsTab.h
    src/app/pages/image/ImageEffectsTab.cpp
    src/app/pages/image/ImageToolsTab.h
    src/app/pages/image/ImageToolsTab.cpp
    src/app/pages/JoinPage.h
    src/app/pages/JoinPage.cpp
    src/app/pages/SynergyPage.h
    src/app/pages/SynergyPage.cpp
    src/app/pages/BatchPage.h
    src/app/pages/BatchPage.cpp
    src/app/pages/batch/BatchFileListCard.h
    src/app/pages/batch/BatchFileListCard.cpp
    src/app/pages/batch/BatchOptionsCard.h
    src/app/pages/batch/BatchOptionsCard.cpp
    src/app/pages/batch/BatchPipelineCard.h
    src/app/pages/batch/BatchPipelineCard.cpp
    src/app/pages/batch/BatchMatrixCard.h
    src/app/pages/batch/BatchMatrixCard.cpp
    src/app/pages/QueuePage.h
    src/app/pages/QueuePage.cpp
    src/app/pages/RepairPage.h
    src/app/pages/RepairPage.cpp
    src/app/pages/repair/RepairTabBase.h
    src/app/pages/repair/RepairTabBase.cpp
    src/app/pages/repair/SalvageRepairTab.h
    src/app/pages/repair/SalvageRepairTab.cpp
    src/app/pages/repair/ScanRepairTab.h
    src/app/pages/repair/ScanRepairTab.cpp
    src/app/pages/repair/UntruncRepairTab.h
    src/app/pages/repair/UntruncRepairTab.cpp
    src/app/pages/SettingsPage.h
    src/app/pages/SettingsPage.cpp
    src/app/pages/VideoPage.h
    src/app/pages/VideoPage.cpp
    src/app/pages/video/VideoTabBase.h
    src/app/pages/video/VideoTabBase.cpp
    src/app/pages/video/VideoClipTab.h
    src/app/pages/video/VideoClipTab.cpp
    src/app/pages/video/VideoAudioTab.h
    src/app/pages/video/VideoAudioTab.cpp
    src/app/pages/video/VideoEffectsTab.h
    src/app/pages/video/VideoEffectsTab.cpp
    src/app/pages/video/VideoFramesTab.h
    src/app/pages/video/VideoFramesTab.cpp
    src/app/pages/AudioPage.h
    src/app/pages/AudioPage.cpp
    src/app/dialogs/ABCompareDialog.h
    src/app/dialogs/ABCompareDialog.cpp
    src/app/dialogs/VideoQualityDialog.h
    src/app/dialogs/VideoQualityDialog.cpp
    src/app/dialogs/LosslessCutDialog.h
    src/app/dialogs/LosslessCutDialog.cpp
    src/app/dialogs/FilterStudioDialog.h
    src/app/dialogs/FilterStudioDialog.cpp
    src/app/dialogs/SubtitleStudioDialog.h
    src/app/dialogs/SubtitleStudioDialog.cpp
    src/app/dialogs/PipCompositorDialog.h
    src/app/dialogs/PipCompositorDialog.cpp
    src/app/dialogs/GifStudioDialog.h
    src/app/dialogs/GifStudioDialog.cpp
    src/app/dialogs/AudioTagStudioDialog.h
    src/app/dialogs/AudioTagStudioDialog.cpp
)

set(TS_FILES
    i18n/ffmedia_en.ts
    i18n/ffmedia_zh_CN.ts
)

add_library(ffmedia-core STATIC ${FFMEDIA_CORE_SOURCES})

target_include_directories(ffmedia-core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(ffmedia-core PUBLIC
    Qt6::Concurrent
    Qt6::Multimedia
    Qt6::MultimediaWidgets
    Qt6::Widgets
)

qt_add_executable(ffmedia-toolbox WIN32
    ${APP_SOURCES}
)

qt_add_translations(ffmedia-toolbox
    TS_FILES ${TS_FILES}
    TS_OUTPUT_DIRECTORY i18n
    LUPDATE_OPTIONS -no-obsolete
    LRELEASE_OPTIONS -idbased
)

target_link_libraries(ffmedia-toolbox PRIVATE
    ffmedia-core
    Ela::WidgetTools
)

set(_qt6_bin_dir "")
set(_qt6_plugins_dir "")
if(TARGET Qt6::qmake)
    get_target_property(_qt6_qmake_location Qt6::qmake IMPORTED_LOCATION)
    if(_qt6_qmake_location)
        get_filename_component(_qt6_bin_dir "${_qt6_qmake_location}" DIRECTORY)
        get_filename_component(_qt6_root_dir "${_qt6_bin_dir}" DIRECTORY)
        if(EXISTS "${_qt6_root_dir}/plugins")
            set(_qt6_plugins_dir "${_qt6_root_dir}/plugins")
        endif()
    endif()
endif()

if(WIN32)
    set(_windeployqt_hints "")
    if(_qt6_bin_dir)
        list(APPEND _windeployqt_hints "${_qt6_bin_dir}")
    endif()
    if(Qt6_DIR)
        list(APPEND _windeployqt_hints "${Qt6_DIR}/../../../bin")
    endif()
    if(Qt6_ROOT)
        list(APPEND _windeployqt_hints "${Qt6_ROOT}/bin")
    endif()
    find_program(WINDEPLOYQT_EXECUTABLE
        NAMES windeployqt windeployqt.exe
        HINTS ${_windeployqt_hints}
    )
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET ffmedia-toolbox POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                --no-translations
                --no-opengl-sw
                --no-compiler-runtime
                "$<TARGET_FILE:ffmedia-toolbox>"
            COMMENT "Deploying Qt runtime..."
        )
    elseif(TARGET Qt6::windeployqt)
        add_custom_command(TARGET ffmedia-toolbox POST_BUILD
            COMMAND "$<TARGET_FILE:Qt6::windeployqt>"
                --no-translations
                --no-opengl-sw
                --no-compiler-runtime
                "$<TARGET_FILE:ffmedia-toolbox>"
            COMMENT "Deploying Qt runtime..."
        )
    else()
        message(WARNING "windeployqt not found; Qt runtime DLLs will not be deployed automatically.")
    endif()
endif()

add_custom_command(TARGET ffmedia-toolbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:ElaWidgetTools>"
        "$<TARGET_FILE_DIR:ffmedia-toolbox>"
    COMMENT "Deploying ElaWidgetTools..."
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Others/untrunc/untrunc_x64")
    add_custom_command(TARGET ffmedia-toolbox POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/Others/untrunc/untrunc_x64"
            "$<TARGET_FILE_DIR:ffmedia-toolbox>/untrunc_x64"
        COMMENT "Deploying untrunc..."
    )
else()
    message(STATUS "Others/untrunc/untrunc_x64 not found; clean build will continue without bundled untrunc.")
endif()

enable_testing()

foreach(test_name IN ITEMS FFmpegCommandBuilder FFmpegProcess JobListModel OutputEstimate OutputNaming Parsers RecentFiles RemuxPolicy Job JobQueue PresetManager BatchPipeline UntruncProcess CorruptedVideoScanner VideoQualityEvaluator SmartCutEngine CutExport MediaFilterStudio BatchProcessing SubtitleEngine MultiTrackCompositor AnimatedImageEngine PlayerNavigation AudioTagEngine MediaSalvageEngine MagickEngine MediaSynergy)
    add_executable(tst_${test_name} tests/tst_${test_name}.cpp)
    target_link_libraries(tst_${test_name} PRIVATE ffmedia-core Qt6::Test)
    add_test(NAME ${test_name} COMMAND tst_${test_name})
    add_custom_command(TARGET tst_${test_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt6::Test>"
            "$<TARGET_FILE:Qt6::Concurrent>"
            "$<TARGET_FILE_DIR:tst_${test_name}>"
        COMMENT "Deploying Qt runtime for tst_${test_name}...")
    if(WIN32)
        if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.22")
            set(_test_env_mods "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
            if(_qt6_plugins_dir)
                list(APPEND _test_env_mods "QT_PLUGIN_PATH=set:${_qt6_plugins_dir}")
            endif()
            set_tests_properties(${test_name} PROPERTIES
                ENVIRONMENT_MODIFICATION "${_test_env_mods}"
            )
        else()
            string(REPLACE ";" "\\;" _escaped_env_path "$ENV{PATH}")
            set(_test_env "PATH=$<TARGET_FILE_DIR:Qt6::Core>\\;${_escaped_env_path}")
            if(_qt6_plugins_dir)
                list(APPEND _test_env "QT_PLUGIN_PATH=${_qt6_plugins_dir}")
            endif()
            set_tests_properties(${test_name} PROPERTIES
                ENVIRONMENT "${_test_env}"
            )
        endif()
    endif()
endforeach()
