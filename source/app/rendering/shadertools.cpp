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

#include "shadertools.h"
#include "openglfunctions.h"

#include "shared/utils/scope_exit.h"

#include <QOpenGLShaderProgram>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QString>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QtGlobal>

#include <iostream>
#include <string>

using namespace Qt::Literals::StringLiterals;

// Replaces each #include "file" line with the contents of that file,
// which is found relative to the one including it
static QString sourceFromFile(const QString& filename)
{
    QFile file(filename);
    if(!file.open(QFile::ReadOnly))
    {
        qFatal("Failed to open shader file");
        return {};
    }

    static const QRegularExpression includeDirective(uR"re(^\s*#include\s+"([^"]+)")re"_s);
    const auto directory = QFileInfo(filename).path();

    QString source;

    const auto lines = QString::fromUtf8(file.readAll()).split(u'\n');

    for(const auto& line : lines)
    {
        const auto match = includeDirective.match(line);
        source += match.hasMatch() ? sourceFromFile(u"%1/%2"_s.arg(directory, match.captured(1))) : line;
        source += u'\n';
    }

    return source;
}

static QString shaderStringFromFile(const QString& filename, const QStringList& defines)
{
    const QSurfaceFormat minimumFormat = OpenGLFunctions::minimumFormat();
    const int shaderVersionNumber = (minimumFormat.majorVersion() * 100) +
        (minimumFormat.minorVersion() * 10);

    const QString contents = sourceFromFile(filename);

    const QSurfaceFormat currentSurfaceFormat = QOpenGLContext::currentContext()->format();
    const QString version = currentSurfaceFormat.renderableType() == QSurfaceFormat::OpenGLES ?
        u"#version %1 es\nprecision mediump float;\n"_s.arg(shaderVersionNumber) :
        u"#version %1 core\n#define mediump\n"_s.arg(shaderVersionNumber);

    QString definitions;

    for(const auto& define : defines)
        definitions += u"#define %1\n"_s.arg(define);

    return version + definitions + contents;
}

void ShaderTools::loadShaderProgram(QOpenGLShaderProgram& program,
    const QString& vertexShader, const QString& fragmentShader,
    const QStringList& defines)
{
    // Temporary message handler that prepends the shader name to any error output
    // that the Qt shader compilation code produces
    static QString shaderName;
    auto* previousHandler = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& msg)
    {
        const std::string lineEnding = !msg.endsWith('\n') ? "\n" : "";
        std::cerr << shaderName.toStdString() << ": " << msg.toStdString() << lineEnding;
    });

    const auto atExit = std::experimental::make_scope_exit([previousHandler] { qInstallMessageHandler(previousHandler); });

    shaderName = vertexShader;
    if(!program.addShaderFromSourceCode(QOpenGLShader::Vertex, shaderStringFromFile(vertexShader, defines)))
        qFatal("Vertex shader compilation failure");

    shaderName = fragmentShader;
    if(!program.addShaderFromSourceCode(QOpenGLShader::Fragment, shaderStringFromFile(fragmentShader, defines)))
        qFatal("Fragment shader compilation failure");

    shaderName = u"%1, %2"_s.arg(vertexShader, fragmentShader);
    if(!program.link())
        qFatal("Shader link failure");
}
