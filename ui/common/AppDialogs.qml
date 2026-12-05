import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
Item {
    id: root
    required property var ui
    readonly property var mcat: ui.backend
    readonly property var updater: ui.updateService
    anchors.fill: parent
    z: 20
    function chooseColor(field) {
        picker.field = field
        picker.selectedColor = ui.appearance[field]
        picker.open()
    }
    function chooseXray() { chooser.open() }
    function chooseSplitApp() {
        if (mcat.android) { appPicker.apps = mcat.installedApps(); appPicker.open() }
        else exePicker.open()
    }
    ColorDialog {
        id: picker
        property string field
        title: "Выберите цвет"
        onAccepted: root.ui.appearance[field] = selectedColor
    }
    Connections {
        target: root.updater
        function onAvailable() { updatePrompt.open() }
    }
    Dialog {
        id: updatePrompt
        anchors.centerIn: parent
        modal: true
        title: "Доступно обновление " + root.updater.version
        standardButtons: Dialog.Yes | Dialog.No
        Label { text: "Скачать обновление MCAT?" }
        onAccepted: { root.ui.navigate(4); root.updater.download() }
    }
    FileDialog {id:chooser;title:"Выберите xray.exe";nameFilters:["Xray (xray.exe)"];onAccepted: mcat.pickXray(selectedFile)}
    FileDialog {
        id: exePicker
        title: "Выберите исполняемый файл приложения"
        nameFilters: ["Программы (*.exe)"]
        onAccepted: mcat.pickSplitExecutable(selectedFile)
    }
    Dialog {
        id: appPicker
        title: "Выберите приложение"
        modal: true
        standardButtons: Dialog.Cancel
        anchors.centerIn: parent
        width: Math.min(root.width - 28, 430)
        height: Math.min(root.height - 60, 560)
        property var apps: []
        onOpened: appSearch.clear()
        contentItem: ColumnLayout {
            McatField { ui: root.ui; id: appSearch; searchIcon: true; Layout.fillWidth: true; placeholderText: "Поиск"; onTextChanged: appList.positionViewAtBeginning() }
            ListView {
                id: appList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: {
                    const query = appSearch.text.trim().toLowerCase()
                    return appPicker.apps.filter(app => app.label.toLowerCase().includes(query)
                                                        || app.name.toLowerCase().includes(query))
                }
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.label + "\n" + modelData.name
                    enabled: !mcat.busy && !mcat.splitApps.includes(modelData.name)
                    onClicked: { if (mcat.addSplitApp(modelData.name)) appPicker.close() }
                }
                Label { anchors.centerIn: parent; visible: appList.count === 0; text: "Приложения не найдены" }
            }
        }
    }
}
