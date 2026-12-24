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

#include "graphrenderercore.h"

#include "app/preferences.h"

#include "glyphmap.h"
#include "shadertools.h"

#include "app/ui/document.h"

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QHashFunctions>
#include <QImage>
#include <QOpenGLContext>
#include <QPoint>
#include <QString>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QtGlobal>

#include <algorithm>
#include <iterator>
#include <limits>
#include <numeric>
#include <ranges>

using namespace Qt::Literals::StringLiterals;

namespace
{
struct TextureFormatAndType
{
    GLenum _format = 0;
    GLenum _type = 0;
};

TextureFormatAndType textureFormatAndTypeFor(GLint internalFormat)
{
    TextureFormatAndType tfat;

    switch(internalFormat)
    {
    case GL_RGBA:               tfat = {._format = GL_RGBA,            ._type = GL_UNSIGNED_BYTE}; break;
    case GL_RG32F:              tfat = {._format = GL_RG,              ._type = GL_FLOAT};         break;
    case GL_R8:                 tfat = {._format = GL_RED,             ._type = GL_UNSIGNED_BYTE}; break;
    case GL_DEPTH_COMPONENT32F: tfat = {._format = GL_DEPTH_COMPONENT, ._type = GL_FLOAT};         break;

    default: qFatal("Unhandled OpenGL internal format");
    }

    return tfat;
}

void setupTexture(OpenGLFunctions* t, GLuint& texture, int width, int height, GLint internalFormat)
{
    if(texture == 0)
        t->glGenTextures(1, &texture);

    t->glBindTexture(GL_TEXTURE_2D, texture);

    const auto tfat = textureFormatAndTypeFor(internalFormat);
    t->glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, tfat._format, tfat._type, nullptr);

    t->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    t->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    t->glBindTexture(GL_TEXTURE_2D, 0);
}
} // namespace

GPUGraphData::GPUGraphData()
{
    resolveOpenGLFunctions();
}

void GPUGraphData::initialise(QOpenGLShaderProgram& nodesShader,
                              QOpenGLShaderProgram& edgesShader,
                              QOpenGLShaderProgram& loopsShader,
                              QOpenGLShaderProgram& textShader)
{
    _nodeQuad.create(nodesShader);
    _edgeQuads.create(edgesShader);
    _loopQuad.create(loopsShader);

    _rectangle.create(textShader);

    prepareVertexBuffers();
    prepareNodeVAO(nodesShader);
    prepareEdgeVAO(edgesShader);
    prepareLoopVAO(loopsShader);
    prepareTextVAO(textShader);
}

GPUGraphData::~GPUGraphData()
{
    if(_fbo != 0)
    {
        glDeleteFramebuffers(1, &_fbo);
        _fbo = 0;
    }

    if(_colorTexture != 0)
    {
        glDeleteTextures(1, &_colorTexture);
        _colorTexture = 0;
    }

    if(_elementTexture != 0)
    {
        glDeleteTextures(1, &_elementTexture);
        _elementTexture = 0;
    }

    if(_subElementTexture != 0)
    {
        glDeleteTextures(1, &_subElementTexture);
        _subElementTexture = 0;
    }

    if(_selectionTexture != 0)
    {
        glDeleteTextures(1, &_selectionTexture);
        _selectionTexture = 0;
    }
}

void GPUGraphData::prepareVertexBuffers()
{
    if(!_nodeVBO.isCreated())
    {
        _nodeVBO.create();
        _nodeVBO.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    }

    if(!_textVBO.isCreated())
    {
        _textVBO.create();
        _textVBO.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    }

    if(!_edgeVBO.isCreated())
    {
        _edgeVBO.create();
        _edgeVBO.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    }

    if(!_loopVBO.isCreated())
    {
        _loopVBO.create();
        _loopVBO.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    }
}

void GPUGraphData::prepareTextVAO(QOpenGLShaderProgram& shader)
{
    _rectangle.vertexArrayObject()->bind();
    shader.bind();
    _textVBO.bind();

    shader.enableAttributeArray("component");
    shader.enableAttributeArray("textureCoord");
    shader.enableAttributeArray("textureLayer");
    shader.enableAttributeArray("anchorNodes");
    shader.enableAttributeArray("basePosition");
    shader.enableAttributeArray("glyphOffset");
    shader.enableAttributeArray("glyphSize");
    shader.enableAttributeArray("glyphScale");
    shader.enableAttributeArray("textHeight");
    shader.enableAttributeArray("color");

    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("component")),              1, GL_INT,  sizeof(GlyphData),
                             reinterpret_cast<const void*>(offsetof(GlyphData, _component))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("textureCoord",    GL_FLOAT, offsetof(GlyphData, _textureCoord),      2,          sizeof(GlyphData));
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("textureLayer")),           1, GL_INT,  sizeof(GlyphData),
                             reinterpret_cast<const void*>(offsetof(GlyphData, _textureLayer))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("anchorNodes")),            2, GL_INT,  sizeof(GlyphData),
                             reinterpret_cast<const void*>(offsetof(GlyphData, _anchorNodes))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("basePosition",    GL_FLOAT, offsetof(GlyphData, _basePosition),      3,          sizeof(GlyphData));
    shader.setAttributeBuffer("glyphOffset",     GL_FLOAT, offsetof(GlyphData, _glyphOffset),       2,          sizeof(GlyphData));
    shader.setAttributeBuffer("glyphSize",       GL_FLOAT, offsetof(GlyphData, _glyphSize),         2,          sizeof(GlyphData));
    shader.setAttributeBuffer("glyphScale",      GL_FLOAT, offsetof(GlyphData, _glyphScale),        1,          sizeof(GlyphData));
    shader.setAttributeBuffer("textHeight",      GL_FLOAT, offsetof(GlyphData, _textHeight),        1,          sizeof(GlyphData));
    shader.setAttributeBuffer("color",           GL_FLOAT, offsetof(GlyphData, _color),             3,          sizeof(GlyphData));
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("component")),               1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("textureCoord")),            1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("textureLayer")),            1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("anchorNodes")),             1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("basePosition")),            1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("glyphOffset")),             1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("glyphSize")),               1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("glyphScale")),              1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("textHeight")),              1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("color")),                   1);

    _textVBO.release();
    shader.release();
    _rectangle.vertexArrayObject()->release();
}

void GPUGraphData::prepareNodeVAO(QOpenGLShaderProgram& shader)
{
    _nodeQuad.vertexArrayObject()->bind();
    shader.bind();

    _nodeVBO.bind();
    shader.enableAttributeArray("nodeIndex");
    shader.enableAttributeArray("component");
    shader.enableAttributeArray("outerColor");
    shader.enableAttributeArray("innerColor");
    shader.enableAttributeArray("selected");
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("nodeIndex")),      1, GL_INT,  sizeof(NodeData),
                          reinterpret_cast<const void*>(offsetof(NodeData, _nodeIndex))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("component")),      1, GL_INT,  sizeof(NodeData),
                          reinterpret_cast<const void*>(offsetof(NodeData, _component))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribPointer(static_cast<GLuint>(shader.attributeLocation("outerColor")),      4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(NodeData),
                          reinterpret_cast<const void*>(offsetof(NodeData, _outerColor))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribPointer(static_cast<GLuint>(shader.attributeLocation("innerColor")),      4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(NodeData),
                          reinterpret_cast<const void*>(offsetof(NodeData, _innerColor))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("selected",     GL_FLOAT, offsetof(NodeData, _selected),      1,          sizeof(NodeData));
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("nodeIndex")),       1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("component")),       1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("innerColor")),      1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("outerColor")),      1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("selected")),        1);
    _nodeVBO.release();

    shader.release();
    _nodeQuad.vertexArrayObject()->release();
}

