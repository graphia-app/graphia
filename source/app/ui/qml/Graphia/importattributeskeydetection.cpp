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

#include "importattributeskeydetection.h"

#include <QFuture>
#include <QtConcurrentRun>
#include <QString>
#include <cstddef>

using namespace Qt::Literals::StringLiterals;

ImportAttributesKeyDetection::ImportAttributesKeyDetection()
{
    connect(&_watcher, &QFutureWatcher<QVariantMap>::started, this, &ImportAttributesKeyDetection::busyChanged);
    connect(&_watcher, &QFutureWatcher<QVariantMap>::finished, this, [this]
    {
        _result = _watcher.result();
        emit resultChanged();
    });
    connect(&_watcher, &QFutureWatcher<QVariantMap>::finished, this, &ImportAttributesKeyDetection::busyChanged);
}

ImportAttributesKeyDetection::~ImportAttributesKeyDetection()
{
    _watcher.waitForFinished();
}

void ImportAttributesKeyDetection::start()
{
    uncancel();

    const QFuture<QVariantMap> future = QtConcurrent::run([this]
    {
        QString bestAttributeName;
        size_t bestColumnIndex = 0;
        int bestPercent = 0;

        const auto attributeNames = _document->availableAttributeNames(
            static_cast<int>(ElementType::NodeAndEdge), static_cast<int>(ValueType::Identifier));

        auto typeIdentities = _tabularData->columnTypeIdentities();

        for(size_t columnIndex = 0; columnIndex < _tabularData->numColumns(); columnIndex++)
        {
            const auto type = typeIdentities.at(columnIndex).type();
            if(type != TypeIdentity::Type::String && type != TypeIdentity::Type::Int)
                continue;

            for(const auto& attributeName : attributeNames)
            {
                // Don't match against any non-user defined attributes
                if(!_document->attribute(attributeName).value(u"userDefined"_s).toBool())
                    continue;

                const auto values = _document->allAttributeValues(attributeName);

                if(values.empty())
                    continue;

                const auto percent = _tabularData->columnMatchPercentage(columnIndex, values);

                // If we already have an equivalent match, prefer the one with the shorter attribute name
                if(percent == bestPercent && attributeName.size() > bestAttributeName.size())
                    continue;

                // If we already have an equivalent match, prefer the earlier column
                if(percent == bestPercent && columnIndex > bestColumnIndex)
                    continue;

                if(percent >= bestPercent)
                {
                    bestAttributeName = attributeName;
                    bestColumnIndex = columnIndex;
                    bestPercent = percent;
                }

                // Can't improve on 100%!
                if(bestPercent >= 100 || cancelled())
                    break;
            }

            if(bestPercent >= 100 || cancelled())
                break;
        }

        if(cancelled())
            return QVariantMap{};

        return QVariantMap{{u"attributeName"_s, bestAttributeName},
            {u"column"_s, static_cast<int>(bestColumnIndex)}, {u"percent"_s, bestPercent}};
    });

    _watcher.setFuture(future);
}

void ImportAttributesKeyDetection::reset()
{
    _result = {};
    emit resultChanged();
}
