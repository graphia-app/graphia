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

#include "graphsizeestimate.h"

#include "shared/utils/utils.h"

#include "shared/graph/elementid_containers.h"
#include "shared/graph/undirectededge.h"

#include <QString>
#include <QVariant>
#include <QVector>

#include <algorithm>
#include <set>
#include <unordered_set>
#include <memory_resource>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <vector>

using namespace Qt::Literals::StringLiterals;

static size_t maxEdgesFor(size_t maxNodes)
{
    if(maxNodes != 0 && maxNodes > std::numeric_limits<size_t>::max() / maxNodes)
        return std::numeric_limits<size_t>::max();

    return maxNodes * maxNodes;
}

QVariantMap graphSizeEstimateThreshold(EdgeList edgeList,
    size_t numSampleNodes, size_t maxNodes)
{
    if(edgeList.empty())
        return {};

    auto maxEdges = maxEdgesFor(maxNodes);
    auto nodesScale = static_cast<double>(maxNodes) / static_cast<double>(numSampleNodes);
    auto edgesScale = nodesScale * nodesScale;

    std::ranges::sort(edgeList,
        [](const auto& a, const auto& b) { return std::abs(a._weight) > std::abs(b._weight); });

    const auto smallestWeight = std::abs(edgeList.back()._weight);
    const auto largestWeight = std::abs(edgeList.front()._weight);
    const auto numEstimateSamples = 100;
    const auto sampleQuantum = (largestWeight - smallestWeight) / (numEstimateSamples - 1);
    auto sampleCutoff = std::abs(largestWeight) - sampleQuantum;

    QVector<double> keys;
    QVector<double> estimatedNumNodes;
    QVector<double> estimatedNumEdges;
    QVector<double> estimatedNumUniqueEdges;
    QVector<double> estimatedNumNodesWithoutLoops;
    QVector<double> estimatedNumEdgesWithoutLoops;
    QVector<double> estimatedNumUniqueEdgesWithoutLoops;

    keys.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumNodes.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumEdges.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumUniqueEdges.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumNodesWithoutLoops.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumEdgesWithoutLoops.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumUniqueEdgesWithoutLoops.reserve(static_cast<qsizetype>(numEstimateSamples));

    size_t numEdges = 0;
    size_t numUniqueEdges = 0;
    size_t numLoops = 0;
    size_t numUniqueLoops = 0;
    NodeIdHashMap<bool> nonSingletonNodes;
    size_t numNonSingletonNodesWithoutLoops = 0;

    // Allocates the set's elements in bulk and frees them all at once
    std::pmr::monotonic_buffer_resource uniqueEdgesMemory;
    std::pmr::unordered_set<UndirectedEdge, UndirectedEdge::Hash> uniqueEdges(&uniqueEdgesMemory);
    uniqueEdges.reserve(edgeList.size());

    auto weight = largestWeight;

    auto scaledNodes = [&](size_t n)
    {
        return std::ceil(std::min(static_cast<double>(n) * nodesScale, static_cast<double>(maxNodes)));
    };

    auto scaledEdges = [&](size_t e)
    {
        return std::ceil(std::min(static_cast<double>(e) * edgesScale, static_cast<double>(maxEdges)));
    };

    const auto append = [&](double w)
    {
        keys.append(w);
        estimatedNumNodes.append(scaledNodes(nonSingletonNodes.size()));
        estimatedNumEdges.append(scaledEdges(numEdges));
        estimatedNumUniqueEdges.append(scaledEdges(numUniqueEdges));
        estimatedNumNodesWithoutLoops.append(scaledNodes(numNonSingletonNodesWithoutLoops));
        estimatedNumEdgesWithoutLoops.append(scaledEdges(numEdges - numLoops));
        estimatedNumUniqueEdgesWithoutLoops.append(scaledEdges(numUniqueEdges - numUniqueLoops));
    };

    for(const auto& edge : edgeList)
    {
        if(std::abs(edge._weight) < sampleCutoff)
        {
            append(weight);
            sampleCutoff -= sampleQuantum;
            weight = std::abs(edge._weight);
        }

        const bool isLoop = edge._source == edge._target;

        for(const auto nodeId : {edge._source, edge._target})
        {
            auto& hasNonLoopEdge = nonSingletonNodes[nodeId];
            if(!isLoop && !hasNonLoopEdge)
            {
                hasNonLoopEdge = true;
                numNonSingletonNodesWithoutLoops++;
            }
        }

        numEdges++;

        const bool unique = uniqueEdges.emplace(edge._source, edge._target).second;
        if(unique)
            numUniqueEdges++;

        if(isLoop)
        {
            numLoops++;

            if(unique)
                numUniqueLoops++;
        }
    }

    append(std::min(weight, smallestWeight));

    std::ranges::reverse(keys);
    std::ranges::reverse(estimatedNumNodes);
    std::ranges::reverse(estimatedNumEdges);
    std::ranges::reverse(estimatedNumUniqueEdges);
    std::ranges::reverse(estimatedNumNodesWithoutLoops);
    std::ranges::reverse(estimatedNumEdgesWithoutLoops);
    std::ranges::reverse(estimatedNumUniqueEdgesWithoutLoops);

    keys.shrink_to_fit();
    estimatedNumNodes.shrink_to_fit();
    estimatedNumEdges.shrink_to_fit();
    estimatedNumUniqueEdges.shrink_to_fit();
    estimatedNumNodesWithoutLoops.shrink_to_fit();
    estimatedNumEdgesWithoutLoops.shrink_to_fit();
    estimatedNumUniqueEdgesWithoutLoops.shrink_to_fit();

    QVariantMap map;
    map.insert(u"keys"_s, QVariant::fromValue(keys));
    map.insert(u"numNodes"_s, QVariant::fromValue(estimatedNumNodes));
    map.insert(u"numEdges"_s, QVariant::fromValue(estimatedNumEdges));
    map.insert(u"numUniqueEdges"_s, QVariant::fromValue(estimatedNumUniqueEdges));
    map.insert(u"numNodesWithoutLoops"_s, QVariant::fromValue(estimatedNumNodesWithoutLoops));
    map.insert(u"numEdgesWithoutLoops"_s, QVariant::fromValue(estimatedNumEdgesWithoutLoops));
    map.insert(u"numUniqueEdgesWithoutLoops"_s, QVariant::fromValue(estimatedNumUniqueEdgesWithoutLoops));
    return map;
}

