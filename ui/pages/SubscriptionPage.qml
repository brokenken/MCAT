import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    readonly property bool wide: availableWidth >= 730
    readonly property int inset: availableWidth < 360 ? 12 : 16
    readonly property bool active: mcat.subscriptionActive
    readonly property bool editable: !mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes && !mcat.profileStorageLocked
    property bool confirming: false
    clip: true
    contentWidth: availableWidth
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    onEditableChanged: if (!editable) confirming = false
    onVisibleChanged: {
        if (!visible) {
            confirming = false
            subscriptionInput.clear()
        }
    }

    ColumnLayout {
        width: page.availableWidth
        spacing: 14
        Label {
            text: "Подписки"
            font.pixelSize: 23
            font.bold: true
            Accessible.role: Accessible.Heading
            Layout.leftMargin: page.inset
            Layout.topMargin: 16
        }
        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            columns: page.wide ? 2 : 1
            columnSpacing: 14
            rowSpacing: 14
            SectionPanel {
                ui: page.ui
                heading: "Персональный доступ"
                Layout.fillHeight: page.wide
                Layout.preferredWidth: 1
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        implicitWidth: 9
                        implicitHeight: 9
                        radius: 5
                        color: page.mcat.subscriptionBusy ? "#FFD18D" : page.active ? "#73E5AC" : page.ui.muted
                    }
                    Label {
                        Layout.fillWidth: true
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                        text: page.mcat.subscriptionBusy ? "Синхронизация…" : page.active ? "Подписка сохранена" : "Нет подписки"
                    }
                }
                SectionNote {
                    ui: page.ui
                    text: page.active ? "При запуске MCAT загружает сохранённые профили. Обновляйте их вручную."
                        : "Подписка добавит профили от администратора. Регистрация не нужна."
                }
                SectionNote {
                    ui: page.ui
                    text: page.mcat.subscriptionStatus
                    visible: text.length > 0 && !page.mcat.subscriptionBusy
                    color: "#F5F3FF"
                }
                SectionNote {
                    ui: page.ui
                    text: page.mcat.profileStorageLocked ? "Хранилище профилей недоступно."
                        : page.mcat.busy ? "Для изменения подписки отключите VPN." : "Дождитесь окончания HTTPS-проверки."
                    visible: !page.editable && !page.mcat.subscriptionBusy
                    color: "#FFD18D"
                }
                ActionButton {
                    ui: page.ui
                    Layout.fillWidth: true
                    text: "Обновить подписку"
                    visible: page.active && !page.confirming
                    enabled: page.editable
                    onClicked: page.mcat.refreshSubscription()
                }
                ActionButton {
                    ui: page.ui
                    Layout.fillWidth: true
                    text: "Удалить подписку"
                    visible: page.active && !page.confirming
                    enabled: page.editable
                    onClicked: page.confirming = true
                }
                SectionNote {
                    ui: page.ui
                    visible: page.confirming
                    color: "#FFB4AB"
                    text: "Удалить подписку и её профили с устройства? Добавленные вручную профили останутся."
                }
                RowLayout {
                    visible: page.confirming
                    Layout.fillWidth: true
                    ActionButton {
                        ui: page.ui
                        Layout.fillWidth: true
                        text: "Отмена"
                        onClicked: page.confirming = false
                    }
                    ActionButton {
                        ui: page.ui
                        Layout.fillWidth: true
                        text: "Удалить"
                        enabled: page.active && page.editable && page.confirming
                        onClicked: {
                            page.confirming = false
                            page.mcat.removeSubscription()
                        }
                    }
                }
            }
            SectionPanel {
                ui: page.ui
                Layout.fillHeight: page.wide
                Layout.preferredWidth: 1
                heading: page.active ? "Заменить подписку" : "Добавить подписку"
                SectionNote {
                    ui: page.ui
                    text: "Вставьте персональную HTTPS-ссылку от администратора. Не передавайте её другим людям."
                }
                McatField {
                    id: subscriptionInput
                    ui: page.ui
                    Layout.fillWidth: true
                    placeholderText: "HTTPS-ссылка"
                    Accessible.name: "Персональная HTTPS-ссылка"
                    echoMode: TextInput.Password
                    passwordMaskDelay: 0
                    enabled: page.editable && !page.confirming
                    inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                }
                SectionNote {
                    ui: page.ui
                    visible: page.active
                    text: "После успешной замены MCAT обновит список профилей подписки."
                }
                ActionButton {
                    ui: page.ui
                    Layout.fillWidth: true
                    text: page.active ? "Заменить подписку" : "Активировать"
                    enabled: subscriptionInput.enabled && subscriptionInput.text.trim().length > 0
                    onClicked: {
                        page.mcat.activateSubscription(subscriptionInput.text)
                        subscriptionInput.clear()
                    }
                }
            }
        }
        ActionButton {
            ui: page.ui
            Layout.fillWidth: true
            Layout.leftMargin: page.inset
            Layout.rightMargin: page.inset
            Layout.bottomMargin: 20
            text: "Вернуться к профилям"
            onClicked: page.ui.navigate(1)
        }
    }
}
