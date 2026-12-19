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

#include "forcedirectedlayoutstability.h"

#include "app/layout/nodepositions.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

// A force directed layout never truly comes to rest; the nodes continue to move
// in response to the forces around them, indefinitely. It is therefore not possible
// to detect that it has converged as such, only that it has reached the point where
// it is no longer making a difference to what the user sees. To that end the nodes'
// net movement is sampled over a window of iterations, and there are two ways in
// which it can indicate that nothing more is going to happen:
//
//  * it is small in comparison to the size of the component, meaning the layout is
//    only being refined, by an ever decreasing amount; or
//  * it holds steady from one window to the next, meaning the nodes are shuffling
//    about rather than going anywhere, which some graphs do forever without the
//    amount of movement ever diminishing
//
// Expressing both as ratios means the tests hold irrespective of the scale of the
// layout, which varies enormously with the size of the graph and the settings in
// play. Any movement of the component as a whole is discounted, as it has no
// bearing on the layout.
void ForceDirectedLayoutStability::check(const std::vector<NodeId>& nodeIds,
    const NodeLayoutPositions& positions, size_t iterations)
{
    // The number of iterations over which node movement is sampled, in order
    // to determine whether the layout is still making progress or not
    const size_t STABILITY_WINDOW_SIZE = 250;

    // A creep and a jiggle look alike over one window, so a settled
    // layout is confirmed over a second, longer one
    const size_t STABILITY_CONFIRMATION_WINDOW_SIZE = 2 * STABILITY_WINDOW_SIZE;

    // When the mean net movement of the nodes over a window is less than this
    // proportion of the radius of the component, the layout is deemed to have
    // stopped making a difference to what the user sees
    const float STABILITY_MOVEMENT_THRESHOLD = 0.04f;

    // When the movement of this many consecutive windows varies by less than this
    // proportion, the nodes are shuffling about, and will continue to do so indefinitely
    const size_t STABILITY_PLATEAU_WINDOWS = 9;
    const float STABILITY_PLATEAU_SPREAD = 0.1f;

    // When the radius of the component changes by more than this proportion
    // over a window, the layout is still growing or shrinking
    const float STABILITY_GROWTH_THRESHOLD = 0.008f;

    // After this many unsettled windows, growth alone no longer holds the layout open
    const size_t STABILITY_MAXIMUM_UNSETTLED_WINDOWS = 60;

    const auto packedPositions = [&]
    {
        std::vector<QVector3D> nodePositions;
        nodePositions.reserve(nodeIds.size());

        std::ranges::transform(nodeIds, std::back_inserter(nodePositions),
            [&positions](NodeId nodeId) { return positions.get(nodeId); });

        return nodePositions;
    };

    if(_startPositions.size() != nodeIds.size())
    {
        _startPositions = packedPositions();
        return;
    }

    const auto windowSize = _confirming ?
        STABILITY_CONFIRMATION_WINDOW_SIZE : STABILITY_WINDOW_SIZE;

    _iteration += iterations;

    if(_iteration < windowSize)
        return;

    auto currentPositions = packedPositions();
    const auto numNodes = static_cast<float>(currentPositions.size());

    QVector3D startCentre;
    QVector3D centre;

    for(size_t i = 0; i < currentPositions.size(); i++)
    {
        startCentre += _startPositions.at(i);
        centre += currentPositions.at(i);
    }

    startCentre /= numNodes;
    centre /= numNodes;

    float movementTotal = 0.0f;
    float radiusSquaredTotal = 0.0f;
    float startRadiusSquaredTotal = 0.0f;

    for(size_t i = 0; i < currentPositions.size(); i++)
    {
        // Where the node would be, had it only moved with the component as a whole
        const auto from = _startPositions.at(i) - startCentre;
        const auto expected = centre + from;

        movementTotal += (currentPositions.at(i) - expected).length();
        radiusSquaredTotal += (currentPositions.at(i) - centre).lengthSquared();
        startRadiusSquaredTotal += from.lengthSquared();
    }

    const auto radius = std::sqrt(radiusSquaredTotal / numNodes);
    const auto startRadius = std::sqrt(startRadiusSquaredTotal / numNodes);
    const auto movement = radius > 0.0f ? ((movementTotal / numNodes) / radius) : 0.0f;
    const auto growth = startRadius > 0.0f ? ((radius - startRadius) / startRadius) : 0.0f;

    // A batch can overrun the window. The thresholds are distances, so they scale with its length.
    const auto scale = static_cast<float>(_iteration) / static_cast<float>(windowSize);

    // Shuffling nodes move by the square root of the window's length
    const auto windowLength = static_cast<float>(_iteration) /
        static_cast<float>(STABILITY_WINDOW_SIZE);

    _recentDisplacements.push_back(movement / std::sqrt(windowLength));

    if(_recentDisplacements.size() > STABILITY_PLATEAU_WINDOWS)
        _recentDisplacements.pop_front();

    const auto [lowest, highest] = std::ranges::minmax(_recentDisplacements);
    const auto plateaued = _recentDisplacements.size() == STABILITY_PLATEAU_WINDOWS &&
        highest < ((1.0f + STABILITY_PLATEAU_SPREAD) * lowest);

    const auto still = movement < (STABILITY_MOVEMENT_THRESHOLD * scale) || plateaued;
    const auto steady = _unsettledWindows >= STABILITY_MAXIMUM_UNSETTLED_WINDOWS ||
        std::abs(growth) < (STABILITY_GROWTH_THRESHOLD * scale);

    if(still && steady)
    {
        if(_confirming)
            _stable = true;

        _confirming = !_confirming;
    }
    else
    {
        _unsettledWindows++;
        _confirming = false;
    }

    _startPositions = std::move(currentPositions);
    _iteration = 0;
}
