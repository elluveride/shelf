# Activity Monitor (IDEA.md: CPU, Memory, Energy, Disk, Network tabs; process table with inspect / quit / force quit;
# GPU history window). Qt Widgets over /proc. Layout lives in src/: proc_metrics.h + format.h (pure, tested),
# sampler (all /proc reads) with appindex (whose process is it), gpuclients and power, processmodel (table models), processcontrol (signals),
# theme + chrome + tableview + summarypanel + appicons (drawing), dialogs (alerts, inspector), cpuwindows, dockicon, mainwindow (menus).
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(KF6WindowSystem 6.0 QUIET)   # window shadow for the frameless window (optional)

# metrics.activityMonitor in design/tokens.json -> am_metrics.h (colours come from shelf_tokens.h, color.activityMonitor)
set(_tokens_json ${CMAKE_SOURCE_DIR}/design/tokens.json)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_tokens_json})
file(READ ${_tokens_json} _tokens)
string(JSON _count LENGTH "${_tokens}" metrics activityMonitor)
math(EXPR _last "${_count} - 1")
set(_metric_lines "")
foreach(_i RANGE ${_last})
    string(JSON _key MEMBER "${_tokens}" metrics activityMonitor ${_i})
    string(JSON _type TYPE "${_tokens}" metrics activityMonitor ${_key})
    if(_type STREQUAL "NUMBER")
        string(JSON _value GET "${_tokens}" metrics activityMonitor ${_key})
        string(APPEND _metric_lines "inline constexpr double ${_key} = ${_value};\n")
    endif()
endforeach()
string(JSON _font GET "${_tokens}" typography familyText)
string(JSON _font_family GET "${_tokens}" typography family)
string(JSON _font_fallback GET "${_tokens}" typography fallback family)
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/am_metrics.h CONTENT
"// Generated from design/tokens.json (metrics.activityMonitor, typography) by apps/activity-monitor/CMakeLists.txt.
#pragma once
namespace am::metrics {
${_metric_lines}inline constexpr const char *fontText = \"${_font}\";
inline constexpr const char *fontFamily = \"${_font_family}\";
inline constexpr const char *fontFallback = \"${_font_fallback}\";
} // namespace am::metrics
")

add_library(activity-monitor-core STATIC
    src/proc_metrics.h src/format.h
    src/appindex.h src/appindex.cpp
    src/gpumemory.h src/gpumemory.cpp
    src/gpuclients.h src/gpuclients.cpp
    src/power.h src/power.cpp
    src/openfiles.h src/openfiles.cpp
    src/samplereport.h src/samplereport.cpp src/samplewindow.h src/samplewindow.cpp
    ${CMAKE_SOURCE_DIR}/apps/common/safesave.h ${CMAKE_SOURCE_DIR}/apps/common/safesave.cpp
    src/sampler.h src/sampler.cpp
    src/processmodel.h src/processmodel.cpp
    src/processcontrol.h src/processcontrol.cpp
    src/theme.h src/theme.cpp
    src/appicons.h src/appicons.cpp
    src/chrome.h src/chrome.cpp
    src/summarypanel.h src/summarypanel.cpp
    src/dialogs.h src/dialogs.cpp
    src/cpuwindows.h src/cpuwindows.cpp
    src/dockicon.h src/dockicon.cpp src/dockmenu.h src/dockmenu.cpp
    src/ontop.h src/ontop.cpp
    src/mainwindow.h src/mainwindow.cpp
    src/tableview.h src/tableview.cpp
    src/windowshadow.h src/windowshadow.cpp
)
add_dependencies(activity-monitor-core shelf_tokens)
# src before shelfwidgets' folders: both have a theme.h and a windowshadow.h. shell/backend: hardware.h (batteries) only
target_include_directories(activity-monitor-core PUBLIC src ${SHELF_GEN_DIR}/cpp ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_include_directories(activity-monitor-core PRIVATE ${CMAKE_SOURCE_DIR}/shell/backend ${CMAKE_SOURCE_DIR}/apps/common)
target_link_libraries(activity-monitor-core PUBLIC Qt6::Widgets Qt6::DBus shelfwidgets ${CMAKE_DL_LIBS})
if(KF6WindowSystem_FOUND)
    target_link_libraries(activity-monitor-core PRIVATE KF6::WindowSystem)
    target_compile_definitions(activity-monitor-core PRIVATE AM_HAVE_KWINDOWSYSTEM)
endif()

qt_add_executable(shelf-activity-monitor src/main.cpp)
target_link_libraries(shelf-activity-monitor PRIVATE activity-monitor-core)

install(TARGETS shelf-activity-monitor ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES org.shelf.activitymonitor.desktop DESTINATION ${KDE_INSTALL_APPDIR})

if(BUILD_TESTING)
    add_executable(activity-monitor-proc-test tests/proc_metrics_test.cpp)
    target_link_libraries(activity-monitor-proc-test PRIVATE Qt6::Core)
    target_include_directories(activity-monitor-proc-test PRIVATE src)
    target_compile_options(activity-monitor-proc-test PRIVATE -UNDEBUG)   # assert()-based: keep it live in RelWithDebInfo (makepkg check)
    add_test(NAME activity-monitor-proc-fixtures COMMAND activity-monitor-proc-test)

    find_package(Qt6 REQUIRED COMPONENTS Test Network)
    add_executable(tst_activitymonitor tests/tst_activitymonitor.cpp)
    target_link_libraries(tst_activitymonitor PRIVATE activity-monitor-core Qt6::Test Qt6::Network)
    add_library(fake-nvml MODULE tests/fake-nvml.cpp)   # stands in for NVIDIA's library
    set_target_properties(fake-nvml PROPERTIES PREFIX "" AUTOMOC OFF CXX_VISIBILITY_PRESET default)
    add_dependencies(tst_activitymonitor fake-nvml)
    target_compile_definitions(tst_activitymonitor PRIVATE FAKE_NVML="$<TARGET_FILE:fake-nvml>")
    add_test(NAME activity-monitor-ui COMMAND tst_activitymonitor)
    set_tests_properties(activity-monitor-ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
