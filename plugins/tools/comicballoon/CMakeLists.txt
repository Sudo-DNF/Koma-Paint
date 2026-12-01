set(kritacomicballoon_SOURCES
    KomaComicBalloonPlugin.cpp
    KomaBalloonTool.cpp
)
kis_add_library(kritacomicballoon MODULE ${kritacomicballoon_SOURCES})
target_link_libraries(kritacomicballoon kritaui)
install(TARGETS kritacomicballoon DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES comicballoon.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
