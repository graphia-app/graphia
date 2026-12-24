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

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <thread>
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

    std::atomic<uint32_t> nextSource(0);
    std::atomic_int progress(0);

    const auto threadIndices = std::views::iota(0U, std::thread::hardware_concurrency());

    // Sources vary in cost, so each thread takes another whenever it finishes one
    parallel_for(threadIndices.begin(), threadIndices.end(),
    [&](unsigned int)
    {
        // These are reset after each source node
        std::vector<int> distance(numNodes, -1);
        std::vector<uint32_t> visitOrder;

        for(auto source = nextSource++; source < numNodes && !cancelled(); source = nextSource++)
        {
            // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
            distance[source] = 0;
            visitOrder.push_back(source);

            for(size_t head = 0; head < visitOrder.size(); head++)
            {
                const auto node = visitOrder[head];

                for(const auto neighbour : adjacency.neighboursOf(node))
                {
                    if(distance[neighbour] < 0)
                    {
                        visitOrder.push_back(neighbour);
                        distance[neighbour] = distance[node] + 1;
                    }
                }
            }

            // The BFS visits nodes in order of distance, so the last is the furthest
            maxDistances[target.nodeIds().at(source)] = distance[visitOrder.back()];

            for(const auto node : visitOrder)
                distance[node] = -1;

            visitOrder.clear();
            // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

            progress++;
            setProgress(progress.load() * 100 / static_cast<int>(numNodes));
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

