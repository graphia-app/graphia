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

#include "nativeloader_legacy.h"

#include "app/legacynames.h"
#include "app/graph/graphmodel.h"

#include "shared/utils/json.h"
#include "shared/utils/string.h"

#include <QByteArray>
#include <QString>

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

// Converts an array indexed by NodeId into the current [{id, value}] form,
// keeping only the nodes that are in the graph
static json graphArrayFrom(const json& jsonArray, const std::set<int>& nodeIds)
{
    json jsonGraphArray = json::array();

    int nodeId = 0;
    for(const auto& value : jsonArray)
    {
        if(nodeIds.contains(nodeId))
            jsonGraphArray.push_back({{"id", nodeId}, {"value", value}});

        nodeId++;
    }

    return jsonGraphArray;
}

// Version 3 and earlier call the ids indexes
static const char* idsKeyFor(const json& jsonUserData)
{
    return jsonUserData.contains("ids") ? "ids" : "indexes";
}

static bool isUserData(const json& jsonUserData)
{
    return jsonUserData.is_object() &&
        jsonUserData.contains(idsKeyFor(jsonUserData)) && jsonUserData[idsKeyFor(jsonUserData)].is_array() &&
        jsonUserData.contains("vectors") && jsonUserData["vectors"].is_array();
}

// Merges one set of user data into another, matching their values by element id
static void mergeUserData(const json& jsonFrom, json& jsonTo)
{
    const std::array<const json*, 2> userDatas{&jsonFrom, &jsonTo};

    std::map<int, size_t> indexes;
    json jsonIds = json::array();

    for(const auto* jsonUserData : userDatas)
    {
        for(const auto& jsonId : (*jsonUserData)[idsKeyFor(*jsonUserData)])
        {
            if(indexes.emplace(jsonId.get<int>(), indexes.size()).second)
                jsonIds.push_back(jsonId); // cppcheck-suppress useStlAlgorithm
        }
    }

    json jsonVectors = json::array();
    json jsonAttributes = json::object();

    for(const auto* jsonUserData : userDatas)
    {
        const auto& jsonUserDataIds = (*jsonUserData)[idsKeyFor(*jsonUserData)];

        for(auto jsonVector : (*jsonUserData)["vectors"])
        {
            if(!jsonVector.is_object() || jsonVector.empty())
                continue;

            auto& jsonValues = jsonVector.begin().value()["values"];
            json jsonMergedValues(std::vector<std::string>(indexes.size()));

            for(size_t i = 0; i < jsonUserDataIds.size() && i < jsonValues.size(); i++)
                jsonMergedValues[indexes.at(jsonUserDataIds[i].get<int>())] = jsonValues[i];

            jsonValues = jsonMergedValues;
            jsonVectors.push_back(jsonVector);
        }

        if(jsonUserData->contains("attributes"))
            jsonAttributes.update((*jsonUserData)["attributes"]);
    }

    jsonTo = {{"ids", jsonIds}, {"vectors", jsonVectors}, {"attributes", jsonAttributes}};
}

// Before version 9, each user data vector was shown as the attribute of the same name, numbered if that
// was taken, and the attribute's saved settings didn't say which vector it showed; this records each
// vector against the attribute it was shown as, so it keeps that name, and returns those names
static std::set<QString> recordUserDataVectorNames(json& jsonUserData)
{
    std::set<QString> attributeNames;

    if(!isUserData(jsonUserData))
        return attributeNames;

    if(!jsonUserData.contains("attributes") || !jsonUserData["attributes"].is_object())
        jsonUserData["attributes"] = json::object();

    auto& jsonAttributes = jsonUserData["attributes"];
    const auto jsonSavedAttributes = jsonAttributes;

    for(const auto& jsonVector : jsonUserData["vectors"])
    {
        if(!jsonVector.is_object() || jsonVector.empty())
            continue;

        const auto& vectorName = jsonVector.begin().key();

        // Dots were replaced, as GraphModel::normalisedAttributeName did, and names that were taken
        // numbered, as u::findUniqueName did; a vector whose attribute has no saved settings keeps its name
        const auto name = QString::fromStdString(vectorName).replace(u'.', u'_');
        auto attributeName = name;

        for(size_t number = 0; number <= jsonSavedAttributes.size(); number++)
        {
            const auto numberedName = number == 0 ? name : u"%1(%2)"_s.arg(name, QString::number(number));

            if(jsonSavedAttributes.contains(numberedName.toStdString()) && !attributeNames.contains(numberedName))
            {
                attributeName = numberedName;
                break;
            }
        }

        jsonAttributes[attributeName.toStdString()]["vector"] = vectorName;
        attributeNames.insert(attributeName);
    }

    return attributeNames;
}

