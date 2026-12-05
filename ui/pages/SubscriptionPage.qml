import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ScrollView {
    id: page
    required property var ui
    readonly property var mcat: ui.backend
    clip: true; contentWidth: availableWidth
    ColumnLayout {
        width: page.availableWidth; spacing: 12
        Label { text: "Подписки"; font.pixelSize: 23; font.bold: true; Layout.leftMargin:16; Layout.topMargin:16 }
        Small { ui: page.ui; text: "Персональная HTTPS-ссылка от администратора. Без регистрации."; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16 }
                Card { ui: page.ui;
                    Layout.leftMargin:16; Layout.rightMargin:16; implicitHeight:subscriptionCol.implicitHeight+24
                    ColumnLayout { id:subscriptionCol; anchors.fill:parent; anchors.margins:12; spacing:6
                        Label { text:"Персональный доступ"; font.bold:true; Layout.fillWidth:true }
                        Small { ui: page.ui; text:mcat.subscriptionActive ? "Подписка активна · профили обновляются при запуске" : "Вставьте персональную HTTPS-ссылку от администратора"; Layout.fillWidth:true }
                        McatField { ui: page.ui; id:subscriptionInput; placeholderText:"HTTPS-ключ доступа"; echoMode:TextInput.Password; Layout.fillWidth:true; enabled:!mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; inputMethodHints:Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase }
                        ActionButton { ui: page.ui; text:"Активировать"; Layout.fillWidth:true; enabled:subscriptionInput.text.length>0 && !mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; onClicked:{mcat.activateSubscription(subscriptionInput.text);subscriptionInput.clear()} }
                        ActionButton { ui: page.ui; text:"Обновить подписку"; visible:mcat.subscriptionActive; Layout.fillWidth:true; enabled:!mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; onClicked:mcat.refreshSubscription() }
                        ActionButton { ui: page.ui; text:"Удалить подписку"; visible:mcat.subscriptionActive; Layout.fillWidth:true; enabled:!mcat.busy && !mcat.subscriptionBusy && !mcat.checkingRoutes; onClicked:mcat.removeSubscription() }
                        Small { ui: page.ui; text:mcat.subscriptionStatus; visible:text.length>0; Layout.fillWidth:true }
                    }
                }
        ActionButton { ui: page.ui; text: "Вернуться к профилям"; Layout.fillWidth:true; Layout.leftMargin:16; Layout.rightMargin:16; onClicked:ui.navigate(1) }
        Item { Layout.preferredHeight: 12 }
    }
}
