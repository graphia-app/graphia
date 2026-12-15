/* Copyright © 2013-2025 Tim Angus
 * Copyright © 2013-2025 Tom Freeman
 *
 * This file is part of Graphia.
 *
 * Graphia is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Graphia is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Graphia.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef FORCEDIRECTEDPROGRAMS_H
#define FORCEDIRECTEDPROGRAMS_H

#include "app/layout/layout.h"

#include <QOpenGLShaderProgram>

#include <cstddef>

struct ForceDirectedPrograms
{
    explicit ForceDirectedPrograms(Layout::Dimensionality dimensionality);

    const size_t _numDimensions;

    QOpenGLShaderProgram _bounds;
    QOpenGLShaderProgram _boundsReduce;
    QOpenGLShaderProgram _cube;
    QOpenGLShaderProgram _leaf;
    QOpenGLShaderProgram _pyramidReduce;
    QOpenGLShaderProgram _occupancy;
    QOpenGLShaderProgram _occupancyReduce;
    QOpenGLShaderProgram _allPairs;
    QOpenGLShaderProgram _barnesHut;
    QOpenGLShaderProgram _integrate;
};

#endif // FORCEDIRECTEDPROGRAMS_H
