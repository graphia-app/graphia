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

#include "importattributescommand.h"

#include "app/graph/graphmodel.h"
#include "app/graph/mutablegraph.h"

#include "shared/utils/string.h"

#include "../crashhandler.h"

#include <QObject>
#include <QtGlobal>

#include <map>
#include <type_traits>
#include <utility>

using namespace Qt::Literals::StringLiterals;

ImportAttributesCommand::ImportAttributesCommand(GraphModel* graphModel, const QString& keyAttributeName,
    TabularData* data, int keyColumnIndex, const std::vector<int>& importColumnIndices, bool replace) :
    _graphModel(graphModel), _keyAttributeName(keyAttributeName), _data(std::move(*data)),
    _keyColumnIndex(static_cast<size_t>(keyColumnIndex)), _importColumnIndices(importColumnIndices),
    _replace(replace)
{}

QString ImportAttributesCommand::firstAttributeName() const
{
    if(!_createdAttributeNames.empty())
        return _createdAttributeNames.front();

    if(!_replacedUserDataVectors.empty())
        return _replacedUserDataVectors.begin()->name();

    return {};
}

QString ImportAttributesCommand::description() const
{
    return multipleAttributes() ? QObject::tr("Import Attributes") : QObject::tr("Import Attribute");
}

QString ImportAttributesCommand::verb() const
{
    return multipleAttributes() ? QObject::tr("Importing Attributes") : QObject::tr("Importing Attribute");
}

QString ImportAttributesCommand::pastParticiple() const
{
    return multipleAttributes() ?
        QObject::tr("%n Attributes Imported", nullptr, static_cast<int>(numAttributes())) :
        QObject::tr("Attribute %1 Imported").arg(firstAttributeName());
}

QString ImportAttributesCommand::debugDescription() const
{
    QString text = description();

    for(const auto& attributeName : _createdAttributeNames)
        text.append(u"\n  %1"_s.arg(attributeName));

    for(const auto& vector : _replacedUserDataVectors)
        text.append(u"\n  %1 (replaced)"_s.arg(vector.name()));

    return text;
}

bool ImportAttributesCommand::execute()
{
    const AttributeChangesTracker tracker(_graphModel);

    const auto* keyAttribute = _graphModel->attributeByName(_keyAttributeName);
    Q_ASSERT(keyAttribute != nullptr);

    if(keyAttribute == nullptr)
    {
        const auto description = u"ImportAttributesCommand: attribute %1 not found in %2"_s
            .arg(_keyAttributeName, _graphModel->availableAttributeNames().join(' '));
        CrashHandler::instance()->submitMinidump(description);

        return false;
    }

    const auto createAttributes = [&](const auto& elementIds)
    {
        using E = std::remove_reference_t<decltype(elementIds)>::value_type;

        std::map<E, size_t> map;

        int elementIdsProcessed = 0;

        for(const auto elementId : elementIds)
        {
            const auto attributeValue = keyAttribute->stringValueOf(elementId);

            for(size_t row = 1; row < _data.numRows(); row++)
            {
                const auto keyColumnValue = _data.valueAt(_keyColumnIndex, row);

                if(attributeValue == keyColumnValue)
                {
                    map[elementId] = row;
                    break;
                }
            }

            setProgress((++elementIdsProcessed * 100) / static_cast<int>(elementIds.size()));
        }

        setProgress(-1);

        if(map.empty())
            return std::vector<QString>();

        UserElementData<E>* userData = nullptr;

        if constexpr(std::is_same_v<E, NodeId>)
            userData = &_graphModel->userNodeData();
        else if constexpr(std::is_same_v<E, EdgeId>)
            userData = &_graphModel->userEdgeData();

        for(const auto columnIndex : _importColumnIndices)
        {
            auto name = _data.valueAt(static_cast<size_t>(columnIndex), 0);
            const auto* existingVector = userData->vector(name);

            const bool replace = _replace && existingVector != nullptr &&
                existingVector->type() == _data.columnTypeIdentity(static_cast<size_t>(columnIndex)).type();

            if(replace)
                _replacedUserDataVectors.emplace_back(*existingVector);
            else
            {
                name = u::findUniqueName(userData->vectorNames(), name);
                _createdVectorNames.emplace(name);
            }

            for(const auto elementId : elementIds)
            {
                const auto value = map.contains(elementId) ?
                    _data.valueAt(static_cast<size_t>(columnIndex), map.at(elementId)) : QString{};
                userData->setValueBy(elementId, name, value);
            }
        }

        return userData->exposeAsAttributes(*_graphModel);
    };

    if(keyAttribute->elementType() == ElementType::Node)
        _createdAttributeNames = createAttributes(_graphModel->mutableGraph().nodeIds());
    else if(keyAttribute->elementType() == ElementType::Edge)
        _createdAttributeNames = createAttributes(_graphModel->mutableGraph().edgeIds());

    return !_createdAttributeNames.empty() || !_replacedUserDataVectors.empty();
}

void ImportAttributesCommand::undo()
{
    const AttributeChangesTracker tracker(_graphModel);

    for(const auto& attributeName : _createdAttributeNames)
        _graphModel->removeAttribute(attributeName);

    _createdAttributeNames.clear();

    const auto* keyAttribute = _graphModel->attributeByName(_keyAttributeName);
    Q_ASSERT(keyAttribute != nullptr);

    const auto undoUserData = [&](auto& userData)
    {
        for(const auto& vectorName : _createdVectorNames)
            userData.remove(vectorName);

        for(auto&& vector : _replacedUserDataVectors)
            userData.setVector(std::move(vector));
    };

    if(keyAttribute->elementType() == ElementType::Node)
        undoUserData(_graphModel->userNodeData());
    else if(keyAttribute->elementType() == ElementType::Edge)
        undoUserData(_graphModel->userEdgeData());

    _createdVectorNames.clear();
    _replacedUserDataVectors.clear();
}
