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

#include "screenshotrenderer.h"

#include "graphrenderer.h"

#include "graphcomponentscene.h"
#include "graphoverviewscene.h"

#include "app/preferences.h"

#include "app/ui/document.h"

#include <QBuffer>
#include <QByteArray>
#include <QColor>
#include <QDebug>
#include <QPainter>
#include <QPixmap>
#include <QQuickOpenGLUtils>
#include <QRect>

#include <cmath>
#include <cstddef>
#include <utility>

using namespace Qt::Literals::StringLiterals;

static const int TILE_SIZE = 1024;

// With some of the post-process fragment shaders, rendering at the edges may
// cause artefacts. Normally this isn't much of a problem, but when tile rendering,
// said artefacts show up at every tile boundary. The solution is to overscan the
// tile, but only use the centre pixels when composing the final image.
static const int TILE_EXTRA = TILE_SIZE / 2;
static const int TILE_SIZE_PLUS_EXTRA = TILE_SIZE + (2 * TILE_EXTRA);

QString ScreenshotRenderer::fetchPreview(QSize screenshotSize)
{
    const auto pixelCount = screenshotSize.width() * screenshotSize.height() * 4;
    std::vector<GLubyte> pixels(static_cast<size_t>(pixelCount));
    glReadPixels(0, 0, screenshotSize.width(), screenshotSize.height(), GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    const QImage screenTile(pixels.data(), screenshotSize.width(), screenshotSize.height(), QImage::Format_RGBA8888_Premultiplied);
    QByteArray byteArray;
    QBuffer buffer(&byteArray);
    screenTile.flipped().save(&buffer, "PNG");

    // QML Can't load raw QImages so as a hack we just base64 encode a png
    return QString::fromLatin1(byteArray.toBase64().data());
}

void ScreenshotRenderer::fetchAndDrawTile(QPixmap& fullScreenshot, int tileX, int tileY, QPoint offset)
{
    std::vector<GLubyte> pixelBytes(static_cast<size_t>(TILE_SIZE * TILE_SIZE) * 4ul);
    glReadPixels(TILE_EXTRA, TILE_EXTRA, TILE_SIZE, TILE_SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixelBytes.data());

    const QImage screenTile(pixelBytes.data(), TILE_SIZE, TILE_SIZE, QImage::Format_RGBA8888_Premultiplied);

    QPainter painter(&fullScreenshot);
    painter.drawImage((tileX * TILE_SIZE) + offset.x(), (tileY * TILE_SIZE) + offset.y(), screenTile.flipped());
}

static QPoint renderOffsetForFill(int imageWidth, int imageHeight, float aspect)
{
    QPoint offset;

    const auto fullWidth = static_cast<float>(imageHeight) * aspect;
    offset.setX(static_cast<int>((fullWidth - static_cast<float>(imageWidth)) * 0.5f));

    return offset;
}

ScreenshotRenderer::ScreenshotRenderer()
{
    setAntialiasing(true);
    _frameAccumulator.setEnabled(true);

    // Ambient occlusion reading past the overscan would show at the seams between tiles
    setMaximumAmbientOcclusionReach(TILE_EXTRA);

    glGenFramebuffers(1, &_screenshotFBO);
    glGenTextures(1, &_screenshotTex);
    glGenTextures(1, &_sdfTexture);
}

ScreenshotRenderer::~ScreenshotRenderer()
{
    glDeleteTextures(1, &_sdfTexture);
    glDeleteTextures(1, &_screenshotTex);
    glDeleteFramebuffers(1, &_screenshotFBO);
}

void ScreenshotRenderer::requestPreview(const GraphRenderer& renderer, int imageWidth, int imageHeight, bool fillSize)
{
    copyState(renderer);

    const auto viewportAspectRatio = static_cast<float>(renderer.width()) / static_cast<float>(renderer.height());

    QSize screenshotSize(imageWidth, imageHeight);
    const QPoint renderOffset = fillSize ? renderOffsetForFill(imageWidth, imageHeight, viewportAspectRatio) : QPoint();

    if(!fillSize)
    {
        // Only need to deal with one dimension in the preview case since the
        // padding etc. is applied on the QML/UI side
        screenshotSize.setHeight(static_cast<int>(static_cast<float>(imageWidth) / viewportAspectRatio));
    }

    if(!resize(screenshotSize.width(), screenshotSize.height()))
    {
        qWarning() << "Attempting to render incomplete FBO";
        return;
    }

    const auto scale = static_cast<float>(screenshotSize.height()) / static_cast<float>(renderer.height());
    setOutlineScale(renderer.outlineScale() * scale);
    setViewportFraction(static_cast<float>(screenshotSize.width()) / (static_cast<float>(renderer.width()) * scale));

    // Update Scene
    updateComponentGPUData(ScreenshotType::Preview, screenshotSize, renderOffset, scale);
    render(Qt::transparent);

    const QString& base64Image = fetchPreview(screenshotSize);
    emit previewComplete(base64Image);
}

void ScreenshotRenderer::render(const QColor& backgroundColor)
{
    QQuickOpenGLUtils::resetOpenGLState();

    glViewport(0, 0, this->width(), this->height());

    glBindTexture(GL_TEXTURE_2D, _screenshotTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, this->width(), this->height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 nullptr);

    // Bind to screenshot FBO
    glBindFramebuffer(GL_FRAMEBUFFER, _screenshotFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _screenshotTex, 0);

    GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0};
    glDrawBuffers(1, static_cast<GLenum*>(drawBuffers));

    do
    {
        renderGraph();
        compositeInto(_screenshotFBO, backgroundColor, GraphRendererCore::Type::Color);
    }
    while(_frameAccumulator.accumulating());
}