void GPUGraphData::prepareEdgeVAO(QOpenGLShaderProgram& shader)
{
    _edgeQuads.vertexArrayObject()->bind();
    shader.bind();

    _edgeVBO.bind();
    shader.enableAttributeArray("sourceIndex");
    shader.enableAttributeArray("targetIndex");
    shader.enableAttributeArray("edgeType");
    shader.enableAttributeArray("component");
    shader.enableAttributeArray("size");
    shader.enableAttributeArray("outerColor");
    shader.enableAttributeArray("innerColor");
    shader.enableAttributeArray("selected");
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("sourceIndex")),        1, GL_INT,  sizeof(EdgeData),
                            reinterpret_cast<const void*>(offsetof(EdgeData, _sourceIndex))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("targetIndex")),        1, GL_INT,  sizeof(EdgeData),
                            reinterpret_cast<const void*>(offsetof(EdgeData, _targetIndex))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("edgeType")),           1, GL_INT,  sizeof(EdgeData),
                            reinterpret_cast<const void*>(offsetof(EdgeData, _edgeType))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("component")),          1, GL_INT,  sizeof(EdgeData),
                           reinterpret_cast<const void*>(offsetof(EdgeData, _component))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("size",           GL_FLOAT, offsetof(EdgeData, _size),            1,          sizeof(EdgeData));
    glVertexAttribPointer(static_cast<GLuint>(shader.attributeLocation("outerColor")),          4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(EdgeData),
                            reinterpret_cast<const void*>(offsetof(EdgeData, _outerColor))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribPointer(static_cast<GLuint>(shader.attributeLocation("innerColor")),          4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(EdgeData),
                            reinterpret_cast<const void*>(offsetof(EdgeData, _innerColor))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("selected",       GL_FLOAT, offsetof(EdgeData, _selected),        1,          sizeof(EdgeData));
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("sourceIndex")),         1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("targetIndex")),         1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("edgeType")),            1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("component")),           1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("size")),                1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("outerColor")),          1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("innerColor")),          1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("selected")),            1);
    _edgeVBO.release();

    shader.release();
    _edgeQuads.vertexArrayObject()->release();
}

void GPUGraphData::prepareLoopVAO(QOpenGLShaderProgram& shader)
{
    _loopQuad.vertexArrayObject()->bind();
    shader.bind();

    _loopVBO.bind();
    shader.enableAttributeArray("nodeIndex");
    shader.enableAttributeArray("orientationIndex");
    shader.enableAttributeArray("component");
    shader.enableAttributeArray("size");
    shader.enableAttributeArray("outerColor");
    shader.enableAttributeArray("innerColor");
    shader.enableAttributeArray("selected");
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("nodeIndex")),          1, GL_INT,  sizeof(LoopData),
                            reinterpret_cast<const void*>(offsetof(LoopData, _nodeIndex))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("orientationIndex")),   1, GL_INT,  sizeof(LoopData),
                            reinterpret_cast<const void*>(offsetof(LoopData, _orientationIndex))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribIPointer(static_cast<GLuint>(shader.attributeLocation("component")),          1, GL_INT,  sizeof(LoopData),
                           reinterpret_cast<const void*>(offsetof(LoopData, _component))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("size",           GL_FLOAT, offsetof(LoopData, _size),            1,          sizeof(LoopData));
    glVertexAttribPointer(static_cast<GLuint>(shader.attributeLocation("outerColor")),          4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(LoopData),
                            reinterpret_cast<const void*>(offsetof(LoopData, _outerColor))); // NOLINT(performance-no-int-to-ptr)
    glVertexAttribPointer(static_cast<GLuint>(shader.attributeLocation("innerColor")),          4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(LoopData),
                            reinterpret_cast<const void*>(offsetof(LoopData, _innerColor))); // NOLINT(performance-no-int-to-ptr)
    shader.setAttributeBuffer("selected",       GL_FLOAT, offsetof(LoopData, _selected),        1,          sizeof(LoopData));
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("nodeIndex")),           1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("orientationIndex")),    1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("component")),           1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("size")),                1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("outerColor")),          1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("innerColor")),          1);
    glVertexAttribDivisor(static_cast<GLuint>(shader.attributeLocation("selected")),            1);
    _loopVBO.release();

    shader.release();
    _loopQuad.vertexArrayObject()->release();
}

bool GPUGraphData::prepareRenderBuffers(int width, int height, GLuint depthTexture)
{
    setupTexture(this, _colorTexture,      width, height, GL_RGBA);
    setupTexture(this, _elementTexture,    width, height, GL_RG32F);
    setupTexture(this, _subElementTexture, width, height, GL_R8);
    setupTexture(this, _selectionTexture,  width, height, GL_RGBA);

    // SMAA and the outline read the selection part way between its texels
    glBindTexture(GL_TEXTURE_2D, _selectionTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);

    if(_fbo == 0)
        glGenFramebuffers(1, &_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _colorTexture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, _elementTexture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, _subElementTexture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT3, GL_TEXTURE_2D, _selectionTexture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,  GL_TEXTURE_2D, depthTexture, 0);

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    const bool fboValid = (status == GL_FRAMEBUFFER_COMPLETE);
    Q_ASSERT(fboValid);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return fboValid;
}

void GPUGraphData::reset()
{
    _componentAlpha = 0.0f;
    _unhighlightAlpha = 0.0f;
    _isOverlay = false;
    _elementsSelected = false;
    _extents = {};
    _numNodesAdded = 0;
    _numEdgesAdded = 0;
    _numLoopsAdded = 0;
    _glyphData.clear();
    _tallestTextHeight = 0.0f;
}

void GPUGraphData::clearFramebuffer(GLbitfield buffers)
{
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);

    GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};
    glDrawBuffers(4, static_cast<GLenum*>(drawBuffers));

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(buffers);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GPUGraphData::clearDepthbuffer()
{
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);

    GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0, GL_NONE, GL_NONE, GL_COLOR_ATTACHMENT3};
    glDrawBuffers(4, static_cast<GLenum*>(drawBuffers));

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_DEPTH_BUFFER_BIT);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GPUGraphData::drawToFramebuffer()
{
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);

    GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};
    glDrawBuffers(4, static_cast<GLenum*>(drawBuffers));
}

void GPUGraphData::resetNodes()
{
    _elementsSelected = false;
    _extents._smallestNodeSize = std::numeric_limits<float>::max();
    _extents._largestNodeSize = 0.0f;
    _extents._totalNodeSize = 0.0f;
    _numNodesAdded = 0;
    _numEdgesAdded = _edgeData.size();
    _numLoopsAdded = _loopData.size();
    _glyphData.clear();
    _tallestTextHeight = 0.0f;
}

void GPUGraphData::finishBuild()
{
    _nodeData.resize(_numNodesAdded);
    _edgeData.resize(_numEdgesAdded);
    _loopData.resize(_numLoopsAdded);
    _changedNodes.limitTo(_numNodesAdded);
    _changedEdges.limitTo(_numEdgesAdded);
    _changedLoops.limitTo(_numLoopsAdded);
}

template<typename T>
static void _write(std::vector<T>& elements, size_t& numAdded, GPUGraphData::ChangedRange& changed, const T& element)
{
    const auto index = numAdded++;

    if(index < elements.size())
    {
        if(elements.at(index) == element) // clazy:exclude=compare-member-check
            return;

        elements.at(index) = element;
    }
    else
        elements.push_back(element);

    changed.add(index);
}

template<typename T>
static bool _upload(QOpenGLBuffer& buffer, const std::vector<T>& elements, GPUGraphData::ChangedRange& changed, int& bufferBytes)
{
    const auto bytes = static_cast<int>(elements.size() * sizeof(T));
    bool uploaded = false;

    buffer.bind();

    if(bytes != bufferBytes)
    {
        // A whole buffer is sent only when its size changes, otherwise just the stretch that did
        buffer.allocate(elements.data(), bytes);
        bufferBytes = bytes;
        uploaded = true;
    }
    else if(!changed.empty())
    {
        buffer.write(static_cast<int>(changed._from * sizeof(T)), &elements.at(changed._from),
            static_cast<int>((changed._to - changed._from) * sizeof(T)));
        uploaded = true;
    }

    buffer.release();
    changed = {};

    return uploaded;
}

void GPUGraphData::upload()
{
    const bool nodesUploaded = _upload(_nodeVBO, _nodeData, _changedNodes, _nodeVBOBytes);
    const bool edgesUploaded = _upload(_edgeVBO, _edgeData, _changedEdges, _edgeVBOBytes);
    const bool loopsUploaded = _upload(_loopVBO, _loopData, _changedLoops, _loopVBOBytes);

    _textVBO.bind();
    _textVBO.allocate(_glyphData.data(), static_cast<int>(_glyphData.size() * sizeof(GlyphData)));
    _textVBO.release();

    if(nodesUploaded || edgesUploaded || loopsUploaded)
        _elementComponentsStale = true;
}

TexelBuffer& GPUGraphData::elementComponents()
{
    if(!_elementComponentsStale)
        return _elementComponents;

    // Padded out to whole texels
    std::vector<GLfloat> elementComponents;
    elementComponents.reserve(_nodeData.size() + _edgeData.size() + _loopData.size() + 3);

    const auto componentOf = [](const auto& elementData) { return static_cast<GLfloat>(elementData._component); };
    std::ranges::transform(_nodeData, std::back_inserter(elementComponents), componentOf);
    std::ranges::transform(_edgeData, std::back_inserter(elementComponents), componentOf);
    std::ranges::transform(_loopData, std::back_inserter(elementComponents), componentOf);

    elementComponents.resize((elementComponents.size() + 3) / 4 * 4);
    _elementComponents.upload(elementComponents);
    _elementComponentsStale = false;

    return _elementComponents;
}

