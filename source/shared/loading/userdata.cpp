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

#include "userdata.h"

#include "shared/attributes/iattribute.h"
#include "shared/utils/container.h"
#include "shared/utils/json.h"

#include <QDebug>
#include <QtGlobal>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

QString UserData::firstVectorName() const
{
    if(!_vectorNames.empty())
        return _vectorNames.front();

    return {};
}

size_t UserData::numUserDataVectors() const
{
    return _userDataVectors.size();
}

size_t UserData::numValues() const
{
    return _numValues;
}

static QString normalise(QString name)
{
    if(name.isEmpty())
        return QObject::tr("Unnamed");

    // These may ultimately be used as attribute names, and
    // dots aren't allowed there
    name.replace('.', '_');

    return name;
}

const std::vector<QString>& UserData::vectorNames() const
{
    return _vectorNames;
}

void UserData::add(const QString& name)
{
    const QString normalisedName = normalise(name);
    if(std::ranges::contains(_vectorNames, normalisedName))
        return;

    _vectorNames.emplace_back(normalisedName);
    _userDataVectors.emplace(normalisedName, UserDataVector(normalisedName));
}

void UserData::add(const AttributeDeclaration& declaration)
{
    add(declaration._name);
    declare(declaration);
}

void UserData::declare(const AttributeDeclaration& declaration)
{
    _declaredVectorNames.insert(normalise(declaration._name));
}

QString UserData::undeclaredVectorName(const QString& name) const
{
    if(!vectorIsDeclared(normalise(name)))
        return name;

    return QObject::tr("User %1").arg(name);
}

bool UserData::setValue(size_t index, const QString& name, const QString& value)
{
    QString normalisedName = normalise(name);

    // Make sure the vector exists first
    add(normalisedName);

    const auto it = std::ranges::find_if(_userDataVectors,
        [&normalisedName](const auto& it2) { return it2.first == normalisedName; });

    Q_ASSERT(it != _userDataVectors.end());

    auto& userDataVector = it->second;

    const bool changed = userDataVector.set(index, value);
    _numValues = std::max(_numValues, userDataVector.numValues());

    if(changed)
        emit vectorValuesChanged(name);

    return changed;
}

QVariant UserData::value(size_t index, const QString& name) const
{
    QString normalisedName = normalise(name);
    const auto it = std::ranges::find_if(_userDataVectors,
        [&normalisedName](const auto& it2) { return it2.first == normalisedName; });

    if(it != _userDataVectors.end())
    {
        const auto& userDataVector = it->second;
        const auto& stringValue = userDataVector.get(index);

        switch(userDataVector.type())
        {
        default:
        case UserDataVector::Type::Unknown:
        case UserDataVector::Type::String:
            return stringValue;

        case UserDataVector::Type::Float:
            return stringValue.toDouble();

        case UserDataVector::Type::Int:
            return stringValue.toLongLong();
        }
    }

    return {};
}

size_t UserData::vectorNamesPositionOf(const QString& name) const
{
    const auto it = std::ranges::find(_vectorNames, normalise(name));
    return static_cast<size_t>(std::distance(_vectorNames.begin(), it));
}

UserDataVector* UserData::vector(const QString& name)
{
    QString normalisedName = normalise(name);
    const auto it = std::ranges::find_if(_userDataVectors,
    [&normalisedName](const auto& pair)
    {
        return pair.first == normalisedName;
    });

    return it != _userDataVectors.end() ? &it->second : nullptr;
}

void UserData::setVector(UserDataVector&& other)
{
    const QString normalisedName = normalise(other.name());
    add(normalisedName);
    *vector(normalisedName) = std::move(other);
}

void UserData::setVector(UserDataVector&& other, size_t position)
{
    const QString normalisedName = normalise(other.name());
    setVector(std::move(other));

    u::removeByValue(_vectorNames, normalisedName);
    position = std::min(position, _vectorNames.size());
    _vectorNames.insert(_vectorNames.begin() + static_cast<std::ptrdiff_t>(position), normalisedName);
}

void UserData::remove(const QString& name)
{
    const QString normalisedName = normalise(name);
    _userDataVectors.erase(normalisedName);
    u::removeByValue(_vectorNames, normalisedName);
    _declaredVectorNames.erase(normalisedName);
}

json UserData::save(Progressable& progressable, const std::vector<size_t>& indexes) const
{
    json jsonObject;

    int i = 0;

    std::vector<std::map<std::string, json>> vectors;
    for(const auto& vectorName : _vectorNames)
    {
        const auto& userDataVector = _userDataVectors.at(vectorName);

        std::map<std::string, json> vector;
        vector.emplace(vectorName.toStdString(), userDataVector.save(indexes));
        vectors.emplace_back(vector);
        progressable.setProgress((i++ * 100) / static_cast<int>(_userDataVectors.size()));
    }

    jsonObject["vectors"] = vectors;

    progressable.setProgress(-1);

    return jsonObject;
}

bool UserData::load(const json& jsonObject, Progressable& progressable)
{
    uint64_t i = 0;

    if(!jsonObject["vectors"].is_array())
        return false;

    const auto& vectorsObject = jsonObject["vectors"];
    for(const auto& vector : vectorsObject)
    {
        if(!vector.is_object())
            return false;

        const auto it = vector.begin();

        const QString& name = normalise(QString::fromStdString(it.key()));

        if(std::ranges::contains(_vectorNames, name))
        {
            qDebug() << "WARNING: Duplicate vector name" << name <<
                "encountered when loading UserData, skipping...";
            continue;
        }

        const auto& jsonVector = it.value();

        UserDataVector userDataVector;
        if(!userDataVector.load(name, jsonVector))
            return false;

        _vectorNames.emplace_back(name);
        _userDataVectors.emplace(name, userDataVector);

        progressable.setProgress(static_cast<int>((i++ * 100) / vectorsObject.size()));
    }

    progressable.setProgress(-1);

    for(const auto& userDataVector : _userDataVectors)
        _numValues = std::max(_numValues, userDataVector.second.numValues()); // cppcheck-suppress useStlAlgorithm

    return true;
}
