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

#ifndef GRAPHRENDERERCORE_H
#define GRAPHRENDERERCORE_H

#include "openglfunctions.h"
#include "graphrenderertypes.h"
#include "ambientocclusion.h"
#include "approximateedgeshading.h"
#include "depthprepass.h"
#include "edgecullresults.h"
#include "elementshaders.h"
#include "frameaccumulator.h"
#include "looporientations.h"
#include "nodegeometry.h"
#include "screenpass.h"
#include "screentexture.h"
#include "smaaantialiasing.h"
#include "splatcompositor.h"
#include "texelbuffer.h"

#include "primitives/impostorquads.h"
#include "primitives/rectangle.h"

#include "app/ui/visualisations/elementvisual.h"

#include "shared/utils/flags.h"
#include "shared/utils/namedbool.h"

#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QRect>
#include <QSize>
#include <QMatrix4x4>
#include <QVector2D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

class ScreenshotRenderer;
class GlyphMap;
class QOpenGLContext;

struct GPUGraphData : OpenGLFunctions
{
    GPUGraphData();
    ~GPUGraphData() override;

    void initialise(QOpenGLShaderProgram& nodesShader,
        QOpenGLShaderProgram& edgesShader,
        QOpenGLShaderProgram& loopsShader,
        QOpenGLShaderProgram& textShader);
    void prepareVertexBuffers();
    void prepareNodeVAO(QOpenGLShaderProgram& shader);
    void prepareEdgeVAO(QOpenGLShaderProgram& shader);
    void prepareLoopVAO(QOpenGLShaderProgram& shader);
    void prepareTextVAO(QOpenGLShaderProgram& shader);

    bool prepareRenderBuffers(int width, int height, GLuint depthTexture);
    void copyState(const GPUGraphData &gpuGraphData, QOpenGLShaderProgram &nodesShader,
        QOpenGLShaderProgram &edgesShader, QOpenGLShaderProgram &loopsShader, QOpenGLShaderProgram &textShader);

    void reset();
    void resetNodes();
    void finishBuild();
    void clearFramebuffer(GLbitfield buffers = GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    void clearDepthbuffer();
    void drawToFramebuffer();

    void upload();

    struct NodeData;
    struct EdgeData;
    struct LoopData;
    struct GlyphData;

    void addNode(const NodeData& nodeData, float size);
    void addEdge(const EdgeData& edgeData);
    void addLoop(const LoopData& loopData);
    void addGlyph(const GlyphData& glyphData);

    size_t numNodes() const;
    size_t numEdges() const;
    size_t numLoops() const;
    size_t numGlyphs() const;

    Primitive::ImpostorQuads _nodeQuad{1};
    Primitive::ImpostorQuads _edgeQuads{2};
    Primitive::ImpostorQuads _loopQuad{1};
    EdgeCullResults _edgeCullResults;
    Primitive::Rectangle _rectangle;

    float alpha() const;
    float selectionAlpha() const;

    float componentAlpha() const;
    float unhighlightAlpha() const;

    bool unused() const;
    bool empty() const;
    bool invisible() const;

    bool hasGraphElements() const;

    using Color = ElementVisual::Color;

    struct NodeData
    {
        int _nodeIndex = -1;
        int _component = -1;
        Color _outerColor = {};
        Color _innerColor = {};
        float _selected = 0.0f;

        bool operator==(const NodeData&) const = default;
    };

    struct EdgeData
    {
        int _sourceIndex = -1;
        int _targetIndex = -1;
        int _edgeType = -1;
        int _component = -1;
        float _size = -1.0f;
        Color _outerColor = {};
        Color _innerColor = {};
        float _selected = 0.0f;

        bool operator==(const EdgeData&) const = default;
    };

    struct LoopData
    {
        int _nodeIndex = -1;
        int _orientationIndex = -1;
        int _component = -1;
        float _size = -1.0f;
        Color _outerColor = {};
        Color _innerColor = {};
        float _selected = 0.0f;

        bool operator==(const LoopData&) const = default;
    };

    struct GlyphData
    {
        int _component = -1;
        float _textureCoord[2] = {0.0f, 0.0f};
        int _textureLayer = -1;
        int _anchorNodes[2] = {-1, -1};
        float _basePosition[3] = {0.0f, 0.0f, 0.0f};
        float _glyphOffset[2] = {0.0f, 0.0f};
        float _glyphSize[2] = {0.0f, 0.0f};
        float _glyphScale = 0.0f;
        float _textHeight = 0.0f;
        float _color[3] = {0.0f, 0.0f, 0.0f};
    };

    // There are two alpha values so that we can split the alpha blended layers
    // depending on their purpose. The rendering occurs in order based on _componentAlpha,
    // going from opaque to transparent, then resorting to _unhighlightAlpha in the same order,
    // when the values of _componentAlpha match
    float _componentAlpha = 0.0f;
    float _unhighlightAlpha = 0.0f;

    bool _isOverlay = false;

    struct ElementExtents
    {
        float _smallestNodeSize = std::numeric_limits<float>::max();
        float _largestNodeSize = 0.0f;
        float _totalNodeSize = 0.0f;

        bool _hasArrowHeads = false;
        float _smallestEdgeSize = std::numeric_limits<float>::max();
        float _largestEdgeSize = 0.0f;

        float _smallestLoopSize = std::numeric_limits<float>::max();
        float _largestLoopSize = 0.0f;
    };

    ElementExtents _extents;

    // Which elements a build changed, since they were last uploaded
    struct ChangedRange
    {
        size_t _from = std::numeric_limits<size_t>::max();
        size_t _to = 0; // Exclusive

        void add(size_t index) { _from = std::min(_from, index); _to = std::max(_to, index + 1); }
        void limitTo(size_t size) { _to = std::min(_to, size); }
        bool empty() const { return _from >= _to; }
    };

    std::vector<NodeData> _nodeData;
    size_t _numNodesAdded = 0;
    ChangedRange _changedNodes;
    int _nodeVBOBytes = -1;
    QOpenGLBuffer _nodeVBO;

    std::vector<GlyphData> _glyphData;
    float _tallestTextHeight = 0.0f;
    QOpenGLBuffer _textVBO;

    std::vector<EdgeData> _edgeData;
    size_t _numEdgesAdded = 0;
    ChangedRange _changedEdges;
    int _edgeVBOBytes = -1;
    QOpenGLBuffer _edgeVBO;

    std::vector<LoopData> _loopData;
    size_t _numLoopsAdded = 0;
    ChangedRange _changedLoops;
    int _loopVBOBytes = -1;
    QOpenGLBuffer _loopVBO;

    TexelBuffer& elementComponents();
    TexelBuffer _elementComponents;
    bool _elementComponentsStale = true;

    bool _elementsSelected = false;

    GLuint _fbo = 0;
    GLuint _colorTexture = 0;
    GLuint _elementTexture = 0;

    // Which part of its element each pixel shows
    GLuint _subElementTexture = 0;

    GLuint _selectionTexture = 0;
};

class GraphRendererCore : public OpenGLFunctions
{
    friend class ScreenshotRenderer;

public:
    GraphRendererCore();
    ~GraphRendererCore() override;

private:
    QOpenGLContext* _context = nullptr;

