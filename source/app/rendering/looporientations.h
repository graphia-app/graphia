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

#ifndef LOOPORIENTATIONS_H
#define LOOPORIENTATIONS_H

#include "texelbuffer.h"
#include "graphrenderertypes.h"

#include "shared/graph/elementid.h"

#include <QtGui/qopengl.h>
#include <QVector3D>

#include <cstddef>
#include <span>
#include <vector>

class IGraph;
class NodeGeometry;

class LoopOrientations
{
public:
    void clear();

    int add(const IGraph& graph, NodeId nodeId);

    void setPositions(const NodeGeometry& nodeGeometry, Projection projection);

    void copyFrom(const LoopOrientations& other);
    void upload();

    void bind(GLenum textureUnit) { _texels.bind(textureUnit); }
    void release(GLenum textureUnit) { _texels.release(textureUnit); }

private:
    struct Loop
    {
        NodeId _nodeId;
        size_t _firstNeighbour = 0; // In _neighbourIds
        size_t _numNeighbours = 0;
    };

    std::vector<Loop> _loops;
    std::vector<NodeId> _neighbourIds;
    std::vector<GLfloat> _orientations;
    TexelBuffer _texels;

    static QVector3D axisFacingFront(const QVector3D& direction);
    static QVector3D axisClearOfEdgesInTheWay(const QVector3D& direction, std::span<const QVector3D> toNeighbours);
};

#endif // LOOPORIENTATIONS_H
