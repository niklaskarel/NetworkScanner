cmake_minimum_required(VERSION 3.24)
project(NetworkScanner LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)   # std::expected
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Input: Qt path
set(QT_ROOT "" CACHE PATH "Qt path")
if(QT_ROOT)
    list(PREPEND CMAKE_PREFIX_PATH "${QT_ROOT}")
endif()

# Input: output path for the programs
set(OUTPUT_DIR "${CMAKE_BINARY_DIR}" CACHE PATH "Output path")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${OUTPUT_DIR}")

# Input: find memory errors while the program runs
option(SANITIZE "Build with the address sanitizer" OFF)
if(SANITIZE)
    if(MSVC)
        # The address sanitizer does not work with these two debug features
        string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
        add_link_options(/INCREMENTAL:NO)
        add_compile_options(/fsanitize=address)
    else()
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Widgets)
qt_standard_project_setup()

# ---- scanner_core: network part, no GUI ----

set(CORE_HEADERS
    include/core/BlockingQueue.h
    include/core/CounterCalculator.h
    include/core/InterfaceWalk.h
    include/core/Logger.h
    include/core/QueueThread.h
    include/core/RequestResult.h
    include/core/RequestTracker.h
    include/core/ScanController.h
    include/core/Types.h
    include/net/IPinger.h
    include/net/SnmpClient.h
    include/net/SnmpCodec.h
)

set(CORE_SOURCES
    src/core/CounterCalculator.cpp
    src/core/InterfaceWalk.cpp
    src/core/Logger.cpp
    src/core/RequestTracker.cpp
    src/core/ScanController.cpp
    src/net/SnmpClient.cpp
    src/net/SnmpCodec.cpp
)

if(WIN32)
    list(APPEND CORE_HEADERS include/net/WindowsPinger.h)
    list(APPEND CORE_SOURCES src/net/WindowsPinger.cpp)
else()
    list(APPEND CORE_HEADERS include/net/LinuxPinger.h)
    list(APPEND CORE_SOURCES src/net/LinuxPinger.cpp)
endif()

add_library(scanner_core STATIC ${CORE_HEADERS} ${CORE_SOURCES})
target_include_directories(scanner_core PUBLIC include/core include/net)
target_link_libraries(scanner_core PUBLIC Qt6::Core Qt6::Network)
if(WIN32)
    target_link_libraries(scanner_core PRIVATE iphlpapi ws2_32)
endif()

# ---- scanner_app: window ----

set(APP_HEADERS
    include/ui/DeviceTableModel.h
    include/ui/MainWindow.h
)

set(APP_SOURCES
    src/main.cpp
    src/ui/DeviceTableModel.cpp
    src/ui/MainWindow.cpp
)

if(WIN32)
    list(APPEND APP_SOURCES resources/scanner.rc)   # icon of the .exe
endif()

qt_add_executable(scanner_app ${APP_HEADERS} ${APP_SOURCES})
qt_add_resources(scanner_app app_icon PREFIX "/" BASE resources
    FILES resources/scanner.png)                    # icon of the window
target_include_directories(scanner_app PRIVATE include/ui)
target_link_libraries(scanner_app PRIVATE scanner_core Qt6::Widgets)
set_target_properties(scanner_app PROPERTIES WIN32_EXECUTABLE ON)
if(WIN32)
    # Copies the Qt DLLs next to the program
    add_custom_command(TARGET scanner_app POST_BUILD
        COMMAND Qt6::windeployqt --no-translations "$<TARGET_FILE:scanner_app>")
endif()

# ---- scanner_tests: GoogleTest ----

include(FetchContent)
FetchContent_Declare(googletest
    URL https://codeload.github.com/google/googletest/tar.gz/refs/tags/v1.16.0
    URL_HASH SHA256=78c676fc63881529bf97bf9d45948d905a66833fbfa5318ea2cd7478cb98f399
    DOWNLOAD_EXTRACT_TIMESTAMP OFF
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)   # same C++ runtime as Qt
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

set(TEST_HEADERS
    tests/QtPrinters.h
)

set(TEST_SOURCES
    tests/CounterCalculatorTest.cpp
    tests/InterfaceWalkTest.cpp
    tests/LoggerTest.cpp
    tests/RequestTrackerTest.cpp
    tests/SnmpCodecTest.cpp
)

enable_testing()
add_executable(scanner_tests ${TEST_HEADERS} ${TEST_SOURCES})
target_link_libraries(scanner_tests PRIVATE scanner_core GTest::gtest_main)
if(WIN32)
    add_dependencies(scanner_tests scanner_app)      # its build copies the Qt DLLs
endif()

include(GoogleTest)
gtest_discover_tests(scanner_tests DISCOVERY_MODE PRE_TEST)
