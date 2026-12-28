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

import QtQuick
import QtQuick.Controls
import QtTest

import Graphia.Utils

TestCase
{
    id: root

    name: "MenuUtils"
    width: 400; height: 400
    when: windowShown

    // A MenuBar is only shown within a visible parent
    visible: true

    Component { id: menuComponent; Menu {} }

    Action { id: actionA; text: "A" }

    property bool showB: false
    property bool showSeparator: false
    property bool showSubMenu: false

    Component
    {
        id: declaredMenuComponent

        Menu
        {
            id: declaredMenu

            property MenuItem a: a
            property MenuItem b: b
            property Menu subMenu: subMenu

            MenuItem { id: a; text: "A" }
            MenuItem
            {
                id: b
                text: "B"
                Component.onCompleted: { MenuUtils.showMenuItemWhen(declaredMenu, this, () => root.showB); }
            }
            MenuSeparator
            {
                Component.onCompleted: { MenuUtils.showMenuItemWhen(declaredMenu, this, () => root.showSeparator); }
            }
            Menu
            {
                id: subMenu
                title: "Sub"
                MenuItem { text: "Sub Item" }
                Component.onCompleted: { MenuUtils.showMenuItemWhen(declaredMenu, this, () => root.showSubMenu); }
            }
            MenuItem { text: "C" }
            MenuItem { text: "D" }
        }
    }

    Component
    {
        id: menuBarComponent

        MenuBar
        {
            id: menuBar

            Menu { title: "Shown" }
            Menu
            {
                title: "Hidden"
                Component.onCompleted: { MenuUtils.showMenuItemWhen(menuBar, this, () => root.showSubMenu); }
            }
        }
    }

    function init()
    {
        showB = false;
        showSeparator = false;
        showSubMenu = false;
    }

    // The items a menu shows, top to bottom, with a separator as "-"
    function shownItems(menu)
    {
        let items = [];
        for(let i = 0; i < menu.count; i++)
        {
            let item = menu.itemAt(i);
            if(item instanceof MenuSeparator)
                items.push({y: item.y, text: "-"});
            else if(item instanceof MenuItem)
                items.push({y: item.y, text: item.text});
        }

        return items.sort((p, q) => p.y - q.y).map(item => item.text).join(",");
    }

    function openMenu(menu)
    {
        menu.popup(root, 0, 0);
        tryVerify(() => menu.opened);
        waitForRendering(menu.contentItem);
    }

    function closeMenu(menu)
    {
        menu.close();
        tryVerify(() => !menu.visible);
    }

    function test_add()
    {
        let menu = createTemporaryObject(menuComponent, this);

        let item = MenuUtils.addItemTo(menu, "Item");
        MenuUtils.addSeparatorTo(menu);
        let actionItem = MenuUtils.addActionTo(menu, actionA);
        let subMenu = MenuUtils.addSubMenuTo(menu, "Sub Menu");

        compare(menu.count, 4);
        compare(menu.itemAt(0), item);
        compare(item.text, "Item");
        verify(menu.itemAt(1) instanceof MenuSeparator);
        compare(menu.itemAt(2), actionItem);
        compare(actionItem.action, actionA);
        compare(actionItem.text, "A");
        compare(menu.itemAt(3).subMenu, subMenu);
        compare(subMenu.title, "Sub Menu");
    }

    Component
    {
        id: boundMenuItemComponent

        MenuItem
        {
            property string source: "Bound"
            text: source
        }
    }

    function test_insertItemInto()
    {
        let menu = createTemporaryObject(menuComponent, this);
        let first = MenuUtils.addItemTo(menu, "First");
        let last = MenuUtils.addItemTo(menu, "Last");

        let bound = boundMenuItemComponent.createObject(null);
        MenuUtils.insertItemInto(menu, 1, bound);

        let checked = boundMenuItemComponent.createObject(null, {checkable: true, checked: true});
        MenuUtils.insertItemInto(menu, 2, checked);

        compare(menu.count, 4);
        compare(menu.itemAt(0), first);
        compare(menu.itemAt(1), bound);
        compare(menu.itemAt(2), checked);
        compare(menu.itemAt(3), last);

        // Forcing the native sync leaves the item as it was
        verify(!bound.checkable);
        verify(checked.checkable);
        verify(checked.checked);

        bound.source = "Rebound";
        compare(bound.text, "Rebound");
    }

    function test_fitToItems()
    {
        let menu = createTemporaryObject(menuComponent, this);
        MenuUtils.fitToItems(menu);
        let padding = menu.leftPadding + menu.rightPadding;

        MenuUtils.addItemTo(menu, "Short");
        compare(menu.implicitWidth, 200 + padding);

        let wide = MenuUtils.addItemTo(menu, "W".repeat(30));
        verify(wide.implicitWidth > 200);
        compare(menu.implicitWidth, wide.implicitWidth + padding);

        wide.text = "W".repeat(100);
        verify(wide.implicitWidth > 600);
        compare(menu.implicitWidth, 600 + padding);

        let subMenu = MenuUtils.addSubMenuTo(menu, "Sub Menu");
        let wideSubItem = MenuUtils.addItemTo(subMenu, "W".repeat(30));
        compare(subMenu.implicitWidth, wideSubItem.implicitWidth + subMenu.leftPadding + subMenu.rightPadding);
    }

    function test_clearDestroysItems()
    {
        let menu = createTemporaryObject(menuComponent, this);
        let destroyed = {count: 0};

        let item = MenuUtils.addItemTo(menu, "Item");
        MenuUtils.addSeparatorTo(menu);
        let separator = menu.itemAt(1);
        let subMenu = MenuUtils.addSubMenuTo(menu, "Sub Menu");
        let subItem = MenuUtils.addItemTo(subMenu, "Sub Item");
        let hiddenItem = MenuUtils.addItemTo(menu, "Hidden");
        MenuUtils.showMenuItemWhen(menu, hiddenItem, () => root.showB);

        for(const object of [item, separator, subMenu, subItem, hiddenItem])
            object.Component.destruction.connect(() => destroyed.count++);

        MenuUtils.clear(menu);
        wait(0);

        compare(menu.count, 0);
        compare(destroyed.count, 5);

        // Nothing of the hidden item is left to return it
        showB = true;
        compare(menu.count, 0);
    }

    function test_visibilityChangesAfterClear_data()
    {
        return [{tag: "hidden", wasShown: true}, {tag: "shown", wasShown: false}];
    }

    function test_visibilityChangesAfterClear(data)
    {
        let menu = createTemporaryObject(menuComponent, this);
        showB = data.wasShown;

        MenuUtils.showMenuItemWhen(menu, MenuUtils.addItemTo(menu, "Item"), () => root.showB);
        MenuUtils.showMenuItemWhen(menu, MenuUtils.addSubMenuTo(menu, "Sub Menu"), () => root.showB);
        MenuUtils.clear(menu);

        // The items still exist, as they're destroyed later
        showB = !data.wasShown;
        compare(menu.count, 0);

        wait(0);
        compare(menu.count, 0);
    }

    function test_hiddenWhenDeclared()
    {
        let menu = createTemporaryObject(declaredMenuComponent, this);

        // Some styles, such as macOS and Windows, space their items
        menu.contentItem.spacing = 2;

        // Hidden items keep their positions in the count
        compare(menu.count, 6);

        openMenu(menu);
        compare(shownItems(menu), "A,C,D");

        // Shown items are laid out without gaps, and keyboard navigation passes the hidden ones
        compare(menu.itemAt(4).y, menu.a.y + menu.a.height + menu.contentItem.spacing);
        compare(menu.contentItem.contentHeight, 3 * menu.a.height + 2 * menu.contentItem.spacing);
        keyClick(Qt.Key_Down);
        keyClick(Qt.Key_Down);
        compare(menu.itemAt(menu.currentIndex).text, "C");
    }

    function test_showAndHide()
    {
        let menu = createTemporaryObject(declaredMenuComponent, this);

        showB = true;
        showSeparator = true;
        showSubMenu = true;
        openMenu(menu);
        compare(shownItems(menu), "A,B,-,Sub,C,D");
        compare(menu.itemAt(3).subMenu, menu.subMenu);

        // While open
        showB = false;
        showSubMenu = false;
        waitForRendering(menu.contentItem);
        compare(shownItems(menu), "A,-,C,D");
        showSubMenu = true;
        waitForRendering(menu.contentItem);
        compare(shownItems(menu), "A,-,Sub,C,D");
        closeMenu(menu);

        // While closed
        showB = true;
        showSeparator = false;
        openMenu(menu);
        compare(shownItems(menu), "A,B,Sub,C,D");
        compare(menu.count, 6);
    }

    function test_subMenuOpensAfterReturning()
    {
        let menu = createTemporaryObject(declaredMenuComponent, this);

        showSubMenu = true;
        openMenu(menu);
        let subMenuItem = menu.itemAt(3);
        compare(subMenuItem.subMenu, menu.subMenu);

        subMenuItem.triggered();
        tryVerify(() => menu.subMenu.opened);
    }

    // Whether item has dark text in image, which leaves out the light-on-dark highlighted item
    function isDrawn(image, item)
    {
        for(let y = item.y; y < item.y + item.height; y++)
        {
            for(let x = item.x; x < item.x + item.width; x++)
            {
                let pixel = image.pixel(x, y);
                if(pixel.r + pixel.g + pixel.b < 1.5)
                    return true;
            }
        }

        return false;
    }

    function test_returnedItemStaysDrawn()
    {
        let menu = createTemporaryObject(declaredMenuComponent, this);

        showB = true;
        openMenu(menu);
        closeMenu(menu);

        // Hidden and returned before the menu's view lays out
        showB = false;
        showB = true;

        openMenu(menu);
        for(let i = 0; i < 3; i++)
        {
            keyClick(Qt.Key_Down);
            waitForRendering(menu.contentItem);
        }

        let image = grabImage(menu.contentItem);
        for(const item of [menu.a, menu.b, menu.itemAt(4), menu.itemAt(5)])
        {
            if(item !== menu.itemAt(menu.currentIndex))
                verify(isDrawn(image, item), item.text + " is no longer drawn");
        }
    }

    function test_menuBar()
    {
        let menuBar = createTemporaryObject(menuBarComponent, this);

        verify(menuBar.itemAt(0).visible);
        verify(!menuBar.itemAt(1).visible);

        showSubMenu = true;
        verify(menuBar.itemAt(1).visible);
        compare(menuBar.count, 2);
    }
}
