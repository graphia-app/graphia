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

#include "mcltransform.h"
#include "app/transform/transformedgraph.h"
#include "app/graph/graphmodel.h"
#include "neighbourlists.h"
#include "shared/utils/threadpool.h"

#include <QElapsedTimer>
#include <QDebug>
#include <QtGlobal>

#include <set>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

static const float MCL_PRUNE_LIMIT = 1e-4f;
static const float MCL_CONVERGENCE_LIMIT = 1e-3f;

namespace
{
struct MCLMatrixEntry
{
    uint32_t _row;
    float _value;
};
} // namespace

// Each column's entries are in ascending order of row
using MCLColumn = std::vector<MCLMatrixEntry>;
using MCLMatrix = std::vector<MCLColumn>;

static void normaliseColumn(MCLColumn& column)
{
    if(column.empty())
        return;

    const float sum = std::accumulate(column.begin(), column.end(), 0.0f,
        [](float total, const auto& entry) { return total + entry._value; });

    Q_ASSERT(sum > 0.0f);
    const float reciprocal = 1.0f / sum;

    for(auto& entry : column)
        entry._value = entry._value * reciprocal;
}

static void inflateColumn(MCLColumn& column, float inflation)
{
    for(auto& entry : column)
        entry._value = std::pow(entry._value, inflation);

    normaliseColumn(column);
}

// A normalised column has converged when its values are (nearly) all equal
static bool columnHasConverged(const MCLColumn& column)
{
    float max = 0.0f;
    float sumOfSquares = 0.0f;
    for(const auto& entry : column)
    {
        max = std::max(entry._value, max);
        sumOfSquares += entry._value * entry._value;
    }

    return (max - sumOfSquares) * static_cast<float>(column.size()) <= MCL_CONVERGENCE_LIMIT;
}

namespace
{
struct MCLRowData
{
    // Matrix values are never negative, so a negative value marks a row the column hasn't reached
    static constexpr float Unreached = -1.0f;

