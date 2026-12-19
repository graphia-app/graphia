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

#ifndef FORCEDIRECTEDLAYOUTSTABILITY_H
#define FORCEDIRECTEDLAYOUTSTABILITY_H

#include "shared/graph/elementid.h"

#include <QVector3D>

#include <cstddef>
#include <deque>
#include <vector>

class NodeLayoutPositions;

class ForceDirectedLayoutStability
{
public:
    void check(const std::vector<NodeId>& nodeIds, const NodeLayoutPositions& positions, size_t iterations);
    bool stable() const { return _stable; }

private:
    std::vector<QVector3D> _startPositions;
    size_t _iteration = 0;
    bool _confirming = false;
    size_t _unsettledWindows = 0;
    std::deque<float> _recentDisplacements;
    bool _stable = false;
};

#endif // FORCEDIRECTEDLAYOUTSTABILITY_H
