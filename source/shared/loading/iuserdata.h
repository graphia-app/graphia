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

#ifndef IUSERDATA_H
#define IUSERDATA_H

#include <QString>
#include <QVariant>

#include <cstddef>
#include <vector>

struct AttributeDeclaration;

class IUserData
{
public:
    virtual ~IUserData() = default;

    virtual QString firstVectorName() const = 0;

    virtual size_t numUserDataVectors() const = 0;
    virtual size_t numValues() const = 0;

    virtual const std::vector<QString>& vectorNames() const = 0;

    virtual void add(const QString& name) = 0;
    virtual void add(const AttributeDeclaration& declaration) = 0;
    virtual void declare(const AttributeDeclaration& declaration) = 0;

    // The name of the vector to hold the values of an attribute that isn't declared, such as one
    // from a file, which is prefixed if a declared vector has its name, to keep their values apart
    virtual QString undeclaredVectorName(const QString& name) const = 0;

    virtual QVariant value(size_t index, const QString& name) const = 0;
    virtual bool setValue(size_t index, const QString& name, const QString& value) = 0;
};

#endif // IUSERDATA_H