size_t GPUGraphData::numNodes() const
{
    return _nodeData.size();
}

size_t GPUGraphData::numEdges() const
{
    return _edgeData.size();
}

size_t GPUGraphData::numLoops() const
{
    return _loopData.size();
}

void GPUGraphData::addNode(const NodeData& nodeData, float size)
{
    _write(_nodeData, _numNodesAdded, _changedNodes, nodeData);
    _extents._smallestNodeSize = std::min(_extents._smallestNodeSize, size);
    _extents._largestNodeSize = std::max(_extents._largestNodeSize, size);
    _extents._totalNodeSize += size;
}

void GPUGraphData::addEdge(const EdgeData& edgeData)
{
    _write(_edgeData, _numEdgesAdded, _changedEdges, edgeData);
    _extents._hasArrowHeads = _extents._hasArrowHeads || edgeData._edgeType == static_cast<int>(EdgeVisualType::Arrow);
    _extents._smallestEdgeSize = std::min(_extents._smallestEdgeSize, edgeData._size);
    _extents._largestEdgeSize = std::max(_extents._largestEdgeSize, edgeData._size);
}

void GPUGraphData::addLoop(const LoopData& loopData)
{
    _write(_loopData, _numLoopsAdded, _changedLoops, loopData);
    _extents._smallestLoopSize = std::min(_extents._smallestLoopSize, loopData._size);
    _extents._largestLoopSize = std::max(_extents._largestLoopSize, loopData._size);
}

void GPUGraphData::addGlyph(const GlyphData& glyphData)
{
    _glyphData.push_back(glyphData);
    _tallestTextHeight = std::max(_tallestTextHeight, glyphData._textHeight);
}

size_t GPUGraphData::numGlyphs() const
{
    return _glyphData.size();
}

float GPUGraphData::alpha() const
{
    return _componentAlpha * _unhighlightAlpha;
}

float GPUGraphData::selectionAlpha() const
{
    return ((_componentAlpha * 1.0f) + (_unhighlightAlpha * 2.0f)) / 3.0f;
}

float GPUGraphData::componentAlpha() const
{
    return _componentAlpha;
}

float GPUGraphData::unhighlightAlpha() const
{
    return _unhighlightAlpha;
}

bool GPUGraphData::unused() const
{
    return _componentAlpha == 0.0f && _unhighlightAlpha == 0.0f;
}

bool GPUGraphData::empty() const
{
    return _nodeData.empty() && _edgeData.empty() && _loopData.empty() && _glyphData.empty();
}

bool GPUGraphData::invisible() const
{
    return alpha() <= 0.0f || empty();
}

bool GPUGraphData::hasGraphElements() const
{
    return !_nodeData.empty() || !_edgeData.empty() || !_loopData.empty();
}

void GPUGraphData::copyState(const GPUGraphData& gpuGraphData,
    QOpenGLShaderProgram& nodesShader,
    QOpenGLShaderProgram& edgesShader,
    QOpenGLShaderProgram& loopsShader,
    QOpenGLShaderProgram& textShader)
{
    _componentAlpha = gpuGraphData._componentAlpha;
    _unhighlightAlpha = gpuGraphData._unhighlightAlpha;
    _isOverlay = gpuGraphData._isOverlay;
    _extents = gpuGraphData._extents;
    _nodeData = gpuGraphData._nodeData;
    _glyphData = gpuGraphData._glyphData;
    _tallestTextHeight = gpuGraphData._tallestTextHeight;
    _edgeData = gpuGraphData._edgeData;
    _loopData = gpuGraphData._loopData;
    _numNodesAdded = _nodeData.size();
    _numEdgesAdded = _edgeData.size();
    _numLoopsAdded = _loopData.size();
    _elementsSelected = gpuGraphData._elementsSelected;

    // Cause VBO to be recreated
    _fbo = 0;
    _colorTexture = 0;
    _elementTexture = 0;
    _subElementTexture = 0;
    _selectionTexture = 0;

    _edgeVBO.destroy();
    _loopVBO.destroy();
    _nodeVBO.destroy();
    _textVBO.destroy();
    _nodeVBOBytes = -1;
    _edgeVBOBytes = -1;
    _loopVBOBytes = -1;

    initialise(nodesShader, edgesShader, loopsShader, textShader);
}

GraphRendererCore::GraphRendererCore() :
    _context(QOpenGLContext::currentContext())
{
    resolveOpenGLFunctions();

    ShaderTools::loadShaderProgram(_screenShader, u":/shaders/fullscreen.vert"_s, u":/shaders/screen.frag"_s);
    ShaderTools::loadShaderProgram(_outlineShader, u":/shaders/fullscreen.vert"_s, u":/shaders/outline.frag"_s);
    _outlineShader.bind();
    _outlineShader.setUniformValue("blendWeights", 1);
    _outlineShader.release();
    ShaderTools::loadShaderProgram(_selectionShader, u":/shaders/fullscreen.vert"_s, u":/shaders/selection.frag"_s);
    ShaderTools::loadShaderProgram(_compositeElementShader, u":/shaders/fullscreen.vert"_s,
        u":/shaders/compositeelement.frag"_s);
    _compositeElementShader.bind();
    _compositeElementShader.setUniformValue("subElementTexture", 1);
    _compositeElementShader.release();

    ShaderTools::loadShaderProgram(_selectionMarkerShader, u":/shaders/2d.vert"_s, u":/shaders/selectionMarker.frag"_s);

    ShaderTools::loadShaderProgram(_sdfShader, u":/shaders/screen.vert"_s, u":/shaders/sdf.frag"_s);
    ShaderTools::loadShaderProgram(_sdfBlocksShader, u":/shaders/screen.vert"_s, u":/shaders/sdfblocks.frag"_s);
    ShaderTools::loadShaderProgram(_textShader, u":/shaders/textrender.vert"_s, u":/shaders/textrender.frag"_s);

    for(auto& gpuGraphData : _gpuGraphData)
        gpuGraphData.initialise(_elementShaders._nodes, _elementShaders._tracedEdges, _elementShaders._tracedLoops,
            _textShader);

    prepareSelectionMarkerVAO();
    prepareScreenQuad();
}

GraphRendererCore::~GraphRendererCore()
{
    if(_depthTexture != 0)
    {
        glDeleteTextures(1, &_depthTexture);
        _depthTexture = 0;
    }
}

void GraphRendererCore::bindComponentDataTexture(GLenum textureUnit, QOpenGLShaderProgram& shader)
{
    _componentDataTexels.bind(textureUnit);
    shader.setUniformValue("componentData", textureUnit - GL_TEXTURE0);
}

void GraphRendererCore::bindNodeGeometryTexture(GLenum textureUnit, QOpenGLShaderProgram& shader)
{
    _nodeGeometry.bind(textureUnit);
    shader.setUniformValue("nodeGeometry", textureUnit - GL_TEXTURE0);
}

bool GraphRendererCore::makeContextCurrent()
{
    return _context->makeCurrent(_context->surface());
}

void GraphRendererCore::renderToLayer(GPUGraphData& gpuGraphData)
{
    gpuGraphData.drawToFramebuffer();
    glViewport(0, 0, _width, _height);
}

void GraphRendererCore::renderNodesWithShader(QOpenGLShaderProgram& shader, GPUGraphData& gpuGraphData,
    NamedBool<"asPoints"> asPoints)
{
    if(gpuGraphData.numNodes() == 0)
        return;

    shader.bind();
    gpuGraphData._nodeVBO.bind();

    _componentDataTexels.bind(ElementShaders::glUnit(ElementShaders::Unit::ComponentData));
    _nodeGeometry.bind(ElementShaders::glUnit(ElementShaders::Unit::NodeGeometry));

    gpuGraphData._nodeQuad.vertexArrayObject()->bind();

    if(asPoints)
    {
#ifndef OPENGL_ES
        glEnable(GL_PROGRAM_POINT_SIZE);
#endif
        glDrawArraysInstanced(GL_POINTS, 0, 1, static_cast<GLsizei>(gpuGraphData.numNodes()));
#ifndef OPENGL_ES
        glDisable(GL_PROGRAM_POINT_SIZE);
#endif
    }
    else
    {
        glDrawElementsInstanced(GL_TRIANGLES, Primitive::ImpostorQuads::glIndexCount(1),
            GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(gpuGraphData.numNodes()));
    }

    gpuGraphData._nodeQuad.vertexArrayObject()->release();

    _nodeGeometry.release(ElementShaders::glUnit(ElementShaders::Unit::NodeGeometry));
    _componentDataTexels.release(ElementShaders::glUnit(ElementShaders::Unit::ComponentData));
    gpuGraphData._nodeVBO.release();
    shader.release();
}

