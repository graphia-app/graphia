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

#include "nativeloader.h"

#include "nativeloader_legacy.h"
#include "nativesaver.h"

#include "app/application.h"
#include "app/graph/graphmodel.h"
#include "app/graph/mutablegraph.h"
#include "app/transform/graphtransformconfigparser.h"

#include "shared/graph/igraphmodel.h"
#include "shared/graph/grapharray_json.h"

#include "shared/plugins/iplugin.h"

#include "shared/utils/scope_exit.h"
#include "shared/utils/source_location.h"
#include "shared/utils/json.h"

#include "shared/loading/userelementdata.h"
#include "shared/loading/jsongraphparser.h"

#include <zlib.h>

#include <QDataStream>
#include <QDebug>
#include <QFile>
#include <QObject>
#include <QRegularExpression>
#include <QVector3D>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>

static bool isCompressed(const QString& filePath)
{
    QFile file(filePath);

    const int GzipHeaderSize = 10;
    if(!file.open(QIODevice::ReadOnly) || file.size() < GzipHeaderSize)
        return false;

    unsigned char header[GzipHeaderSize];

    if(file.read(reinterpret_cast<char*>(header), GzipHeaderSize) != GzipHeaderSize)
        return false;

    // Gzip magic number
    return header[0] == 0x1f && header[1] == 0x8b;
}

static bool decompress(const QString& filePath, QByteArray& byteArray,
                       int maxReadSize = -1, Loader* loader = nullptr)
{
    QFile file(filePath);

    if(!file.open(QIODevice::ReadOnly))
        return false;

    const auto totalBytes = static_cast<uint64_t>(file.size());

    if(totalBytes == 0)
        return false;

    uint64_t bytesRead = 0;
    uint64_t bytesDecompressed = 0;
    QDataStream input(&file);

    z_stream zstream = {};
    auto ret = inflateInit2(&zstream, MAX_WBITS + 32); // 32 means read gzip header/trailer
    if(ret != Z_OK)
        return false;

    const auto atExit = std::experimental::make_scope_exit([&zstream]
    {
       inflateEnd(&zstream);
    });

    const int ChunkSize = 1 << 14;
    std::vector<unsigned char> inBuffer(ChunkSize);
    std::vector<unsigned char> outBuffer(ChunkSize);

    do
    {
        auto numBytes = input.readRawData(reinterpret_cast<char*>(inBuffer.data()), ChunkSize);

        bytesRead += static_cast<uint64_t>(numBytes);

        if(loader != nullptr)
            loader->setProgress(static_cast<int>((bytesRead * 100u) / totalBytes));

        zstream.avail_in = static_cast<uInt>(numBytes);
        if(zstream.avail_in == 0)
            break;

        zstream.next_in = static_cast<z_const Bytef*>(inBuffer.data());

        do
        {
            zstream.avail_out = ChunkSize;
            zstream.next_out = static_cast<Bytef*>(outBuffer.data());

            ret = inflate(&zstream, Z_NO_FLUSH);
            Q_ASSERT(ret != Z_STREAM_ERROR);

            switch(ret)
            {
            case Z_NEED_DICT:
            case Z_DATA_ERROR:
            case Z_MEM_ERROR:
                return false;

            default: break;
            }

            numBytes = ChunkSize - static_cast<int>(zstream.avail_out);
            bytesDecompressed += static_cast<uint64_t>(numBytes);
            byteArray.append(reinterpret_cast<const char*>(outBuffer.data()), static_cast<qsizetype>(numBytes));

            // Check if we've read more than we've been asked to
            if(maxReadSize >= 0 && std::cmp_greater_equal(bytesDecompressed, maxReadSize))
                return true;

        } while(zstream.avail_out == 0);
    } while(ret != Z_STREAM_END);

    return true;
}