    std::vector<float> values;
    std::vector<size_t> indices;
    explicit MCLRowData(size_t columnCount) : values(columnCount, Unreached),
        indices(columnCount, 0UL) {}
};
} // namespace

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
template<typename CancelledFn>
static void expandAndPruneRow(const MCLMatrix& mclMatrix, size_t columnId,
    MCLColumn& expandedColumn, MCLRowData& rowData,
    float minValueCutoff, const CancelledFn& cancelledFn)
{
    const bool DEBUG = false;

    // Perhaps make these changable parameters later
    const size_t RECOVERY_COUNT = 1400;
    const size_t SELECTION_COUNT = 1100;

    size_t nonzeros = 0;

    size_t minIndex = std::numeric_limits<size_t>::max();
    size_t maxIndex = 0UL;

    // Perform multiply and populate prune dependant data structures
    for(const auto& lelem : mclMatrix[columnId])
    {
        if(cancelledFn())
            break;

        // For each column (left)
        for(const auto& relem : mclMatrix[lelem._row])
        {
            // For each column starting at left column index (right)
            const float mult = lelem._value * relem._value;

            if(rowData.values[relem._row] == MCLRowData::Unreached)
            {
                rowData.values[relem._row] = mult;
                // Position in the rowData.values vector
                rowData.indices[nonzeros] = relem._row;
                ++nonzeros;

                minIndex = std::min(static_cast<size_t>(relem._row), minIndex);
                maxIndex = std::max(static_cast<size_t>(relem._row), maxIndex);
            }
            else
                rowData.values[relem._row] += mult;
        }
    }

    if(cancelledFn())
        return;

    if(nonzeros > 0UL)
    {
        Q_ASSERT(minIndex <= maxIndex);

        size_t remainCount = nonzeros;
        float rowPruneSum = 0.0f;
        // Mass is always normalised!
        const float targetMass = 0.9f;

        for(size_t i = 0UL; i < nonzeros; ++i)
        {
            const size_t index = rowData.indices[i];
            if(std::abs(rowData.values[index]) <= minValueCutoff)
            {
                // Remove from the remainCount;
                remainCount--;
            }
            else
            {
                // Calculate pruned sum
                rowPruneSum += rowData.values[index];
            }
        }

        if(DEBUG)
            qDebug() << "RowPruneSum (mass?)" << rowPruneSum << "targetmass" << targetMass;

        auto first = rowData.indices.begin();
        auto last = rowData.indices.begin() + static_cast<std::ptrdiff_t>(nonzeros);

        const auto keepLargest = [&](size_t count)
        {
            count = std::min(count, nonzeros);

            if(count < nonzeros)
            {
                std::nth_element(first, first + static_cast<std::ptrdiff_t>(count), last,
                    [&rowData](size_t i1, size_t i2) { return rowData.values[i1] > rowData.values[i2]; });

                minValueCutoff = rowData.values[rowData.indices[count]];
            }
            else
                minValueCutoff = std::numeric_limits<float>::lowest();

            remainCount = count;
            rowPruneSum = 0;
            for(size_t i = 0UL; i < count; ++i)
                rowPruneSum += rowData.values[rowData.indices[i]];
        };

        if(remainCount != nonzeros && rowPruneSum < targetMass && remainCount < RECOVERY_COUNT)
        {
            // Recover
            if(DEBUG)
                qDebug() << "RECOVERY" << "MASS:" << rowPruneSum;

            keepLargest(RECOVERY_COUNT);
        }
        else if(remainCount > SELECTION_COUNT)
        {
            // Selection prune
            // Refine the cutoff so MAXIMUM SELECTION_COUNT elements remain
            // Should speedtest this vs copy+std::greater<float>
            if(DEBUG)
                qDebug() << "Pre selection Remain" << remainCount << "mass" << rowPruneSum;

            keepLargest(SELECTION_COUNT);

            if(DEBUG)
            {
                qDebug() << "Selection Cutoff" << minValueCutoff;
                qDebug() << "Post selection Remain" << remainCount << "mass" << rowPruneSum;
            }

            Q_ASSERT(remainCount < RECOVERY_COUNT);

            // Do Another recovery if needed
            if(remainCount != nonzeros && rowPruneSum < targetMass)
            {
                if(DEBUG)
                    qDebug() << "RECOVERY 2" << "MASS:" << rowPruneSum;

                keepLargest(RECOVERY_COUNT);
            }
        }

        // Finally, remove unneeded rowData.indices
        if(remainCount < nonzeros)
        {
            if(DEBUG)
            {
                qDebug() << "Prune:" << nonzeros - remainCount;
                qDebug() << "Raw count" << nonzeros;
                qDebug() << "Remain Count" << remainCount;
            }
            for(size_t i = 0UL; i < nonzeros; ++i)
            {
                if(std::abs(rowData.values[rowData.indices[i]]) <= minValueCutoff)
                {
                    rowData.values[rowData.indices[i]] = MCLRowData::Unreached;
                }
                else
                {
                    // Rescale
                    rowData.values[rowData.indices[i]] /= rowPruneSum;
                }
            }
        }

        if(DEBUG)
        {
            qDebug() << columnId << "pruned" << nonzeros - remainCount;
            qDebug() << rowData.values;
        }

        // Populate new matrix
        // If sorting is too big just brute force the whole range
        // If the range is small just do it contiguously
        const float EPSILON = 1e-8f;
        if((2 * nonzeros) < (maxIndex - minIndex))
        {
            std::sort(first, last);

            for(size_t j = 0UL; j<nonzeros; ++j)
            {
                const size_t index = rowData.indices[j];
                if(rowData.values[index] > EPSILON)
                    expandedColumn.push_back({._row = static_cast<uint32_t>(index), ._value = rowData.values[index]});

                rowData.values[index] = MCLRowData::Unreached;
            }
        }
        else
        {
            for(size_t j = minIndex; j <= maxIndex; ++j)
            {
                if(rowData.values[j] > EPSILON)
                    expandedColumn.push_back({._row = static_cast<uint32_t>(j), ._value = rowData.values[j]});

                rowData.values[j] = MCLRowData::Unreached;
            }
        }
    }
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

void MCLTransform::apply(TransformedGraph& target)
{
    const auto granularity = std::get<double>(
                config().parameterByName(u"Granularity"_s)->_value);

    if(_debugIteration)
    {
        QElapsedTimer mclTimer;
        mclTimer.start();
        calculateMCL(static_cast<float>(granularity), target);
        qDebug() << "MCL Elapsed Time" << mclTimer.elapsed();
    }
    else
        calculateMCL(static_cast<float>(granularity), target);
}

namespace
{
class ColumnsIterator
{
public:
    class iterator
    {
    public:
        using value_type = size_t;
        using reference = value_type;
        using pointer = value_type*;
        using iterator_category = std::input_iterator_tag;
        using difference_type = ptrdiff_t;

    private:
        const MCLMatrix* _matrix = nullptr;
        size_t _num = 0;

    public:
        iterator() = default;
        iterator(const MCLMatrix& matrix, size_t num) : _matrix(&matrix), _num(num) {}
        iterator& operator++() { _num = _num + 1; return *this; }
        iterator operator++(int) { iterator retval = *this; ++(*this); return retval; }
        bool operator==(iterator other) const { return _matrix == other._matrix && _num == other._num; }
        bool operator!=(iterator other) const { return !(*this == other); }
        value_type operator*() const { return _num; }
        const iterator* operator->() const { return this; }

        // The number of multiplications needed to expand the column
        uint64_t computeCostHint() const
        {
            const auto& column = (*_matrix).at(_num);
            return std::accumulate(column.begin(), column.end(), uint64_t{1},
                [this](uint64_t sum, const auto& entry) { return sum + (*_matrix).at(entry._row).size(); });
        }
    };

    explicit ColumnsIterator(const MCLMatrix& matrix) : _matrix(&matrix) {}
    iterator begin() const { return {*_matrix, 0}; }
    iterator end() const { return {*_matrix, _matrix->size()}; }

private:
    const MCLMatrix* _matrix;
};
} // namespace

static size_t numNonZeros(const MCLMatrix& matrix)
{
    return std::accumulate(matrix.begin(), matrix.end(), size_t{0},
        [](size_t sum, const auto& column) { return sum + column.size(); });
}

void MCLTransform::calculateMCL(float inflation, TransformedGraph& target)
{
    setPhase(QObject::tr("MCL Initialising"));

    auto nodeCount = target.numNodes();

    const auto& indexToNodeMap = target.nodeIds();
    const NeighbourLists neighbourLists(target, indexToNodeMap);

    MCLMatrix clusterMatrix(nodeCount);

    // Populate the Matrix
    std::vector<uint32_t> connectedIndexes;
    connectedIndexes.reserve(nodeCount);
    for(uint32_t nodeIndex = 0; nodeIndex < nodeCount; nodeIndex++)
    {
        const auto neighbours = neighbourLists.of(nodeIndex);
        connectedIndexes.assign(neighbours.begin(), neighbours.end());

        // Add self loop
        connectedIndexes.push_back(nodeIndex);

        std::ranges::sort(connectedIndexes);
        const auto duplicates = std::ranges::unique(connectedIndexes);
        connectedIndexes.erase(duplicates.begin(), duplicates.end());

        auto& column = clusterMatrix.at(nodeIndex);
        column.reserve(connectedIndexes.size());
        std::ranges::transform(connectedIndexes, std::back_inserter(column),
            [](uint32_t connectedIndex) { return MCLMatrixEntry{._row = connectedIndex, ._value = 1.0f}; });

        normaliseColumn(column);

        // Pre-inflation
        inflateColumn(column, 3.0f);

        std::erase_if(column, [](const auto& entry) { return entry._value < MCL_PRUNE_LIMIT; });
    }

    if(_debugIteration)
        qDebug() << "Pre-prune nnz" << numNonZeros(clusterMatrix);

    MCLMatrix expandedMatrix(nodeCount);

    bool converged = true;
    // Start the MCL loop
    int iter = 0;
    do
    {
        if(cancelled())
            return;

        setPhase(QObject::tr("MCL Iteration %1").arg(QString::number(iter + 1)));

        if(_debugIteration)
            qDebug() << "Iteration" << iter;

        QElapsedTimer threadedTimer;
        if(_debugIteration)
            threadedTimer.start();

        // Threaded expansion
        const ColumnsIterator colIterator(clusterMatrix);

        // To reduce vector allocations for every row we do some magic with rowData
        MCLRowData rowData(nodeCount);

        std::atomic<uint64_t> iteration(0);
        std::atomic<bool> allColumnsConverged(true);
        setProgress(0);

        auto cancelledFn = [this] { return cancelled(); };

        // Capture rowData by value; this gives each thread a copy of rowData, rather re-allocating vectors per row (slow)
        parallel_for(colIterator.begin(), colIterator.end(),
        [&, rowData](size_t column) mutable
        {
            auto& expandedColumn = expandedMatrix.at(column);
            expandedColumn.clear();

            expandAndPruneRow(clusterMatrix, column, expandedColumn,
                rowData, MCL_PRUNE_LIMIT, cancelledFn);

            inflateColumn(expandedColumn, inflation);

            if(!columnHasConverged(expandedColumn))
                allColumnsConverged.store(false, std::memory_order_relaxed);

            setProgress(static_cast<int>((iteration++ * 100) / nodeCount));
        });

        setProgress(-1);

        if(cancelled())
            return;

        std::swap(clusterMatrix, expandedMatrix);
        converged = allColumnsConverged;

        if(_debugIteration)
        {
            qDebug() << "Threaded Expansion time ms" << threadedTimer.restart();
            qDebug() << "Expand nnz" << numNonZeros(clusterMatrix);
        }

        iter++;
    } while(!converged);

    if(_debugIteration)
        qDebug() << iter << "iterations";

    setPhase(QObject::tr("MCL Interpreting"));

    // Interpret the matrix
    std::vector<std::set<size_t>> clusters;
    std::vector<size_t> clusterGroups(nodeCount, 0);
    std::vector<bool> clusterGroupAssigned(nodeCount, false);
    for(size_t k = 0; k < clusterMatrix.size(); ++k)
    {
        for(const auto& entry : clusterMatrix.at(k))
        {
            if(entry._value < MCL_PRUNE_LIMIT)
                continue;

            const auto rowCluster = clusterGroups.at(entry._row);
            const auto columnCluster = clusterGroups.at(k);
            const auto rowClusterAssigned = clusterGroupAssigned.at(entry._row);
            const auto columnClusterAssigned = clusterGroupAssigned.at(k);

            // If no cluster exists, make one
            if(!rowClusterAssigned && !columnClusterAssigned)
            {
                std::set<size_t> newClusterNodeIndex;
                newClusterNodeIndex.insert(entry._row);
                newClusterNodeIndex.insert(k);
                clusters.emplace_back(std::move(newClusterNodeIndex));

                const auto index = clusters.size() - 1;
                clusterGroups.at(entry._row) = index;
                clusterGroups.at(k) = index;
                clusterGroupAssigned.at(entry._row) = true;
                clusterGroupAssigned.at(k) = true;
            }
            else if(rowClusterAssigned)
            {
                if(columnClusterAssigned)
                {
                    if(columnCluster != rowCluster)
                    {
                        // There's overlap with both row and column cluster here
                        // we can preserve overlap in future but for now just
                        // ignore and leave the node in the rowCluster
                    }
                }
                else
                {
                    // Add to row cluster
                    clusterGroups.at(k) = rowCluster;
                    clusterGroupAssigned.at(k) = true;
                    clusters.at(rowCluster).insert(k);
                }
            }
            else if(columnClusterAssigned)
            {
                // Add to Column Cluster
                clusterGroups.at(entry._row) = columnCluster;
                clusterGroupAssigned.at(entry._row) = true;
                clusters.at(columnCluster).insert(entry._row);
            }
        }
    }

    // Sort clusters descending by size
    std::ranges::sort(clusters,
    [](const auto& a, const auto& b)
    {
        if(a.size() == b.size())
            return *a.begin() > *b.begin();

        return a.size() > b.size();
    });

    NodeArray<QString> clusterNames(target);
    NodeArray<int> clusterSizes(target);
    int clusterNumber = 1;
    for(const auto& cluster : clusters)
    {
        for(const auto index : cluster)
        {
            const auto nodeId = indexToNodeMap.at(index);
            const auto clusterName = u"Cluster %1"_s.arg(QString::number(clusterNumber));

            clusterNames[nodeId] = clusterName;
            clusterSizes[nodeId] = static_cast<int>(cluster.size());
        }

        clusterNumber++;
    }

    _graphModel->createAttribute(MCLTransformFactory::clusterAttribute())
        .setDescription(QObject::tr("The MCL cluster in which the node resides."))
        .setStringValueFn([clusterNames](NodeId nodeId) { return clusterNames[nodeId]; })
        .setDisplayValueFns(Attribute::numberedDisplayValueFns(u"Cluster "_s, QObject::tr("Cluster %1")))
        .setValueMissingFn([clusterNames](NodeId nodeId) { return clusterNames[nodeId].isEmpty(); })
        .setFlag(AttributeFlag::FindShared)
        .setFlag(AttributeFlag::Searchable);

    _graphModel->createAttribute(MCLTransformFactory::clusterSizeAttribute())
        .setDescription(QObject::tr("The size of the MCL cluster in which the node resides."))
        .setIntValueFn([clusterSizes](NodeId nodeId) { return clusterSizes[nodeId]; })
        .setFlag(AttributeFlag::AutoRange);
}

std::unique_ptr<GraphTransform> MCLTransformFactory::create(GraphModel& graphModel, const GraphTransformConfig&) const
{
    return std::make_unique<MCLTransform>(&graphModel);
}
