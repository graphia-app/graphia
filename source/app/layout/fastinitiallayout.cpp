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

#include "fastinitiallayout.h"

#include "app/graph/csradjacency.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <vector>

namespace
{
// High-Dimensional Embedding -- Harel and Koren
// https://jgaa.info/index.php/jgaa/article/view/paper89
class HDEPivotDistances
{
public:
    HDEPivotDistances(const CSRAdjacency& adjacency, size_t numPivots, size_t numNodes) :
        _numPivots(numPivots), _numNodes(numNodes), _rowMeans(numPivots)
    {
        const uint32_t Unreached = std::numeric_limits<uint32_t>::max();

        _distances.assign(_numPivots, std::vector<uint32_t>(_numNodes, Unreached));
        std::vector<uint32_t> nearest(_numNodes, Unreached);
        uint32_t pivot = 0;

        const auto furthestFromPivots = [&](const std::vector<uint32_t>& distances) -> uint32_t
        {
            uint32_t furthest = 0;
            uint32_t furthestDistance = 0;

            for(size_t i = 0; i < nearest.size(); i++)
            {
                nearest.at(i) = std::min(nearest.at(i), distances.at(i));

                if(nearest.at(i) > furthestDistance)
                {
                    furthestDistance = nearest.at(i);
                    furthest = static_cast<uint32_t>(i);
                }
            }

            return furthest;
        };

        const auto measureDistances = [&](std::vector<uint32_t>& distances)
        {
            std::vector<uint32_t> queue(distances.size());
            size_t tail = 0;

            distances.at(pivot) = 0;
            queue.at(tail++) = pivot;

            for(size_t head = 0; head < tail; head++)
            {
                const auto index = queue.at(head);
                const auto distance = distances.at(index) + 1;

                for(const auto neighbour : adjacency.neighboursOf(index))
                {
                    if(distances.at(neighbour) != Unreached)
                        continue;

                    distances.at(neighbour) = distance;
                    queue.at(tail++) = neighbour;
                }
            }
        };

        for(size_t p = 0; p < _numPivots; p++)
        {
            auto& distances = _distances.at(p);
            measureDistances(distances);

            const double total = std::accumulate(distances.begin(), distances.end(), 0.0);
            _rowMeans.at(p) = total / static_cast<double>(_numNodes);

            pivot = furthestFromPivots(distances);
        }
    }

    double intrinsicDimension() const
    {
        if(_numNodes < 2)
            return 0.0;

        std::vector<double> dimensions;

        // A least squares fit of log ball size against log distance. It starts two steps out,
        // as one step reflects degree, and stops at half the component, where balls saturate.
        const auto dimensionFrom = [this](const std::vector<uint32_t>& distances,
            uint32_t furthest) -> std::optional<double>
        {
            std::vector<size_t> ballSizes(furthest + 1, 0);

            for(const auto distance : distances)
                ballSizes.at(distance)++;

            std::partial_sum(ballSizes.begin(), ballSizes.end(), ballSizes.begin());

            double sx = 0.0;
            double sy = 0.0;
            double sxx = 0.0;
            double sxy = 0.0;
            size_t n = 0;

            for(size_t r = 2; r < ballSizes.size() && ballSizes.at(r) * 2 <= _numNodes; r++)
            {
                const auto x = std::log(static_cast<double>(r));
                const auto y = std::log(static_cast<double>(ballSizes.at(r)));

                sx += x;
                sy += y;
                sxx += x * x;
                sxy += x * y;
                n++;
            }

            const auto numPoints = static_cast<double>(n);
            const auto denominator = (numPoints * sxx) - (sx * sx);

            if(n < 3 || denominator <= 0.0)
                return std::nullopt;

            return ((numPoints * sxy) - (sx * sy)) / denominator;
        };

        for(size_t p = 0; p < _numPivots; p++)
        {
            const auto& distances = _distances.at(p);
            const auto furthest = *std::ranges::max_element(distances);

            if(furthest < 2)
                continue;

            if(const auto dimension = dimensionFrom(distances, furthest))
                dimensions.push_back(*dimension);
        }

        if(dimensions.empty())
            return 0.0;

        // The median, a pivot or two being likely to sit somewhere unrepresentative
        const auto median = dimensions.begin() + static_cast<std::ptrdiff_t>(dimensions.size() / 2);
        std::ranges::nth_element(dimensions, median);

        return *median;
    }

