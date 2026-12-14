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

#include "hierarchicalclusteringcommand.h"

#include "correlationplugin.h"
#include "correlationdatavector.h"
#include "correlation.h"

#include "shared/utils/container.h"

#include <QtGlobal>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace
{
class Unions
{
private:
    std::vector<size_t> _unions;

public:
    explicit Unions(size_t size) : _unions(size)
    {
        u::iota(_unions, 0);
    }

    size_t find(size_t i)
    {
        if(_unions.at(i) == i)
            return i;

        _unions.at(i) = find(_unions.at(i));
        return _unions.at(i);
    }

    void join(size_t a, size_t b)
    {
        const auto parentA = find(a);
        const auto parentB = find(b);

        if(parentB > parentA)
            _unions.at(parentA) = parentB;
        else
            _unions.at(parentB) = parentA;
    }
};

struct Link
{
    size_t _index;
    size_t _pi;
};
} // namespace

HierarchicalClusteringCommand::HierarchicalClusteringCommand(const std::vector<double>& data,
    size_t numColumns, size_t numRows, CorrelationPluginInstance& correlationPluginInstance) :
    _data(&data), _numColumns(numColumns), _numRows(numRows),
    _correlationPluginInstance(&correlationPluginInstance)
{
    Q_ASSERT(_numColumns > 0 && _numRows > 0);
}

bool HierarchicalClusteringCommand::execute()
{
    ContinuousDataVectors dataColumns;

    for(size_t column = 0; column < _numColumns; column++)
        dataColumns.emplace_back(*_data, column, _numColumns, _numRows);

    for(auto& dataColumn : dataColumns)
        dataColumn.update();

    auto correlation = ContinuousCorrelation::createEuclideanDistance();

    setPhase(QObject::tr("Correlating"));
    const auto matrix = correlation->matrix(dataColumns, {}, this, this);

    if(cancelled())
        return false;

    setPhase(QObject::tr("Clustering"));

    std::vector<double> ls(dataColumns.size());
    std::vector<size_t> ps(dataColumns.size());
    std::vector<double> ms(dataColumns.size());

    ps.at(0) = 0;
    ls.at(0) = std::numeric_limits<double>::infinity();

    uint64_t progress = 0;
    const uint64_t total = (dataColumns.size() * (dataColumns.size() - 1)) / 2;

    // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
    for(size_t i = 1; i < dataColumns.size(); i++)
    {
        ps[i] = i;
        ls[i] = std::numeric_limits<double>::infinity();

        for(size_t j = 0; j < i; j++)
            ms[j] = matrix.valueAt(i, j);

        for(size_t j = 0; j < i; j++)
        {
            const auto pi = ps[j];

            if(ls[j] >= ms[j])
            {
                ms[pi] = std::min(ms[pi], ls[j]);
                ls[j] = ms[j];
                ps[j] = i;
            }
            else
                ms[pi] = std::min(ms[pi], ms[j]);
        }

        for(size_t j = 0; j < i; j++)
        {
            const auto pi = ps[j];

            if(ls[j] >= ls[pi])
                ps[j] = i;

            setProgress(static_cast<int>((progress++ * 100) / total));
        }

        if(cancelled())
            return false;
    }
    // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

    setProgress(-1);

    std::vector<size_t> sortedIndices(dataColumns.size());
    u::iota(sortedIndices, 0);

    std::ranges::sort(sortedIndices,
        [&ls](auto a, auto b) { return ls.at(a) < ls.at(b); });

    std::vector<Link> links;
    links.reserve(dataColumns.size());

    Unions unions(dataColumns.size() * 2);

    // Generate linkage
    for(size_t i = 0; i < dataColumns.size() - 1; i++)
    {
        const auto index = sortedIndices.at(i);
        const auto pi = ps.at(index);

        const auto rIndex = unions.find(index);
        const auto rPi = unions.find(pi);

        links.push_back({._index = rIndex, ._pi = rPi});

        unions.join(index, dataColumns.size() + i);
        unions.join(pi, dataColumns.size() + i);
    }

    // Find leaves
    size_t orderingIndex = 0;
    size_t i = 0;
    std::vector<size_t> current(dataColumns.size());
    current.at(0) = (dataColumns.size() * 2) - 2;
    std::vector<bool> visited(dataColumns.size() * 2);
    std::vector<size_t> ordering(dataColumns.size());

    const auto add = [&](size_t index)
    {
        if(visited.at(index))
            return false;

        visited.at(index) = true;
        if(index >= dataColumns.size())
        {
            current.at(++i) = index;
            return true;
        }

        ordering.at(index) = orderingIndex++;
        return false;
    };

    while(true)
    {
        const auto& link = links.at(current.at(i) - dataColumns.size());

        if(add(link._index) || add(link._pi))
            continue;

        if(i == 0)
            break;

        i--;
    }

    _correlationPluginInstance->setHcOrdering(ordering);

    return true;
}
