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

#ifndef SCREENSHOTRENDERER_H
#define SCREENSHOTRENDERER_H

#include "graphrenderercore.h"
#include "graphcomponentrenderer.h"

#include <QImage>
#include <QObject>
#include <QPoint>
#include <QSize>
#include <QString>

#include <vector>

class GraphModel;
class GraphRenderer;
class QColor;
class QPixmap;

class ScreenshotRenderer : public QObject, public GraphRendererCore
{
    Q_OBJECT

    enum class ScreenshotType : unsigned char { Preview, Tile };

public:
    ScreenshotRenderer();
    ~ScreenshotRenderer() override;

    void requestPreview(const GraphRenderer& renderer, int imageWidth, int imageHeight, bool fillSize);
    void requestScreenshot(const GraphRenderer& renderer, int imageWidth, int imageHeight,
        const QString& path, int dpi, bool fillSize, bool transparentBackground);

private:
    GraphModel* _graphModel = nullptr;

    GLuint _screenshotFBO = 0;
    GLuint _screenshotTex = 0;
    GLuint _sdfTexture = 0;

    struct ComponentView
    {
        GraphComponentRenderer::CameraAndLighting _cameraAndLighting;
        float _radius = 0.0f;
    };

    std::vector<ComponentView> _componentViews;

    GLuint sdfTexture() const override;

    void render(const QColor& backgroundColor);
    QString fetchPreview(QSize screenshotSize);
    void fetchAndDrawTile(QPixmap& fullScreenshot, int tileX, int tileY, QPoint offset);
    bool copyState(const GraphRenderer& renderer);
    void updateComponentGPUData(ScreenshotType screenshotType, QSize screenshotSize,
        QPoint offset, float scale, int tileX = 0, int tileY = 0);

signals:
    // Base64 encoded png image for QML...
    void previewComplete(QString previewBase64);
    // Screenshot doesn't go to QML so we can use QImage
    void screenshotComplete(const QImage& screenshot, const QString& path);
};

#endif // SCREENSHOTRENDERER_H
