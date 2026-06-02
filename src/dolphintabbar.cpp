/*
 * SPDX-FileCopyrightText: 2014 Emmanuel Pescosta <emmanuelpescosta099@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dolphintabbar.h"
#include "dolphin_generalsettings.h"
#include <KLocalizedString>

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPointingDevice>
#include <QResizeEvent>
#include <QStyleOptionTab>
#include <QTimer>
#include <QToolButton>

class PreventFocusWhileHidden : public QObject
{
public:
    PreventFocusWhileHidden(QObject *parent)
        : QObject(parent){};

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        switch (ev->type()) {
        case QEvent::Hide:
            static_cast<QWidget *>(obj)->setFocusPolicy(Qt::NoFocus);
            return false;
        case QEvent::Show:
            static_cast<QWidget *>(obj)->setFocusPolicy(Qt::TabFocus);
            return false;
        default:
            return false;
        }
    };
};

/**
 * Notices the Escape key that cancels a drag. QDrag::exec() returns the same for a cancelled drag as
 * for a drop that nothing accepts.
 */
class EscapeWatcher : public QObject {
public:
    bool wasEscapePressed() const
    {
        return m_wasEscapePressed;
    }

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override
    {
        if (ev->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(ev)->key() == Qt::Key_Escape) {
            m_wasEscapePressed = true;
        }
        return QObject::eventFilter(obj, ev);
    }

private:
    bool m_wasEscapePressed = false;
};

DolphinTabBar::DolphinTabBar(QWidget *parent)
    : QTabBar(parent)
    , m_autoActivationIndex(-1)
{
    setAcceptDrops(true);
    setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    setMovable(true);
    setTabsClosable(true);

    setFocusPolicy(Qt::NoFocus);
    installEventFilter(new PreventFocusWhileHidden(this));

    m_autoActivationTimer = new QTimer(this);
    m_autoActivationTimer->setSingleShot(true);
    m_autoActivationTimer->setInterval(800);
    connect(m_autoActivationTimer, &QTimer::timeout, this, &DolphinTabBar::slotAutoActivationTimeout);
    connect(GeneralSettings::self(), &GeneralSettings::tabBarChanged, this, &DolphinTabBar::slotTabBarChanged);

    QTimer::singleShot(0, this, &DolphinTabBar::slotTabBarChanged);
}

QSize DolphinTabBar::tabSizeHint(int index) const
{
    if (GeneralSettings::tabStyle() == GeneralSettings::EnumTabStyle::FixedSize) {
        QSize defaultSize = QTabBar::tabSizeHint(index);
        defaultSize.setWidth(225);
        return defaultSize;
    } else if (GeneralSettings::tabStyle() == GeneralSettings::EnumTabStyle::FullWidth && count() > 0) {
        QSize defaultSize = QTabBar::tabSizeHint(index);
        // The button is as wide as the tabs are high, see updateNewTabButtonGeometry().
        const int buttonSpace = m_newTabButton ? defaultSize.height() : 0;
        defaultSize.setWidth(qMax(25, (width() - buttonSpace) / count()));
        return defaultSize;
    }
    return QTabBar::tabSizeHint(index);
}

QSize DolphinTabBar::minimumSizeHint() const
{
    QSize s = QTabBar::minimumSizeHint();

    if (GeneralSettings::tabStyle() == GeneralSettings::EnumTabStyle::FullWidth) {
        s.setWidth(0); // allow shrinking
    }

    return s;
}

void DolphinTabBar::dragEnterEvent(QDragEnterEvent *event)
{
    const QMimeData *mimeData = event->mimeData();
    const int index = tabAt(event->position().toPoint());

    if (mimeData->hasUrls()) {
        event->acceptProposedAction();
        updateAutoActivationTimer(index);
    }

    QTabBar::dragEnterEvent(event);
}

void DolphinTabBar::dragLeaveEvent(QDragLeaveEvent *event)
{
    updateAutoActivationTimer(-1);

    QTabBar::dragLeaveEvent(event);
}