void GraphRendererCore::renderLoopsWithShader(QOpenGLShaderProgram& shader, GPUGraphData& gpuGraphData)
{
    shader.bind();
    gpuGraphData._loopVBO.bind();

    _componentDataTexels.bind(ElementShaders::glUnit(ElementShaders::Unit::ComponentData));
    _nodeGeometry.bind(ElementShaders::glUnit(ElementShaders::Unit::NodeGeometry));
    _loopOrientations.bind(ElementShaders::glUnit(ElementShaders::Unit::LoopOrientations));

    shader.setUniformValue("firstLoopEdgeIndex", static_cast<GLint>(gpuGraphData.numEdges()));

    gpuGraphData._loopQuad.vertexArrayObject()->bind();
    glDrawElementsInstanced(GL_TRIANGLES, Primitive::ImpostorQuads::glIndexCount(1),
        GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(gpuGraphData.numLoops()));
    gpuGraphData._loopQuad.vertexArrayObject()->release();

    _loopOrientations.release(ElementShaders::glUnit(ElementShaders::Unit::LoopOrientations));
    _nodeGeometry.release(ElementShaders::glUnit(ElementShaders::Unit::NodeGeometry));
    _componentDataTexels.release(ElementShaders::glUnit(ElementShaders::Unit::ComponentData));
    gpuGraphData._loopVBO.release();
    shader.release();
}

void GraphRendererCore::bindEdgeParameters(GPUGraphData& gpuGraphData)
{
    gpuGraphData._edgeVBO.bind();

    _componentDataTexels.bind(ElementShaders::glUnit(ElementShaders::Unit::ComponentData));
    _nodeGeometry.bind(ElementShaders::glUnit(ElementShaders::Unit::NodeGeometry));
}

void GraphRendererCore::releaseEdgeParameters(GPUGraphData& gpuGraphData)
{
    _nodeGeometry.release(ElementShaders::glUnit(ElementShaders::Unit::NodeGeometry));
    _componentDataTexels.release(ElementShaders::glUnit(ElementShaders::Unit::ComponentData));
    gpuGraphData._edgeVBO.release();
}

void GraphRendererCore::renderEdgesWithShader(QOpenGLShaderProgram& shader, GPUGraphData& gpuGraphData,
    CullingResults cullingResults)
{
    shader.bind();
    bindEdgeParameters(gpuGraphData);
    gpuGraphData._edgeCullResults.bind(ElementShaders::glUnit(ElementShaders::Unit::VisibleRanges), shader);

    const bool withPrepassHits = cullingResults == CullingResults::VisibleRangesAndPrepassHits;

    if(withPrepassHits)
    {
        gpuGraphData._edgeCullResults.bindPrevious(ElementShaders::glUnit(ElementShaders::Unit::PreviousVisibleRanges),
            shader);
        _depthPrepass.bindHits(ElementShaders::glUnit(ElementShaders::Unit::PrepassHits));
    }

    shader.setUniformValue("hasVisibleRanges", cullingResults != CullingResults::None ? 1 : 0);

    gpuGraphData._edgeQuads.vertexArrayObject()->bind();
    glDrawElementsInstanced(GL_TRIANGLES,
        Primitive::ImpostorQuads::glIndexCount(gpuGraphData._extents._hasArrowHeads ? 2 : 1),
        GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(gpuGraphData.numEdges()));
    gpuGraphData._edgeQuads.vertexArrayObject()->release();

    if(withPrepassHits)
    {
        _depthPrepass.releaseHits(ElementShaders::glUnit(ElementShaders::Unit::PrepassHits));
        gpuGraphData._edgeCullResults.release(ElementShaders::glUnit(ElementShaders::Unit::PreviousVisibleRanges));
    }

    gpuGraphData._edgeCullResults.release(ElementShaders::glUnit(ElementShaders::Unit::VisibleRanges));
    releaseEdgeParameters(gpuGraphData);
    shader.release();
}

// Traced edges write their depth, which turns off the early depth test
// So the stretch of each that may be seen is found first, by walking it along the depth prepass
bool GraphRendererCore::cullHiddenEdgeStretches(GPUGraphData& gpuGraphData)
{
    auto& cullResults = gpuGraphData._edgeCullResults;
    cullResults.reserve(gpuGraphData.numEdges());

    if(!_depthPrepass.usable() || !cullResults.usable())
        return false;

    _depthPrepass.begin();

    renderNodesWithShader(_elementShaders._nodeDepthPrepass, gpuGraphData);
    renderEdgesWithShader(_elementShaders._edgeDepthPrepass, gpuGraphData,
        cullResults.written() ? CullingResults::VisibleRanges : CullingResults::None);

    _depthPrepass.buildPyramid();

    auto& cullShader = _elementShaders._edgeCull;
    cullShader.bind();
    cullResults.bindForWriting(cullShader);
    bindEdgeParameters(gpuGraphData);
    _depthPrepass.bindPyramid(ElementShaders::glUnit(ElementShaders::Unit::DepthPyramid), cullShader);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    // A point for each part of each edge
    gpuGraphData._edgeQuads.vertexArrayObject()->bind();
    glDrawArraysInstanced(GL_POINTS, 0, gpuGraphData._extents._hasArrowHeads ? 2 : 1,
        static_cast<GLsizei>(gpuGraphData.numEdges()));
    gpuGraphData._edgeQuads.vertexArrayObject()->release();

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);

    _depthPrepass.releasePyramid(ElementShaders::glUnit(ElementShaders::Unit::DepthPyramid));
    releaseEdgeParameters(gpuGraphData);
    cullShader.release();

    return true;
}

void GraphRendererCore::fitEdgeShading(GPUGraphData& gpuGraphData)
{
    _approximateEdgeShading.reserve(gpuGraphData.numEdges());

    auto& fitShader = _elementShaders._edgeFit;
    fitShader.bind();
    _approximateEdgeShading.bindForWriting(fitShader);
    bindEdgeParameters(gpuGraphData);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    gpuGraphData._edgeQuads.vertexArrayObject()->bind();
    glDrawArraysInstanced(GL_POINTS, 0, 1, static_cast<GLsizei>(gpuGraphData.numEdges()));
    gpuGraphData._edgeQuads.vertexArrayObject()->release();

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);

    releaseEdgeParameters(gpuGraphData);
    fitShader.release();
}

DetailLevels GraphRendererCore::requiredDetailLevels(const GPUGraphData& gpuGraphData,
    const PixelScaleRange& pixelScale) const
{
    const auto thresholds = detailThresholds();
    const auto& extents = gpuGraphData._extents;

    const bool nodes = gpuGraphData.numNodes() > 0;
    const auto narrowestNode = 2.0f * extents._smallestNodeSize * pixelScale._minimum;
    const auto widestNode = 2.0f * extents._largestNodeSize * pixelScale._maximum;

    const bool edges = u::pref(u"visuals/showEdges"_s).toBool() && gpuGraphData.numEdges() > 0;
    const auto narrowestShaft = 2.0f * extents._smallestEdgeSize * pixelScale._minimum;
    const auto widestShaft = 2.0f * extents._largestEdgeSize * pixelScale._maximum;

    const auto anyTracedEdges = edges && widestShaft >= thresholds._minimumApproximateTracedEdgeWidth;
    const auto anySplattedEdges = edges && narrowestShaft < thresholds._minimumApproximateTracedEdgeWidth;
    const auto approximateTracedEdges = anyTracedEdges && narrowestShaft < thresholds._minimumTracedEdgeWidth;

    const bool loops = u::pref(u"visuals/showEdges"_s).toBool() && gpuGraphData.numLoops() > 0;
    const auto narrowestLoop = 2.0f * extents._smallestLoopSize * pixelScale._minimum;
    const auto widestLoop = 2.0f * extents._largestLoopSize * pixelScale._maximum;

    return
    {
        ._tracedNodes = nodes && widestNode >= thresholds._minimumTracedNodeWidth,
        ._splattedNodes = nodes && narrowestNode < thresholds._minimumTracedNodeWidth,
        ._tracedEdges = anyTracedEdges && widestShaft >= thresholds._minimumTracedEdgeWidth,
        ._approximateTracedEdges = approximateTracedEdges,
        ._splattedEdges = (anySplattedEdges && widestShaft >= thresholds._minimumSplattedEdgeWidth) ||
            approximateTracedEdges,
        ._fastSplattedEdges = anySplattedEdges && narrowestShaft < thresholds._minimumSplattedEdgeWidth,
        ._tracedLoops = loops && widestLoop >= thresholds._minimumApproximateTracedEdgeWidth,
        ._splattedLoops = loops && narrowestLoop < thresholds._minimumTracedEdgeWidth,
    };
}

