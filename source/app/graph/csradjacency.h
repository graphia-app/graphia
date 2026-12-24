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

#ifndef CSRADJACENCY_H
#define CSRADJACENCY_H

#include "shared/graph/elementid.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

class IGraph;
class IGraphComponent;

// Cheap adjacency queries via compressed sparse row form
class CSRAdjacency
{
public:
    CSRAdjacency() = default;

    CSRAdjacency(const IGraph& graph, const std::vector<NodeId>& nodeIds,
        const std::vector<EdgeId>& edgeIds);

    explicit CSRAdjacency(const IGraph& graph);
    explicit CSRAdjacency(const IGraphComponent& graphComponent);

    size_t numNodes() const;

    const std::vector<uint32_t>& neighbourStarts() const { return _neighbourStarts; }
    const std::vector<uint32_t>& neighbours() const { return _neighbours; }

    // The edge that leads to each neighbour, in the same order as neighbours()
    const std::vector<EdgeId>& neighbourEdgeIds() const { return _edgeIds; }

    std::span<const uint32_t> neighboursOf(size_t index) const;

private:
    std::vector<uint32_t> _neighbourStarts;
    std::vector<uint32_t> _neighbours;
    std::vector<EdgeId> _edgeIds;
};

#endif // CSRADJACENCY_H