    int _width = 0;
    int _height = 0;

    std::array<GPUGraphData, 7> _gpuGraphData;

    QOpenGLShaderProgram _sdfShader;
    QOpenGLShaderProgram _sdfBlocksShader;

    class SdfCache
    {
    public:
        std::optional<std::vector<uchar>> find(size_t key) const;
        void add(size_t key, std::vector<uchar> pixels);

    private:
        mutable std::mutex _mutex;
        std::deque<std::pair<size_t, std::vector<uchar>>> _entries;
    };

    static SdfCache _sdfCache;

    ElementShaders& _elementShaders = ElementShaders::forCurrentShareGroup();
    QOpenGLShaderProgram _textShader;

    QOpenGLShaderProgram _screenShader;
    QOpenGLShaderProgram _outlineShader;
    QOpenGLShaderProgram _selectionShader;

    QOpenGLShaderProgram _compositeElementShader;
    ScreenPass _screenPass;

    ScreenTexture _composite{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR};
    ScreenTexture _compositeElements{GL_RG32F, GL_RG, GL_FLOAT, GL_NEAREST};
    bool _antialiasing = true;
    SmaaAntialiasing _smaaAntialiasing;

    ScreenTexture _smoothedSelection{GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR};
    SplatCompositor _splatCompositor{ElementShaders::glUnit(ElementShaders::Unit::NearestNode)};

    AmbientOcclusion _ambientOcclusion;
    AmbientOcclusionMode _ambientOcclusionMode = AmbientOcclusionMode::SmoothShadingOnly;

    GLuint _depthTexture = 0;

    DepthPrepass _depthPrepass;

    ApproximateEdgeShading _approximateEdgeShading;

    struct ComponentData
    {
        QMatrix4x4 _modelViewMatrix;
        QMatrix4x4 _projectionMatrix;
        float _distance = 0.0f;
        float _lightScale = 0.0f;
        float _radius = 0.0f;

        bool operator==(const ComponentData&) const = default; // clazy:exclude=compare-member-check
    };

    std::vector<ComponentData> _componentData;
    std::vector<ComponentData> _accumulatedComponentData;
    TexelBuffer _componentDataTexels;
    QVector2D _componentDataSampleOffset;

    Shading _shading = Shading::Smooth;

    float _outlineScale = 1.0f;
    float _viewportFraction = 1.0f;

    QOpenGLShaderProgram _selectionMarkerShader;
    QOpenGLBuffer _selectionMarkerDataBuffer;
    QOpenGLVertexArrayObject _selectionMarkerDataVAO;

