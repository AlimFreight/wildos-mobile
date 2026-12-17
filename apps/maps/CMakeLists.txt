cmake_minimum_required(VERSION 3.24)
project(wild-maps VERSION 0.5 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick Multimedia DBus)
qt_standard_project_setup(REQUIRES 6.8)

# The CoMaps engine, built once by core/build-core.sh (see README.md).
set(WILD_MAPS_CORE "$ENV{WILD_MAPS_CORE}" CACHE PATH "CoMaps checkout built by core/build-core.sh")
if(NOT EXISTS "${WILD_MAPS_CORE}/wild-core.cmake")
    message(FATAL_ERROR "Set WILD_MAPS_CORE to a CoMaps checkout built by apps/maps/core/build-core.sh")
endif()
include("${WILD_MAPS_CORE}/wild-core.cmake")

# Development only: the simulated position for testing directions without
# GPS (src/devlocation.h). Release bundles turn it off.
option(WILD_MAPS_DEV_LOCATION "Build the development-only simulated location" ON)

qt_add_executable(wild-maps
    src/main.cpp
    src/glframes.cpp
    src/mapview.cpp
    src/maps.cpp
    src/speech.cpp
    src/devlocation.cpp
)
qt_add_qml_module(wild-maps
    URI WildMaps
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/MapScreen.qml
        qml/SearchSheet.qml
        qml/PlaceCard.qml
        qml/PlaceAction.qml
        qml/MapIcons.js
        qml/RouteSheet.qml
        qml/NavigationBanner.qml
        qml/MapButton.qml
        qml/SavedPage.qml
        qml/OfflineMapsPage.qml
        qml/RegionsPage.qml
        qml/AboutPage.qml
        qml/TurnIcon.qml
)
target_include_directories(wild-maps PRIVATE src ${WILD_MAPS_CORE_INCLUDES} ${WILD_MAPS_ESPEAK_INCLUDE})
target_compile_definitions(wild-maps PRIVATE ${WILD_MAPS_CORE_DEFINES})
if(WILD_MAPS_DEV_LOCATION)
    target_compile_definitions(wild-maps PRIVATE WILD_MAPS_DEV_LOCATION)
endif()
target_link_libraries(wild-maps PRIVATE
    Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Multimedia Qt6::DBus
    -Wl,--start-group ${WILD_MAPS_CORE_LIBS} ${WILD_MAPS_ESPEAK_LIBS} -Wl,--end-group
    GLESv2 EGL harfbuzz
)
# The engine's libraries hold link-time-optimisation code only (CoMaps
# builds them that way), so the final link optimises the engine and the app
# together, on four jobs so a shared build machine stays usable. Keep the
# binary from exporting the engine's symbols.
target_link_options(wild-maps PRIVATE -flto=4 -O3 -Wl,--gc-sections -Wl,--exclude-libs,ALL)

# Installed under the bundle's files/ (see tools/wild-app-repo).
install(TARGETS wild-maps RUNTIME DESTINATION bin)
install(FILES icon.svg DESTINATION share)
install(FILES LICENSE NOTICE DESTINATION share/licenses)
install(FILES "${WILD_MAPS_CORE}/LICENSE" DESTINATION share/licenses RENAME CoMaps-LICENSE)
install(FILES "${WILD_MAPS_CORE}/NOTICE" DESTINATION share/licenses RENAME CoMaps-NOTICE)

# The parts of CoMaps' data the app reads: the dark map styles, symbols,
# fonts, the catalogue of regions with their borders, search categories and
# the spoken direction phrases. Map files themselves are downloaded.
set(DATA "${WILD_MAPS_CORE_DATA}")
install(FILES
    "${DATA}/categories.txt"
    "${DATA}/categories_brands.txt"
    "${DATA}/classificator.txt"
    "${DATA}/colors.txt"
    "${DATA}/copyright.html"
    "${DATA}/countries.txt"
    "${DATA}/countries_meta.txt"
    "${DATA}/drules_proto_default_dark.bin"
    "${DATA}/drules_proto_vehicle_dark.bin"
    "${DATA}/drules_proto_walking_dark.bin"
    "${DATA}/drules_proto_cycling_dark.bin"
    "${DATA}/drules_proto_driving_dark.bin"
    "${DATA}/editor.config"
    "${DATA}/packed_polygons.bin"
    "${DATA}/patterns.txt"
    "${DATA}/subtypes.csv"
    "${DATA}/transit_colors.txt"
    "${DATA}/types.txt"
    "${DATA}/mapcss-mapping.csv"
    "${DATA}/welcome.html"
    DESTINATION share/data)
install(DIRECTORY "${DATA}/countries-strings" "${DATA}/sound-strings" "${DATA}/fonts"
    DESTINATION share/data PATTERN "default.json" EXCLUDE)
# Upstream's default names are a link to the English ones; bundles may not
# hold links, so the file itself goes in.
install(FILES "${DATA}/countries-strings/en.json/localize.json"
    DESTINATION share/data/countries-strings/default.json)
install(DIRECTORY "${DATA}/symbols" DESTINATION share/data
    PATTERN "light" EXCLUDE PATTERN "*.svg" EXCLUDE)
# eSpeak NG's data, with the dictionaries only for the languages CoMaps has
# spoken directions in (data/sound-strings); the rest would be 10 MB unused.
if(WILD_MAPS_ESPEAK_DATA)
    install(DIRECTORY "${WILD_MAPS_ESPEAK_DATA}" DESTINATION share PATTERN "*_dict" EXCLUDE)
    foreach(lang ar be bg ca cs da de el en es et eu fa fi fr gl hi hr hu id it ja ko lo lt lv mk mr
                 nb no nl pl pt ro ru sk sr sv sw ta th tr uk vi cmn yue)
        if(EXISTS "${WILD_MAPS_ESPEAK_DATA}/${lang}_dict")
            install(FILES "${WILD_MAPS_ESPEAK_DATA}/${lang}_dict" DESTINATION share/espeak-ng-data)
        endif()
    endforeach()
endif()