static bool load(const QString& filePath, QByteArray& byteArray,
                 int maxReadSize = -1, Loader* loader = nullptr)
{
    if(isCompressed(filePath))
    {
        if(loader != nullptr)
            loader->setPhase(QObject::tr("Decompressing"));

        return decompress(filePath, byteArray, maxReadSize, loader);
    }

    QFile file(filePath);

    if(!file.open(QIODevice::ReadOnly))
        return false;

    auto totalBytes = file.size(); // NOLINT(misc-const-correctness)

    if(totalBytes == 0)
        return false;

    decltype(totalBytes) bytesRead = 0;
    QDataStream input(&file);

    const int ChunkSize = 2 << 16;
    std::vector<unsigned char> buffer(ChunkSize);

    const auto bytesToReserve = maxReadSize >= 0 ?
        std::min(totalBytes, static_cast<decltype(totalBytes)>(maxReadSize)) : totalBytes;
    byteArray.reserve(static_cast<qsizetype>(bytesToReserve));

    do
    {
        const auto numBytes = input.readRawData(reinterpret_cast<char*>(buffer.data()), ChunkSize);
        byteArray.append(reinterpret_cast<char*>(buffer.data()), static_cast<qsizetype>(numBytes));

        bytesRead += numBytes;

        if(loader != nullptr)
            loader->setProgress(static_cast<int>((bytesRead * 100u) / totalBytes));

        // Check if we've read more than we've been asked to
        if(maxReadSize >= 0 && bytesRead >= maxReadSize)
            return true;

    } while(!input.atEnd());

    return true;
}

namespace
{
struct Header
{
    int _version = -1;
    QString _pluginName;
    int _pluginDataVersion = -1;
};
} // namespace

static bool parseHeader(const QUrl& url, Header* header = nullptr)
{
    if(!url.isLocalFile())
        return false;

    QByteArray byteArray;

    if(!load(url.toLocalFile(), byteArray, NativeSaver::MaxHeaderSize))
        return false;

    // byteArray now has a JSON fragment that hopefully includes the header
    QString fragment(byteArray);

    // Strip off the leading [
    static const QRegularExpression re(uR"(^\s*\[\s*)"_s);
    fragment.replace(re, {});

    int position = 0;
    int braceDepth = 0;
    bool inQuotes = false;
    bool escaping = false;
    for(const auto character : fragment)
    {
        if(!escaping)
        {
            switch(character.toLatin1())
            {
            case '{': braceDepth++; break;
            case '}': braceDepth--; break;
            case '"': inQuotes = !inQuotes; break;
            case '\\': escaping = true; break;
            default: break;
            }
        }
        else
            escaping = false;

        position++;

        if(braceDepth == 0)
            break;
    }

    const QString headerString = fragment.left(position);
    auto headerByteArray = headerString.toUtf8();
    json jsonHeader = json::parse(headerByteArray.begin(), headerByteArray.end(), nullptr, false);

    if(jsonHeader.is_discarded() || jsonHeader.is_null() || !jsonHeader.is_object())
        return false;

    if(!jsonHeader.contains("version") || !jsonHeader["version"].is_number_integer())
        return false;

    if(!jsonHeader.contains("pluginName") || !jsonHeader["pluginName"].is_string())
        return false;

    if(!jsonHeader.contains("pluginDataVersion") || !jsonHeader["pluginDataVersion"].is_number_integer())
        return false;

    if(header != nullptr)
    {
        header->_version            = jsonHeader["version"];
        header->_pluginName         = QString::fromStdString(jsonHeader["pluginName"]);
        header->_pluginDataVersion  = jsonHeader["pluginDataVersion"];
    }

    return true;
}