void DolphinTabBar::dragMoveEvent(QDragMoveEvent *event)
{
    const QMimeData *mimeData = event->mimeData();
    const int index = tabAt(event->position().toPoint());

    if (mimeData->hasUrls()) {
        Q_EMIT tabDragMoveEvent(index, event);
        updateAutoActivationTimer(index);
    }

    QTabBar::dragMoveEvent(event);
}

void DolphinTabBar::dropEvent(QDropEvent *event)
{
    // Disable the auto activation timer
    updateAutoActivationTimer(-1);

    const QMimeData *mimeData = event->mimeData();
    const int index = tabAt(event->position().toPoint());

    if (mimeData->hasUrls()) {
        Q_EMIT tabDropEvent(index, event);
    }

    QTabBar::dropEvent(event);
}

void DolphinTabBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressedTab = tabAt(event->pos());
        m_dragBoundaryX.reset();
        m_clickOffsetInTab = 0;

        if (m_pressedTab >= 0) {
            const int n = pinnedCount();
            if (n > 0 && n < count()) {
                // The edge between the pinned tabs and the others, which are left of them in right-to-left layouts.
                m_dragBoundaryX = layoutDirection() == Qt::RightToLeft ? tabRect(n).right() + 1 : tabRect(n).left();
                m_clickOffsetInTab = static_cast<int>(event->position().x()) - tabRect(m_pressedTab).left();
                m_pressedTabWidth = tabRect(m_pressedTab).width();
            }
        }
    }

    const int index = tabAt(event->pos());
    if (index >= 0 && event->button() == Qt::MiddleButton) {
        m_tabToBeClosedOnMiddleMouseButtonRelease = index;
        return;
    }

    if (m_pressedTab >= 0 && event->button() == Qt::LeftButton && !isPinned(m_pressedTab)) {
        const QRect rect = tabRect(m_pressedTab);
        m_drag.tabIndex = m_pressedTab;
        m_drag.startPosition = event->pos();
        m_drag.offsetInTabX = event->pos().x() - rect.x();
        m_drag.offsetInTabY = event->pos().y() - rect.y();
        m_drag.tabWidth = rect.width();
        m_drag.tabHeight = rect.height() > 0 ? rect.height() : height();
        m_drag.isOngoing = false;
    }

    QTabBar::mousePressEvent(event);
}

void DolphinTabBar::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton) || m_pressedTab < 0 || !m_dragBoundaryX) {
        QTabBar::mouseMoveEvent(event);
        updateTabDetachDrag(event);
        return;
    }

    QPointF pos = event->position();

    // The dragged tab stays on its side of the boundary.
    const bool staysLeftOfBoundary = isPinned(m_pressedTab) != (layoutDirection() == Qt::RightToLeft);
    if (staysLeftOfBoundary) {
        const double maxX = *m_dragBoundaryX - m_pressedTabWidth + m_clickOffsetInTab;
        pos.setX(std::min(pos.x(), maxX));
    } else {
        const double minX = *m_dragBoundaryX + m_clickOffsetInTab;
        pos.setX(std::max(pos.x(), minX));
    }

    QMouseEvent clamped(event->type(),
        pos,
        event->globalPosition(),
        event->button(),
        event->buttons(),
        event->modifiers(),
        static_cast<const QPointingDevice*>(event->device()));
    QTabBar::mouseMoveEvent(&clamped);
    updateTabDetachDrag(event);
}

void DolphinTabBar::updateTabDetachDrag(QMouseEvent* event)
{
    if (!((event->buttons() & Qt::LeftButton) && m_drag.tabIndex >= 0 && count() > 1)) {
        return;
    }

    if (!m_drag.isOngoing) {
        if ((event->pos() - m_drag.startPosition).manhattanLength() >= QApplication::startDragDistance()) {
            m_drag.isOngoing = true;
        }
        return;
    }

    if (count() > 1 && isOutsideUndetachableZone(event->pos())) {
        startTabDrag(event);
    }
}

