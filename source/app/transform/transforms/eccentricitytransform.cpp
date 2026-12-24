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

#include "eccentricitytransform.h"

#include "app/transform/transformedgraph.h"
#include "app/graph/csradjacency.h"
#include "app/graph/graphmodel.h"

#include "shared/graph/grapharray.h"
#include "shared/utils/threadpool.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#include <thread>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

void EccentricityTransform::apply(TransformedGraph& target)
{
    setPhase(QObject::tr("Eccentricity"));
    calculateDistances(target);
}

void EccentricityTransform::calculateDistances(TransformedGraph& target)
{
    setProgress(0);

    const CSRAdjacency adjacency(target);
    const auto numNodes = adjacency.numNodes();

    NodeArray<int> maxDistances(target);

    // Each search has many sources, with a bit for each in these sets
    using SourceSet = uint64_t;
    constexpr size_t MaxSourcesPerSearch = std::numeric_limits<SourceSet>::digits;

    const auto breadthFirstOrder = [&adjacency, numNodes]
    {
        std::vector<uint32_t> order;
        order.reserve(numNodes);
        std::vector<bool> visited(numNodes, false);

        for(uint32_t root = 0; root < numNodes; root++)
        {
            if(visited.at(root))
                continue;

            visited.at(root) = true;
            order.push_back(root);

            for(auto head = order.size() - 1; head < order.size(); head++)
            {
                for(const auto neighbour : adjacency.neighboursOf(order.at(head)))
                {
                    if(!visited.at(neighbour))
                    {
                        visited.at(neighbour) = true;
                        order.push_back(neighbour);
                    }
                }
            }
        }

        return order;
    };

    // Nearby sources reach most nodes at similar distances, so searching from them together is cheaper
    const auto sources = breadthFirstOrder();

    std::atomic<size_t> nextSourceIndex(0);
    std::atomic<size_t> progress(0);

    const auto threadIndices = std::views::iota(0U, std::thread::hardware_concurrency());

    // Searches vary in cost, so each thread takes another whenever it finishes one
    parallel_for(threadIndices.begin(), threadIndices.end(),
    [&](unsigned int)
    {
        // The sources that have reached each node
        std::vector<SourceSet> reached(numNodes, 0);

        // The sources that first reach each node at the current distance, and at the next
        std::vector<SourceSet> current(numNodes, 0);
        std::vector<SourceSet> next(numNodes, 0);

        // The nodes whose current and next sets aren't empty
        std::vector<uint32_t> currentNodes;
        std::vector<uint32_t> nextNodes;

        for(auto first = nextSourceIndex.fetch_add(MaxSourcesPerSearch); first < numNodes && !cancelled();
            first = nextSourceIndex.fetch_add(MaxSourcesPerSearch))
        {
            const auto searchSources = std::span(sources).subspan(first,
                std::min(MaxSourcesPerSearch, numNodes - first));

            // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
            std::ranges::fill(reached, 0);

            for(size_t i = 0; i < searchSources.size(); i++)
            {
                const auto source = searchSources[i];
                reached[source] = current[source] = SourceSet{1} << i;
                currentNodes.push_back(source);
            }

            for(int distance = 1; !currentNodes.empty() && !cancelled(); distance++)
            {
                for(const auto node : currentNodes)
                {
                    const auto nodeSources = std::exchange(current[node], 0);

                    for(const auto neighbour : adjacency.neighboursOf(node))
                    {
                        const auto newSources = nodeSources & ~reached[neighbour];
                        if(newSources == 0)
                            continue;

                        if(next[neighbour] == 0)
                            nextNodes.push_back(neighbour);

                        next[neighbour] |= newSources;
                    }
                }

                SourceSet advancedSources = 0;
                for(const auto node : nextNodes)
                {
                    reached[node] |= next[node];
                    advancedSources |= next[node];
                }

                for(size_t i = 0; i < searchSources.size(); i++)
                {
                    if((advancedSources & (SourceSet{1} << i)) != 0)
                        maxDistances[target.nodeIds().at(searchSources[i])] = distance;
                }

                std::swap(current, next);
                std::swap(currentNodes, nextNodes);
                nextNodes.clear();
            }
            // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

            progress += searchSources.size();
            setProgress(static_cast<int>(progress.load() * 100 / numNodes));
        }
    });

    setProgress(-1);

    if(cancelled())
        return;

    _graphModel->createAttribute(EccentricityTransformFactory::nodeEccentricityAttribute())
        .setDescription(QObject::tr("A node's eccentricity is the length of the shortest path to the furthest node."))
        .setIntValueFn([maxDistances](NodeId nodeId) { return maxDistances[nodeId]; })
        .setFlag(AttributeFlag::AutoRange)
        .setFlag(AttributeFlag::VisualiseByComponent);
}

std::unique_ptr<GraphTransform> EccentricityTransformFactory::create(GraphModel& graphModel, const GraphTransformConfig&) const
{
    return std::make_unique<EccentricityTransform>(&graphModel);
}

