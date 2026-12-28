#include "QmlDockPreview.h"

#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QQuickView>

#include <algorithm>

namespace {

const QUrl kDockPreviewUrl(
    QStringLiteral("qrc:/qt/qml/DNote/Ui/Overlays/DockPreview.qml"));
constexpr int kPreviewMaxTextLength = 400;

QColor mixColor(const QColor &from, const QColor &to, qreal factor)
{
    const qreal clamped = std::clamp(factor, 0.0, 1.0);
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * clamped,
                            from.greenF() + (to.greenF() - from.greenF()) * clamped,
                            from.blueF() + (to.blueF() - from.blueF()) * clamped,
                            from.alphaF() + (to.alphaF() - from.alphaF()) * clamped);
}

QString normalizePreview(const QString &preview)
{
    QString normalized = preview.simplified();
    if (normalized.size() > kPreviewMaxTextLength) {
        int cut = kPreviewMaxTextLength;
        // Do not split a UTF-16 surrogate pair at the truncation point.
        if (cut > 0 && normalized.at(cut - 1).isHighSurrogate())
            --cut;
        normalized = normalized.left(cut) + QStringLiteral("…");
    }
    return normalized;
}

} // namespace

QmlDockPreview::QmlDockPreview(QObject *parent)
    : QObject(parent)
    , m_overlay(true, false)
    , m_paper(QColor(QStringLiteral("#FFF3C4")))
{
    setObjectName(QStringLiteral("dockPreview"));
    m_overlay.load(kDockPreviewUrl, QStringLiteral("dockPreview"), QStringLiteral("dockPreviewModel"),
                   this);
    m_overlay.view()->setMinimumSize(QSize(Width, Height));
    m_overlay.view()->setMaximumSize(QSize(Width, Height));
    m_overlay.setSize(Width, Height);

    m_animation = new QPropertyAnimation(this, QByteArrayLiteral("progress"), this);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QPropertyAnimation::finished, this, &QmlDockPreview::finishAnimation);
}

QmlDockPreview::~QmlDockPreview()
{
    if (m_animation)
        m_animation->stop();
    m_overlay.clear();
}

void QmlDockPreview::setProgress(qreal progress)
{
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    if (qFuzzyCompare(m_progress + 1.0, clamped + 1.0))
        return;
    m_progress = clamped;
    emit progressChanged();
}

void QmlDockPreview::setContent(const QString &preview, const QColor &paper, DockEdge edge)
{
    const QString normalized = normalizePreview(preview);
    const QColor resolvedPaper = paper.isValid()
        ? paper
        : QColor(QStringLiteral("#FFF3C4"));
    const bool changed = m_text != normalized || m_paper != resolvedPaper || m_edge != edge;
    m_text = normalized;
    m_paper = resolvedPaper;
    m_edge = edge;
    if (changed)
        emit contentChanged();
}

QString QmlDockPreview::previewText() const
{
    return m_text.isEmpty() ? QStringLiteral("空白便签") : m_text;
}

QColor QmlDockPreview::cardColor() const
{
    return mixColor(m_paper, QColor(QStringLiteral("#FBFBFD")), 0.64);
}

void QmlDockPreview::animateIn()
{
    if (!m_overlay.isVisible()) {
        setProgress(0.0);
        m_overlay.show();
        m_overlay.raise();
        emit shown();
    }
    if (m_progress >= 1.0)
        return;
    m_animation->stop();
    m_hideOnFinish = false;
    m_animation->setDuration(qMax(0, m_revealDuration));
    m_animation->setStartValue(m_progress);
    m_animation->setEndValue(1.0);
    m_animation->start();
}

void QmlDockPreview::animateOut()
{
    if (!m_overlay.isVisible())
        return;
    m_animation->stop();
    m_hideOnFinish = true;
    m_animation->setDuration(qMax(0, m_hideDuration));
    m_animation->setStartValue(m_progress);
    m_animation->setEndValue(0.0);
    m_animation->start();
}

void QmlDockPreview::hideImmediately()
{
    m_animation->stop();
    m_hideOnFinish = false;
    const bool wasVisible = m_overlay.isVisible();
    const bool progressWasVisible = m_progress != 0.0;
    m_progress = 0.0;
    m_overlay.hide();
    if (progressWasVisible)
        emit progressChanged();
    if (wasVisible)
        emit hidden();
}

void QmlDockPreview::finishAnimation()
{
    if (!m_hideOnFinish)
        return;
    m_hideOnFinish = false;
    m_overlay.hide();
    emit hidden();
}

void QmlDockPreview::show()
{
    if (!m_overlay.isVisible()) {
        m_overlay.show();
        m_overlay.raise();
        emit shown();
    }
}

void QmlDockPreview::hide()
{
    hideImmediately();
}

void QmlDockPreview::raise()
{
    m_overlay.raise();
}

bool QmlDockPreview::isVisible() const
{
    return m_overlay.isVisible();
}

void QmlDockPreview::setGeometry(const QRect &rect)
{
    m_overlay.setGeometry(rect);
}

QRect QmlDockPreview::geometry() const
{
    return m_overlay.geometry();
}

void QmlDockPreview::setRevealDuration(int milliseconds)
{
    m_revealDuration = qMax(0, milliseconds);
}

void QmlDockPreview::setHideDuration(int milliseconds)
{
    m_hideDuration = qMax(0, milliseconds);
}