void ScreenshotRenderer::requestScreenshot(const GraphRenderer& renderer, int imageWidth, int imageHeight,
                                           const QString& path, int dpi, bool fillSize, bool transparentBackground)
{
    copyState(renderer);

    const auto viewportAspectRatio = static_cast<float>(renderer.width()) / static_cast<float>(renderer.height());

    QSize screenshotSize(imageWidth, imageHeight);
    const QPoint renderOffset = fillSize ? renderOffsetForFill(imageWidth, imageHeight, viewportAspectRatio) : QPoint();
    QPoint tileOffset;

    if(!fillSize)
    {
        screenshotSize.setHeight(static_cast<int>(static_cast<float>(imageWidth) / viewportAspectRatio));
        if(screenshotSize.height() > imageHeight)
        {
            screenshotSize.setWidth(static_cast<int>(static_cast<float>(imageHeight) * viewportAspectRatio));
            screenshotSize.setHeight(imageHeight);
        }

        tileOffset.setX((imageWidth  - screenshotSize.width())  / 2);
        tileOffset.setY((imageHeight - screenshotSize.height()) / 2);
    }

    const auto scale = static_cast<float>(screenshotSize.height()) / static_cast<float>(renderer.height());
    setOutlineScale(renderer.outlineScale() * scale);
    setViewportFraction(static_cast<float>(TILE_SIZE_PLUS_EXTRA) / (static_cast<float>(renderer.width()) * scale));

    if(!resize(TILE_SIZE_PLUS_EXTRA, TILE_SIZE_PLUS_EXTRA))
    {
        qWarning() << "Attempting to render incomplete FBO";
        return;
    }

    // Need a pixmap to construct the full image
    auto pixmap = QPixmap(imageWidth, imageHeight);
    const auto backgroundColor = transparentBackground ? QColor(Qt::transparent) :
        u::pref(u"visuals/backgroundColor"_s).value<QColor>();
    pixmap.fill(backgroundColor);

    const auto tileXCount = static_cast<int>(std::ceil(static_cast<float>(screenshotSize.width()) / static_cast<float>(TILE_SIZE)));
    const auto tileYCount = static_cast<int>(std::ceil(static_cast<float>(screenshotSize.height()) / static_cast<float>(TILE_SIZE)));
    for(auto tileY = 0; tileY < tileYCount; tileY++)
    {
        for(auto tileX = 0; tileX < tileXCount; tileX++)
        {
            updateComponentGPUData(ScreenshotType::Tile, screenshotSize,
                renderOffset, scale, tileX, tileY);

            render(backgroundColor);
            fetchAndDrawTile(pixmap, tileX, tileY, tileOffset);
        }
    }

    auto image = pixmap.toImage();

    const int DOTS_PER_METER = static_cast<int>(dpi * 39.3700787);
    image.setDotsPerMeterX(DOTS_PER_METER);
    image.setDotsPerMeterY(DOTS_PER_METER);
    emit screenshotComplete(image, path);
}

