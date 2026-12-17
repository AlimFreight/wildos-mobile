cmake_minimum_required(VERSION 3.24)
project(wild-encore VERSION 1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.8)

include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/media/media.cmake)

wild_media_app(wild-encore WildEncore
    SOURCES src/main.cpp
    QML_FILES
        qml/Main.qml qml/HomePage.qml qml/ListenView.qml qml/SearchView.qml qml/LibraryView.qml
        qml/Shelf.qml qml/TrackRow.qml qml/MiniPlayer.qml qml/NowPlaying.qml qml/TrackActions.qml
        qml/AlbumPage.qml qml/ArtistPage.qml qml/MusicPlaylistPage.qml qml/TrackListPage.qml
        qml/CollectionPage.qml qml/SettingsPage.qml)