    struct Axes
    {
        std::array<std::vector<double>, 3> directions;
        std::array<double, 3> eigenvalues = {};
    };

    Axes principalAxes() const
    {
        const auto covarianceMatrix = covariance();
        Axes axes;

        const auto turnToStrongest = [&](std::span<const std::vector<double>> strongerAxes,
            std::vector<double>& axis) -> double
        {
            // Enough to find the main directions, too few to remove the weaker ones
            const size_t PowerIterations = 8;

            std::vector<double> next(axis.size());
            double eigenvalue = 0.0;

            for(size_t iteration = 0; iteration < PowerIterations; iteration++)
            {
                // Make orthogonal
                for(const auto& strongerAxis : strongerAxes)
                {
                    const auto dot = std::inner_product(axis.begin(), axis.end(), strongerAxis.begin(), 0.0);

                    for(size_t i = 0; i < axis.size(); i++)
                        axis.at(i) -= dot * strongerAxis.at(i);
                }

                // Multiply
                const auto size = axis.size();
                for(size_t a = 0; a < size; a++)
                {
                    double total = 0.0;

                    for(size_t b = 0; b < size; b++)
                        total += covarianceMatrix.at((a * size) + b) * axis.at(b);

                    next.at(a) = total;
                }

                const auto length = std::sqrt(std::inner_product(next.begin(), next.end(), next.begin(), 0.0));

                if(length <= 0.0)
                    break;

                eigenvalue = length;

                for(size_t i = 0; i < next.size(); i++)
                    axis.at(i) = next.at(i) / length;
            }

            return eigenvalue;
        };

        for(size_t d = 0; d < axes.directions.size(); d++)
        {
            auto& axis = axes.directions.at(d);

            // Each starts along a different pivot, so none starts orthogonal to its result
            axis.assign(_numPivots, 0.0);
            axis.at(d % _numPivots) = 1.0;

            const auto strongerAxes = std::span(axes.directions).first(d);
            axes.eigenvalues.at(d) = turnToStrongest(strongerAxes, axis);
        }

        return axes;
    }

    std::vector<QVector3D> project(const Axes& axes, size_t numAxes) const
    {
        std::vector<QVector3D> positions(_numNodes);

        for(size_t d = 0; d < numAxes; d++)
        {
            const auto component = static_cast<int>(d);

            for(size_t p = 0; p < _numPivots; p++)
            {
                const auto weight = static_cast<float>(axes.directions.at(d).at(p));
                const auto mean = static_cast<float>(_rowMeans.at(p));

                for(auto&& [position, distance] : std::views::zip(positions, _distances.at(p)))
                    position[component] += (static_cast<float>(distance) - mean) * weight;
            }
        }

        return positions;
    }

private:
    size_t _numPivots = 0;
    size_t _numNodes = 0;

    std::vector<std::vector<uint32_t>> _distances;
    std::vector<double> _rowMeans;

    std::vector<double> covariance() const
    {
        std::vector<double> covariance(_numPivots * _numPivots, 0.0);
        std::vector<double> centred(_numNodes);

        for(size_t a = 0; a < _numPivots; a++)
        {
            const auto meanA = _rowMeans.at(a);
            std::ranges::transform(_distances.at(a), centred.begin(),
                [meanA](uint32_t distance) { return distance - meanA; });

            for(size_t b = a; b < _numPivots; b++)
            {
                const auto meanB = _rowMeans.at(b);
                const auto total = std::inner_product(centred.begin(), centred.end(),
                    _distances.at(b).begin(), 0.0, std::plus<>(),
                    [meanB](double centredA, uint32_t distanceB) { return centredA * (distanceB - meanB); });

                covariance.at((a * _numPivots) + b) = total;
                covariance.at((b * _numPivots) + a) = total;
            }
        }

        return covariance;
    }
};
} // namespace