void DolphinTabBar::startTabDrag(QMouseEvent *event)
{
    const int detachIndex = currentIndex();
    if (detachIndex < 0 || detachIndex >= count()) {
        cancelTabDrag();
        return;
    }

    // Preview tab rendering for drag
    QStyleOptionTab tab;
    initStyleOption(&tab, detachIndex);
    tab.state &= ~QStyle::State_MouseOver;
    tab.position = QStyleOptionTab::OnlyOneTab;
    tab.leftButtonSize = QSize();
    tab.rightButtonSize = QSize();

    QWidget *closeButton = tabButton(detachIndex, QTabBar::RightSide);
    if (!closeButton) {
        closeButton = tabButton(detachIndex, QTabBar::LeftSide);
    }
    if (closeButton) {
        const int width = tab.fontMetrics.horizontalAdvance(tab.text) + closeButton->width();
        tab.text = tab.fontMetrics.elidedText(tabText(detachIndex), Qt::ElideRight, width);
    }

    const qreal dpr = qMax(qreal(1.0), devicePixelRatioF());
    QPixmap tabPixmap(tab.rect.size() * dpr);
    tabPixmap.setDevicePixelRatio(dpr);
    tabPixmap.fill(Qt::transparent);
    tab.rect = QRect(QPoint(0, 0), tab.rect.size());

    QPainter tabPainter(&tabPixmap);
    style()->drawControl(QStyle::CE_TabBarTab, &tab, &tabPainter, this);
    tabPainter.end();

    // Reset QTabBar internal move state before QDrag takes over
    QMouseEvent releaseEvent(QEvent::MouseButtonRelease, event->position(), event->globalPosition(), Qt::LeftButton, Qt::NoButton, event->modifiers());
    QTabBar::mouseReleaseEvent(&releaseEvent);

    QDrag *drag = new QDrag(this);
    drag->setMimeData(new QMimeData());

    const int tabW = tabPixmap.width() / dpr;
    const int tabH = tabPixmap.height() / dpr;

    if (!tabPixmap.isNull()) {
        QPixmap previewPixmap(tabPixmap.size());
        previewPixmap.setDevicePixelRatio(dpr);
        previewPixmap.fill(Qt::transparent);

        QPainter painter(&previewPixmap);
        painter.setOpacity(0.7);
        painter.drawPixmap(0, 0, tabPixmap);
        painter.end();

        drag->setPixmap(previewPixmap);
        const int hotX = std::clamp(m_drag.offsetInTabX, 0, tabW);
        const int hotY = std::clamp(m_drag.offsetInTabY, 0, tabH);
        drag->setHotSpot(QPoint(hotX, hotY));
    }

    // Installed once the drag runs. The drag has a filter of its own that takes the key, and the filter
    // installed last comes first.
    EscapeWatcher escapeWatcher;
    QTimer::singleShot(0, &escapeWatcher, [&escapeWatcher]() {
        qApp->installEventFilter(&escapeWatcher);
    });
    drag->exec(Qt::MoveAction);

    const QPoint releasePos = mapFromGlobal(QCursor::pos());
    const bool shouldDetach = !escapeWatcher.wasEscapePressed() && isOutsideUndetachableZone(releasePos);
    cancelTabDrag();

    if (shouldDetach) {
        Q_EMIT tabDetachRequested(detachIndex);
    }
}

void DolphinTabBar::mouseReleaseEvent(QMouseEvent *event)
{
    m_pressedTab = -1;
    m_dragBoundaryX.reset();
    m_clickOffsetInTab = 0;

    const int index = tabAt(event->pos());
    if (index >= 0 && index == m_tabToBeClosedOnMiddleMouseButtonRelease && event->button() == Qt::MiddleButton) {
        if (!isPinned(index)) {
            Q_EMIT tabCloseRequested(index);
        }
        return;
    }

    if (event->button() == Qt::LeftButton) {
        cancelTabDrag();
    }

    QTabBar::mouseReleaseEvent(event);
}

