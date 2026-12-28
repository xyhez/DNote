import QtQuick

Item {
    id: root
    objectName: "magicLampOverlay"
    width: 100
    height: 100

    property real progress: magicLampModel.progress
    property bool reverse: magicLampModel.reverse

    function requestMeshPaint() {
        meshCanvas.requestPaint()
    }

    function globalMeshPoint(localX, localY, p) {
        var side = resolveSide()
        var point = deformPoint(side, localX, localY, p)
        return [point[0] + magicLampModel.originX,
                point[1] + magicLampModel.originY]
    }

    function gridLines(length) {
        var lines = []
        if (length <= 0)
            return [0]
        for (var value = 0; value < length; value += 40)
            lines.push(value)
        if (lines[lines.length - 1] !== length)
            lines.push(length)
        return lines
    }

    function resolveSide() {
        var edge = magicLampModel.edge
        if (edge === 3)
            return "top"
        if (edge === 1)
            return "left"
        if (edge === 2)
            return "right"
        var startCx = magicLampModel.startX + magicLampModel.startWidth / 2
        var startCy = magicLampModel.startY + magicLampModel.startHeight / 2
        var endCx = magicLampModel.endX + magicLampModel.endWidth / 2
        var endCy = magicLampModel.endY + magicLampModel.endHeight / 2
        var dx = endCx - startCx
        var dy = endCy - startCy
        if (Math.abs(dx) > Math.abs(dy))
            return dx < 0 ? "left" : "right"
        return dy < 0 ? "top" : "bottom"
    }

    function progressFactor(offset, denominator) {
        if (Math.abs(denominator) < 1e-12)
            return 1.0
        return Math.abs(Math.min(offset / denominator, 1.0))
    }

    // Port of KWin's magiclamp vertex deformation in overlay-local coordinates.
    function deformPoint(side, localX, localY, p) {
        var geoX = magicLampModel.startX - magicLampModel.originX
        var geoY = magicLampModel.startY - magicLampModel.originY
        var iconX = magicLampModel.endX - magicLampModel.originX
        var iconY = magicLampModel.endY - magicLampModel.originY
        var width = magicLampModel.startWidth
        var height = magicLampModel.startHeight
        var iconW = magicLampModel.endWidth
        var iconH = magicLampModel.endHeight
        if (width <= 0 || height <= 0)
            return [geoX + localX, geoY + localY]

        function mapX(pp) {
            return (iconX + iconW * (localX / width) - (localX + geoX)) * pp + localX
        }
        function mapY(pp) {
            return (iconY + iconH * (localY / height) - (localY + geoY)) * pp + localY
        }

        if (side === "bottom") {
            var qfB = localY + (height - localY) * p
            var cubeB = (qfB * qfB * qfB) / (height * height * height)
            var offsetB = (iconY + localY - geoY) * p * cubeB
            var ppB = progressFactor(offsetB, iconY + iconH - geoY - localY)
            return [geoX + mapX(ppB), Math.min(iconY, geoY + localY + offsetB)]
        }
        if (side === "top") {
            var qfT = height - localY + localY * p
            var cubeT = (qfT * qfT * qfT) / (height * height * height)
            var offsetT = (geoY - iconH + height + localY - iconY) * p * cubeT
            var ppT = progressFactor(offsetT,
                geoY - iconH + height - iconY - (height - localY))
            return [geoX + mapX(ppT), Math.max(iconY + iconH, geoY + localY - offsetT)]
        }
        if (side === "left") {
            var qfL = width - localX + localX * p
            var cubeL = (qfL * qfL * qfL) / (width * width * width)
            var offsetL = (geoX - iconW + width + localX - iconX) * p * cubeL
            var ppL = progressFactor(offsetL,
                geoX - iconW + width - iconX - (width - localX))
            offsetL = -offsetL
            return [Math.max(iconX + iconW, geoX + localX + offsetL), geoY + mapY(ppL)]
        }
        var qfR = localX + (width - localX) * p
        var cubeR = (qfR * qfR * qfR) / (width * width * width)
        var offsetR = (iconX + localX - geoX) * p * cubeR
        var ppR = progressFactor(offsetR, iconX + iconW - geoX - localX)
        return [Math.min(iconX, geoX + localX + offsetR), geoY + mapY(ppR)]
    }

    function drawTriangle(ctx, t0, t1, t2, s0, s1, s2) {
        var ux = s1[0] - s0[0]
        var uy = s1[1] - s0[1]
        var vx = s2[0] - s0[0]
        var vy = s2[1] - s0[1]
        var denom = ux * vy - uy * vx
        if (Math.abs(denom) < 1e-9)
            return
        var dux = t1[0] - t0[0]
        var duy = t1[1] - t0[1]
        var dvx = t2[0] - t0[0]
        var dvy = t2[1] - t0[1]
        var a = (dux * vy - dvx * uy) / denom
        var c = (dvx * ux - dux * vx) / denom
        var b = (duy * vy - dvy * uy) / denom
        var d = (dvy * ux - duy * vx) / denom
        var e = t0[0] - (a * s0[0] + c * s0[1])
        var f = t0[1] - (b * s0[0] + d * s0[1])

        ctx.save()
        ctx.beginPath()
        ctx.moveTo(t0[0], t0[1])
        ctx.lineTo(t1[0], t1[1])
        ctx.lineTo(t2[0], t2[1])
        ctx.closePath()
        ctx.clip()
        ctx.transform(a, b, c, d, e, f)
        ctx.drawImage(snapshotImage, 0, 0,
                      magicLampModel.startWidth, magicLampModel.startHeight)
        ctx.restore()
    }

    function paintMesh(ctx) {
        ctx.clearRect(0, 0, width, height)
        if (snapshotImage.status !== Image.Ready)
            return
        var startW = magicLampModel.startWidth
        var startH = magicLampModel.startHeight
        if (startW <= 0 || startH <= 0)
            return
        var side = resolveSide()
        var rawProgress = Math.max(0.0, Math.min(1.0, magicLampModel.progress))
        var p = root.reverse ? 1.0 - rawProgress : rawProgress
        var xs = gridLines(startW)
        var ys = gridLines(startH)
        ctx.imageSmoothingEnabled = true

        // Deform each grid vertex once per frame and reuse it across the
        // four mesh cells that share it.
        var grid = []
        for (var gy = 0; gy < ys.length; ++gy) {
            var row = []
            for (var gx = 0; gx < xs.length; ++gx)
                row.push(deformPoint(side, xs[gx], ys[gy], p))
            grid.push(row)
        }

        for (var yi = 0; yi + 1 < ys.length; ++yi) {
            var y0 = ys[yi]
            var y1 = ys[yi + 1]
            for (var xi = 0; xi + 1 < xs.length; ++xi) {
                var x0 = xs[xi]
                var x1 = xs[xi + 1]
                var t00 = grid[yi][xi]
                var t10 = grid[yi][xi + 1]
                var t11 = grid[yi + 1][xi + 1]
                var t01 = grid[yi + 1][xi]
                var s00 = [x0, y0]
                var s10 = [x1, y0]
                var s11 = [x1, y1]
                var s01 = [x0, y1]
                drawTriangle(ctx, t00, t10, t11, s00, s10, s11)
                drawTriangle(ctx, t00, t11, t01, s00, s11, s01)
            }
        }
    }

    Image {
        id: snapshotImage
        objectName: "magicLampSnapshot"
        visible: false
        source: magicLampModel.snapshotUrl
        sourceSize: Qt.size(magicLampModel.startWidth, magicLampModel.startHeight)
        asynchronous: false
        cache: false
        smooth: true
        onStatusChanged: {
            if (status === Image.Ready)
                meshCanvas.requestPaint()
        }
        onSourceSizeChanged: meshCanvas.requestPaint()
    }

    Canvas {
        id: meshCanvas
        objectName: "magicLampCanvas"
        anchors.fill: parent
        onPaint: root.paintMesh(getContext("2d"))
        onAvailableChanged: {
            if (available)
                requestPaint()
        }
    }

    onProgressChanged: meshCanvas.requestPaint()
    onReverseChanged: meshCanvas.requestPaint()
    onWidthChanged: meshCanvas.requestPaint()
    onHeightChanged: meshCanvas.requestPaint()
    Component.onCompleted: {
        meshCanvas.requestPaint()
        Qt.callLater(meshCanvas.requestPaint)
    }
}
