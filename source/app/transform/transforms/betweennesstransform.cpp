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

#include "betweennesstransform.h"

#include "app/transform/transformedgraph.h"
#include "app/graph/csradjacency.h"
#include "app/graph/graphmodel.h"

#include "shared/graph/grapharray.h"
#include "shared/utils/threadpool.h"

#include <cstdint>
#include <thread>
#include <atomic>
#include <cstddef>
#include <ranges>
#include <vector>

using namespace Qt::Literals::StringLiterals;

void BetweennessTransform::apply(TransformedGraph& target)
{
    setPhase(QObject::tr("Betweenness"));
    setProgress(0);

    const CSRAdjacency adjacency(target);
    const auto numNodes = adjacency.numNodes();
    const auto& neighbourStarts = adjacency.neighbourStarts();
    const auto& neighbours = adjacency.neighbours();

    struct BetweennessArrays
    {
        BetweennessArrays(size_t numNodes, size_t numNeighbours) :
            nodeBetweenness(numNodes, 0.0),
            neighbourBetweenness(numNeighbours, 0.0),
            sigma(numNodes, 0.0),
            distance(numNodes, -1),
            delta(numNodes, 0.0)
        {}

        std::vector<double> nodeBetweenness;

        // Indexed like the neighbours, which the backward pass visits in order
        std::vector<double> neighbourBetweenness;

        // These are reset after each source node
        std::vector<double> sigma;
        std::vector<int> distance;
        std::vector<double> delta;
        std::vector<uint32_t> visitOrder;
    };

    std::vector<BetweennessArrays> betweennessArrays(
        std::thread::hardware_concurrency(),
        BetweennessArrays{numNodes, neighbours.size()});

    std::atomic<uint32_t> nextSource(0);
    std::atomic_int progress(0);

    // Sources vary in cost, so each thread takes another whenever it finishes one
    parallel_for(betweennessArrays.begin(), betweennessArrays.end(),
    [&](BetweennessArrays& arrays)
    {
        auto& [nodeBetweenness, neighbourBetweenness, sigma, distance, delta, visitOrder] = arrays;

        for(auto source = nextSource++; source < numNodes && !cancelled(); source = nextSource++)
        {
            // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
            // Brandes algorithm
            sigma[source] = 1.0;
            distance[source] = 0;
            visitOrder.push_back(source);

            for(size_t head = 0; head < visitOrder.size(); head++)
            {
                const auto node = visitOrder[head];
                const auto nextDistance = distance[node] + 1;

                for(const auto neighbour : adjacency.neighboursOf(node))
                {
                    if(distance[neighbour] < 0)
                    {
                        visitOrder.push_back(neighbour);
                        distance[neighbour] = nextDistance;
                    }

                    if(distance[neighbour] == nextDistance)
                        sigma[neighbour] += sigma[node];
                }
            }

            // The BFS visits nodes in order of distance, so reversing it gives Brandes' stack
            for(const auto node : visitOrder | std::views::reverse)
            {
                const auto predecessorDistance = distance[node] - 1;
                const auto dependencyPerPath = (1.0 + delta[node]) / sigma[node];

                for(auto i = neighbourStarts[node]; i < neighbourStarts[node + 1]; i++)
                {
                    const auto neighbour = neighbours[i];
                    if(distance[neighbour] != predecessorDistance)
                        continue;

                    const auto d = sigma[neighbour] * dependencyPerPath;
                    neighbourBetweenness[i] += d;
                    delta[neighbour] += d;
                }

                if(node != source)
                    nodeBetweenness[node] += delta[node];
            }

            for(const auto node : visitOrder)
            {
                sigma[node] = 0.0;
                distance[node] = -1;
                delta[node] = 0.0;
            }

            visitOrder.clear();
            // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

            progress++;
            setProgress(progress.load() * 100 / static_cast<int>(numNodes));
        }
    });

    setProgress(-1);

    if(cancelled())
        return;

    NodeArray<double> nodeBetweenness(target, 0.0);
    EdgeArray<double> edgeBetweenness(target, 0.0);

    // Each shortest path is found twice from each of its ends, so the totals are halved
    for(const auto& arrays : betweennessArrays)
    {
        for(size_t i = 0; i < numNodes; i++)
            nodeBetweenness[target.nodeIds().at(i)] += arrays.nodeBetweenness.at(i) * 0.5;

        for(size_t i = 0; i < neighbours.size(); i++)
            edgeBetweenness[adjacency.neighbourEdgeIds().at(i)] += arrays.neighbourBetweenness.at(i) * 0.5;
    }

    _graphModel->createAttribute(BetweennessTransformFactory::nodeBetweennessAttribute())
        .setDescription(QObject::tr("A node's betweenness is the number of shortest paths that pass through it."))
        .setFloatValueFn([nodeBetweenness](NodeId nodeId) { return nodeBetweenness[nodeId]; })
        .setFlag(AttributeFlag::AutoRange)
        .setFlag(AttributeFlag::VisualiseByComponent);

    _graphModel->createAttribute(BetweennessTransformFactory::edgeBetweennessAttribute())
        .setDescription(QObject::tr("An edge's betweenness is the number of shortest paths that pass through it."))
        .setFloatValueFn([edgeBetweenness](EdgeId edgeId) { return edgeBetweenness[edgeId]; })
        .setFlag(AttributeFlag::AutoRange)
        .setFlag(AttributeFlag::VisualiseByComponent);
}

std::unique_ptr<GraphTransform> BetweennessTransformFactory::create(GraphModel& graphModel, const GraphTransformConfig&) const
{
    return std::make_unique<BetweennessTransform>(&graphModel);
}

