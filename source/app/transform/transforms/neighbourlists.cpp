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

#include "neighbourlists.h"

#include "shared/graph/igraph.h"
#include "shared/graph/grapharray.h"

#include <algorithm>
#include <iterator>

NeighbourLists::NeighbourLists(const IGraph& graph, const std::vector<NodeId>& nodeIds)
{
    NodeArray<uint32_t> indices(graph);
    for(size_t index = 0; index < nodeIds.size(); index++)
        indices.at(nodeIds.at(index)) = static_cast<uint32_t>(index);

    _offsets.reserve(nodeIds.size() + 1);
    for(const auto nodeId : nodeIds)
    {
        _offsets.push_back(_neighbours.size());

        std::ranges::transform(graph.neighboursOf(nodeId), std::back_inserter(_neighbours),
            [&indices](NodeId neighbour) { return indices.at(neighbour); });
    }
    _offsets.push_back(_neighbours.size());
}

std::span<const uint32_t> NeighbourLists::of(size_t index) const
{
    const auto from = _offsets.at(index);
    const auto to = _offsets.at(index + 1);

    return std::span(_neighbours).subspan(from, to - from);
}

std::vector<std::vector<uint32_t>> NeighbourLists::components() const
{
    std::vector<std::vector<uint32_t>> components;
    std::vector<bool> visited(_offsets.size() - 1);

    for(uint32_t root = 0; root < visited.size(); root++)
    {
        if(visited.at(root))
            continue;

        auto& component = components.emplace_back(1, root);
        visited.at(root) = true;

        for(size_t head = 0; head < component.size(); head++)
        {
            for(const auto neighbour : of(component.at(head)))
            {
                if(!visited.at(neighbour))
                {
                    visited.at(neighbour) = true;
                    component.push_back(neighbour);
                }
            }
        }

        std::ranges::sort(component);
    }

    return components;
}