static std::unique_ptr<TransformCache> transformCacheFrom(const json& jsonResults, GraphModel& graphModel)
{
    auto transformCache = std::make_unique<TransformCache>(graphModel);

    for(const auto& jsonResult : jsonResults)
    {
        try
        {
            TransformCache::Result result;
            result._index = jsonResult.at("index").get<int>();
            result._precursorHash = jsonResult.at("precursorHash").get<QString>();

            GraphTransformConfigParser parser;
            if(!parser.parse(jsonResult.at("config").get<QString>()))
                continue;

            result._config = parser.result();

            for(const auto& [requestedName, assignedName] : jsonResult.at("assignedAttributeNames").items())
                result._assignedAttributeNames.emplace(QString::fromStdString(requestedName), assignedName.get<QString>());

            bool success = true;
            for(const auto& [name, jsonAttribute] : jsonResult.at("attributes").items())
            {
                const auto attributeName = QString::fromStdString(name);

                Attribute attribute;
                success = attribute.load(jsonAttribute);
                if(!success)
                    break;

                const auto* declaration = graphModel.attributeDeclaration(result.requestedAttributeName(attributeName));
                if(declaration != nullptr)
                {
                    attribute.setDisplayName(declaration->_displayName)
                        .setDisplayValueFns(declaration->_displayValueFns);
                }

                result._addedOrChangedAttributes.emplace(attributeName, attribute);
            }

            if(success)
                transformCache->addLoaded(std::move(result));
        }
        catch(const json::exception& e)
        {
            // The transform will be applied instead
            qDebug() << "Failed to load transform result" << e.what();
        }
    }

    return transformCache;
}

bool Loader::parse(const QUrl& url, IGraphModel* igraphModel)
{
    try
    {
        return parseNativeFile(url, igraphModel);
    }
    catch(const json::exception& e)
    {
        // A value isn't of the expected type
        setFailureReason(QObject::tr("Invalid content: %1").arg(QString::fromStdString(e.what())));
    }

    return false;
}

