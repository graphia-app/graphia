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

#include "featurescaling.h"

#include "shared/loading/iparser.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
struct StandardNormalisationValues
{
    std::vector<double>* mins = nullptr;
    std::vector<double>* maxs = nullptr;
    std::vector<double>* ranges = nullptr;
    std::vector<double>* means = nullptr;
    std::vector<double>* stddevs = nullptr;
};
} // namespace

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
static bool calcStandardValues(const ContinuousDataVectors& dataRows,
    const StandardNormalisationValues& values, IParser* parser = nullptr)
{
    if(dataRows.empty())
        return true;

    const auto numColumns = dataRows.at(0).size();
    const auto numRows = static_cast<double>(dataRows.size());

    if(values.mins != nullptr)
        values.mins->resize(numColumns, std::numeric_limits<double>::max());

    if(values.maxs != nullptr)
        values.maxs->resize(numColumns, std::numeric_limits<double>::lowest());

    if(values.ranges != nullptr)
        values.ranges->resize(numColumns);

    if(values.means != nullptr)
        values.means->resize(numColumns, 0.0);

    if(values.stddevs != nullptr)
        values.stddevs->resize(numColumns, 0.0);

    uint64_t i = 0;

    for(const auto& dataRow : dataRows)
    {
        if(parser != nullptr && parser->cancelled())
            return false;

        for(size_t column = 0; column < numColumns; column++)
        {
            const auto value = dataRow.valueAt(column);

            if(values.mins != nullptr)
                (*values.mins)[column] = std::min((*values.mins)[column], value);

            if(values.maxs != nullptr)
                (*values.maxs)[column] = std::max((*values.maxs)[column], value);

            if(values.means != nullptr)
                (*values.means)[column] += (value / numRows);
        }

        if(parser != nullptr)
            parser->setProgress(static_cast<int>((i * 100) / dataRows.size()));

        i++;
    }

    if(values.ranges != nullptr && values.mins != nullptr && values.maxs != nullptr)
    {
        for(size_t column = 0; column < numColumns; column++)
            (*values.ranges).at(column) = (*values.maxs).at(column) - (*values.mins).at(column);
    }

    if(values.stddevs != nullptr && values.means != nullptr)
    {
        i = 0;

        for(const auto& dataRow : dataRows)
        {
            if(parser != nullptr && parser->cancelled())
                return false;

            for(size_t column = 0; column < numColumns; column++)
            {
                auto deviation = dataRow.valueAt(column) - (*values.means)[column];
                deviation *= deviation;
                (*values.stddevs)[column] += (deviation / numRows);
            }

            if(parser != nullptr)
                parser->setProgress(static_cast<int>((i * 100) / dataRows.size()));

            i++;
        }

        // Variance -> Std. Deviations
        for(size_t column = 0; column < numColumns; column++)
            (*values.stddevs).at(column) = std::sqrt((*values.stddevs).at(column));
    }

    return true;
}

static bool normalise(ContinuousDataVectors& dataRows,
    const std::vector<double>& subtractors,
    const std::vector<double>& denominators,
    IParser* parser)
{
    const auto numColumns = dataRows.at(0).size();

    uint64_t i = 0;

    for(auto& dataRow : dataRows)
    {
        if(parser != nullptr && parser->cancelled())
            return false;

        for(size_t column = 0; column < numColumns; column++)
        {
            if(denominators[column] > 0.0)
            {
                dataRow.setValueAt(column,
                    (dataRow.valueAt(column) - subtractors[column]) / denominators[column]);
            }
            else
                dataRow.setValueAt(column, 0.0);
        }

        if(parser != nullptr)
            parser->setProgress(static_cast<int>((i * 100) / dataRows.size()));

        i++;
    }

    if(parser != nullptr)
        parser->setProgress(-1);

    return true;
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

bool MinMaxNormaliser::process(ContinuousDataVectors& dataRows,
    IParser* parser) const
{
    if(dataRows.empty())
        return true;

    std::vector<double> mins;
    std::vector<double> maxs;
    std::vector<double> ranges;

    if(!calcStandardValues(dataRows, {.mins = &mins, .maxs = &maxs, .ranges = &ranges}, parser))
        return false;

    return normalise(dataRows, mins, ranges, parser);
}

bool MeanNormaliser::process(ContinuousDataVectors& dataRows, IParser* parser) const
{
    if(dataRows.empty())
        return true;

    std::vector<double> mins;
    std::vector<double> maxs;
    std::vector<double> ranges;
    std::vector<double> means;

    if(!calcStandardValues(dataRows, {.mins = &mins, .maxs = &maxs, .ranges = &ranges,
        .means = &means}, parser))
        return false;

    return normalise(dataRows, means, ranges, parser);
}

bool StandardisationNormaliser::process(ContinuousDataVectors& dataRows, IParser* parser) const
{
    if(dataRows.empty())
        return true;

    std::vector<double> mins;
    std::vector<double> maxs;
    std::vector<double> ranges;
    std::vector<double> means;
    std::vector<double> stddevs;

    if(!calcStandardValues(dataRows, {.mins = &mins, .maxs = &maxs, .ranges = &ranges,
        .means = &means, .stddevs = &stddevs}, parser))
        return false;

    return normalise(dataRows, means, stddevs, parser);
}

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
bool UnitScalingNormaliser::process(ContinuousDataVectors& dataRows, IParser* parser) const
{
    if(dataRows.empty())
        return true;

    const auto numColumns = dataRows.at(0).size();

    std::vector<double> vectorLengthColumn(numColumns);

    uint64_t i = 0;

    for(const auto& dataRow : dataRows)
    {
        if(parser != nullptr && parser->cancelled())
            return false;

        for(size_t column = 0; column < numColumns; column++)
        {
            const auto value = dataRow.valueAt(column);
            vectorLengthColumn[column] += (value * value);
        }

        if(parser != nullptr)
            parser->setProgress(static_cast<int>((i * 100) / dataRows.size()));

        i++;
    }

    if(parser != nullptr)
        parser->setProgress(-1);

    for(size_t column = 0; column < numColumns; column++)
        vectorLengthColumn.at(column) = std::sqrt(vectorLengthColumn.at(column));

    i = 0;

    for(auto& dataRow : dataRows)
    {
        if(parser != nullptr && parser->cancelled())
            return false;

        for(size_t column = 0; column < numColumns; column++)
        {
            const auto scaledValue = vectorLengthColumn[column] > 0.0 ?
                dataRow.valueAt(column) / vectorLengthColumn[column] : 0.0;
            dataRow.setValueAt(column, scaledValue);
        }

        if(parser != nullptr)
            parser->setProgress(static_cast<int>((i * 100) / dataRows.size()));

        i++;
    }

    return true;
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