DetailLevels GraphRendererCore::allDetailLevels(const GPUGraphData& gpuGraphData)
{
    const bool nodes = gpuGraphData.numNodes() > 0;
    const bool edges = gpuGraphData.numEdges() > 0 && u::pref(u"visuals/showEdges"_s).toBool();
    const bool loops = gpuGraphData.numLoops() > 0 && u::pref(u"visuals/showEdges"_s).toBool();

    return
    {
        ._tracedNodes = nodes,
        ._splattedNodes = nodes,
        ._tracedEdges = edges,
        ._approximateTracedEdges = edges,
        ._splattedEdges = edges,
        ._fastSplattedEdges = edges,
        ._tracedLoops = loops,
        ._splattedLoops = loops,
    };
}

void GraphRendererCore::renderEdges(GPUGraphData& gpuGraphData, const DetailLevels& levels)
{
    // Both the approximate traced build and renderSplats read the fit
    if(levels._splattedEdges)
        fitEdgeShading(gpuGraphData);

    const bool culled = levels._tracedEdges && cullHiddenEdgeStretches(gpuGraphData);

    renderToLayer(gpuGraphData);

    if(levels._approximateTracedEdges)
    {
        auto& approximateTracedShader = _elementShaders._approximateTracedEdges;
        approximateTracedShader.bind();
        _approximateEdgeShading.bind(ElementShaders::glUnit(ElementShaders::Unit::ApproximateShadingThirds),
            approximateTracedShader);
        renderEdgesWithShader(approximateTracedShader, gpuGraphData);
        _approximateEdgeShading.release(ElementShaders::glUnit(ElementShaders::Unit::ApproximateShadingThirds));
    }

    if(levels._tracedEdges)
    {
        renderEdgesWithShader(_elementShaders._tracedEdges, gpuGraphData,
            culled ? CullingResults::VisibleRangesAndPrepassHits : CullingResults::None);
    }

    if(levels._tracedLoops)
        renderLoopsWithShader(_elementShaders._tracedLoops, gpuGraphData);
}

// What is too narrow to trace is drawn by how much of each pixel it covers,
// over everything else in the layer and in any order
void GraphRendererCore::renderSplats(GPUGraphData& gpuGraphData, const DetailLevels& levels)
{
    if(!levels.anySplatted())
        return;

    _splatCompositor.beginNearestNodes();

    if(levels._splattedNodes)
    {
        renderNodesWithShader(_elementShaders._nodeDepths, gpuGraphData, "asPoints"_yes);
        _splatCompositor.beginFarthestNodes();
        renderNodesWithShader(_elementShaders._nodeDepths, gpuGraphData, "asPoints"_yes);
        _splatCompositor.beginNodeOcclusion();
        renderNodesWithShader(_elementShaders._nodeOcclusion, gpuGraphData, "asPoints"_yes);
    }

    _splatCompositor.begin();

    if(levels._splattedNodes)
        renderNodesWithShader(_elementShaders._splattedNodes, gpuGraphData, "asPoints"_yes);

    if(levels._fastSplattedEdges)
        renderEdgesWithShader(_elementShaders._fastSplattedEdges, gpuGraphData);

    if(levels._splattedEdges)
    {
        auto& splattedShader = _elementShaders._splattedEdges;
        splattedShader.bind();
        _approximateEdgeShading.bind(ElementShaders::glUnit(ElementShaders::Unit::ApproximateShadingThirds),
            splattedShader);
        renderEdgesWithShader(splattedShader, gpuGraphData);
        _approximateEdgeShading.release(ElementShaders::glUnit(ElementShaders::Unit::ApproximateShadingThirds));
    }

    if(levels._splattedLoops)
        renderLoopsWithShader(_elementShaders._splattedLoops, gpuGraphData);

    _splatCompositor.resolveInto(gpuGraphData._fbo);
}

void GraphRendererCore::renderAmbientOcclusion(GPUGraphData& gpuGraphData, float radius)
{
    const auto rotation = _frameAccumulator.nextSampleOffset().x() + 0.5f;

    const AmbientOcclusion::Layer layer
    {
        ._colorTexture = gpuGraphData._colorTexture,
        ._elementTexture = gpuGraphData._elementTexture,
        ._subElementTexture = gpuGraphData._subElementTexture,
        ._depthTexture = _depthTexture,
        ._elementComponents = &gpuGraphData.elementComponents(),
        ._numNodes = static_cast<int>(gpuGraphData.numNodes())
    };

    _ambientOcclusion.darken(layer, _componentDataTexels, radius, rotation, _outlineScale);
}

float GraphRendererCore::ambientOcclusionRadius() const
{
    float totalNodeSize = 0.0f;
    size_t numNodes = 0;

    for(const auto& gpuGraphData : _gpuGraphData)
    {
        if(gpuGraphData.invisible())
            continue;

        totalNodeSize += gpuGraphData._extents._totalNodeSize;
        numNodes += gpuGraphData.numNodes();
    }

    if(numNodes == 0)
        return 0.0f;

    return 2.0f * totalNodeSize / static_cast<float>(numNodes);
}

void GraphRendererCore::renderText(GPUGraphData& gpuGraphData, const PixelScaleRange& pixelScale)
{
    // Text whose x-height is shorter than this on screen can't be read, so isn't drawn...
    constexpr float IllegibleTextPixels = 3.5f;

    // ...and it fades in until it is this tall, rather than popping in
    constexpr float LegibleTextPixels = 4.0f;

    if(gpuGraphData.numGlyphs() == 0)
        return;

    if(gpuGraphData._tallestTextHeight * pixelScale._maximum <= IllegibleTextPixels)
        return;

    renderToLayer(gpuGraphData);

    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    _textShader.bind();
    gpuGraphData._textVBO.bind();

     // Bind SDF textures
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, sdfTexture());

    // Set to linear filtering for SDF text
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    _textShader.setUniformValue("tex", 0);

    bindComponentDataTexture(GL_TEXTURE0 + 1, _textShader);
    bindNodeGeometryTexture(GL_TEXTURE0 + 2, _textShader);

    _textShader.setUniformValue("viewportHeight", static_cast<float>(_height));
    _textShader.setUniformValue("illegibleTextPixels", IllegibleTextPixels);
    _textShader.setUniformValue("legibleTextPixels", LegibleTextPixels);

    gpuGraphData._rectangle.vertexArrayObject()->bind();
    glDrawElementsInstanced(GL_TRIANGLES, Primitive::Rectangle::glIndexCount(),
        GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(gpuGraphData.numGlyphs()));
    gpuGraphData._rectangle.vertexArrayObject()->release();

    _nodeGeometry.release(GL_TEXTURE0 + 2);
    _componentDataTexels.release(GL_TEXTURE0 + 1);

    gpuGraphData._textVBO.release();
    _textShader.release();
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

GPUGraphData* GraphRendererCore::gpuGraphDataForAlpha(float componentAlpha, float unhighlightAlpha)
{
    for(auto& gpuGraphData : _gpuGraphData)
    {
        // cppcheck-suppress useStlAlgorithm
        if(qFuzzyCompare(gpuGraphData._componentAlpha, componentAlpha) && qFuzzyCompare(gpuGraphData._unhighlightAlpha, unhighlightAlpha))
            return &gpuGraphData;
    }

    for(auto& gpuGraphData : _gpuGraphData)
    {
        if(gpuGraphData.unused())
        { // cppcheck-suppress useStlAlgorithm
            gpuGraphData._componentAlpha = componentAlpha;
            gpuGraphData._unhighlightAlpha = unhighlightAlpha;
            return &gpuGraphData;
        }
    }

    qWarning() << "Not enough gpuGraphData instances for" << componentAlpha << unhighlightAlpha;
    for(const auto& gpuGraphData : _gpuGraphData)
        qWarning() << "  " << gpuGraphData._componentAlpha << gpuGraphData._unhighlightAlpha;

    return nullptr;
}

GPUGraphData* GraphRendererCore::gpuGraphDataForOverlay(float alpha)
{
    for(auto& gpuGraphData : _gpuGraphData)
    {
        // cppcheck-suppress useStlAlgorithm
        if(gpuGraphData._isOverlay && qFuzzyCompare(gpuGraphData._componentAlpha, alpha))
            return &gpuGraphData;
    }

    for(auto& gpuGraphData : _gpuGraphData)
    {
        if(gpuGraphData.unused())
        { // cppcheck-suppress useStlAlgorithm
            gpuGraphData._componentAlpha = alpha;
            gpuGraphData._unhighlightAlpha = 1.0f;
            gpuGraphData._isOverlay = true;
            return &gpuGraphData;
        }
    }

    qWarning() << "Not enough gpuGraphData instances for overlay" << alpha;
    for(const auto& gpuGraphData : _gpuGraphData)
    {
        qWarning() << "  " << gpuGraphData._componentAlpha <<
            gpuGraphData._unhighlightAlpha << gpuGraphData._isOverlay;
    }

    return nullptr;
}