QVariantMap graphSizeEstimateKnn(EdgeList edgeList, size_t maximumK,
    size_t numSampleNodes, size_t maxNodes)
{
    if(edgeList.empty() || maximumK == 0)
        return {};

    const auto maxEdges = maxEdgesFor(maxNodes);
    const auto scale = static_cast<double>(maxNodes) / static_cast<double>(numSampleNodes);

    std::ranges::sort(edgeList,
        [](const auto& a, const auto& b) { return std::abs(a._weight) > std::abs(b._weight); });

    const auto numEstimateSamples = std::min(static_cast<size_t>(100), maximumK);
    auto sampleIntervals = u::evenDivisionOf(maximumK - 1, numEstimateSamples - 1);

    QVector<double> keys;
    QVector<double> estimatedNumNodes;
    QVector<double> estimatedNumEdges;
    QVector<double> estimatedNumUniqueEdges;

    keys.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumNodes.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumEdges.reserve(static_cast<qsizetype>(numEstimateSamples));
    estimatedNumUniqueEdges.reserve(static_cast<qsizetype>(numEstimateSamples));

    NodeIdMap<std::vector<size_t>> nodes;
    for(size_t i = 0; i < edgeList.size(); i++)
    {
        const auto& edge = edgeList.at(i);
        nodes[edge._source].push_back(i);
        nodes[edge._target].push_back(i);
    }

    const auto numNonSingletonNodes = nodes.size();
    size_t k = 1;
    std::set<size_t> edges;
    std::set<UndirectedEdge> uniqueEdges;
    size_t i = 0;

    while(k <= maximumK)
    {
        while(i < k)
        {
            for(const auto& [nodeId, indices] : nodes)
            {
                if(i >= indices.size())
                    continue;

                const auto index = indices.at(i);
                edges.insert(index);

                const auto& edge = edgeList.at(index);
                const NodeId opposite = (nodeId == edge._source) ? edge._target : edge._source;

                uniqueEdges.emplace(nodeId, opposite);
            }

            i++;
        }

        const auto numEdges = edges.size();
        const auto numUniqueEdges = uniqueEdges.size();

        keys.append(static_cast<double>(k));
        estimatedNumNodes.append(std::ceil(std::min(static_cast<double>(numNonSingletonNodes) * scale, static_cast<double>(maxNodes))));
        estimatedNumEdges.append(std::ceil(std::min(static_cast<double>(numEdges) * scale, static_cast<double>(maxEdges))));
        estimatedNumUniqueEdges.append(std::ceil(std::min(static_cast<double>(numUniqueEdges) * scale, static_cast<double>(maxEdges))));

        if(sampleIntervals.empty())
            break;

        k += sampleIntervals.back();
        sampleIntervals.pop_back();
    }

    std::ranges::reverse(keys);
    std::ranges::reverse(estimatedNumNodes);
    std::ranges::reverse(estimatedNumEdges);
    std::ranges::reverse(estimatedNumUniqueEdges);

    keys.shrink_to_fit();
    estimatedNumNodes.shrink_to_fit();
    estimatedNumEdges.shrink_to_fit();
    estimatedNumUniqueEdges.shrink_to_fit();

    QVariantMap map;
    map.insert(u"keys"_s, QVariant::fromValue(keys));
    map.insert(u"numNodes"_s, QVariant::fromValue(estimatedNumNodes));
    map.insert(u"numEdges"_s, QVariant::fromValue(estimatedNumEdges));
    map.insert(u"numUniqueEdges"_s, QVariant::fromValue(estimatedNumUniqueEdges));
    return map;
}
