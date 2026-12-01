/*
 *  SPDX-FileCopyrightText: 2010 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kis_abstract_tile_compressor.h"

KisAbstractTileCompressor::KisAbstractTileCompressor()
{
}

KisAbstractTileCompressor::~KisAbstractTileCompressor()
{
}

bool KisAbstractTileCompressor::readTiles(QIODevice *stream, KisTiledDataManager *dm, quint32 numTiles)
{
    bool success = true;
    for (quint32 i = 0; i < numTiles; i++) {
        if (!readTile(stream, dm)) {
            success = false;
        }
    }
    return success;
}
