cmake_minimum_required(VERSION 3.24)
project(wild-browser VERSION 0.1.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick Sql DBus WebEngineCore WebEngineQuick Positioning)
find_package(Corrosion REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)

# Brave's adblock-rust behind Angelfish's cxx bridge, built at build time
# into a static library inside the app. Cargo.lock pins every crate.
corrosion_import_crate(MANIFEST_PATH ${CMAKE_CURRENT_SOURCE_DIR}/rs/Cargo.toml LOCKED)
set(cxxbridge_dir ${CMAKE_BINARY_DIR}/cargo/build/${Rust_CARGO_TARGET}/cxxbridge/wild-browser-adblock/src)

# The Wild OS filter channel: where updated lists come from and the Ed25519
# key their index must be signed with. Without a key the app keeps the lists
# it was built with and says it cannot update them.
set(WILD_FILTER_KEY "${CMAKE_CURRENT_SOURCE_DIR}/../../build/keys/filters.pub" CACHE FILEPATH "Filter channel public key (PEM)")
set(WILD_FILTER_CHANNEL "http://10.0.2.2:8791/filters/" CACHE STRING "Filter channel URL (development: the emulator host)")
set(filter_key_bytes "")
if(EXISTS "${WILD_FILTER_KEY}")
    execute_process(COMMAND openssl pkey -pubin -in "${WILD_FILTER_KEY}" -outform DER -out "${CMAKE_BINARY_DIR}/filters.der"
                    RESULT_VARIABLE key_rc)
    if(key_rc EQUAL 0)
        file(READ "${CMAKE_BINARY_DIR}/filters.der" der HEX)
        string(LENGTH "${der}" der_len)
        math(EXPR raw_start "${der_len} - 64")
        string(SUBSTRING "${der}" ${raw_start} 64 raw)
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," filter_key_bytes "${raw}")
    endif()
endif()
if(filter_key_bytes STREQUAL "")
    message(WARNING "No filter channel key at ${WILD_FILTER_KEY}; this build cannot update its filter lists")
    set(filter_channel_url "")
    set(filter_key_bytes "0")
else()
    set(filter_channel_url "${WILD_FILTER_CHANNEL}")
endif()
configure_file(src/filterkey.h.in ${CMAKE_BINARY_DIR}/filterkey.h @ONLY)

qt_add_executable(wild-browser
    src/main.cpp
    src/downloads.cpp
    src/filterlists.cpp
    src/profile.cpp
    src/settings.cpp
    src/shield.cpp
    src/storage.cpp
    src/tabsmodel.cpp
    src/web.cpp
)
target_compile_definitions(wild-browser PRIVATE BROWSER_VERSION="${PROJECT_VERSION}")
qt_add_qml_module(wild-browser
    URI WildBrowser
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/AddressBar.qml
        qml/LetterTile.qml
        qml/NewTabPage.qml
        qml/Toolbar.qml
        qml/BrowserPage.qml
        qml/DownloadsPage.qml
        qml/FilePickerSheet.qml
        qml/FindBar.qml
        qml/SheetFrame.qml
        qml/LibraryPage.qml
        qml/MenuSheet.qml
        qml/PermissionFlow.qml
        qml/SettingsPage.qml
        qml/ShieldSheet.qml
        qml/Suggestions.qml
        qml/TabCard.qml
        qml/TabsPage.qml
        qml/WebView.qml
    RESOURCES
        src/privacy.js
        migrations/init.sql
)
# The script and migration are read as :/privacy.js and :/migrations/init.sql.
qt_add_resources(wild-browser browser_data PREFIX "/" BASE src FILES src/privacy.js)
qt_add_resources(wild-browser browser_sql PREFIX "/" FILES migrations/init.sql)

target_include_directories(wild-browser PRIVATE ${CMAKE_BINARY_DIR} ${cxxbridge_dir} src)
target_link_libraries(wild-browser PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::Sql Qt6::DBus
    Qt6::WebEngineCore Qt6::WebEngineQuick
    wild_browser_adblock)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-browser RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(DIRECTORY filters/ DESTINATION share/filters)

if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(test-engine tests/test_engine.cpp src/settings.cpp src/shield.cpp src/web.cpp)
    target_include_directories(test-engine PRIVATE ${cxxbridge_dir} src)
    target_compile_definitions(test-engine PRIVATE FILTERS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/filters")
    target_link_libraries(test-engine PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Network Qt6::Test
                          Qt6::WebEngineCore wild_browser_adblock)
    add_test(NAME engine COMMAND test-engine)
endif()

install(DIRECTORY LICENSES/ DESTINATION share/licenses)
install(FILES README.md DESTINATION share/licenses)

# Website location through the broker (position/brokerposition.cpp). Qt finds
# it in lib/plugins, which main.cpp adds to the library path.
add_library(wildbroker MODULE position/brokerposition.cpp)
target_link_libraries(wildbroker PRIVATE Qt6::Core Qt6::Network Qt6::Positioning)
install(TARGETS wildbroker LIBRARY DESTINATION lib/plugins/position)
