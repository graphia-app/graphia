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

#include "forcedirectedprograms.h"

#include "forcedirectedsimulation.h"

#include "app/rendering/shadertools.h"

#include <QString>
#include <QStringList>

using namespace Qt::Literals::StringLiterals;

ForceDirectedPrograms::ForceDirectedPrograms(Layout::Dimensionality dimensionality) :
    _numDimensions(dimensionality == Layout::Dimensionality::TwoDee ? 2 : 3)
{
    const QStringList defines =
    {
        u"DIMENSIONS %1"_s.arg(_numDimensions),
        u"NODES_WIDTH %1"_s.arg(ForceDirectedSimulation::NodesTexWidth),
        u"NEIGHBOURS_WIDTH %1"_s.arg(ForceDirectedSimulation::NeighboursTexWidth)
    };

    const auto fullscreen = u":/shaders/fullscreen.vert"_s;

    ShaderTools::loadShaderProgram(_allPairs, fullscreen, u":/layout/shaders/allpairs.frag"_s, defines);
    ShaderTools::loadShaderProgram(_integrate, fullscreen, u":/layout/shaders/integrate.frag"_s, defines);
}
