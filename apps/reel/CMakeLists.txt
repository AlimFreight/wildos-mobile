cmake_minimum_required(VERSION 3.24)
project(wild-reel VERSION 1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core)
qt_standard_project_setup(REQUIRES 6.8)

include(${CMAKE_CURRENT_SOURCE_DIR}/../shared/media/media.cmake)

wild_media_app(wild-reel WildReel
    SOURCES src/main.cpp
    QML_FILES
        qml/Main.qml qml/HomePage.qml qml/FeedView.qml qml/SearchView.qml qml/LibraryView.qml
        qml/VideoCard.qml qml/WatchView.qml qml/ChannelPage.qml qml/PlaylistPage.qml
        qml/LocalPlaylistPage.qml qml/SubscriptionsPage.qml qml/HistoryPage.qml
        qml/DownloadsPage.qml qml/SettingsPage.qml qml/Captions.qml)
