// SPDX-License-Identifier: MIT
// The endpoint, the keys (kept in the system keychain), privacy switches, the theme and the window
// presets.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BurnTheReport

Sheet {
    id: sheet
    objectName: "settingsSheet"
    title: qsTr("Settings")
    subtitle: qsTr("Stored in %1. The API keys are kept in the system keychain, never in a file.").arg(App.settings.folder)
    width: Math.min(parent ? parent.width - 80 : 760, 760)

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        GridLayout {
            width: parent.width
            columns: 2
            columnSpacing: 16
            rowSpacing: 12

            Text { text: qsTr("Endpoint"); color: Look.textSecondary; font.pixelSize: Look.fontBody }
            TextField {
                Layout.fillWidth: true
                text: App.settings.baseUrl
                onEditingFinished: App.settings.baseUrl = text
                placeholderText: "https://api.thesys.dev/v1"
            }
            Item { width: 1 }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: App.settings.local ? qsTr("Local: requests stay on this computer (Ollama, llama.cpp and other OpenAI-compatible servers).")
                                         : qsTr("OpenUI Cloud or any OpenAI-compatible endpoint. Only the redacted report and the series index are sent.")
                color: App.settings.local ? Look.verified : Look.textTertiary
                font.pixelSize: Look.fontSmall
            }
            Text { text: qsTr("Model"); color: Look.textSecondary; font.pixelSize: Look.fontBody }
            TextField { Layout.fillWidth: true; text: App.settings.model; onEditingFinished: App.settings.model = text }
            Item { width: 1 }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("The default, %1, was the most faithful of the fast models in this project's evaluation. "
                           + "%2 was the most faithful of all, about 26 s before the first card.")
                          .arg(App.settings.defaultModel).arg(App.settings.faithfulModel)
                color: Look.textTertiary
                font.pixelSize: Look.fontSmall
            }

            Text { text: qsTr("API key"); color: Look.textSecondary; font.pixelSize: Look.fontBody }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: key
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    placeholderText: App.settings.hasKey ? qsTr("A key is stored") : qsTr("Paste the key")
                    enabled: !App.settings.keyFromEnvironment
                }
                Button { text: qsTr("Save"); enabled: key.text.length > 0; onClicked: { App.settings.setApiKey(key.text); key.text = "" } }
                Button { text: qsTr("Forget"); enabled: App.settings.hasKey && !App.settings.keyFromEnvironment; onClicked: App.settings.clearApiKey() }
            }
            Item { width: 1; visible: App.settings.keychainError !== "" || App.settings.keyFromEnvironment }
            Text {
                Layout.fillWidth: true
                visible: App.settings.keychainError !== "" || App.settings.keyFromEnvironment
                wrapMode: Text.Wrap
                text: App.settings.keyFromEnvironment ? qsTr("The key comes from OPENUI_API_KEY in the environment.") : App.settings.keychainError
                color: Look.checking
                font.pixelSize: Look.fontSmall
            }

            Text { text: qsTr("Monid key"); color: Look.textSecondary; font.pixelSize: Look.fontBody }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: monidKey
                    objectName: "monidKeyField"
                    Layout.fillWidth: true
                    echoMode: TextInput.Password
                    placeholderText: App.settings.hasMonidKey ? qsTr("A key is stored") : qsTr("Paste the key")
                    enabled: !App.settings.monidKeyFromEnvironment
                }
                Button { text: qsTr("Save"); enabled: monidKey.text.length > 0; onClicked: { App.settings.setMonidKey(monidKey.text); monidKey.text = "" } }
                Button { text: qsTr("Forget"); enabled: App.settings.hasMonidKey && !App.settings.monidKeyFromEnvironment; onClicked: App.settings.clearMonidKey() }
            }
            Item { width: 1 }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: (App.settings.monidKeyFromEnvironment ? qsTr("The key comes from MONID_API_KEY in the environment. ") : "")
                      + qsTr("Monid looks a verified term up on Wikipedia or Google Scholar when you ask, after showing you the request: the term only, about $0.00015 a lookup from your Monid wallet.")
                color: Look.textTertiary
                font.pixelSize: Look.fontSmall
            }

            Text { text: qsTr("Privacy"); color: Look.textSecondary; font.pixelSize: Look.fontBody; Layout.alignment: Qt.AlignTop }
            ColumnLayout {
                Layout.fillWidth: true
                CheckBox { text: qsTr("Record each exchange (redacted request and reply) for offline replay"); checked: App.settings.record; onToggled: App.settings.record = checked }
                CheckBox {
                    text: qsTr("Read photos with a local vision model (local endpoints only)")
                    checked: App.settings.visionTranscription
                    enabled: App.settings.local
                    onToggled: App.settings.visionTranscription = checked
                }
            }

            Text { text: qsTr("Theme"); color: Look.textSecondary; font.pixelSize: Look.fontBody }
            ComboBox {
                model: [qsTr("Dark (reading room)"), qsTr("Light"), qsTr("System")]
                readonly property var keys: ["dark", "light", "system"]
                currentIndex: Math.max(0, keys.indexOf(App.settings.theme))
                onActivated: index => App.settings.theme = keys[index]
            }

            Text { text: qsTr("Window presets"); color: Look.textSecondary; font.pixelSize: Look.fontBody; Layout.alignment: Qt.AlignTop }
            ColumnLayout {
                id: presets
                Layout.fillWidth: true
                property var list: App.settings.presets
                Repeater {
                    model: presets.list
                    delegate: RowLayout {
                        required property var modelData
                        required property int index
                        TextField { Layout.preferredWidth: 160; text: modelData.name; onEditingFinished: presets.edit(index, "name", text) }
                        Text { text: "W"; color: Look.textTertiary }
                        SpinBox { from: 1; to: 8000; editable: true; value: modelData.width; onValueModified: presets.edit(index, "width", value) }
                        Text { text: "L"; color: Look.textTertiary }
                        SpinBox { from: -2000; to: 4000; editable: true; value: modelData.level; onValueModified: presets.edit(index, "level", value) }
                    }
                }
                function edit(i, field, v) {
                    const copy = list.map(p => Object.assign({}, p))
                    copy[i][field] = v
                    App.settings.presets = copy
                }
                Button { text: qsTr("Restore the defaults"); flat: true; onClicked: App.settings.resetPresets() }
            }
        }
    }
    actions: [
        Button { text: qsTr("About and attribution"); flat: true; onClicked: { Ui.settingsOpen = false; Ui.aboutOpen = true } },
        Item { Layout.fillWidth: true },
        Button { text: qsTr("Done"); highlighted: true; onClicked: Ui.settingsOpen = false }
    ]
}