void GraphRendererCore::resetGPUGraphData()
{
    for(auto& gpuGraphData : _gpuGraphData)
        gpuGraphData.reset();
}

void GraphRendererCore::resetGPUNodeData()
{
    for(auto& gpuGraphData : _gpuGraphData)
        gpuGraphData.resetNodes();
}

size_t GraphRendererCore::numElementsDrawn() const
{
    return std::accumulate(_gpuGraphData.begin(), _gpuGraphData.end(), size_t{0},
        [](size_t numElements, const auto& gpuGraphData)
        {
            return numElements + gpuGraphData.numNodes() + gpuGraphData.numEdges() + gpuGraphData.numLoops();
        });
}

void GraphRendererCore::uploadGPUGraphData()
{
    _frameAccumulator.restartWhereNecessary();

    for(auto& gpuGraphData : _gpuGraphData)
    {
        gpuGraphData.finishBuild();

        if(gpuGraphData.empty())
            gpuGraphData.reset();

        if(gpuGraphData.alpha() > 0.0f)
            gpuGraphData.upload();
    }
}

void GraphRendererCore::resetGPUComponentData()
{
    _componentData.clear();
}

void GraphRendererCore::appendGPUComponentData(const QMatrix4x4& modelViewMatrix,
    const QMatrix4x4& projectionMatrix, float distance, float lightScale, float radius)
{
    _componentData.push_back({._modelViewMatrix = modelViewMatrix, ._projectionMatrix = projectionMatrix,
        ._distance = distance, ._lightScale = lightScale, ._radius = radius});
}

void GraphRendererCore::uploadGPUComponentData()
{
    if(_componentData != _accumulatedComponentData)
    {
        _frameAccumulator.restart();
        _accumulatedComponentData = _componentData;
    }

    uploadComponentDataWithOffset(_frameAccumulator.nextSampleOffset());
}

void GraphRendererCore::uploadComponentDataWithOffset(QVector2D sampleOffset)
{
    const auto shiftX = 2.0f * sampleOffset.x() / static_cast<float>(_width);
    const auto shiftY = 2.0f * sampleOffset.y() / static_cast<float>(_height);

    std::vector<GLfloat> texels;
    texels.reserve(_componentData.size() * (16 + 16 + 4));

    for(const auto& componentData : _componentData)
    {
        auto projectionMatrix = componentData._projectionMatrix;
        projectionMatrix.setRow(0, projectionMatrix.row(0) + (shiftX * projectionMatrix.row(3)));
        projectionMatrix.setRow(1, projectionMatrix.row(1) + (shiftY * projectionMatrix.row(3)));

        const auto* modelView = componentData._modelViewMatrix.constData();
        const auto* projection = projectionMatrix.constData();

        texels.insert(texels.end(), modelView, modelView + 16);
        texels.insert(texels.end(), projection, projection + 16);
        texels.insert(texels.end(), {componentData._distance, componentData._lightScale, componentData._radius, 0.0f});
    }

    _componentDataTexels.upload(texels);
    _componentDataSampleOffset = sampleOffset;
}

void GraphRendererCore::uploadNodeGeometry()
{
    if(_nodeGeometry.changed())
        _frameAccumulator.restart();

    _nodeGeometry.upload();
    _loopOrientations.upload();
}

Shading GraphRendererCore::shading() const
{
    return _shading;
}

void GraphRendererCore::setShading(Shading shading)
{
    if(shading != _shading)
    {
        _shading = shading;
        _frameAccumulator.restart();
    }
}

void GraphRendererCore::setAmbientOcclusionMode(AmbientOcclusionMode ambientOcclusionMode)
{
    if(ambientOcclusionMode != _ambientOcclusionMode)
    {
        _ambientOcclusionMode = ambientOcclusionMode;
        _frameAccumulator.restart();
    }
}

bool GraphRendererCore::ambientOcclusionApplied() const
{
    return _ambientOcclusionMode == AmbientOcclusionMode::On ||
        (_ambientOcclusionMode == AmbientOcclusionMode::SmoothShadingOnly && _shading == Shading::Smooth) ||
        (_ambientOcclusionMode == AmbientOcclusionMode::FlatShadingOnly && _shading == Shading::Flat);
}

void GraphRendererCore::setOutlineScale(float outlineScale)
{
    if(outlineScale != _outlineScale)
    {
        _outlineScale = outlineScale;
        _frameAccumulator.restart();
    }
}

void GraphRendererCore::resizeScreenQuad(int width, int height)
{
    const auto w = static_cast<GLfloat>(width);
    const auto h = static_cast<GLfloat>(height);
    GLfloat quadData[] =
    {
        0, 0,
        w, 0,
        w, h,

        w, h,
        0, h,
        0, 0,
    };

    _screenQuadDataBuffer.bind();
    _screenQuadDataBuffer.allocate(static_cast<void*>(quadData), static_cast<int>(sizeof(quadData)));
    _screenQuadDataBuffer.release();
}

bool GraphRendererCore::resize(int width, int height)
{
    _width = width;
    _height = height;

    bool FBOcomplete = false;

    if(width > 0 && height > 0)
    {
        setupTexture(this, _depthTexture, width, height, GL_DEPTH_COMPONENT32F);
        _depthPrepass.resize(width, height);

        if(!_gpuGraphData.empty())
        {
            FBOcomplete = _composite.resize(width, height) && _compositeElements.resize(width, height) &&
                _smaaAntialiasing.resize(width, height) && _frameAccumulator.resize(width, height) &&
                _smoothedSelection.resize(width, height) && _splatCompositor.resize(width, height, _depthTexture) &&
                _ambientOcclusion.resize(width, height);

            for(auto& gpuGraphData : _gpuGraphData)
                FBOcomplete = FBOcomplete && gpuGraphData.prepareRenderBuffers(width, height, _depthTexture);
        }
        else
            FBOcomplete = false;
    }

    return FBOcomplete;
}

void GraphRendererCore::prepareSelectionMarkerVAO()
{
    _selectionMarkerDataVAO.create();

    _selectionMarkerDataVAO.bind();
    _selectionMarkerShader.bind();

    _selectionMarkerDataBuffer.create();
    _selectionMarkerDataBuffer.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    _selectionMarkerDataBuffer.bind();

    _selectionMarkerShader.enableAttributeArray("position");
    _selectionMarkerShader.enableAttributeArray("color");
    _selectionMarkerShader.disableAttributeArray("texCoord");
    _selectionMarkerShader.setAttributeBuffer("position", GL_FLOAT, 0, 2, 5 * sizeof(GLfloat));
    _selectionMarkerShader.setAttributeBuffer("color", GL_FLOAT, 2 * sizeof(GLfloat), 3, 5 * sizeof(GLfloat));

    _selectionMarkerDataBuffer.release();
    _selectionMarkerDataVAO.release();
    _selectionMarkerShader.release();
}

void GraphRendererCore::prepareScreenQuad()
{
    if(!_screenQuadVAO.isCreated())
        _screenQuadVAO.create();

    _screenQuadVAO.bind();

    if(!_screenQuadDataBuffer.isCreated())
        _screenQuadDataBuffer.create();

    _screenQuadDataBuffer.bind();
    _screenQuadDataBuffer.setUsagePattern(QOpenGLBuffer::DynamicDraw);

    _sdfShader.bind();
    _sdfShader.enableAttributeArray("position");
    _sdfShader.setAttributeBuffer("position", GL_FLOAT, 0, 2, 2 * sizeof(GLfloat));
    _sdfShader.release();

    _screenQuadDataBuffer.release();
    _screenQuadVAO.release();
}

GraphRendererCore::PixelScaleRange GraphRendererCore::pixelScaleRange() const
{
    PixelScaleRange range{._minimum = std::numeric_limits<float>::max(), ._maximum = 0.0f};
    const auto halfHeight = static_cast<float>(_height) * 0.5f;

    for(const auto& componentData : _componentData)
    {
        const auto& projectionMatrix = componentData._projectionMatrix;
        const auto modelViewProjectionMatrix = projectionMatrix * componentData._modelViewMatrix;
        const auto focalLengthPixels = projectionMatrix(1, 1) * halfHeight;

        // Clip w is linear in position, so over a box it is at its extremes at the corners
        for(const auto& corner : _nodeGeometry.bounds().corners())
        {
            const auto w = (modelViewProjectionMatrix * QVector4D(corner, 1.0f)).w();

            // A corner at or behind the eye leaves no bound on how large anything is
            // The farthest corner still bounds how small
            if(w <= 0.0f)
            {
                range._maximum = std::numeric_limits<float>::infinity();
                continue;
            }

            range._minimum = std::min(range._minimum, focalLengthPixels / w);
            range._maximum = std::max(range._maximum, focalLengthPixels / w);
        }
    }

    return range;
}