bool FastInitialLayout::execute(bool, Dimensionality dimensionality)
{
    // A component this small settles quickly from any start
    const size_t MaximumUnplacedNodes = 64;

    const size_t MaximumPivots = 25;
    const size_t MinimumPivots = 8;
    const size_t MaximumDistances = size_t{10} * 1024 * 1024;

    // A flat surface starts flat. Projected into 3D it creases, which the layout can't undo
    const double MaximumSurfaceDimension = 2.2;
    const double MaximumFlatThirdAxis = 0.8;

    const auto& nodeIds = graphComponent().nodeIds();
    const auto numNodes = graphComponent().numNodes();

    if(numNodes <= MaximumUnplacedNodes)
        return false;

    const auto numPivots = std::min({MaximumPivots, numNodes,
        std::max(MinimumPivots, MaximumDistances / numNodes)});

    const CSRAdjacency adjacency(graphComponent());
    const HDEPivotDistances distances(adjacency, numPivots, numNodes);
    const auto axes = distances.principalAxes();

    // Zero means too small to tell, so not a surface
    const auto dimension = distances.intrinsicDimension();
    const auto isSurface = dimension > 0.0 && dimension < MaximumSurfaceDimension;

    // A tube or a shell needs its third axis as much as its second
    const auto thirdAxis = axes.eigenvalues.at(1) > 0.0 ? axes.eigenvalues.at(2) / axes.eigenvalues.at(1) : 1.0;
    const auto isFlat = isSurface && thirdAxis < MaximumFlatThirdAxis;

    auto projected = distances.project(axes, isFlat ? 2 : 3);

    // What the layout settles on, with the default settings
    const float SettledEdgeLength = 50.0f;

    // Of an edge, enough to part nodes the graph can't tell apart
    const float Jitter = 0.05f;

    const auto centre = std::accumulate(projected.begin(), projected.end(), QVector3D()) /
        static_cast<float>(numNodes);

    double totalEdgeLength = 0.0;
    size_t totalEdges = 0;

    for(size_t i = 0; i < numNodes; i++)
    {
        for(const auto neighbour : adjacency.neighboursOf(i))
        {
            // Skip loops
            if(i == neighbour)
                continue;

            totalEdgeLength += static_cast<double>((projected.at(i) - projected.at(neighbour)).length());
            totalEdges++;
        }
    }

    const auto scale = SettledEdgeLength * (totalEdgeLength > 0.0 ?
        static_cast<float>(static_cast<double>(totalEdges) / totalEdgeLength) :
        std::cbrt(3.0f * static_cast<float>(numNodes) / (4.0f * std::numbers::pi_v<float>)));

    const auto jitterFor = [](size_t index, size_t axis) -> float
    {
        // Use a hash function so that the jitter is deterministic
        uint64_t x = ((index * 2654435761U) + (axis * 2246822519U)) & 0xFFFFFFFFU;
        x = ((x ^ (x >> 15U)) * 2246822519U) & 0xFFFFFFFFU;
        x = ((x ^ (x >> 13U)) * 3266489917U) & 0xFFFFFFFFU;
        x ^= x >> 16U;

        return (static_cast<float>(x) / static_cast<float>(std::numeric_limits<uint32_t>::max())) - 0.5f;
    };

    for(size_t i = 0; i < numNodes; i++)
    {
        const QVector3D jitter(
            jitterFor(i, 0) * Jitter * SettledEdgeLength,
            jitterFor(i, 1) * Jitter * SettledEdgeLength,
            jitterFor(i, 2) * Jitter * SettledEdgeLength);

        projected.at(i) = ((projected.at(i) - centre) * scale) + jitter;
    }

    for(size_t i = 0; i < numNodes; i++)
        positions().set(nodeIds.at(i), projected.at(i));

    if(dimensionality == Dimensionality::TwoDee)
        positions().flatten(nodeIds);

    return true;
}