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

#include "csradjacency.h"

#include "shared/graph/grapharray.h"
#include "shared/graph/igraph.h"
#include "shared/graph/igraphcomponent.h"

#include <numeric>

CSRAdjacency::CSRAdjacency(const IGraph& graph, const std::vector<NodeId>& nodeIds,
    const std::vector<EdgeId>& edgeIds)
{
    NodeArray<uint32_t> nodeIndices(graph);

    for(size_t i = 0; i < nodeIds.size(); i++)
        nodeIndices.set(nodeIds.at(i), static_cast<uint32_t>(i));

    _neighbourStarts.assign(nodeIds.size() + 1, 0);

    for(const auto edgeId : edgeIds)
    {
        const auto& edge = graph.edgeById(edgeId);
        _neighbourStarts.at(nodeIndices.get(edge.sourceId()) + 1)++;
        _neighbourStarts.at(nodeIndices.get(edge.targetId()) + 1)++;
    }

    std::partial_sum(_neighbourStarts.begin(), _neighbourStarts.end(), _neighbourStarts.begin());

    _neighbours.resize(_neighbourStarts.back());
    _edgeIds.resize(_neighbourStarts.back());
    auto nextNeighbour = _neighbourStarts;

    const auto addNeighbour = [&](uint32_t node, uint32_t neighbour, EdgeId edgeId)
    {
        const auto i = nextNeighbour.at(node)++;
        _neighbours.at(i) = neighbour;
        _edgeIds.at(i) = edgeId;
    };

    for(const auto edgeId : edgeIds)
    {
        const auto& edge = graph.edgeById(edgeId);
        const auto source = nodeIndices.get(edge.sourceId());
        const auto target = nodeIndices.get(edge.targetId());

        addNeighbour(source, target, edgeId);
        addNeighbour(target, source, edgeId);
    }
}

CSRAdjacency::CSRAdjacency(const IGraph& graph) :
    CSRAdjacency(graph, graph.nodeIds(), graph.edgeIds())
{}

CSRAdjacency::CSRAdjacency(const IGraphComponent& graphComponent) :
    CSRAdjacency(graphComponent.graph(), graphComponent.nodeIds(), graphComponent.edgeIds())
{}

size_t CSRAdjacency::numNodes() const
{
    return !_neighbourStarts.empty() ? _neighbourStarts.size() - 1 : 0;
}

std::span<const uint32_t> CSRAdjacency::neighboursOf(size_t index) const
{
    return std::span(_neighbours).subspan(_neighbourStarts.at(index),
        _neighbourStarts.at(index + 1) - _neighbourStarts.at(index));
}