bool DolphinTabBar::isOutsideUndetachableZone(const QPoint &pos) const
{
    const int tabWidth = m_drag.tabWidth > 0 ? m_drag.tabWidth : 100;
    const int tabHeight = m_drag.tabHeight > 0 ? m_drag.tabHeight : height();

    const QPoint draggedTabCenter(pos.x() - m_drag.offsetInTabX + tabWidth / 2, pos.y() - m_drag.offsetInTabY + tabHeight / 2);
    const QRect safeZone = rect().adjusted(0, -2 * tabHeight, 0, 2 * tabHeight);

    return !safeZone.contains(draggedTabCenter);
}

void DolphinTabBar::cancelTabDrag()
{
    m_drag = {};
}

void DolphinTabBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        int index = tabAt(event->pos());

        if (index < 0) {
            // empty tabbar area case
            index = currentIndex();
        }
        // Double left click on the tabbar opens a new activated tab
        // with the url from the doubleclicked tab or currentTab otherwise.
        Q_EMIT openNewActivatedTab(index);
    }

    QTabBar::mouseDoubleClickEvent(event);
}

void DolphinTabBar::contextMenuEvent(QContextMenuEvent *event)
{
    const int index = tabAt(event->pos());

    if (index >= 0) {
        // Tab context menu
        QMenu menu(this);

        const bool pinned = isPinned(index);
        QAction *newTabAction = menu.addAction(QIcon::fromTheme(QStringLiteral("tab-new")), i18nc("@action:inmenu", "New Tab"));
        QAction *detachTabAction = menu.addAction(QIcon::fromTheme(QStringLiteral("tab-detach")), i18nc("@action:inmenu", "Detach Tab"));
        detachTabAction->setEnabled(!pinned);
        QAction* pinTabAction;
        if (pinned) {
            pinTabAction = menu.addAction(QIcon::fromTheme(QStringLiteral("window-unpin")), i18nc("@action:inmenu", "Unpin Tab"));
        } else {
            pinTabAction = menu.addAction(QIcon::fromTheme(QStringLiteral("window-pin")), i18nc("@action:inmenu", "Pin Tab"));
        }
        menu.addSeparator();
        QAction *renameTabAction = menu.addAction(QIcon::fromTheme(QStringLiteral("edit-rename")), i18nc("@action:inmenu", "Rename Tab"));
        menu.addSeparator();
        QAction *closeOtherTabsAction = menu.addAction(QIcon::fromTheme(QStringLiteral("tab-close-other")), i18nc("@action:inmenu", "Close Other Tabs"));
        QAction *closeTabsToLeftAction = menu.addAction(QIcon::fromTheme(QStringLiteral("go-previous")), i18nc("@action:inmenu", "Close Tabs to the Left"));
        closeTabsToLeftAction->setEnabled(index > pinnedCount());
        QAction *closeTabsToRightAction = menu.addAction(QIcon::fromTheme(QStringLiteral("go-next")), i18nc("@action:inmenu", "Close Tabs to the Right"));
        closeTabsToRightAction->setEnabled(qMax(index + 1, pinnedCount()) < count());
        QAction *closeTabAction = menu.addAction(QIcon::fromTheme(QStringLiteral("tab-close")), i18nc("@action:inmenu", "Close Tab"));
        closeTabAction->setEnabled(!pinned);

        QAction *selectedAction = menu.exec(event->globalPos());
        if (selectedAction == newTabAction) {
            Q_EMIT openNewActivatedTab(index);
        } else if (selectedAction == detachTabAction) {
            Q_EMIT tabDetachRequested(index);
        } else if (selectedAction == pinTabAction) {
            setPinned(index, !pinned);
        } else if (selectedAction == closeOtherTabsAction) {
            for (int i = count() - 1; i >= 0; --i) {
                if (i != index && !isPinned(i))
                    Q_EMIT tabCloseRequested(i);
            }
        } else if (selectedAction == closeTabsToLeftAction) {
            for (int i = index - 1; i >= 0; --i) {
                if (!isPinned(i)) {
                    Q_EMIT tabCloseRequested(i);
                }
            }
        } else if (selectedAction == closeTabsToRightAction) {
            for (int i = count() - 1; i > index; --i) {
                if (!isPinned(i)) {
                    Q_EMIT tabCloseRequested(i);
                }
            }
        } else if (selectedAction == closeTabAction) {
            Q_EMIT tabCloseRequested(index);
        } else if (selectedAction == renameTabAction) {
            bool renamed = false;
            const QString tabNewName = QInputDialog::getText(this, i18nc("@title:window for text input", "Rename Tab"), i18n("New tab name:"), QLineEdit::Normal, tabText(index), &renamed);

            if (renamed) {
                Q_EMIT tabRenamed(index, tabNewName);
            }
        }

        return;
    }

    QTabBar::contextMenuEvent(event);
}

