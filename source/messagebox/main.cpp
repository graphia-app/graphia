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

#include "build_defines.h"

#include "shared/utils/translator.h"

#include <QApplication>
#include <QCoreApplication>
#include <QMessageBox>
#include <QAbstractButton>
#include <QCommandLineParser>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QIcon>
#include <QHash>

using namespace Qt::Literals::StringLiterals;

static QMessageBox::Icon parseIcon(const QString& text)
{
    QHash<QString, QMessageBox::Icon> icons =
    {
        {u"Question"_s,    QMessageBox::Question},
        {u"Information"_s, QMessageBox::Information},
        {u"Warning"_s,     QMessageBox::Warning},
        {u"Critical"_s,    QMessageBox::Critical},
    };

    if(icons.contains(text))
        return icons[text];

    return QMessageBox::NoIcon;
}

namespace
{
struct Button
{
    QString _text;
    QMessageBox::ButtonRole _role = QMessageBox::InvalidRole;
};
} // namespace

static QMessageBox::ButtonRole parseRole(const QString& text)
{
    QHash<QString, QMessageBox::ButtonRole> roles =
    {
        {u"Accept"_s,      QMessageBox::AcceptRole},
        {u"Reject"_s,      QMessageBox::RejectRole},
        {u"Destructive"_s, QMessageBox::DestructiveRole},
        {u"Action"_s,      QMessageBox::ActionRole},
        {u"Help"_s,        QMessageBox::HelpRole},
        {u"Yes"_s,         QMessageBox::YesRole},
        {u"No"_s,          QMessageBox::NoRole},
        {u"Apply"_s,       QMessageBox::ApplyRole},
        {u"Reset"_s,       QMessageBox::ResetRole},
    };

    const auto role = text.trimmed();

    if(roles.contains(role))
        return roles[role];

    return QMessageBox::InvalidRole;
}

static Button parseButton(const QString& text)
{
    Button button;

    // The role follows the last colon, as the text may contain colons of its own
    const auto separator = text.lastIndexOf(u':');

    if(separator < 0)
        return button;

    button._text = text.first(separator).trimmed();
    button._role = parseRole(text.sliced(separator + 1));

    return button;
}

int main(int argc, char *argv[])
{
    QStringList arguments;
    arguments.reserve(argc);
    for(int i = 0; i < argc; i++)
        arguments << QString::fromLocal8Bit(argv[i]);

    const QApplication app(argc, argv);
    u::installTranslator();

    QCoreApplication::setOrganizationName(u"Graphia"_s);
    QCoreApplication::setOrganizationDomain(u"graphia.app"_s);
    QCoreApplication::setApplicationName(QStringLiteral(PRODUCT_NAME));
    QCoreApplication::setApplicationVersion(QStringLiteral(VERSION));

    QIcon mainIcon;
    mainIcon.addFile(u":/icon/icon.svg"_s);
    QApplication::setWindowIcon(mainIcon);

    QCommandLineParser p;

    p.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    p.addHelpOption();
    p.addOptions(
    {
        {{"t", "title"},                QObject::tr("Window title."),                   "title",                u"MessageBox"_s},
        {{"q", "text"},                 QObject::tr("Window text."),                    "text",
            u"Lorem ipsum dolor sit amet, consectetur adipiscing elit, "
            u"sed do eiusmod tempor incididunt ut labore et dolore magna aliqua. "
            u"Ut enim ad minim veniam, quis nostrud exercitation ullamco laboris "
            u"nisi ut aliquip ex ea commodo consequat. Duis aute irure dolor in "
            u"reprehenderit in voluptate velit esse cillum dolore eu fugiat nulla "
            u"pariatur. Excepteur sint occaecat cupidatat non proident, sunt in "
            u"culpa qui officia deserunt mollit anim id est laborum."_s},
        {{"i", "icon"},                 QObject::tr("Window icon."),                    "icon",                 u"Question"_s},
        {{"b", "button"},               QObject::tr("Window button."),                  "button",               u"OK:Accept"_s},
        {{"d", "defaultButtonRole"},    QObject::tr("Role of the default button."),     "defaultButtonRole"},
    });

    p.process(arguments);

    QMessageBox mb;

    mb.setWindowTitle(p.value(u"title"_s));
    mb.setText(p.value(u"text"_s));
    mb.setIcon(parseIcon(p.value(u"icon"_s)));
    const auto defaultButtonRole = parseRole(p.value(u"defaultButtonRole"_s));

    const auto buttonTexts = p.values(u"button"_s);
    for(const auto& buttonText : buttonTexts)
    {
        const auto button = parseButton(buttonText);

        auto* pushButton = mb.addButton(button._text, button._role);

        if(defaultButtonRole != QMessageBox::InvalidRole && button._role == defaultButtonRole)
            mb.setDefaultButton(pushButton);
    }

    mb.exec();

    return mb.buttonRole(mb.clickedButton());
}
