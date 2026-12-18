import QtQuick
import QtTest
import Blissmont.Shell

// tst_TasksMenuExit.qml — Exit is a task, and a GUARDED one (brief §D).
//
// Ruled: any cashier may leave, no PIN. What is NOT negotiable is where it sits and what it
// refuses. It is the LAST item, alone in its own group after a separator, with no hotkey —
// because the one thing worse than not being able to quit is quitting by reflex, mid-bill,
// with a customer at the counter. It closes the SHELL only: the shift stays open and the
// engine keeps running, so the next cashier finds the till exactly as it was left.
TestCase {
    id: suite
    name: "TasksMenuExit"
    when: windowShown

    Component {
        id: menuComponent
        TasksMenu {}
    }

    function createMenu() {
        var menu = createTemporaryObject(menuComponent, suite)
        verify(menu, "TasksMenu failed to instantiate")
        return menu
    }

    function test_exitIsTheLastItemInTheMenu() {
        var menu = createMenu()
        verify(menu.count > 1)
        var last = menu.itemAt(menu.count - 1)
        verify(last, "the menu has no last item")
        compare(last.taskAction, "exit",
                "Exit is the way out of the shell and belongs at the end of the list, where a "
                + "cashier reaching for History never lands on it")
    }

    function test_exitSitsAloneAfterASeparator() {
        var menu = createMenu()
        var before = menu.itemAt(menu.count - 2)
        verify(before, "nothing precedes Exit")
        // A separator is the one entry with no taskAction: every TaskItem declares one.
        compare(before.taskAction, undefined,
                "Exit must be fenced off by a separator, not sat next to Settings")
    }

    function test_exitCarriesNoHotkey() {
        var menu = createMenu()
        var exit = menu.itemAt(menu.count - 1)
        compare(exit.shortcutHint, "",
                "no F-key may quit the shell: a keyboard reflex must not end a session")
    }

    function test_exitHasAnIconLikeEveryOtherTask() {
        var menu = createMenu()
        var exit = menu.itemAt(menu.count - 1)
        compare(exit.iconName, "exit")
    }

    // Every task item carries an icon that matches its function (brief §B). A menu where some
    // rows have icons and some do not reads as a menu that was half finished.
    function test_everyTaskItemHasAnIcon() {
        var menu = createMenu()
        for (var i = 0; i < menu.count; ++i) {
            var item = menu.itemAt(i)
            if (!item || !item.hasOwnProperty("taskAction")) continue   // separators
            verify(item.iconName && item.iconName.length > 0,
                   "task '" + item.taskAction + "' has no icon")
        }
    }
}
