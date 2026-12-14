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

#ifndef MATLABFILEPARSER_H
#define MATLABFILEPARSER_H

#include "shared/loading/iparser.h"
#include "shared/loading/tabulardata.h"

#include <matio.h>

#include <QLocale>
#include <QString>
#include <QtGlobal>
#include <QUrl>

#include <cstddef>
#include <cstdint>
#include <type_traits>

class MatLabFileParser : public IParser
{
private:
    TabularData _tabularData;

    template<typename T>
    static QString toString(T value)
    {
        if constexpr(std::is_same_v<T, float>)
        {
            // As a double, a float has digits it was never given, so use the fewest
            // digits that read back as the same float
            for(int precision = 1; precision < 9; precision++)
            {
                auto s = QString::number(value, 'g', precision);
                if(s.toFloat() == value)
                    return s;
            }

            return QString::number(value, 'g', 9);
        }
        else if constexpr(std::is_floating_point_v<T>)
            return QString::number(value, 'g', QLocale::FloatingPointShortest);
        else
            return QString::number(value);
    }

    template<class T>
    bool storeMatVarAsTabularData(const matvar_t* v)
    {
        _tabularData.reset();

        setProgress(-1);

        if(v->class_type == MAT_C_SPARSE)
        {
            const auto* sparseMatrix = reinterpret_cast<mat_sparse_t*>(v->data);

            _tabularData.reserve(3, static_cast<size_t>(sparseMatrix->njc));
            size_t tabularDataRow = 0;

            const auto* dataPtr = reinterpret_cast<const T*>(sparseMatrix->data);

            for(mat_uint32_t i = 0; i < sparseMatrix->njc - 1; i++ )
            {
                if(cancelled())
                    return false;

                const auto row = static_cast<size_t>(i);

                for(mat_uint32_t j = sparseMatrix->jc[i]; j < sparseMatrix->jc[i + 1] && j < sparseMatrix->ndata; j++ )
                {
                    const auto column = static_cast<size_t>(sparseMatrix->ir[j]);

                    T value = *(dataPtr + j);

                    _tabularData.setValueAt(0, tabularDataRow, QString::number(column));
                    _tabularData.setValueAt(1, tabularDataRow, QString::number(row));
                    _tabularData.setValueAt(2, tabularDataRow, toString(value));
                    tabularDataRow++;

                    setProgress(static_cast<int>((i * 100) / sparseMatrix->njc));
                }
            }
        }
        else
        {
            Q_ASSERT(v->class_type >= MAT_C_DOUBLE && v->class_type <= MAT_C_UINT64);

            const size_t numRows = v->dims[0];
            const size_t numColumns = v->dims[1];
            const auto totalIterations = static_cast<uint64_t>(numColumns * numRows);
            uint64_t progress = 0;

            _tabularData.reserve(numColumns, numRows);

            const auto* dataPtr = reinterpret_cast<T*>(v->data);

            // MATLAB stores matrices a column at a time
            for(size_t column = 0; column < numColumns; column++)
            {
                const size_t columnOffset = column * numRows;

                for(size_t row = 0; row < numRows; row++)
                {
                    if(cancelled())
                        return false;

                    T value = *(dataPtr + columnOffset + row);
                    _tabularData.setValueAt(column, row, toString(value));

                    setProgress(static_cast<int>((progress++ * 100) / totalIterations));
                }
            }
        }

        setProgress(-1);
        _tabularData.shrinkToFit();

        return true;
    }

public:
    explicit MatLabFileParser(IParser* parent = nullptr)
    {
        if(parent != nullptr)
            setProgressFn([parent](int percent) { parent->setProgress(percent); });
    }

    bool parse(const QUrl& url, IGraphModel* graphModel = nullptr) override;

    TabularData& tabularData() { return _tabularData; }

    static bool canLoad(const QUrl& url);
};

#endif // MATLABFILEPARSER_H