void DolphinTabBar::slotTabBarChanged()
{
    if (GeneralSettings::tabStyle() == GeneralSettings::EnumTabStyle::FixedSize) {
        setExpanding(false);
        setUsesScrollButtons(true);
    } else if (GeneralSettings::tabStyle() == GeneralSettings::EnumTabStyle::FullWidth) {
        // tabSizeHint() shares the width between the tabs. Expanding ones would take the room of the New Tab button.
        setExpanding(false);
        setUsesScrollButtons(false);
    } else {
        setExpanding(false);
        setUsesScrollButtons(true);
    }

    // Switching the close buttons off also removes the pin badges, which take their place.
    QTimer::singleShot(0, this, &DolphinTabBar::updatePinnedTabButtons);

    updateGeometry();
}

void DolphinTabBar::slotAutoActivationTimeout()
{
    if (m_autoActivationIndex >= 0) {
        setCurrentIndex(m_autoActivationIndex);
        updateAutoActivationTimer(-1);
    }
}

void DolphinTabBar::updateAutoActivationTimer(const int index)
{
    if (m_autoActivationIndex != index) {
        m_autoActivationIndex = index;

        if (m_autoActivationIndex < 0) {
            m_autoActivationTimer->stop();
        } else {
            m_autoActivationTimer->start();
        }
    }
}

void DolphinTabBar::setNewTabButtonVisible(bool visible)
{
    if (visible) {
        if (m_newTabButton) {
            return;
        }
        m_newTabButton = new QToolButton(this);
        m_newTabButton->setObjectName(QStringLiteral("AddTabButton"));
        m_newTabButton->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::ListAdd));
        m_newTabButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
        m_newTabButton->setToolTip(i18nc("@info:tooltip", "Open a new tab"));
        m_newTabButton->setAutoRaise(true);
        m_newTabButton->setFocusPolicy(Qt::NoFocus);
        connect(m_newTabButton, &QToolButton::clicked, this, &DolphinTabBar::newTabRequested);
        m_newTabButton->show();
    } else {
        if (!m_newTabButton) {
            return;
        }
        delete m_newTabButton;
        m_newTabButton = nullptr;
    }
    QResizeEvent resizeEv(size(), size());
    QApplication::sendEvent(this, &resizeEv);
}

void DolphinTabBar::resizeEvent(QResizeEvent *event)
{
    QTabBar::resizeEvent(event);
    updateNewTabButtonGeometry();
}

namespace {
const QLatin1String PinnedKey("dolphinPinned");
const QLatin1String CloseButtonKey("dolphinCloseButton");
constexpr char PinBadgeProperty[] = "dolphinPinBadge";
}

bool DolphinTabBar::isPinned(int index) const
{
    if (index < 0 || index >= count()) {
        return false;
    }
    return tabData(index).toMap().value(PinnedKey, false).toBool();
}

int DolphinTabBar::pinnedCount() const
{
    int n = 0;
    for (int i = 0; i < count(); ++i) {
        if (isPinned(i)) {
            ++n;
        }
    }
    return n;
}

