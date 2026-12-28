.pragma library

/*
 * Copyright © 2013-2025 Tim Angus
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

.import QtQuick.Controls as QtQuickControls

function createQmlItem(itemName, parent)
{
    return Qt.createQmlObject(
        "import QtQuick\n" +
        "import QtQuick.Controls\n" +
        itemName + " {}", parent);
}

// When a MenuItem is inserted into a native Menu (e.g. one in a macOS MenuBar), Qt
// doesn't copy its properties to the native item, so it has no text until one of them
// changes (QTBUG-153368); toggling checkable forces that sync, leaving any text
// binding intact
function syncNativeMenuItem(item)
{
    if(!(item instanceof QtQuickControls.MenuItem))
        return;

    let checkable = item.checkable;
    item.checkable = !checkable;
    item.checkable = checkable;
}

// Use in place of Menu.insertIten
function insertItemInto(menu, index, item)
{
    menu.insertItem(index, item);
    syncNativeMenuItem(item);
}

function addSeparatorTo(menu)
{
    menu.addItem(createQmlItem("MenuSeparator", menu));
}

function addItemTo(menu, text)
{
    let menuItem = createQmlItem("MenuItem", menu);

    if(text)
        menuItem.text = text;

    menu.addItem(menuItem);
    syncNativeMenuItem(menuItem);
    return menuItem;
}

function addActionTo(menu, action)
{
    let menuItem = addItemTo(menu);
    menuItem.action = action;
    return menuItem;
}

function addSubMenuTo(menu, title)
{
    let subMenu = createQmlItem("Menu", menu);
    subMenu.title = title;
    fitToItems(subMenu);
    menu.addMenu(subMenu);
    return subMenu;
}

// By default, Menus don't do a very good job of sizing themselves
function fitToItems(menu)
{
    const minWidth = 200;
    const maxWidth = 600;

    menu.implicitWidth = Qt.binding(() =>
    {
        let widest = minWidth;

        for(let i = 0; i < menu.count; i++)
        {
            let item = menu.itemAt(i);
            if(item instanceof QtQuickControls.MenuItem)
                widest = Math.max(widest, item.implicitWidth);
        }

        return Math.min(maxWidth, widest) + menu.leftPadding + menu.rightPadding;
    });
}

function childNamed(item, name)
{
    for(let child of item.children)
    {
        if(child.objectName === name)
            return child;
    }

    return null;
}

// Qt sets a shortcut's colour only when its label is created (QTBUG-152058)
function bindShortcutColors(menu)
{
    for(let i = 0; i < menu.count; i++)
    {
        let menuItem = menu.itemAt(i);
        if(!(menuItem instanceof QtQuickControls.MenuItem))
            continue;

        if(menuItem.subMenu)
            bindShortcutColors(menuItem.subMenu);

        let label = childNamed(menuItem.contentItem, "label");
        let shortcutLabel = childNamed(menuItem.contentItem, "shortcutLabel");
        if(label && shortcutLabel)
            shortcutLabel.color = Qt.binding(() => label.color);
    }
}

function bindShortcutColorsWhenShown(menuBar)
{
    for(let menu of menuBar.menus)
        menu.aboutToShow.connect(() => { bindShortcutColors(menu); });
}

function clear(menu)
{
    while(menu.count > 0)
    {
        let item = menu.itemAt(0);
        let subMenu = menu.menuAt(0);

        if(item.hiddenItem !== undefined)
            item.hiddenItem.destroy();

        if(subMenu !== null)
            menu.removeMenu(subMenu);
        else
            menu.removeItem(item);
    }
}

function indexOfItem(menu, item)
{
    for(let i = 0; i < menu.count; i++)
    {
        if(menu.itemAt(i) === item)
            return i;
    }

    return -1;
}

// Setting/binding the visible property isn't enough to hide an item in a Menu:
// - its ListView still leaves space for the item
// - its key navigation still lands on the item
// - a native Menu still shows the item
// So a hidden item is taken out, leaving a placeholder that holds its index
function showMenuItemWhen(menu, item, isShown)
{
    // A MenuBar lays out its items in a Row, which *does* skip invisible ones
    if(menu instanceof QtQuickControls.MenuBar)
    {
        item.parent.visible = Qt.binding(isShown);
        return;
    }

    let isSubMenu = item instanceof QtQuickControls.Menu;
    let itemInMenu = () => isSubMenu ? item.parent : item;
    let placeholder = null;

    let update = (shown) =>
    {
        if(!shown && placeholder === null)
        {
            let index = indexOfItem(menu, itemInMenu());
            if(index < 0)
                return;

            placeholder = Qt.createQmlObject("import QtQuick\nItem { property QtObject hiddenItem }",
                menu.contentItem);
            placeholder.hiddenItem = item;

            // Cancels the spacing the ListView adds after each entry
            placeholder.height = Qt.binding(() => -menu.contentItem.spacing);
            menu.insertItem(index, placeholder);

            if(isSubMenu)
                menu.takeMenu(index + 1);
            else
                menu.takeItem(index + 1);

            menu.contentItem.forceLayout();
        }
        else if(shown && placeholder !== null)
        {
            let index = indexOfItem(menu, placeholder);
            if(index < 0)
                return;

            if(isSubMenu)
                menu.insertMenu(index, item);
            else
                menu.insertItem(index, item);

            menu.removeItem(placeholder);
            placeholder = null;

            menu.contentItem.forceLayout();
        }
    };

    let glue = Qt.createQmlObject("import QtQml\nQtObject { property bool shown }", item);
    glue.shown = Qt.binding(isShown);
    glue.shownChanged.connect(() => { update(glue.shown); });
    update(glue.shown);
}