bool Loader::parseNativeFile(const QUrl& url, IGraphModel* igraphModel)
{
    auto* graphModel = dynamic_cast<GraphModel*>(igraphModel);

    Q_ASSERT(graphModel != nullptr);
    if(graphModel == nullptr)
        return false;

    Header header;
    if(!parseHeader(url, &header))
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    const auto version = header._version;

    if(version > NativeSaver::Version)
    {
        setFailureReason(QObject::tr("It was saved using a newer version of %1. "
            "Please visit the %1 website to upgrade.")
            .arg(Application::name()));
        return false;
    }

    QByteArray byteArray;

    if(!load(url.toLocalFile(), byteArray, -1, this))
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    setProgress(-1);
    setPhase(QObject::tr("Parsing"));

    auto jsonArray = parseJsonFrom(byteArray, this);

    byteArray.clear();

    if(cancelled())
        return false;

    if(jsonArray.is_null() || !jsonArray.is_array())
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    if(jsonArray.size() != 2)
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    const auto allObjects = std::ranges::all_of(jsonArray,
    [](const auto& i)
    {
       return i.is_object();
    });

    if(!allObjects)
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    auto& jsonBody = jsonArray.at(1);
    upgradeLegacyFormat(jsonBody, version, *graphModel);

    if(jsonBody.contains("infiniteParse"))
    {
        while(!cancelled())
        {
            using namespace std::chrono_literals;
            std::this_thread::sleep_for(1000ms);
        }

        return false;
    }

    if(!jsonBody.contains("graph") || !jsonBody["graph"].is_object())
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    const auto& jsonGraph = jsonBody["graph"];

    if(!JsonGraphParser::parseGraphObject(jsonGraph, graphModel, *this, "useElementIdsLiterally"_yes))
        return false;

    setProgress(-1);

    if(jsonBody.contains("nodeNames"))
    {
        u::forEachJsonGraphArray(jsonBody["nodeNames"], [graphModel](NodeId nodeId, const QString& nodeName)
        {
            if(graphModel->mutableGraph().containsNodeId(nodeId))
                graphModel->setNodeName(nodeId, nodeName);
        });
    }

    if(jsonBody.contains("userNodeData") && jsonBody["userNodeData"].is_object() &&
        !graphModel->userNodeData().load(jsonBody["userNodeData"], *this))
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    if(jsonBody.contains("userEdgeData") && jsonBody["userEdgeData"].is_object() &&
        !graphModel->userEdgeData().load(jsonBody["userEdgeData"], *this))
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    if(jsonBody.contains("transforms"))
    {
        for(const auto& transform : jsonBody["transforms"])
            _transforms.append(QString::fromStdString(transform));
    }

    // Only loading transform results when the file version matches the application
    // version prevents us from restoring potentially stale ones
    if(version == NativeSaver::Version && jsonBody.contains("transformResults"))
        _transformCache = transformCacheFrom(jsonBody["transformResults"], *graphModel);

    if(jsonBody.contains("visualisations"))
    {
        for(const auto& visualisation : jsonBody["visualisations"])
            _visualisations.append(QString::fromStdString(visualisation));
    }

    if(jsonBody.contains("projection"))
        _projection = jsonBody["projection"];

    if(jsonBody.contains("2dshading"))
        _shading2D = jsonBody["2dshading"];

    if(jsonBody.contains("3dshading"))
        _shading3D = jsonBody["3dshading"];

    if(jsonBody.contains("bookmarks"))
    {
        const auto bookmarks = jsonBody["bookmarks"];
        for(auto bookmarkIt = bookmarks.begin(); bookmarkIt != bookmarks.end(); ++bookmarkIt)
        {
            const QString name = QString::fromStdString(bookmarkIt.key());
            const auto& array = bookmarkIt.value();

            if(array.is_array())
            {
                NodeIdSet nodeIds;

                for(const auto& nodeId : array)
                    nodeIds.insert(nodeId.get<int>());

                _bookmarks.insert({name, nodeIds});
            }
        }
    }

    if(jsonBody.contains("log"))
        _log = QString::fromStdString(jsonBody["log"]);

    if(jsonBody.contains("enrichmentTables"))
    {
        for(const auto& tableModel : jsonBody["enrichmentTables"])
        {
            auto& data = _enrichmentTableData.emplace_back();

            // If Data is empty then it's just an empty table
            if(tableModel.contains("data"))
            {
                for(const auto& dataRow : tableModel["data"])
                {
                    if(dataRow.is_null())
                    {
                        qDebug() << "null dataRow in enrichment table";
                        continue;
                    }

                    if(dataRow.size() != EnrichmentTableModel::Results::NumResultColumns)
                    {
                        qDebug() << "enrichment table dataRow has the wrong number of values";
                        continue;
                    }

                    auto& row = data._table.emplace_back();
                    row.reserve(dataRow.size());

                    for(const auto& value : dataRow)
                    {
                        if(value.is_number())
                            row.emplace_back(value.get<std::double_t>());
                        else
                            row.emplace_back(QString::fromStdString(value.get<std::string>()));
                    }
                }
            }

            if(tableModel.contains("selectionA"))
                data._selectionA = QString::fromStdString(tableModel["selectionA"]);

            if(tableModel.contains("selectionB"))
                data._selectionB = QString::fromStdString(tableModel["selectionB"]);
        }
    }

    if(jsonBody.contains("layout"))
    {
        const auto& jsonLayout = jsonBody["layout"];

        if(jsonLayout.contains("algorithm"))
            _layoutName = QString::fromStdString(jsonLayout["algorithm"]);

        if(jsonLayout.contains("settings"))
        {
            const auto settings = jsonLayout["settings"];
            for(auto settingsIt = settings.begin(); settingsIt != settings.end(); ++settingsIt)
            {
                const QString name = QString::fromStdString(settingsIt.key());
                const auto& value = settingsIt.value();

                if(value.is_number())
                    _layoutSettings.push_back({._name = name, ._value = value});
            }
        }

        if(jsonLayout.contains("positions"))
        {
            _nodePositions = std::make_unique<ExactNodePositions>(graphModel->mutableGraph());

            u::forEachJsonGraphArray(jsonLayout["positions"], [this, graphModel](NodeId nodeId, const json& position)
            {
                if(!graphModel->mutableGraph().containsNodeId(nodeId))
                    return;

                _nodePositions->set(nodeId, QVector3D(
                    position.at(0),
                    position.at(1),
                    position.at(2)));
            });
        }

        _layoutPaused = jsonLayout["paused"];
    }

    if(jsonBody.contains("nodeSize"))
        graphModel->setNodeSize(jsonBody["nodeSize"]);

    if(jsonBody.contains("edgeSize"))
        graphModel->setEdgeSize(jsonBody["edgeSize"]);

    if(jsonBody.contains("textSize"))
        graphModel->setTextSize(jsonBody["textSize"]);

    if(jsonBody.contains("ui"))
    {
        const auto& jsonUiDataJsonValue = jsonBody["ui"];

        if(jsonUiDataJsonValue.is_object() || jsonUiDataJsonValue.is_array())
            _uiData = QByteArray::fromStdString(jsonUiDataJsonValue.dump());
        else
        {
            setGenericFailureReason(CURRENT_SOURCE_LOCATION);
            return false;
        }
    }

    if(!jsonBody.contains("pluginData"))
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    const auto& pluginDataJsonValue = jsonBody["pluginData"];

    QByteArray pluginData;

    if(pluginDataJsonValue.is_object() || pluginDataJsonValue.is_array())
        pluginData = QByteArray::fromStdString(pluginDataJsonValue.dump());
    else if(pluginDataJsonValue.is_string())
        pluginData = QByteArray::fromHex(QByteArray::fromStdString(pluginDataJsonValue));
    else
    {
        setGenericFailureReason(CURRENT_SOURCE_LOCATION);
        return false;
    }

    // Save some memory
    jsonBody.erase("pluginData");

    if(header._pluginDataVersion > _pluginInstance->plugin()->dataVersion())
    {
        setFailureReason(QObject::tr("Produced using a newer version of the plugin '%1'. Please upgrade.")
            .arg(_pluginInstance->plugin()->displayName()));
        return false;
    }

    if(!_pluginInstance->load(pluginData, header._pluginDataVersion, graphModel->mutableGraph(), *this))
    {
        if(!_pluginInstance->failureReason().isEmpty())
            setFailureReason(_pluginInstance->failureReason());
        else if(!failureReason().isEmpty())
            setFailureReason(failureReason());

        return false;
    }

    if(jsonBody.contains("pluginUiData"))
    {
        const auto& pluginUiDataJsonValue = jsonBody["pluginUiData"];

        if(pluginUiDataJsonValue.is_object() || pluginUiDataJsonValue.is_array())
            _pluginUiData = QByteArray::fromStdString(pluginUiDataJsonValue.dump());
        else if(pluginUiDataJsonValue.is_string())
            _pluginUiData = QByteArray::fromHex(QByteArray::fromStdString(pluginUiDataJsonValue));
        else
        {
            setGenericFailureReason(CURRENT_SOURCE_LOCATION);
            return false;
        }

        _pluginUiDataVersion = header._pluginDataVersion;
    }

    return true;
}

void Loader::setPluginInstance(IPluginInstance* pluginInstance)
{
    _pluginInstance = pluginInstance;
}

const ExactNodePositions* Loader::nodePositions() const
{
    return _nodePositions.get();
}

QString Loader::pluginNameFor(const QUrl& url)
{
    Header header;
    if(parseHeader(url, &header))
        return header._pluginName;

    return {};
}

bool Loader::canOpen(const QUrl& url)
{
    if(!url.isLocalFile())
        return false;

    Header header;
    const auto result = parseHeader(url, &header);

    return result;
}