static void renameLegacyNames(json& jsonBody, const GraphModel& graphModel)
{
    std::set<QString> userAttributeNames;

    for(const auto* key : {"userNodeData", "userEdgeData"})
    {
        if(jsonBody.contains(key))
            userAttributeNames.merge(recordUserDataVectorNames(jsonBody[key]));
    }

    LegacyNames legacyNames(
        [&graphModel](const QString& name) { return graphModel.transformFactory(name); },
        [&graphModel](const QString& name) { return graphModel.attributeIsDeclared(name); },
        userAttributeNames);

    if(jsonBody.contains("transforms"))
        renameEachIn(jsonBody["transforms"], [&legacyNames](const QString& transform) { return legacyNames.transform(transform); });

    if(jsonBody.contains("visualisations"))
        renameEachIn(jsonBody["visualisations"], [&legacyNames](const QString& visualisation) { return legacyNames.visualisation(visualisation); });

    if(jsonBody.contains("enrichmentTables") && jsonBody["enrichmentTables"].is_array())
    {
        for(auto& jsonTable : jsonBody["enrichmentTables"])
            legacyNames.renameAttributesIn(jsonTable, {"selectionA", "selectionB"});
    }

    if(jsonBody.contains("ui"))
        legacyNames.renameAttributesIn(jsonBody["ui"], {"lastAdvancedFindAttributeName", "lastFindByAttributeName"});

    if(jsonBody.contains("pluginUiData"))
    {
        auto& jsonPluginUiData = jsonBody["pluginUiData"];

        const auto jsonDecodedPluginUiData = jsonPluginUiData.is_string() ?
            parseJsonFrom(QByteArray::fromHex(QByteArray::fromStdString(jsonPluginUiData.get<std::string>()))) :
            jsonPluginUiData;

        auto jsonRenamedPluginUiData = jsonDecodedPluginUiData;

        // The keys of the plugins' UI data whose values are attribute names, or table columns named after one
        legacyNames.renameAttributesIn(jsonRenamedPluginUiData, {"sortColumn", "hiddenColumns", "columnOrder",
            "plotScaleAttributeName", "plotAveragingAttributeName"});

        if(jsonRenamedPluginUiData != jsonDecodedPluginUiData)
            jsonPluginUiData = jsonRenamedPluginUiData;
    }
}

static bool holdsIntegersBeyond32Bits(const json& jsonVector)
{
    if(!jsonVector.is_object() || !jsonVector.contains("values"))
        return false;

    bool anyBeyond32Bits = false;
    for(const auto& jsonValue : jsonVector["values"])
    {
        const auto value = jsonValue.get<QString>();
        if(value.isEmpty())
            continue;

        bool isIntValue = false;
        const auto intValue = value.toLongLong(&isIntValue);
        if(!isIntValue)
            return false;

        anyBeyond32Bits = anyBeyond32Bits || !std::in_range<int32_t>(intValue);
    }

    return anyBeyond32Bits;
}

// Before version 9, attributes with integers beyond 32 bits were saved as Float; without
// a saved type, their type is that of their values
static void removeFloatTypeOfIntegers(json& jsonUserData)
{
    if(!isUserData(jsonUserData) || !jsonUserData.contains("attributes") || !jsonUserData["attributes"].is_object())
        return;

    for(const auto& jsonVector : jsonUserData["vectors"])
    {
        if(!jsonVector.is_object() || jsonVector.empty() || !holdsIntegersBeyond32Bits(jsonVector.begin().value()))
            continue;

        for(auto& jsonAttribute : jsonUserData["attributes"])
        {
            if(jsonAttribute.contains("vector") && jsonAttribute["vector"] == jsonVector.begin().key() &&
                jsonAttribute.contains("type") && jsonAttribute["type"] == "Float")
            {
                jsonAttribute.erase("type");
            }
        }
    }
}

void upgradeLegacyFormat(json& jsonBody, int version, const GraphModel& graphModel)
{
    if(version < 2 && jsonBody.contains("ui"))
    {
        // There is no UI data of our own, and the plugin's is stored under "ui"
        jsonBody["pluginUiData"] = jsonBody["ui"];
        jsonBody.erase("ui");
    }

    if(version < 4 && jsonBody.contains("graph") && jsonBody["graph"].contains("nodes"))
    {
        // Node names and positions are plain arrays indexed by NodeId
        std::set<int> nodeIds;
        for(const auto& jsonNode : jsonBody["graph"]["nodes"])
        {
            if(jsonNode.contains("id") && jsonNode["id"].is_string() &&
                u::isNumeric(jsonNode["id"].get<std::string>()))
            {
                nodeIds.insert(std::stoi(jsonNode["id"].get<std::string>()));
            }
        }

        if(jsonBody.contains("nodeNames"))
            jsonBody["nodeNames"] = graphArrayFrom(jsonBody["nodeNames"], nodeIds);

        if(jsonBody.contains("layout") && jsonBody["layout"].contains("positions"))
            jsonBody["layout"]["positions"] = graphArrayFrom(jsonBody["layout"]["positions"], nodeIds);
    }

    if(version < 6 && jsonBody.contains("pluginData") && jsonBody["pluginData"].is_object())
    {
        // The user data is stored in the plugin section, and sometimes partly in the body too
        auto& jsonPluginData = jsonBody["pluginData"];

        for(const auto* key : {"userNodeData", "userEdgeData"})
        {
            if(!jsonPluginData.contains(key))
                continue;

            const bool bodyHasUserData = jsonBody.contains(key) && isUserData(jsonBody[key]);

            if(bodyHasUserData && isUserData(jsonPluginData[key]))
                mergeUserData(jsonPluginData[key], jsonBody[key]);
            else if(!bodyHasUserData)
                jsonBody[key] = jsonPluginData[key];

            jsonPluginData.erase(key);
        }
    }

    if(version < 9)
    {
        renameLegacyNames(jsonBody, graphModel);

        for(const auto* key : {"userNodeData", "userEdgeData"})
        {
            if(jsonBody.contains(key))
                removeFloatTypeOfIntegers(jsonBody[key]);
        }
    }
}