DetailThresholds GraphRendererCore::detailThresholds() const
{
    return _frameAccumulator.nextFrameIsSample() ? DetailThresholds::exact() : DetailThresholds{};
}

std::vector<size_t> GraphRendererCore::gpuGraphDataRenderOrder() const
{
    std::vector<size_t> renderOrder;
    renderOrder.reserve(_gpuGraphData.size());

    for(size_t i = 0; i < _gpuGraphData.size(); i++)
        renderOrder.push_back(i);

    std::ranges::sort(renderOrder, [this](auto a, auto b)
    {
        const auto& ggda = _gpuGraphData.at(a);
        const auto& ggdb = _gpuGraphData.at(b);

        if(ggda._isOverlay != ggdb._isOverlay)
            return ggdb._isOverlay;

        if(ggda._componentAlpha == ggdb._componentAlpha)
            return ggda._unhighlightAlpha > ggdb._unhighlightAlpha;

        return ggda._componentAlpha > ggdb._componentAlpha;
    });

    // Filter out any invisible layers
    std::erase_if(renderOrder, [this](auto index)
    {
        return _gpuGraphData.at(index).invisible();
    });

    return renderOrder;
}

void GraphRendererCore::renderGraph()
{
    if(_frameAccumulator.complete())
        return;

    // Accumulation may have restarted since the component data was uploaded
    if(_frameAccumulator.nextSampleOffset() != _componentDataSampleOffset)
        uploadComponentDataWithOffset(_frameAccumulator.nextSampleOffset());

    _elementShaders.setFrameUniforms(
    {
        ._viewportSize = QVector2D(static_cast<float>(_width), static_cast<float>(_height)),
        ._viewportFraction = _viewportFraction,
        ._flatness = shading() == Shading::Flat ? 1.0f : 0.0f,
        ._outlineColor = Document::contrastingColorForBackground(),
        ._outlineScale = _outlineScale,
        ._widestEdgeSize = std::ranges::max(_gpuGraphData | std::views::transform(
            [](const auto& gpuGraphData) { return gpuGraphData._extents._largestEdgeSize; })),
        ._thresholds = detailThresholds(),
    });

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glDisable(GL_BLEND);
    glDisable(GL_DITHER);

    const auto pixelScale = pixelScaleRange();
    const auto ambientOcclusionRadius = ambientOcclusionApplied() ? this->ambientOcclusionRadius() : 0.0f;

    const auto renderOrder = gpuGraphDataRenderOrder();
    const bool forceAllShadersToBuild = !_shadersCompiled && std::ranges::any_of(renderOrder, [this](auto i)
        { return _gpuGraphData.at(i).numNodes() > 0 || _gpuGraphData.at(i).numEdges() > 0; });

    _shadersCompiled = _shadersCompiled || forceAllShadersToBuild;

    bool depthCleared = false;

    for(const auto i : renderOrder)
    {
        auto& gpuGraphData = _gpuGraphData.at(i);

        // Clear the depth buffer, but only when we're about to render graph elements
        // that are found, so that subsequent render passes of not highlighted elements
        // use the existing depth information
        if(gpuGraphData._unhighlightAlpha >= 1.0f || !depthCleared)
        {
            gpuGraphData.clearDepthbuffer();
            depthCleared = true;
        }

        gpuGraphData.clearFramebuffer(GL_COLOR_BUFFER_BIT);
        renderToLayer(gpuGraphData);

        const auto levels = forceAllShadersToBuild ? allDetailLevels(gpuGraphData) :
            requiredDetailLevels(gpuGraphData, pixelScale);

        if(levels._tracedNodes)
            renderNodesWithShader(_elementShaders._nodes, gpuGraphData);

        renderEdges(gpuGraphData, levels);

        // Ambient occlusion works from depth, which only traced elements write
        if(ambientOcclusionRadius > 0.0f && levels.anyTraced())
            renderAmbientOcclusion(gpuGraphData, ambientOcclusionRadius);

        renderSplats(gpuGraphData, levels);
        renderText(gpuGraphData, pixelScale);
    }
}

void GraphRendererCore::render2D(QRect selectionRect)
{
    if(_frameAccumulator.complete())
        return;

    const auto& renderOrder = gpuGraphDataRenderOrder();
    const auto index = !renderOrder.empty() ? renderOrder.front() : 0;
    auto& gpuGraphData = _gpuGraphData.at(index);

    if(gpuGraphData.unused())
        return;

    glBindFramebuffer(GL_FRAMEBUFFER, gpuGraphData._fbo);

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    glViewport(0, 0, _width, _height);

    QMatrix4x4 m;
    m.ortho(0, static_cast<float>(_width), 0, static_cast<float>(_height), -1.0f, 1.0f);

    if(!selectionRect.isNull())
    {
        const QColor color(Qt::white);

        QRect r;
        r.setLeft(selectionRect.left());
        r.setRight(selectionRect.right());
        r.setTop(_height - selectionRect.top());
        r.setBottom(_height - selectionRect.bottom());

        std::vector<GLfloat> quadData =
        {
            static_cast<GLfloat>(r.left()), static_cast<GLfloat>(r.bottom()),
            static_cast<GLfloat>(color.redF()), static_cast<GLfloat>(color.blueF()), static_cast<GLfloat>(color.greenF()),
            static_cast<GLfloat>(r.right()), static_cast<GLfloat>(r.bottom()),
            static_cast<GLfloat>(color.redF()), static_cast<GLfloat>(color.blueF()), static_cast<GLfloat>(color.greenF()),
            static_cast<GLfloat>(r.right()), static_cast<GLfloat>(r.top()),
            static_cast<GLfloat>(color.redF()), static_cast<GLfloat>(color.blueF()), static_cast<GLfloat>(color.greenF()),

            static_cast<GLfloat>(r.right()), static_cast<GLfloat>(r.top()),
            static_cast<GLfloat>(color.redF()), static_cast<GLfloat>(color.blueF()), static_cast<GLfloat>(color.greenF()),
            static_cast<GLfloat>(r.left()),  static_cast<GLfloat>(r.top()),
            static_cast<GLfloat>(color.redF()), static_cast<GLfloat>(color.blueF()), static_cast<GLfloat>(color.greenF()),
            static_cast<GLfloat>(r.left()),  static_cast<GLfloat>(r.bottom()),
            static_cast<GLfloat>(color.redF()), static_cast<GLfloat>(color.blueF()), static_cast<GLfloat>(color.greenF()),
        };

        GLenum drawBuffers[] = {GL_NONE, GL_NONE, GL_NONE, GL_COLOR_ATTACHMENT3};
        glDrawBuffers(4, static_cast<GLenum*>(drawBuffers));

        _selectionMarkerDataBuffer.bind();
        _selectionMarkerDataBuffer.allocate(quadData.data(), static_cast<int>(quadData.size() * sizeof(GLfloat)));

        _selectionMarkerShader.bind();
        _selectionMarkerShader.setUniformValue("projectionMatrix", m);

        _selectionMarkerDataVAO.bind();
        glDrawArrays(GL_TRIANGLES, 0, 6);
        _selectionMarkerDataVAO.release();

        _selectionMarkerShader.release();
        _selectionMarkerDataBuffer.release();

        // Force rendering of the selection layer
        gpuGraphData._elementsSelected = true;
    }

    glEnable(GL_DEPTH_TEST);
}

void GraphRendererCore::compositeLayer(QOpenGLShaderProgram& shader, float alpha,
    std::initializer_list<GLuint> textures)
{
    shader.bind();
    shader.setUniformValue("alpha", alpha);
    _screenPass.draw(shader, textures);
}

void GraphRendererCore::compositeElements()
{
    _compositeElements.bindForDrawing();

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND);

    for(const auto i : gpuGraphDataRenderOrder())
    {
        const auto& graphData = _gpuGraphData.at(i);

        if(graphData.hasGraphElements())
        {
            _screenPass.draw(_compositeElementShader,
                {graphData._elementTexture, graphData._subElementTexture});
        }
    }
}

