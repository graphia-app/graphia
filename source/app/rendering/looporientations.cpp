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

#include "looporientations.h"

#include "nodegeometry.h"

#include "shared/graph/igraph.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <span>

void LoopOrientations::clear()
{
    _loops.clear();
    _neighbourIds.clear();
}

int LoopOrientations::add(const IGraph& graph, NodeId nodeId)
{
    Loop loop{._nodeId = nodeId, ._firstNeighbour = _neighbourIds.size()};

    for(const auto edgeId : graph.nodeById(nodeId).edgeIds())
    {
        const auto neighbourId = graph.edgeById(edgeId).oppositeId(nodeId);

        if(neighbourId != nodeId)
            _neighbourIds.push_back(neighbourId);
    }

    loop._numNeighbours = _neighbourIds.size() - loop._firstNeighbour;
    _loops.push_back(loop);

    return static_cast<int>(_loops.size()) - 1;
}

void LoopOrientations::setPositions(const NodeGeometry& nodeGeometry, Projection projection)
{
    // Neighbours this evenly spread leave no clear way out, so the loop turns up instead
    const float EvenSpread = 0.25f;
    const QVector3D Up(0.0f, 1.0f, 0.0f);

    _orientations.resize(_loops.size() * 8);
    std::vector<QVector3D> toNeighbours;

    for(size_t i = 0; i < _loops.size(); i++)
    {
        const auto& loop = _loops.at(i);
        const auto position = nodeGeometry.position(loop._nodeId);
        const auto neighbourIds = std::span(_neighbourIds).subspan(loop._firstNeighbour, loop._numNeighbours);

        QVector3D away;
        toNeighbours.clear();

        for(const auto neighbourId : neighbourIds)
        {
            const auto toNeighbour = nodeGeometry.position(neighbourId) - position;

            if(toNeighbour.isNull())
                continue;

            toNeighbours.push_back(toNeighbour.normalized());
            away -= toNeighbours.back();
        }

        if(!toNeighbours.empty())
            away /= static_cast<float>(toNeighbours.size());

        auto direction = (away + (Up * std::max(EvenSpread - away.length(), 0.0f))).normalized();

        if(direction.isNull())
            direction = Up;

        // In 2D the layout is only ever seen from the front
        const auto axis = projection == Projection::TwoDee ?
            axisFacingFront(direction) : axisClearOfEdgesInTheWay(direction, toNeighbours);

        auto* texels = &_orientations.at(i * 8);
        texels[0] = direction.x();
        texels[1] = direction.y();
        texels[2] = direction.z();
        texels[3] = 0.0f;
        texels[4] = axis.x();
        texels[5] = axis.y();
        texels[6] = axis.z();
        texels[7] = 0.0f;
    }
}

QVector3D LoopOrientations::axisFacingFront(const QVector3D& direction)
{
    const QVector3D Z(0.0f, 0.0f, 1.0f);
    const QVector3D X(1.0f, 0.0f, 0.0f);

    auto axis = Z - (direction * QVector3D::dotProduct(Z, direction));

    // A loop leaving along Z is edge on from the front, whichever way its ring turns
    if(axis.length() < 0.0001f)
        axis = X - (direction * QVector3D::dotProduct(X, direction));

    return axis.normalized();
}

QVector3D LoopOrientations::axisClearOfEdgesInTheWay(const QVector3D& direction, std::span<const QVector3D> toNeighbours)
{
    // An edge within about 60 degrees of the direction crosses the ring outside the node, so is in the way
    const float InTheWayFrom = 0.3f;
    const float InTheWayTo = 0.6f;
    const float FrontBias = 0.05f;

    const auto front = axisFacingFront(direction);
    const auto side = QVector3D::crossProduct(direction, front);

    // How the edges in the way spread, in the plane square to the direction
    float frontSpread = FrontBias;
    float sideSpread = 0.0f;
    float sharedSpread = 0.0f;

    for(const auto& toNeighbour : toNeighbours)
    {
        const float t = std::clamp((QVector3D::dotProduct(toNeighbour, direction) - InTheWayFrom) /
            (InTheWayTo - InTheWayFrom), 0.0f, 1.0f);
        const float inTheWay = t * t * (3.0f - (2.0f * t));
        const float alongFront = QVector3D::dotProduct(toNeighbour, front);
        const float alongSide = QVector3D::dotProduct(toNeighbour, side);

        frontSpread += inTheWay * alongFront * alongFront;
        sideSpread += inTheWay * alongSide * alongSide;
        sharedSpread += inTheWay * alongFront * alongSide;
    }

    // The axis lies the way they spread most
    const float angle = 0.5f * std::atan2(2.0f * sharedSpread, frontSpread - sideSpread);
    return (front * std::cos(angle)) + (side * std::sin(angle));
}

void LoopOrientations::copyFrom(const LoopOrientations& other)
{
    _loops = other._loops;
    _neighbourIds = other._neighbourIds;
    _orientations = other._orientations;
}

void LoopOrientations::upload()
{
    _texels.upload(_orientations);
}