void ScreenshotRenderer::updateComponentGPUData(ScreenshotType screenshotType, QSize screenshotSize,
    QPoint offset, float scale, int tileX, int tileY)
{
    resetGPUComponentData();

    for(const auto& componentView : _componentViews)
    {
        const Camera& componentCamera = componentView._cameraAndLighting._camera;
        const QRectF componentViewport(
            componentCamera.viewport().topLeft() * static_cast<double>(scale),
            componentCamera.viewport().size() * static_cast<double>(scale));

        QRect viewport;

        if(screenshotType == ScreenshotType::Tile)
        {
            const auto tileXOffset = ((tileX * TILE_SIZE) - TILE_EXTRA) + offset.x();
            const auto tileYOffset = ((tileY * TILE_SIZE) - TILE_EXTRA) + offset.y();
            viewport = {tileXOffset, tileYOffset, TILE_SIZE_PLUS_EXTRA, TILE_SIZE_PLUS_EXTRA};
        }
        else
            viewport = {offset, screenshotSize};

        const auto projectionMatrix = GraphComponentRenderer::subViewportMatrix(componentViewport, viewport) *
            componentCamera.projectionMatrix();

        appendGPUComponentData(componentCamera.viewMatrix(),
            projectionMatrix,
            componentCamera.distance(),
            componentView._cameraAndLighting._lightScale,
            componentView._radius);
    }

    uploadGPUComponentData();
}

bool ScreenshotRenderer::copyState(const GraphRenderer& renderer)
{
    _componentViews.clear();

    for(size_t i = 0; i < renderer._gpuGraphData.size(); ++i)
        _gpuGraphData.at(i).copyState(renderer._gpuGraphData.at(i), _elementShaders._nodes, _elementShaders._tracedEdges,
            _elementShaders._tracedLoops, _textShader);

    _nodeGeometry.copyFrom(renderer._nodeGeometry);
    _loopOrientations.copyFrom(renderer._loopOrientations);

    for(const auto& componentRendererRef : renderer.componentRenderers())
    {
        const GraphComponentRenderer* componentRenderer = componentRendererRef;

        // Skip invisible components
        if(!componentRenderer->visible())
            continue;

        // This order MUST match graphrenderer component order!
        _componentViews.push_back({._cameraAndLighting = *componentRenderer->cameraAndLighting(),
            ._radius = componentRenderer->maxDistanceFromFocus()});
    }

    setShading(renderer.shading());
    setAmbientOcclusionMode(renderer.ambientOcclusionMode());

    // Just copy the SDF texture
    GLuint textureFBO = 0;
    glGenFramebuffers(1, &textureFBO);

    glBindFramebuffer(GL_FRAMEBUFFER, textureFBO);

    glBindTexture(GL_TEXTURE_2D_ARRAY, renderer.sdfTexture());

    const auto sdfTextureSize = renderer.sdfTextureSize();
    const int renderWidth = sdfTextureSize.width();
    const int renderHeight = sdfTextureSize.height();

    if(!renderer._glyphMap->images().empty())
    {
        // SDF texture
        glBindTexture(GL_TEXTURE_2D_ARRAY, _sdfTexture);

        // Generate FBO texture
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, renderWidth, renderHeight,
                     static_cast<GLsizei>(renderer._glyphMap->images().size()), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     nullptr);

        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

        for(int layer = 0; std::cmp_less(layer, renderer._glyphMap->images().size()); layer++)
        {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, renderer.sdfTexture(), 0, layer);

            GLenum DrawBuffers[1] = {GL_COLOR_ATTACHMENT0};
            glDrawBuffers(1, DrawBuffers);

            glBindFramebuffer(GL_FRAMEBUFFER, textureFBO);
            glViewport(0, 0, renderWidth, renderHeight);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glCopyTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, 0, 0, renderWidth, renderHeight);
        }
    }

    glDeleteFramebuffers(1, &textureFBO);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glReadBuffer(GL_BACK);

    uploadNodeGeometry();
    uploadGPUGraphData();

    return true;
}

GLuint ScreenshotRenderer::sdfTexture() const { return _sdfTexture; }