void DolphinTabBar::setPinned(int index, bool pinned)
{
    if (index < 0 || index >= count() || isPinned(index) == pinned)
        return;

    const int n = pinnedCount();

    QVariantMap data = tabData(index).toMap();
    data[PinnedKey] = pinned;
    setTabData(index, data);

    int newIndex = index;
    if (pinned) {
        if (index != n) {
            moveTab(index, n);
            newIndex = n;
        }
    } else {
        const int firstNonPinned = n - 1;
        if (index != firstNonPinned) {
            moveTab(index, firstNonPinned);
            newIndex = firstNonPinned;
        }
    }

    updatePinnedTabButtons();
    update();
    Q_EMIT tabPinStateChanged(newIndex, pinned);
}

void DolphinTabBar::tabInserted(int index)
{
    QTabBar::tabInserted(index);
    QTimer::singleShot(0, this, [this]() {
        updateNewTabButtonGeometry();
        updatePinnedTabButtons();
    });
}

void DolphinTabBar::tabRemoved(int index)
{
    QTabBar::tabRemoved(index);
    QTimer::singleShot(0, this, [this]() {
        updateNewTabButtonGeometry();
        updatePinnedTabButtons();
    });
}

void DolphinTabBar::tabLayoutChange()
{
    QTabBar::tabLayoutChange();
    updateNewTabButtonGeometry();
    updatePinnedTabButtons();
}

void DolphinTabBar::updateNewTabButtonGeometry()
{
    if (!m_newTabButton || !isVisible() || count() == 0) {
        return;
    }

    // tabRect() is mirrored in right-to-left layouts, where the last tab is the leftmost one.
    const QRect lastTabRect = tabRect(count() - 1);
    const int btnSize = lastTabRect.height();
    const int x = layoutDirection() == Qt::RightToLeft ? lastTabRect.left() - btnSize : lastTabRect.right() + 1;
    m_newTabButton->setGeometry(x, lastTabRect.top(), btnSize, btnSize);

    // Without free room after the last tab, the button would cover the close button of a tab.
    const auto* scrollLeftButton = findChild<QToolButton*>(QStringLiteral("ScrollLeftButton"));
    const bool tabsAreScrolled = scrollLeftButton && !scrollLeftButton->isHidden();
    m_newTabButton->setVisible(!tabsAreScrolled && x >= 0 && x + btnSize <= width());
    m_newTabButton->raise();
}

void DolphinTabBar::updatePinnedTabButtons()
{
    const auto side = static_cast<QTabBar::ButtonPosition>(style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, this));
    bool closeButtonMissing = false;

    for (int i = 0; i < count(); ++i) {
        const bool pinned = isPinned(i);
        QWidget* button = tabButton(i, side);
        const bool showsPinBadge = button && button->property(PinBadgeProperty).toBool();

        if (pinned && !showsPinBadge) {
            QVariantMap data = tabData(i).toMap();
            if (button) {
                data[CloseButtonKey] = QVariant::fromValue(button);
            }
            setTabData(i, data);

            auto* pinBadge = new QLabel(this);
            pinBadge->setProperty(PinBadgeProperty, true);
            pinBadge->setPixmap(QIcon::fromTheme(QStringLiteral("window-pin")).pixmap(iconSize()));
            pinBadge->setAlignment(Qt::AlignCenter);
            setTabButton(i, side, pinBadge);
        } else if (!pinned && showsPinBadge) {
            QVariantMap data = tabData(i).toMap();
            QWidget* original = data.value(CloseButtonKey).value<QWidget*>();
            data.remove(CloseButtonKey);
            setTabData(i, data);
            // The setting for close buttons can have changed while the tab was pinned.
            if (original && !tabsClosable()) {
                original->deleteLater();
                original = nullptr;
            }
            closeButtonMissing = closeButtonMissing || (!original && tabsClosable());
            setTabButton(i, side, original);
            button->deleteLater();
        }
    }

    if (closeButtonMissing) {
        // Only QTabBar can create its close buttons, and it does so when they are switched on.
        setTabsClosable(false);
        setTabsClosable(true);
    }
}

#include "moc_dolphintabbar.cpp"
