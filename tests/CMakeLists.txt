add_executable(ReaperLooperTests
    SmokeTests.cpp
    engine/LaunchQuantizerTests.cpp
    engine/LoopSegmenterTests.cpp
    engine/MidiOutputMergerTests.cpp
    engine/PerformanceRecorderTests.cpp
    model/MidiClipTests.cpp
    model/MidiFileImportTests.cpp
    model/AudioClipTests.cpp
    session/TrackTests.cpp
    session/SessionTests.cpp
    session/PluginStateTests.cpp
    reaper/TransportBridgeTests.cpp
    reaper/TrackRegistryTests.cpp
    reaper/TrackRouterTests.cpp
    reaper/ReaperCellSyncTests.cpp
    reaper/PerformanceWriterTests.cpp
    controller/LaunchpadProfileTests.cpp
    controller/GridViewportTests.cpp
    plugin/UiEventQueueTests.cpp
    plugin/ClipEditCommitQueueTests.cpp
)

target_include_directories(ReaperLooperTests PRIVATE ${CMAKE_SOURCE_DIR}/source)

target_link_libraries(ReaperLooperTests
    PRIVATE
        ReaperLooperCore
        ReaperLooperReaperAdapter
        Catch2::Catch2WithMain
)

catch_discover_tests(ReaperLooperTests)
