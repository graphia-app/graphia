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

#include "pageranktransform.h"

#include "app/transform/transformedgraph.h"

#include "app/graph/csradjacency.h"
#include "app/graph/graphmodel.h"

#include <QElapsedTimer>
#include <QDebug>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <numeric>
#include <ranges>
#include <vector>

using namespace Qt::Literals::StringLiterals;

static const float PAGERANK_DAMPING = 0.8f;
static const float PAGERANK_EPSILON = 1e-6f;
static const float PAGERANK_ACCELERATION_MINIMUM = 1e-10f;
static const int PAGERANK_ITERATION_LIMIT = 1000;
static const int AVG_COUNT = 10;

void PageRankTransform::apply(TransformedGraph& target)
{
    calculatePageRank(target);
}

void PageRankTransform::calculatePageRank(TransformedGraph& target)
{
    // Performs an estimated pagerank calculation optimised to
    // not use a matrix. This dramatically lowers the memory footprint.
    // http://www.dcs.bbk.ac.uk/~dell/teaching/cc/book/mmds/mmds_ch5_2.pdf
    // http://michaelnielsen.org/blog/using-your-laptop-to-compute-pagerank-for-millions-of-webpages/
    NodeArray<float> pageRankScores(target);

    setPhase(QObject::tr("PageRank"));

    const CSRAdjacency adjacency(target);
    const auto& nodeIds = target.nodeIds();

    std::vector<float> pageRanks(nodeIds.size());
    std::vector<float> newPageRanks(nodeIds.size());
    std::vector<float> sharesPerNeighbour(nodeIds.size());

    std::vector<bool> visited(nodeIds.size(), false);
    std::vector<uint32_t> component;

    const auto findComponent = [&](uint32_t start)
    {
        component.clear();
        component.push_back(start);
        visited.at(start) = true;

        for(size_t i = 0; i < component.size(); i++)
        {
            for(const auto neighbour : adjacency.neighboursOf(component.at(i)))
            {
                if(!visited.at(neighbour))
                {
                    visited.at(neighbour) = true;
                    component.push_back(neighbour);
                }
            }
        }

        // Ascending order lets each iteration walk memory sequentially
        std::ranges::sort(component);
    };

    int totalIterationCount = 0;
    for(uint32_t start = 0; start < nodeIds.size(); start++)
    {
        if(visited.at(start) || target.typeOf(nodeIds.at(start)) == MultiElementType::Tail)
            continue;

        findComponent(start);

        const auto componentNodeCount = component.size();

        if(componentNodeCount == 1)
        {
            const auto nodeId = nodeIds.at(component.front());
            pageRankScores.at(nodeId) = 1.0f;
            continue;
        }

        QElapsedTimer timer;
        if (_debug)
            timer.start();

        const float teleportation = (1.0f - PAGERANK_DAMPING) /
            static_cast<float>(componentNodeCount);

        for(const auto index : component)
            pageRanks.at(index) = 1.0f / static_cast<float>(componentNodeCount);

        float change = std::numeric_limits<float>::max();
        int iterationCount = 0;
        std::deque<float> changeBuffer;
        float previousBufferChangeAverage = 0.0f;
        float pagerankAcceleration = std::numeric_limits<float>::max();
        while(change > PAGERANK_EPSILON &&
              iterationCount < PAGERANK_ITERATION_LIMIT &&
              pagerankAcceleration > PAGERANK_ACCELERATION_MINIMUM)
        {
            if(cancelled())
                return;

            setPhase(QObject::tr("PageRank Iteration %1").arg(
                                QString::number(totalIterationCount + 1)));

            for(const auto index : component)
            {
                sharesPerNeighbour.at(index) = pageRanks.at(index) /
                    static_cast<float>(adjacency.neighboursOf(index).size());
            }

            // Calculate pagerank
            for(const auto index : component)
            {
                const auto neighbours = adjacency.neighboursOf(index);
                const float prSum = std::accumulate(neighbours.begin(), neighbours.end(), 0.0f,
                    [&sharesPerNeighbour](float total, uint32_t neighbour)
                    { return total + sharesPerNeighbour.at(neighbour); });

                newPageRanks.at(index) = (prSum * PAGERANK_DAMPING) + teleportation;
            }

            // Normalise result
            const float sum = std::accumulate(component.begin(), component.end(), 0.0f,
                [&newPageRanks](float total, uint32_t index) { return total + newPageRanks.at(index); });

            const float normalisation = 1.0f / sum;
            for(const auto index : component)
                newPageRanks.at(index) *= normalisation;

            // Detect PR Change
            change = std::accumulate(component.begin(), component.end(), 0.0f,
                [&newPageRanks, &pageRanks](float total, uint32_t index)
                { return total + std::abs(newPageRanks.at(index) - pageRanks.at(index)); });

            // Oscillation detection (delta avg)
            changeBuffer.push_front(change);
            if(changeBuffer.size() >= static_cast<size_t>(AVG_COUNT))
                changeBuffer.pop_back();

            // Average the last 10 steps
            const float bufferChangeAverage = std::accumulate(changeBuffer.begin(), changeBuffer.end(), 0.0f) /
                static_cast<float>(AVG_COUNT);

            pagerankAcceleration = std::abs(previousBufferChangeAverage - bufferChangeAverage);

            // Only update the previousAvg after AVG_COUNT steps
            if(iterationCount % AVG_COUNT == 0)
                previousBufferChangeAverage = bufferChangeAverage;

            std::swap(pageRanks, newPageRanks);
            iterationCount++;
            totalIterationCount++;
        }
        if(_debug && iterationCount == PAGERANK_ITERATION_LIMIT)
            qDebug() << "HIT ITERATION LIMIT ON PAGERANK. LIKELY UNSTABLE PAGERANK VECTOR";

        const float maxPageRank = std::ranges::max(component |
            std::views::transform([&pageRanks](uint32_t index) { return pageRanks.at(index); }));

        const float maxNormalisation = 1.0f / maxPageRank;
        for(const auto index : component)
        {
            const auto nodeId = nodeIds.at(index);
            pageRankScores.at(nodeId) = pageRanks.at(index) * maxNormalisation;
        }

        if (_debug)
        {
            qDebug() << "PageRank" << component.size() << "nodes";
            qDebug() << "Pagerank took" << iterationCount << "iterations";
            qDebug() << "The efficient pagerank operation took" << timer.elapsed();
        }
    }

    _graphModel->createAttribute(PageRankTransformFactory::nodePageRankAttribute())
        .setDescription(QObject::tr("A node's PageRank is a measure of relative importance in the graph."))
        .floatRange().setMin(0.0)
        .floatRange().setMax(1.0)
        .setFloatValueFn([pageRankScores](NodeId nodeId) { return pageRankScores.at(nodeId); })
        .setFlag(AttributeFlag::AutoRange)
        .setFlag(AttributeFlag::VisualiseByComponent);
}

std::unique_ptr<GraphTransform> PageRankTransformFactory::create(GraphModel& graphModel, const GraphTransformConfig&) const
{
    return std::make_unique<PageRankTransform>(&graphModel);
}

