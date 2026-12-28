import QtQuick
import DNote.Ui 1.0

Item {
    id: windowRoot
    objectName: "noteWindowRoot"

    width: 520
    height: 620
    focus: true

    property var model: (typeof noteWindowModel !== "undefined" && noteWindowModel)
                        ? noteWindowModel
                        : null
    readonly property var shell: (typeof noteWindowShell !== "undefined" && noteWindowShell)
                                 ? noteWindowShell
                                 : null
    property Item editorItem: null
    property Item activeEditorItem: null
    readonly property Item editorSlot: editorSlotItem
    readonly property real cardRadius: noteCard.radius
    readonly property real shadowMarginValue: model ? model.shadowMargin : 14
    property alias slashMenuOpen: slashMenu.visible
    property alias findBarOpen: findBar.visible
    property alias linkPopupOpen: linkPopup.shown
    property alias contextMenuOpen: contextMenu.shown
    readonly property bool slashManualOpen: slashMenu.open && slashMenu.manualMode

    function installEditorItem(item) {
        editorItem = item
    }

    function forgetEditorItem() {
        // Called when an externally deleted editor is being destroyed: avoid
        // touching the dying item from onEditorItemChanged.
        activeEditorItem = null
        editorItem = null
    }

    function focusEditor() {
        if (editorItem && editorItem.forceActiveFocus) {
            editorItem.forceActiveFocus()
        } else if (placeholder) {
            placeholder.forceActiveFocus()
        }
    }

    function focusSlashSearch() {
        slashMenu.focusSearch()
    }

    function closeSlashInteraction() {
        slashMenu.dismiss()
        focusEditor()
    }

    function closeFindInteraction() {
        findBar.dismiss()
        focusEditor()
    }

    function closeLinkInteraction() {
        linkPopup.cancel()
    }

    function closeContextInteraction() {
        contextMenu.hideMenu()
    }

    function dismissInteractionOverlays() {
        contextMenu.hideMenu()
        linkPopup.dismiss()
        slashMenu.dismiss()
        findBar.dismiss()
    }

    function resetInteractionOverlays() {
        contextMenu.hideMenu()
        linkPopup.dismiss()
        slashMenu.resetUi()
        findBar.resetUi()
    }

    function normalizeLinkUrl(value) {
        if (shell && shell.normalizeLinkUrl)
            return shell.normalizeLinkUrl(value)
        return ""
    }

    function closePanelOverlay() {
        if (!model)
            return false
        if (model.appearanceOpen) {
            model.closeAppearance()
            return true
        }
        if (model.moreMenuOpen) {
            model.closeMoreMenu()
            return true
        }
        return false
    }

    function closeTopOverlay() {
        if (closePanelOverlay())
            return true
        if (contextMenuOpen) {
            closeContextInteraction()
            return true
        }
        if (slashMenuOpen) {
            closeSlashInteraction()
            return true
        }
        if (linkPopupOpen) {
            closeLinkInteraction()
            return true
        }
        if (findBarOpen) {
            closeFindInteraction()
            return true
        }
        return false
    }

    function handleEscape() {
        if (closeTopOverlay())
            return
        if (model)
            model.handleEscape()
    }

    onEditorItemChanged: {
        resetInteractionOverlays()
        if (activeEditorItem && activeEditorItem !== editorItem) {
            activeEditorItem.visible = false
            activeEditorItem.parent = null
        }
        activeEditorItem = editorItem
        if (!editorItem) {
            if (model && model.editing)
                placeholder.forceActiveFocus()
            return
        }
        editorItem.parent = editorSlotItem
        editorItem.x = 0
        editorItem.y = 0
        editorItem.visible = true
        editorItem.width = Qt.binding(function() { return editorSlotItem.width })
        editorItem.height = Qt.binding(function() { return editorSlotItem.height })
        if (model && model.editing)
            editorItem.forceActiveFocus()
    }

    Keys.onEscapePressed: (event) => {
        handleEscape()
        event.accepted = true
    }

    Connections {
        target: windowRoot.model
        enabled: windowRoot.model !== null
        function onEditingChanged() {
            if (windowRoot.model && windowRoot.model.editing) {
                windowRoot.focusEditor()
            } else {
                windowRoot.resetInteractionOverlays()
            }
        }
        function onActiveChanged() {
            if (!windowRoot.model || !windowRoot.model.active)
                windowRoot.dismissInteractionOverlays()
        }
    }

    Connections {
        target: windowRoot.editorItem
        enabled: windowRoot.editorItem !== null
        ignoreUnknownSignals: true
        function onFindRequested() {
            if (windowRoot.editorItem)
                findBar.showBar()
        }
        function onLinkInsertRequested() {
            if (windowRoot.editorItem) {
                if (slashMenu.open)
                    slashMenu.dismiss()
                linkPopup.showFor(windowRoot.editorItem)
            }
        }
        function onContextMenuRequested(position) {
            if (windowRoot.editorItem)
                contextMenu.showAt(position, windowRoot.editorItem)
        }
        function onReadOnlyChanged() {
            if (windowRoot.editorItem && windowRoot.editorItem.readOnly) {
                contextMenu.hideMenu()
                linkPopup.dismiss()
            }
        }
    }

    NoteCard {
        id: noteCard
        objectName: "noteCard"
        anchors.fill: parent
        anchors.margins: windowRoot.shadowMarginValue
        radius: windowRoot.model ? windowRoot.model.cornerRadius : 16
        paperColor: windowRoot.model ? windowRoot.model.paperColor : "#FFF3C4"
        cardOpacity: windowRoot.model ? windowRoot.model.opacity : 1.0
        active: windowRoot.model ? windowRoot.model.active : false
        borderColor: windowRoot.model ? windowRoot.model.borderColor : "#1A000000"
    }

    Item {
        id: contentLayer
        objectName: "noteContentLayer"
        anchors.fill: parent
        anchors.margins: windowRoot.shadowMarginValue

        NoteTopBar {
            id: topBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: windowRoot.model ? windowRoot.model.topBarHeight : 60
            model: windowRoot.model
            z: 30
        }

        Item {
            id: editorRegion
            objectName: "noteEditorRegion"
            anchors.top: topBar.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: contentLayer.height - topBar.height
                    - (toolBar.visible ? toolBar.height : 0)

            Item {
                id: editorSlotItem
                objectName: "editorSlot"
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: reminderLabel.top
                anchors.topMargin: 18
                anchors.bottomMargin: 6
                anchors.leftMargin: 50
                anchors.rightMargin: 50

                function applyScrollRatio(ratio) {
                    var clamped = Math.max(0, Math.min(1, ratio))
                    if (windowRoot.editorItem
                            && windowRoot.editorItem.setContentY) {
                        var maxY = Math.max(0, windowRoot.editorItem.contentHeight
                                               - (windowRoot.editorItem.height > 0
                                                  ? windowRoot.editorItem.height : 0))
                        windowRoot.editorItem.setContentY(clamped * maxY)
                    } else {
                        var flickMax = Math.max(0, editorScroll.contentHeight
                                                   - editorScroll.height)
                        editorScroll.contentY = clamped * flickMax
                    }
                }

                Flickable {
                    id: editorScroll
                    objectName: "noteEditorScroll"
                    anchors.fill: parent
                    visible: windowRoot.editorItem === null
                    clip: true
                    contentWidth: width
                    contentHeight: Math.max(height, placeholder.height)
                    boundsBehavior: Flickable.StopAtBounds

                    TextEdit {
                        id: placeholder
                        objectName: "noteEditorPlaceholder"
                        width: editorScroll.width
                        height: Math.max(implicitHeight, 1)
                        text: windowRoot.model ? windowRoot.model.plainText : ""
                        readOnly: true
                        activeFocusOnTab: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        color: windowRoot.model ? windowRoot.model.inkColor : "#2B2B2B"
                        selectionColor: windowRoot.model
                                        ? windowRoot.model.selectionColor : "#888888"
                        selectedTextColor: windowRoot.model
                                           ? windowRoot.model.selectionTextColor : "#FFFFFF"
                        font.family: windowRoot.model
                                     ? windowRoot.model.effectiveFontFamily : Theme.uiFont
                        font.pointSize: windowRoot.model
                                        ? windowRoot.model.fontPointSize : 11
                    }

                    Text {
                        objectName: "noteEditorPlaceholderHint"
                        visible: placeholder.text.length === 0 && windowRoot.model !== null
                        x: 2
                        y: 2
                        text: windowRoot.model && windowRoot.model.editing
                              ? qsTr("只读预览（未注入编辑器）")
                              : qsTr("空白便签")
                        color: windowRoot.model ? windowRoot.model.mutedColor : "#8A8A8A"
                        font.family: windowRoot.model
                                     ? windowRoot.model.effectiveFontFamily : Theme.uiFont
                        font.pointSize: windowRoot.model
                                        ? windowRoot.model.fontPointSize : 11
                        opacity: 0.7
                    }
                }

                Rectangle {
                    id: editorScrollBar
                    objectName: "noteEditorScrollBar"
                    readonly property bool hasEditorMetrics: windowRoot.editorItem !== null
                        && windowRoot.editorItem.contentHeight !== undefined
                        && windowRoot.editorItem.contentY !== undefined
                    readonly property real viewportHeight: hasEditorMetrics
                        ? Math.max(1, windowRoot.editorItem.height)
                        : editorScroll.height
                    readonly property real contentHeightTotal: {
                        if (hasEditorMetrics)
                            return Math.max(windowRoot.editorItem.contentHeight,
                                            viewportHeight)
                        return Math.max(editorScroll.contentHeight, viewportHeight)
                    }
                    readonly property real scrollPosition: hasEditorMetrics
                        ? windowRoot.editorItem.contentY : editorScroll.contentY
                    readonly property real maxScroll: Math.max(0, contentHeightTotal
                                                                  - viewportHeight)
                    readonly property bool overflow: maxScroll > 0.5
                    readonly property real visibleRatio: Math.min(
                        1.0, viewportHeight / Math.max(1, contentHeightTotal))
                    visible: windowRoot.model
                             ? (windowRoot.model.editorScrollBarVisible && overflow)
                             : false
                    anchors.right: parent.right
                    z: 2
                    width: 3
                    radius: 1.5
                    color: windowRoot.model
                           ? windowRoot.model.separatorColor : "#16000000"
                    height: Math.max(20, editorSlotItem.height * visibleRatio)
                    y: maxScroll > 0
                       ? (editorSlotItem.height - height)
                         * Math.max(0, Math.min(1, scrollPosition / maxScroll))
                       : 0

                    MouseArea {
                        id: scrollBarDragArea
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        preventStealing: true
                        cursorShape: Qt.PointingHandCursor
                        property real pressPointerY: 0
                        property real pressThumbY: 0

                        onPressed: (mouse) => {
                            var slotPoint = mapToItem(editorSlotItem, mouse.x, mouse.y)
                            pressPointerY = slotPoint.y
                            pressThumbY = editorScrollBar.y
                            mouse.accepted = true
                        }
                        onPositionChanged: (mouse) => {
                            if (!pressed)
                                return
                            var slotPoint = mapToItem(editorSlotItem, mouse.x, mouse.y)
                            var travel = Math.max(1, editorSlotItem.height
                                                     - editorScrollBar.height)
                            var targetY = pressThumbY + (slotPoint.y - pressPointerY)
                            editorSlotItem.applyScrollRatio(targetY / travel)
                            mouse.accepted = true
                        }
                    }
                }

                MouseArea {
                    id: editorScrollTrack
                    objectName: "noteEditorScrollTrack"
                    visible: editorScrollBar.visible
                    anchors.right: parent.right
                    z: 1
                    width: 12
                    height: parent.height

                    function applyPointer(y) {
                        editorSlotItem.applyScrollRatio(y / Math.max(1, height))
                    }

                    onPressed: (mouse) => {
                        applyPointer(mouse.y)
                        mouse.accepted = true
                    }
                    onPositionChanged: (mouse) => {
                        if (pressed)
                            applyPointer(mouse.y)
                    }
                }
            }

            Item {
                id: reminderLabel
                objectName: "noteReminderLabel"
                property alias text: reminderLabelText.text
                anchors.left: editorSlotItem.left
                anchors.right: editorSlotItem.right
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                height: visible ? reminderLabelText.implicitHeight : 0
                visible: windowRoot.model
                         ? windowRoot.model.reminderLabelVisible : false

                Text {
                    id: reminderLabelText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    text: windowRoot.model ? windowRoot.model.reminderText : ""
                    color: windowRoot.model ? windowRoot.model.mutedColor : "#8A8A8A"
                    font.family: Theme.uiFont
                    font.pixelSize: 10
                    elide: Text.ElideRight
                }
            }
        }

        NoteToolBar {
            id: toolBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: windowRoot.model ? windowRoot.model.toolBarHeight : 50
            model: windowRoot.model
            visible: windowRoot.model ? windowRoot.model.toolBarVisible : false
            z: 10
        }

        MouseArea {
            id: moreDismissArea
            objectName: "noteMoreDismissArea"
            visible: windowRoot.model ? windowRoot.model.moreMenuOpen : false
            anchors.top: topBar.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: toolBar.visible ? toolBar.top : parent.bottom
            z: 5
            acceptedButtons: Qt.AllButtons
            preventStealing: true
            onPressed: (mouse) => {
                if (windowRoot.model)
                    windowRoot.model.closeMoreMenu()
                mouse.accepted = true
            }
        }

        MouseArea {
            id: appearanceDismissArea
            objectName: "noteAppearanceDismissArea"
            visible: windowRoot.model ? windowRoot.model.appearanceOpen : false
            anchors.top: topBar.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            z: 20
            acceptedButtons: Qt.AllButtons
            preventStealing: true
            onPressed: (mouse) => {
                if (windowRoot.model)
                    windowRoot.model.closeAppearance()
                mouse.accepted = true
            }
        }

        NoteAppearancePanel {
            id: appearancePanel
            anchors.top: topBar.bottom
            anchors.topMargin: 4
            anchors.right: parent.right
            anchors.rightMargin: 10
            model: windowRoot.model
        }
    }

    MouseArea {
        id: contextMenuDismissArea
        objectName: "noteContextMenuDismissArea"
        visible: contextMenu.shown
        anchors.fill: parent
        z: contextMenu.z - 1
        acceptedButtons: Qt.AllButtons
        preventStealing: true
        onPressed: (mouse) => {
            contextMenu.hideMenu()
            mouse.accepted = true
        }
    }

    MouseArea {
        id: linkPopupDismissArea
        objectName: "noteLinkDismissArea"
        visible: linkPopup.shown
        anchors.fill: parent
        z: linkPopup.z - 1
        acceptedButtons: Qt.AllButtons
        preventStealing: true
        onPressed: (mouse) => {
            windowRoot.closeLinkInteraction()
            mouse.accepted = true
        }
    }

    MouseArea {
        id: slashMenuDismissArea
        objectName: "noteSlashDismissArea"
        visible: windowRoot.slashManualOpen
        anchors.fill: parent
        z: slashMenu.z - 1
        acceptedButtons: Qt.AllButtons
        preventStealing: true
        onPressed: (mouse) => {
            windowRoot.closeSlashInteraction()
            mouse.accepted = true
        }
    }

    NoteFindBar {
        id: findBar
        editor: windowRoot.editorItem
        x: Math.max(windowRoot.shadowMarginValue + 8,
                    windowRoot.width - width - windowRoot.shadowMarginValue - 8)
        y: windowRoot.shadowMarginValue + topBar.height + 8
        onCloseRequested: windowRoot.closeFindInteraction()
    }

    NoteLinkPopup {
        id: linkPopup
        editor: windowRoot.editorItem
        hostWindow: windowRoot
        x: Math.max(windowRoot.shadowMarginValue + 8,
                    (windowRoot.width - width) / 2)
        y: windowRoot.shadowMarginValue + topBar.height + 20
        onCloseRequested: windowRoot.closeLinkInteraction()
    }

    NoteSlashMenu {
        id: slashMenu
        editor: windowRoot.editorItem
        model: windowRoot.model
        x: {
            var revision = slashMenu.anchorRevision
            if (!windowRoot.editorItem
                    || windowRoot.editorItem.slashMenuAnchor === undefined)
                return windowRoot.shadowMarginValue + 8
            var anchor = windowRoot.editorItem.slashMenuAnchor
            var point = windowRoot.editorItem.mapToItem(windowRoot, anchor.x, anchor.y)
            var margin = windowRoot.shadowMarginValue + 6
            var maxX = Math.max(margin, windowRoot.width - margin - slashMenu.width)
            return Math.max(margin, Math.min(maxX, point.x))
        }
        y: {
            var revision = slashMenu.anchorRevision
            if (!windowRoot.editorItem
                    || windowRoot.editorItem.slashMenuAnchor === undefined)
                return windowRoot.shadowMarginValue + topBar.height + 8
            var anchor = windowRoot.editorItem.slashMenuAnchor
            var point = windowRoot.editorItem.mapToItem(windowRoot, anchor.x, anchor.y)
            var margin = windowRoot.shadowMarginValue + 6
            var maxY = Math.max(margin, windowRoot.height - margin - slashMenu.height)
            return Math.max(margin, Math.min(maxY, point.y))
        }
        onCloseRequested: windowRoot.closeSlashInteraction()
    }

    NoteContextMenu {
        id: contextMenu
        editor: windowRoot.editorItem
        hostWindow: windowRoot
    }
}