    QOpenGLVertexArrayObject _screenQuadVAO;
    QOpenGLBuffer _screenQuadDataBuffer;

    void prepareSelectionMarkerVAO();
    void prepareScreenQuad();

    std::vector<size_t> gpuGraphDataRenderOrder() const;

    void bindComponentDataTexture(GLenum textureUnit, QOpenGLShaderProgram& shader);
    void bindNodeGeometryTexture(GLenum textureUnit, QOpenGLShaderProgram& shader);

    struct PixelScaleRange
    {
        float _minimum = 0.0f;
        float _maximum = 0.0f;
    };

    PixelScaleRange pixelScaleRange() const;

    // Which levels of detail a layer may draw, from how narrow and wide its elements
    // can be on screen; each element picks its own level in the shader
    DetailLevels requiredDetailLevels(const GPUGraphData& gpuGraphData, const PixelScaleRange& pixelScale) const;

    bool _shadersCompiled = false;
    static DetailLevels allDetailLevels(const GPUGraphData& gpuGraphData);

    void renderEdges(GPUGraphData& gpuGraphData, const DetailLevels& levels);
    void renderSplats(GPUGraphData& gpuGraphData, const DetailLevels& levels);

    void renderToLayer(GPUGraphData& gpuGraphData);
    void renderNodesWithShader(QOpenGLShaderProgram& shader, GPUGraphData& gpuGraphData,
        NamedBool<"asPoints"> asPoints = "asPoints"_no);
    void bindEdgeParameters(GPUGraphData& gpuGraphData);
    void releaseEdgeParameters(GPUGraphData& gpuGraphData);

    enum class CullingResults : uint8_t { None, VisibleRanges, VisibleRangesAndPrepassHits };

    void renderEdgesWithShader(QOpenGLShaderProgram& shader, GPUGraphData& gpuGraphData,
        CullingResults cullingResults = CullingResults::None);
    void renderLoopsWithShader(QOpenGLShaderProgram& shader, GPUGraphData& gpuGraphData);
    bool cullHiddenEdgeStretches(GPUGraphData& gpuGraphData);
    void fitEdgeShading(GPUGraphData& gpuGraphData);
    void renderAmbientOcclusion(GPUGraphData& gpuGraphData, float radius);
    bool ambientOcclusionApplied() const;
    float ambientOcclusionRadius() const;

    void uploadComponentDataWithOffset(QVector2D sampleOffset);
    DetailThresholds detailThresholds() const;

    void compositeElements();
    void compositeLayer(QOpenGLShaderProgram& shader, float alpha,
        std::initializer_list<GLuint> textures);

    void prepare();

protected:
    FrameAccumulator _frameAccumulator;
    NodeGeometry _nodeGeometry;
    LoopOrientations _loopOrientations;

    bool makeContextCurrent();

    int width() const { return _width; }
    int height() const { return _height; }

    void resizeScreenQuad(int width, int height);
    bool resize(int width, int height);

    GPUGraphData* gpuGraphDataForAlpha(float componentAlpha, float unhighlightAlpha);
    GPUGraphData* gpuGraphDataForOverlay(float alpha);
    void resetGPUGraphData();
    void resetGPUNodeData();
    void uploadGPUGraphData();

    void resetGPUComponentData();
    void appendGPUComponentData(const QMatrix4x4& modelViewMatrix,
        const QMatrix4x4& projectionMatrix,
        float distance, float lightScale, float radius);
    void uploadGPUComponentData();

    void uploadNodeGeometry();

    void setAntialiasing(bool enabled) { _antialiasing = enabled; }

    size_t numElementsDrawn() const;

    Shading shading() const;
    void setShading(Shading shading);

    AmbientOcclusionMode ambientOcclusionMode() const { return _ambientOcclusionMode; }
    void setAmbientOcclusionMode(AmbientOcclusionMode ambientOcclusionMode);
    void setMaximumAmbientOcclusionReach(int pixels) { _ambientOcclusion.setMaximumReach(pixels); }
    void setLogicalPixelScale(int scale) { _ambientOcclusion.setTexelScale(scale); }

    float outlineScale() const { return _outlineScale; }
    void setOutlineScale(float outlineScale);

    void setViewportFraction(float viewportFraction) { _viewportFraction = viewportFraction; }

    void renderText(GPUGraphData& gpuGraphData, const PixelScaleRange& pixelScale);
    void renderGraph();
    void render2D(QRect selectionRect = {});

    enum class Type : unsigned char
    {
        None        = 0x0,
        Color       = 0x1,
        Selection   = 0x2,
        All = Color | Selection
    };

    void compositeInto(GLuint framebuffer, Flags<Type> type = Type::All);

    QSize renderSdfTexture(const GlyphMap& glyphMap, GLuint texture);
    virtual GLuint sdfTexture() const = 0;
};

#endif // GRAPHRENDERERCORE_H
