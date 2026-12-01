set(kritacomicframe_SOURCES
    KomaComicFramePlugin.cpp
    KomaFrameTool.cpp
)
kis_add_library(kritacomicframe MODULE ${kritacomicframe_SOURCES})
target_link_libraries(kritacomicframe kritaui)
install(TARGETS kritacomicframe DESTINATION ${KRITA_PLUGIN_INSTALL_DIR})
install(FILES comicframe.action DESTINATION ${KDE_INSTALL_DATADIR}/krita/actions)
