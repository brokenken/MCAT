pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    readonly property bool wide: availableWidth >= 730
    readonly property int inset: availableWidth < 360 ? 12 : 16
    readonly property bool editable: !mcat.busy && !mcat.checkingRoutes && !mcat.subscriptionBusy && !mcat.profileStorageLocked
    readonly property string query: profileSearch.text.trim().toLowerCase()
    readonly property bool hasProfiles: mcat.profiles.length > 0
    property int expandedIndex: -1
    clip: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    function matches(profile) {
        return !query || (profile.title + " " + profile.host + " " + profile.transport).toLowerCase().includes(query)
    }

    onQueryChanged: expandedIndex = -1
    onVisibleChanged: if (!visible) expandedIndex = -1
    Shortcut {
        sequences: [StandardKey.Paste]
        enabled: page.ui.tab === 1 && !profileSearch.activeFocus && page.editable
        onActivated: page.mcat.importClipboard()
    }
    ColumnLayout {
        width: page.availableWidth
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            Layout.topMargin: 16
            Label {
                text: "Профили"
                font.pixelSize: 23
                font.bold: true
                Layout.fillWidth: true
                Accessible.role: Accessible.Heading
            }
            Small {
                ui: page.ui
                visible: page.hasProfiles
                font.pixelSize: 13
                text: "Всего: " + page.mcat.profiles.length
            }
        }
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            columns: page.wide && page.hasProfiles ? 2 : 1
            columnSpacing: 14
            rowSpacing: 12
            SectionPanel {
                ui: page.ui
                heading: "Добавить профили"
                Layout.preferredWidth: 1
                Layout.fillHeight: page.wide && page.hasProfiles
                SectionNote {
                    ui: page.ui
                    visible: page.wide || !page.hasProfiles
                    text: "VLESS: WS/XHTTP + TLS или TCP/RAW + REALITY (Vision). Одна ссылка на строку."
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: page.wide || !page.hasProfiles ? 1 : 2
                    columnSpacing: 8
                    rowSpacing: 6
                    ActionButton {
                        ui: page.ui
                        text: page.wide || !page.hasProfiles ? "Добавить из буфера обмена" : "Из буфера"
                        Accessible.name: "Добавить из буфера обмена"
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        leftPadding: 8
                        rightPadding: 8
                        enabled: page.editable
                        onClicked: page.mcat.importClipboard()
                    }
                    ActionButton {
                        ui: page.ui
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        leftPadding: 8
                        rightPadding: 8
                        text: !page.wide && page.hasProfiles ? "Подписки"
                            : page.mcat.subscriptionActive ? "Управление подпиской" : "Добавить подписку"
                        onClicked: page.ui.navigate(3)
                    }
                }
                SectionNote {
                    ui: page.ui
                    visible: page.mcat.profileStorageLocked || (!page.mcat.busy &&
                        (text.startsWith("Ошибка импорта") || text.startsWith("Добавлено профилей") || text === "Профили уже добавлены"))
                    color: page.mcat.profileStorageLocked || text.startsWith("Ошибка") ? "#FFB4AB" : page.ui.muted
                    text: page.mcat.profileStorageLocked ? "Хранилище профилей недоступно. Исходный файл сохранён." : page.mcat.status
                }
            }
            RouteChecks {
                ui: page.ui
                allProfiles: true
                visible: page.hasProfiles
                Layout.preferredWidth: 1
                Layout.fillHeight: page.wide
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            Layout.bottomMargin: 20
            spacing: 8
            McatField {
                id: profileSearch
                ui: page.ui
                visible: page.hasProfiles
                searchIcon: true
                placeholderText: "Поиск профиля или сервера"
                Accessible.name: placeholderText
                Layout.fillWidth: true
                onVisibleChanged: if (!page.hasProfiles) clear()
            }
            Card {
                ui: page.ui
                implicitHeight: autoRoute.implicitHeight + 12
                border.color: autoRoute.checked ? page.ui.appearance.accentColor : page.ui.outline
                color: autoRoute.checked ? page.ui.selection : page.ui.panel
                RadioButton {
                    id: autoRoute
                    anchors.fill: parent
                    anchors.margins: 6
                    text: "Автоматический маршрут"
                    font.pixelSize: 14
                    checked: page.mcat.selected === 0
                    enabled: page.editable
                    onClicked: page.mcat.selected = 0
                }
            }
            Repeater {
                model: page.mcat.profiles
                delegate: ProfileRow {
                    required property var modelData
                    required property int index
                    ui: page.ui
                    profile: modelData
                    profileIndex: index
                    expanded: page.expandedIndex === index
                    onExpandRequested: page.expandedIndex = expanded ? -1 : profileIndex
                    visible: page.matches(modelData)
                }
            }
            SectionNote {
                ui: page.ui
                visible: !page.hasProfiles || (page.query !== "" && !page.mcat.profiles.some(p => page.matches(p)))
                text: page.hasProfiles ? "Совпадений нет. Измените запрос." : "Профилей пока нет. Добавьте ссылку или подключите подписку."
            }
        }
    }
}
