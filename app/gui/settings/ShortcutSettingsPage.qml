import QtQuick
import QtQuick.Controls
import KeyboardShortcuts 1.0
import "../theme"

Column {
    id: page
    spacing: Theme.spaceLg

    property int translationRevision: 0

    SettingsCard {
        searchCategory: "shortcuts"
        title: qsTr("Keyboard layout")

        ChoiceRow {
            title: qsTr("Shortcut labels")
            description: qsTr("Choose how keys are shown in shortcut hints.")
            selectedValue: KeyboardShortcuts.layout
            onValueActivated: function(value) { KeyboardShortcuts.layout = value }

            model: ListModel {
                ListElement { text: qsTr("Match system"); val: KeyboardShortcuts.Automatic }
                ListElement { text: qsTr("Windows"); val: KeyboardShortcuts.Windows }
                ListElement { text: qsTr("Mac"); val: KeyboardShortcuts.Mac }
            }
        }

        SettingsRow {
            title: qsTr("Restore defaults")
            description: qsTr("Reset all shortcuts, modifier mappings and the display layout.")
            searchFocusTarget: resetButton

            HardButton {
                id: resetButton
                text: qsTr("Restore defaults")
                onClicked: resetDialog.open()
            }
        }
    }

    SettingsCard {
        searchCategory: "shortcuts"
        title: qsTr("Application")

        Repeater {
            model: KeyboardShortcuts.Count - KeyboardShortcuts.SearchSettings
            delegate: ShortcutBindingRow {
                required property int index
                action: KeyboardShortcuts.SearchSettings + index
            }
        }
    }

    SettingsCard {
        searchCategory: "shortcuts"
        title: qsTr("Streaming")

        Repeater {
            model: KeyboardShortcuts.SearchSettings
            delegate: ShortcutBindingRow {
                required property int index
                action: index
            }
        }
    }

    SettingsCard {
        searchCategory: "shortcuts"
        title: qsTr("Modifier mapping")
        searchKeywords: "Modifier mapping Ctrl Alt Win Control Option Command"
        subtitle: qsTr("Choose which Windows modifier each physical key sends to the remote PC. Selecting a key already in use swaps the two assignments.")

        Repeater {
            model: KeyboardShortcuts.ModifierCount

            ChoiceRow {
                required property int index

                title: {
                    page.translationRevision
                    return KeyboardShortcuts.modifierNames[index]
                }
                selectedValue: KeyboardShortcuts.modifierMappings[index]
                onValueActivated: function(value) { KeyboardShortcuts.setModifierMapping(index, value) }

                model: ListModel {
                    ListElement { text: qsTr("Left Ctrl"); val: KeyboardShortcuts.LeftControl }
                    ListElement { text: qsTr("Right Ctrl"); val: KeyboardShortcuts.RightControl }
                    ListElement { text: qsTr("Left Alt"); val: KeyboardShortcuts.LeftAlt }
                    ListElement { text: qsTr("Right Alt"); val: KeyboardShortcuts.RightAlt }
                    ListElement { text: qsTr("Left Win"); val: KeyboardShortcuts.LeftWin }
                    ListElement { text: qsTr("Right Win"); val: KeyboardShortcuts.RightWin }
                }
            }
        }
    }

    component ShortcutBindingRow: SettingsRow {
        id: row
        required property int action

        title: {
            page.translationRevision
            return KeyboardShortcuts.actionName(action)
        }
        searchFocusTarget: bindingButton

        HardButton {
            id: bindingButton
            objectName: "shortcut-" + row.action
            text: KeyboardShortcuts.labels[row.action] || qsTr("Not assigned")
            Accessible.name: qsTr("Change shortcut for %1").arg(row.title)
            onClicked: recordingDialog.edit(row.action, row.title)
        }
    }

    Dialog {
        id: recordingDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, Overlay.overlay.width - Theme.spaceLg * 2)
        modal: true
        focus: true
        standardButtons: Dialog.Cancel
        property int action: 0
        property string errorMessage: ""

        function edit(shortcutAction, actionName) {
            action = shortcutAction
            title = qsTr("Change shortcut for %1").arg(actionName)
            errorMessage = ""
            open()
        }

        onOpened: recorder.forceActiveFocus()
        closePolicy: Popup.CloseOnPressOutside

        contentItem: Column {
            id: recorder
            spacing: Theme.spaceSm
            Accessible.name: prompt.text

            Keys.onShortcutOverride: function(event) { event.accepted = true }
            Keys.onPressed: function(event) {
                event.accepted = true
                if (event.isAutoRepeat || event.key === Qt.Key_Control || event.key === Qt.Key_Alt ||
                    event.key === Qt.Key_Meta || event.key === Qt.Key_Shift) {
                    return
                }
                if (event.key === Qt.Key_Escape && event.modifiers === Qt.NoModifier &&
                    recordingDialog.action !== KeyboardShortcuts.CancelReconnect) {
                    recordingDialog.reject()
                    return
                }
                recordingDialog.errorMessage =
                    KeyboardShortcuts.setBinding(recordingDialog.action, event.key, event.modifiers)
                if (!recordingDialog.errorMessage) {
                    recordingDialog.accept()
                }
            }

            Label {
                id: prompt
                width: parent.width
                text: qsTr("Press the new key combination.")
                wrapMode: Text.Wrap
            }

            Label {
                width: parent.width
                visible: text !== ""
                text: recordingDialog.errorMessage
                wrapMode: Text.Wrap
                Accessible.role: Accessible.AlertMessage
            }
        }
    }

    Dialog {
        id: resetDialog
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, Overlay.overlay.width - Theme.spaceLg * 2)
        modal: true
        title: qsTr("Restore defaults")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: KeyboardShortcuts.reset()

        contentItem: Column {
            Label {
                width: resetDialog.availableWidth
                text: qsTr("Restore the default shortcuts, modifier mappings and display layout?")
                wrapMode: Text.Wrap
            }
        }
    }
}
