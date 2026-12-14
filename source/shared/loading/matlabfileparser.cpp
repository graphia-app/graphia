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

#include "matlabfileparser.h"

#include "shared/utils/source_location.h"

#include <QObject>

namespace
{
struct MatLabMatrix
{
    matvar_t* _var = nullptr;

    bool operator>(const MatLabMatrix& other) const
    {
        const auto area = _var != nullptr ? _var->dims[0] * _var->dims[1] : 0;
        const auto otherArea = other._var != nullptr ? other._var->dims[0] * other._var->dims[1] : 0;

        return area > otherArea;
    }
};
} // namespace

static MatLabMatrix findBiggestMatrix(matvar_t* v, MatLabMatrix& m, bool& complexFound)
{
    switch(v->class_type)
    {
    case MAT_C_STRUCT:
    {
        for(auto i = 0u; i < Mat_VarGetNumberOfFields(v); i++)
        {
            auto* field = Mat_VarGetStructFieldByIndex(v, i, 0);
            findBiggestMatrix(field, m, complexFound);
        }
        break;
    }

    case MAT_C_SPARSE:
    case MAT_C_DOUBLE:
    case MAT_C_SINGLE:
    case MAT_C_INT8:
    case MAT_C_UINT8:
    case MAT_C_INT16:
    case MAT_C_UINT16:
    case MAT_C_INT32:
    case MAT_C_UINT32:
    case MAT_C_INT64:
    case MAT_C_UINT64:
    {
        if(v->rank != 2)
            break;

        // Complex values are stored differently, and have no meaning as weights or data
        if(v->isComplex != 0)
        {
            complexFound = true;
            break;
        }

        const MatLabMatrix candidate{._var = v};
        if(candidate > m)
            m = candidate;

        break;
    }

    // Ignore everything else
    case MAT_C_OBJECT:
    case MAT_C_CHAR:
    case MAT_C_EMPTY:
    case MAT_C_FUNCTION:
    case MAT_C_OPAQUE:
    case MAT_C_CELL:
    default:
        break;
    }

    return m;
}

static MatLabMatrix findBiggestMatrix(matvar_t* v, bool& complexFound)
{
    MatLabMatrix m;
    return findBiggestMatrix(v, m, complexFound);
}

bool MatLabFileParser::parse(const QUrl& url, IGraphModel*)
{
    setProgress(-1);

    auto* matFile = Mat_Open(url.toLocalFile().toUtf8().data(), MAT_ACC_RDONLY);

    if(matFile == nullptr)
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    // Find the biggest matrix in the file, keeping only the variable that contains it
    MatLabMatrix biggestMatrix;
    matvar_t* biggestMatrixVar = nullptr;
    matvar_t* matVar = nullptr;
    bool complexFound = false;

    while((matVar = Mat_VarReadNext(matFile)) != nullptr)
    {
        const auto candidate = findBiggestMatrix(matVar, complexFound);

        if(candidate > biggestMatrix)
        {
            Mat_VarFree(biggestMatrixVar);
            biggestMatrix = candidate;
            biggestMatrixVar = matVar;
        }
        else
            Mat_VarFree(matVar);
    }

    Mat_Close(matFile);

    bool result = false;

    if(biggestMatrix._var != nullptr)
    {
        const auto* v = biggestMatrix._var;

        switch(v->data_type)
        {
        case MAT_T_DOUBLE:  result = storeMatVarAsTabularData<double>(v); break;
        case MAT_T_SINGLE:  result = storeMatVarAsTabularData<float>(v); break;
        case MAT_T_INT64:   result = storeMatVarAsTabularData<mat_int64_t>(v); break;
        case MAT_T_UINT64:  result = storeMatVarAsTabularData<mat_uint64_t>(v); break;
        case MAT_T_INT32:   result = storeMatVarAsTabularData<mat_int32_t>(v); break;
        case MAT_T_UINT32:  result = storeMatVarAsTabularData<mat_uint32_t>(v); break;
        case MAT_T_INT16:   result = storeMatVarAsTabularData<mat_int16_t>(v); break;
        case MAT_T_UINT16:  result = storeMatVarAsTabularData<mat_uint16_t>(v); break;
        case MAT_T_INT8:    result = storeMatVarAsTabularData<mat_int8_t>(v); break;
        case MAT_T_UINT8:   result = storeMatVarAsTabularData<mat_uint8_t>(v); break;
        default:
            setGenericFailureReason(CURRENT_SOURCE_LOCATION);
            break;
        }
    }
    else if(complexFound)
        setFailureReason(QObject::tr("The file contains only matrices of complex numbers, which can't be loaded."));
    else
        setFailureReason(QObject::tr("The file contains no matrices."));

    Mat_VarFree(biggestMatrixVar);

    return result;
}

bool MatLabFileParser::canLoad(const QUrl& url)
{
    auto* matFile = Mat_Open(url.toLocalFile().toUtf8().data(), MAT_ACC_RDONLY);

    if(matFile == nullptr)
        return false;

    Mat_Close(matFile);
    return true;
}
