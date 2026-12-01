set(kritacomiclines_SOURCES
    KomaComicLinesPlugin.cpp
    KomaEffectLinesTool.cpp
)
kis_add_library(kritacomiclines MODULE ${kritacomiclines_SOURCES})
target_link_libraries(kritacomiclines kritaui)
install(TARGETS kritacomiclines DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES comiclines.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