void GraphRendererCore::compositeInto(GLuint framebuffer, Flags<Type> type)
{
    if(_frameAccumulator.complete())
    {
        _frameAccumulator.draw(framebuffer);
        return;
    }

    glDisable(GL_DEPTH_TEST);

    const bool smoothed = _antialiasing && !_frameAccumulator.nextFrameIsSample();

    if(smoothed)
    {
        compositeElements();
        _smaaAntialiasing.findSilhouettes(_compositeElements.texture());
    }

    _composite.bindForDrawing();

    const auto backgroundColor = u::pref(u"visuals/backgroundColor"_s).value<QColor>();

    glClearColor(static_cast<GLfloat>(backgroundColor.redF()),
        static_cast<GLfloat>(backgroundColor.greenF()),
        static_cast<GLfloat>(backgroundColor.blueF()), 1.0f);

    glClear(GL_COLOR_BUFFER_BIT);

    // Layers hold premultiplied colour, since what covers part of a pixel is blended into them
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glEnable(GL_BLEND);

    _selectionShader.bind();
    _selectionShader.setUniformValue("highlightColor",
        u::pref(u"visuals/highlightColor"_s).value<QColor>());
    _selectionShader.setUniformValue("outlineScale", _outlineScale);
    _selectionShader.release();

    _outlineShader.bind();
    _outlineShader.setUniformValue("outlineColor",
        Document::contrastingColorForBackground());
    _outlineShader.setUniformValue("smoothed", smoothed ? 1 : 0);
    _outlineShader.setUniformValue("outlineScale", _outlineScale);
    _outlineShader.release();

    for(const auto i : gpuGraphDataRenderOrder())
    {
        const auto& graphData = _gpuGraphData.at(i);

        if(type.test(GraphRendererCore::Type::Color))
        {
            compositeLayer(_screenShader, graphData.alpha(), {graphData._colorTexture});

            if(_shading == Shading::Flat && graphData.hasGraphElements())
            {
                compositeLayer(_outlineShader, graphData.alpha(),
                    {graphData._elementTexture, smoothed ? _smaaAntialiasing.weights() : 0});
            }
        }

        if(type.test(GraphRendererCore::Type::Selection) && graphData._elementsSelected)
        {
            auto selectionTexture = graphData._selectionTexture;

            if(smoothed)
            {
                _smaaAntialiasing.blend(selectionTexture, _smoothedSelection.framebuffer());
                selectionTexture = _smoothedSelection.texture();

                _composite.bindForDrawing();
                glEnable(GL_BLEND);
            }

            compositeLayer(_selectionShader, graphData.selectionAlpha(), {selectionTexture});
        }
    }

    if(!_frameAccumulator.accumulating())
    {
        if(smoothed)
            _smaaAntialiasing.blend(_composite.texture(), framebuffer);
        else
            _composite.copyTo(framebuffer);

        return;
    }

    if(!_frameAccumulator.nextFrameIsSample())
    {
        _smaaAntialiasing.blend(_composite.texture(), _frameAccumulator.beginInterimFrame());
        _frameAccumulator.drawInterimFrame(framebuffer);
        return;
    }

    _frameAccumulator.add(_composite.texture());
    _frameAccumulator.draw(framebuffer);
}

std::optional<std::vector<uchar>> GraphRendererCore::SdfCache::find(size_t key) const
{
    const std::unique_lock<std::mutex> lock(_mutex);

    const auto it = std::ranges::find(_entries, key, &decltype(_entries)::value_type::first);
    if(it == _entries.end())
        return std::nullopt;

    return it->second;
}

void GraphRendererCore::SdfCache::add(size_t key, std::vector<uchar> pixels)
{
    const size_t MaximumEntries = 4;
    const std::unique_lock<std::mutex> lock(_mutex);

    _entries.emplace_front(key, std::move(pixels));
    if(_entries.size() > MaximumEntries)
        _entries.pop_back();
}

GraphRendererCore::SdfCache GraphRendererCore::_sdfCache{};

QSize GraphRendererCore::renderSdfTexture(const GlyphMap& glyphMap, GLuint texture)
{
    if(glyphMap.images().empty())
        return {0, 0};

    const auto scaleFactor = 4;
    const auto sourceWidth = glyphMap.images().at(0).width();
    const auto sourceHeight = glyphMap.images().at(0).height();
    const auto renderWidth = glyphMap.images().at(0).width() / scaleFactor;
    const auto renderHeight = glyphMap.images().at(0).height() / scaleFactor;
    const auto numImages = glyphMap.images().size();

    size_t key = qHashMulti(0, numImages, sourceWidth, sourceHeight);
    for(const auto& image : glyphMap.images())
        key = qHashBits(image.constBits(), static_cast<size_t>(image.sizeInBytes()), key);

    const auto cachedPixels = _sdfCache.find(key);

    glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA,
        renderWidth, renderHeight, static_cast<GLsizei>(numImages),
        0, GL_RGBA, GL_UNSIGNED_BYTE, cachedPixels ? cachedPixels->data() : nullptr);

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    if(cachedPixels)
        return {renderWidth, renderHeight};

    glViewport(0, 0, renderWidth, renderHeight);

    QMatrix4x4 m;
    m.ortho(0, static_cast<float>(renderWidth), 0, static_cast<float>(renderHeight), -1.0f, 1.0f);

    const int blockSize = 8;
    const auto blocksWide = sourceWidth / blockSize;
    const auto blocksHigh = sourceHeight / blockSize;

    _sdfBlocksShader.bind();
    _sdfBlocksShader.setUniformValue("tex", 0);
    _sdfBlocksShader.setUniformValue("projectionMatrix", m);
    _sdfBlocksShader.setUniformValue("blockSize", blockSize);

    _sdfShader.bind();
    _sdfShader.setUniformValue("tex", 0);
    _sdfShader.setUniformValue("blocks", 1);
    _sdfShader.setUniformValue("blockSize", blockSize);
    _sdfShader.setUniformValue("projectionMatrix", m);
    _sdfShader.setUniformValue("scaleFactor", static_cast<GLfloat>(scaleFactor));
    _sdfShader.setUniformValue("texSize", QPoint(sourceWidth, sourceHeight));

    resizeScreenQuad(renderWidth, renderHeight);
    _screenQuadDataBuffer.bind();
    _screenQuadVAO.bind();

    glEnable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);

    GLuint fbo = 0u;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    const auto layerBytes = static_cast<size_t>(renderWidth) * static_cast<size_t>(renderHeight) * 4;
    std::vector<uchar> pixels(layerBytes * numImages);
    bool complete = true;

    GLuint sourceTexture;
    glGenTextures(1, &sourceTexture);

    glBindTexture(GL_TEXTURE_2D, sourceTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

    // The SDF shader reads the coverage of individual source texels, so it must
    // not be given an interpolation of the texels surrounding the sample point
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    GLuint blocksTexture;
    glGenTextures(1, &blocksTexture);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blocksTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, blocksWide, blocksHigh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glActiveTexture(GL_TEXTURE0);

    // Render an SDF texture for each source glyph layer
    for(size_t layer = 0; layer < numImages; layer++)
    {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texture, 0, static_cast<GLint>(layer));

        GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0};
        glDrawBuffers(1, static_cast<GLenum*>(drawBuffers));

        if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            qWarning() << "FBO incomplete while rendering SDF textures";
            complete = false;
            break;
        }

        // Buffer the glyph texture from the source image
        auto image = glyphMap.images().at(layer).flipped().convertToFormat(QImage::Format_RGBA8888);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image.width(), image.height(),
            0, GL_RGBA, GL_UNSIGNED_BYTE, image.bits());

        // Summarise each block of the source, which the SDF shader then reads
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, blocksTexture, 0);
        glViewport(0, 0, blocksWide, blocksHigh);
        glDisable(GL_BLEND);
        _sdfBlocksShader.bind();
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, texture, 0, static_cast<GLint>(layer));
        glViewport(0, 0, renderWidth, renderHeight);
        glEnable(GL_BLEND);
        _sdfShader.bind();
        glDrawArrays(GL_TRIANGLES, 0, 6);

        auto* layerPixels = &pixels.at(layer * layerBytes);
        glReadPixels(0, 0, renderWidth, renderHeight, GL_RGBA, GL_UNSIGNED_BYTE, layerPixels);

        if(u::pref(u"debug/saveGlyphMaps"_s).toBool())
        {
            const QImage sdfImage(layerPixels, renderWidth, renderHeight, QImage::Format_RGBA8888);
            sdfImage.flipped().save(u"%1/graphia-SDF%2.png"_s.arg(QDir::tempPath(), QString::number(layer)));
        }
    }

    if(complete)
        _sdfCache.add(key, std::move(pixels));

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDeleteTextures(1, &blocksTexture);
    glActiveTexture(GL_TEXTURE0);

    glBindTexture(GL_TEXTURE_2D, 0);
    glDeleteTextures(1, &sourceTexture);

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    _screenQuadVAO.release();
    _screenQuadDataBuffer.release();
    _sdfShader.release();

    glDeleteFramebuffers(1, &fbo);

    glDepthMask(GL_TRUE);

    return {renderWidth, renderHeight};
}
