// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tolook.h"
#include "core/toiconsizestyle.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"

#include <QApplication>
#include <QMainWindow>
#include <QMenuBar>
#include <QKeyEvent>
#include <QProxyStyle>
#include <QStyleFactory>
#include "core/toicons.h"
#include "core/totoolbarlabels.h"

#include <QAction>
#include <QActionEvent>
#include <QCommonStyle>
#include <QPainter>
#include <QStyleOption>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>

namespace
{
    // The Flow workspace underlines the letters of the menus only while Alt
    // is held, as the desktops that have that habit do
    class AltWatch : public QObject
    {
        public:
            static bool down;
            static void install()
            {
                static AltWatch *watch = nullptr;
                if (!watch)
                    qApp->installEventFilter(watch = new AltWatch);
            }
        protected:
            bool eventFilter(QObject *, QEvent *event) override
            {
                bool now = down;
                if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Alt)
                    now = true;
                else if ((event->type() == QEvent::KeyRelease && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Alt)
                         || event->type() == QEvent::ApplicationDeactivate)
                    now = false;
                if (now != down)
                {
                    down = now;
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMainWindow *main = qobject_cast<QMainWindow*>(top))
                            if (QWidget *bar = main->menuWidget())
                                bar->update();
                }
                return false;
            }
    };
    bool AltWatch::down = false;

    class toIconSizeProxy : public QProxyStyle
    {
        public:
            explicit toIconSizeProxy(const QString &key)
                : QProxyStyle(key)
                , m_extent(toIconSizeStyle::toolbarIconExtent())
                , m_theme(toLook::theme())
            {
                static const Qt::ToolButtonStyle styles[] = { Qt::ToolButtonIconOnly, Qt::ToolButtonTextBesideIcon, Qt::ToolButtonTextUnderIcon };
                m_buttons = styles[qBound(0, toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ToolbarTextInt).toInt(), 2)];
            }

            // Only label frequent actions on a tool's main bar. Keep the
            // original QAction, its menu, checked state and native overflow.
            // The worksheet manages its own shortcut captions.
            static void labelAction(QToolButton *button)
            {
                auto *bar = qobject_cast<QToolBar *>(button->parentWidget());
                if (!bar || !bar->parentWidget() || bar->objectName() == "worksheetToolbar" || !button->defaultAction()
                    || button->toolButtonStyle() != Qt::ToolButtonIconOnly)
                    return;
                // a tool may ask for the words of a button no picture explains, on any of its bars
                const bool asked = button->defaultAction()->property("barLabel").toBool();
                if (!asked && !bar->parentWidget()->inherits("toToolWidget"))
                    return;
                // the workspace may have drawn its own mark already: the action then says which picture it was
                QString icon = toIcons::name(button->defaultAction()->icon());
                if (icon.isEmpty())
                    icon = button->defaultAction()->property("flowBarIcon").toString();
                // in the debugger, going on, halting and ending a run are named as the steps are
                const bool run = bar->parentWidget()->inherits("toDebugger")
                                 && (icon == "executeall" || icon == "pause" || icon == "stop");
                if (!run && !asked && icon != "refresh" && icon != "execute" && icon != "filter" && icon != "compile"
                    && icon != "todebug" && icon != "stepinto" && icon != "stepover" && icon != "returnfrom")
                    return;
                button->setProperty("flowLabel", true);
                button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            }

            void unpolish(QWidget *widget) override
            {
                if (m_theme == toLook::Theme::Flow && widget->property("flowLabel").toBool())
                    if (auto *button = qobject_cast<QToolButton *>(widget))
                    {
                        button->setProperty("flowLabel", QVariant());
                        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
                    }
                QProxyStyle::unpolish(widget);
            }
            using QProxyStyle::unpolish;

            // Every toolbar, whoever made it, shows its buttons as the
            // preference says; a new style object polishes them all again.
            void polish(QWidget *widget) override
            {
                QProxyStyle::polish(widget);
                // Breeze dresses the menu bar and the toolbars in the header colors of
                // the desktop's scheme: under TOra's own Light or Dark they take TOra's
                // (dark text on the dark bar made the menu bar unreadable)
                if (toLook::appearance() != toLook::Appearance::System && (qobject_cast<QMenuBar*>(widget) || qobject_cast<QToolBar*>(widget))
                        && baseStyle()->name().compare(QLatin1String("breeze"), Qt::CaseInsensitive) == 0)
                    widget->setPalette(QPalette());
                if (m_theme == toLook::Theme::Flow)
                    if (auto *button = qobject_cast<QToolButton *>(widget))
                        labelAction(button);
                if (m_theme == toLook::Theme::Flow && qobject_cast<QMainWindow*>(widget))
                    widget->installEventFilter(this);
                if (QToolBar *toolbar = qobject_cast<QToolBar*>(widget))
                {
                    if (toolbar->toolButtonStyle() != m_buttons)
                        toolbar->setToolButtonStyle(m_buttons);
                    // The words of a button are one or two; the sentence an
                    // action was made with stays its tooltip.
                    for (QAction *action : toolbar->actions())
                        shorten(action);
                    toolbar->removeEventFilter(this);
                    toolbar->installEventFilter(this);
                }
            }
            using QProxyStyle::polish;

            bool eventFilter(QObject *watched, QEvent *event) override
            {
                // Recompute the shell colors after a desktop switch. A sheet
                // change can itself send palette events, so defer repolishing.
                if (event->type() == QEvent::ApplicationPaletteChange && m_theme == toLook::Theme::Flow
                        && qobject_cast<QMainWindow*>(watched))
                    QMetaObject::invokeMethod(this, &toLook::apply, Qt::QueuedConnection);
                if (event->type() == QEvent::ActionAdded && qobject_cast<QToolBar*>(watched))
                    shorten(static_cast<QActionEvent*>(event)->action());
                return QProxyStyle::eventFilter(watched, event);
            }

            bool windows11() const
            {
                return baseStyle() && baseStyle()->name().compare(QLatin1String("windows11"), Qt::CaseInsensitive) == 0;
            }

            int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
            {
                if (metric == PM_ToolBarIconSize)
                    return m_extent;
                // The tab bars of docked windows, which belong to the main window
                // (or to a floating group of docks); other tab bars keep their size
                if (metric == PM_TabBarIconSize && qobject_cast<const QTabBar*>(widget) && widget->parentWidget()
                        && (qobject_cast<const QMainWindow*>(widget->parentWidget())
                            || widget->parentWidget()->inherits("QDockWidgetGroupWindow")))
                    return m_extent;
                // Tabs are as wide as their text, with the same room on every side
                switch (metric)
                {
                    case PM_TabBarTabHSpace:
                        return m_theme == toLook::Theme::System ? 22 : 26;
                    case PM_TabBarTabVSpace:
                        return m_theme == toLook::Theme::System ? 10 : 13;
                    case PM_TabBarTabShiftHorizontal:
                    case PM_TabBarTabShiftVertical:
                    case PM_TabBarTabOverlap:
                    case PM_TabBarBaseOverlap:
                    case PM_TabBarBaseHeight:
                        return 0;
                    case PM_MenuBarItemSpacing:
                        if (windows11())
                            return 0;   // the room is in the items themselves (sizeFromContents)
                        break;
                    default:
                        break;
                }
                return QProxyStyle::pixelMetric(metric, option, widget);
            }

            // Use a highlight line for the active tab and scroll arrows to keep
            // labels intact.
            QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override
            {
                if (type == CT_TabBarTab)
                    return size;   // QTabBar has added the room of the metrics above; the style adds no least width
                // The Windows 11 style leaves a wide gap around every word of
                // the menu bar; TOra's are as close as in Toad and the other
                // styles: the text with 8 pixels on either side.
                if (type == CT_MenuBarItem && windows11())
                    return QSize(size.width() + 16, QProxyStyle::sizeFromContents(type, option, size, widget).height());
                // a list's cell with the room the workspace's rule keeps at its right:
                // the rule's padding is not counted when a column is fitted to what it holds
                if (type == CT_ItemViewItem && m_theme == toLook::Theme::Flow && widget && widget->inherits("QTreeView"))
                {
                    QSize fitted = QProxyStyle::sizeFromContents(type, option, size, widget);
                    fitted.rwidth() += 12;
                    return fitted;
                }
                return QProxyStyle::sizeFromContents(type, option, size, widget);
            }

            // The marks of a message window, drawn here in the workspace
            // look: a system's own may be dark on its dark ground.
            QIcon standardIcon(StandardPixmap which, const QStyleOption *option, const QWidget *widget) const override
            {
                if (m_theme != toLook::Theme::Flow
                        || (which != SP_MessageBoxQuestion && which != SP_MessageBoxInformation
                            && which != SP_MessageBoxWarning && which != SP_MessageBoxCritical))
                    return QProxyStyle::standardIcon(which, option, widget);
                const QColor ground = which == SP_MessageBoxWarning ? QColor(0xd9, 0x8a, 0x00)
                                      : which == SP_MessageBoxCritical ? QColor(0xd6, 0x45, 0x45) : QColor(0x2f, 0x8f, 0x9d);
                const QString letter = which == SP_MessageBoxQuestion ? QStringLiteral("?")
                                       : which == SP_MessageBoxInformation ? QStringLiteral("i") : QStringLiteral("!");
                QIcon icon;
                for (int side : { 32, 48, 64, 96, 128 })
                {
                    QPixmap picture(side, side);
                    picture.fill(Qt::transparent);
                    QPainter painter(&picture);
                    painter.setRenderHint(QPainter::Antialiasing);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(ground);
                    painter.drawEllipse(QRectF(side * 0.06, side * 0.06, side * 0.88, side * 0.88));
                    QFont font = painter.font();
                    font.setBold(true);
                    font.setPixelSize(int(side * 0.6));
                    painter.setFont(font);
                    painter.setPen(Qt::white);
                    painter.drawText(QRect(0, 0, side, side), Qt::AlignCenter, letter);
                    painter.end();
                    icon.addPixmap(picture);
                }
                return icon;
            }

            int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *data) const override
            {
                if (hint == SH_TabBar_ElideMode)
                    return Qt::ElideNone;
                if (hint == SH_TabBar_PreferNoArrows)
                    return 0;
                if (hint == SH_TabBar_Alignment)
                    return Qt::AlignLeft;
#ifdef Q_OS_MACOS
                // macOS has no Alt-key letters: none is underlined, on tabs, labels or buttons
                if (hint == SH_UnderlineShortcut)
                    return 0;
#endif
                if (hint == SH_UnderlineShortcut && toLook::theme() == toLook::Theme::Flow && qobject_cast<const QMenuBar*>(widget))
                    return AltWatch::down ? 1 : 0;
                return QProxyStyle::styleHint(hint, option, widget, data);
            }

            void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
            {
                if (element == CE_DockWidgetTitle && widget && baseStyle()->name() == QLatin1String("macos"))
                {
                    if (const auto *dock = qstyleoption_cast<const QStyleOptionDockWidget*>(option))
                    {
                        // Qt lays out dock titles with the widget font but Aqua paints
                        // them with a smaller title font, which is hard to read when rotated.
                        QStyleOptionDockWidget title(*dock);
                        painter->save();
                        painter->setFont(widget->font());
                        title.fontMetrics = painter->fontMetrics();
                        QProxyStyle::drawControl(element, &title, painter, widget);
                        painter->restore();
                        return;
                    }
                }
                const QStyleOptionTab *tab = qstyleoption_cast<const QStyleOptionTab*>(option);
                if (element == CE_TabBarTabShape && tab)
                {
                    const bool chosen = tab->state & State_Selected;
                    QColor accent = tab->palette.color(QPalette::Active, QPalette::Highlight);
                    if (m_theme == toLook::Theme::Flow)
                        accent = tab->palette.color(QPalette::Window).lightness() < 128 ? QColor(0xff, 0xb5, 0x36) : QColor(0xae, 0x59, 0x00);
                    if (!chosen && (tab->state & State_MouseOver) && (tab->state & State_Enabled))
                    {
                        QColor hover = accent;
                        hover.setAlpha(28);
                        painter->fillRect(tab->rect, hover);
                    }
                    if (chosen)
                        painter->fillRect(pageSide(tab->rect, tab->shape, MarkWidth), accent);
                    return;
                }
                if (element == CE_TabBarTabLabel && tab && !(tab->state & State_Selected))
                {
                    // the tabs that are not chosen step back
                    QStyleOptionTab quiet(*tab);
                    const QColor text = tab->palette.color(QPalette::WindowText), back = tab->palette.color(QPalette::Window);
                    const QColor between((text.red() * 7 + back.red() * 3) / 10, (text.green() * 7 + back.green() * 3) / 10,
                                         (text.blue() * 7 + back.blue() * 3) / 10);
                    quiet.palette.setColor(QPalette::WindowText, between);
                    quiet.palette.setColor(QPalette::ButtonText, between);
                    tabLabel(&quiet, painter, widget);
                    return;
                }
                if (element == CE_TabBarTabLabel && tab && (tab->state & State_Selected)
                        && !tab->documentMode && baseStyle()->name() == QLatin1String("macos"))
                {
                    // Aqua draws active selected labels in white for its filled tabs.
                    // TOra's underline leaves the label on the normal window background.
                    QStyleOptionTab flat(*tab);
                    flat.state &= ~State_Active;
                    tabLabel(&flat, painter, widget);
                    return;
                }
                if (element == CE_TabBarTabLabel && tab)
                {
                    tabLabel(tab, painter, widget);
                    return;
                }
                QProxyStyle::drawControl(element, option, painter, widget);
            }

            // macOS's style lays a label out for its own rounded tabs, in less
            // room than TOra's flat ones give, and cut the title at both ends:
            // there the label is laid out over the whole tab
            void tabLabel(const QStyleOptionTab *tab, QPainter *painter, const QWidget *widget) const
            {
                if (baseStyle()->name() != QLatin1String("macos") || m_theme == toLook::Theme::Flow)
                {
                    QProxyStyle::drawControl(CE_TabBarTabLabel, tab, painter, widget);
                    return;
                }
                static QCommonStyle *const plain = []() { auto *style = new QCommonStyle; style->setParent(qApp); return style; }();
                plain->drawControl(CE_TabBarTabLabel, tab, painter, widget);
            }

            void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
            {
                // Retain the platform's check, mixed and radio markers. A
                // quiet rim makes an unchecked control visible on dark panels.
                if (m_theme == toLook::Theme::Flow && (element == PE_IndicatorCheckBox || element == PE_IndicatorRadioButton)
                    && option->palette.color(QPalette::Window).lightness() < 128)
                {
                    QProxyStyle::drawPrimitive(element, option, painter, widget);
                    painter->save();
                    painter->setRenderHint(QPainter::Antialiasing);
                    const bool active = option->state & (State_MouseOver | State_HasFocus);
                    const QRectF rim = QRectF(option->rect).adjusted(.5, .5, -.5, -.5);
                    painter->setPen(active ? QColor(88, 230, 204)
                                    : option->state & State_Enabled ? QColor(126, 151, 180) : QColor(68, 84, 102));
                    painter->setBrush(Qt::NoBrush);
                    if (element == PE_IndicatorCheckBox)
                        painter->drawRoundedRect(rim, 2, 2);
                    else
                        painter->drawEllipse(rim);
                    painter->restore();
                    return;
                }
                // One thin line between the tabs and their page, no frame round the page
                if (element == PE_FrameTabBarBase)
                {
                    if (const QStyleOptionTabBarBase *base = qstyleoption_cast<const QStyleOptionTabBarBase*>(option))
                        painter->fillRect(pageSide(base->rect, base->shape, 1), base->palette.color(QPalette::Mid));
                    return;
                }
                if (element == PE_FrameTabWidget)
                {
                    if (const QStyleOptionTabWidgetFrame *frame = qstyleoption_cast<const QStyleOptionTabWidgetFrame*>(option))
                    {
                        // the line is on the side of the page where the tabs are
                        QRect line = frame->rect;
                        switch (frame->shape)
                        {
                            case QTabBar::RoundedSouth: case QTabBar::TriangularSouth: line.setTop(line.bottom()); break;
                            case QTabBar::RoundedWest:  case QTabBar::TriangularWest:  line.setRight(line.left()); break;
                            case QTabBar::RoundedEast:  case QTabBar::TriangularEast:  line.setLeft(line.right()); break;
                            default:                                                   line.setBottom(line.top()); break;
                        }
                        painter->fillRect(line, frame->palette.color(QPalette::Mid));
                    }
                    return;
                }
                if (element == PE_FrameFocusRect && qobject_cast<const QTabBar*>(widget))
                    return;
                if (element == PE_IndicatorTabClose && (option->state & State_Selected)
                        && baseStyle()->name() == QLatin1String("macos"))
                {
                    // the close button's bar: under a style sheet Qt passes the bar itself
                    const QTabBar *bar = widget ? qobject_cast<const QTabBar*>(widget) : nullptr;
                    if (!bar && widget)
                        bar = qobject_cast<const QTabBar*>(widget->parentWidget());
                    if (bar && !bar->documentMode()
                            && bar->palette().color(QPalette::Window).lightness() > 127)
                    {
                        // Use Aqua's dark cross on a light, unfilled tab.
                        QStyleOption flat(*option);
                        flat.state &= ~State_Selected;
                        QProxyStyle::drawPrimitive(element, &flat, painter, widget);
                        return;
                    }
                }
                QProxyStyle::drawPrimitive(element, option, painter, widget);
            }

        private:
            static constexpr int MarkWidth = 2;

            /** The strip of the rectangle that lies toward the page of the tabs */
            static QRect pageSide(QRect rect, QTabBar::Shape shape, int width)
            {
                switch (shape)
                {
                    case QTabBar::RoundedSouth: case QTabBar::TriangularSouth: rect.setBottom(rect.top() + width - 1); break;
                    case QTabBar::RoundedWest:  case QTabBar::TriangularWest:  rect.setLeft(rect.right() - width + 1); break;
                    case QTabBar::RoundedEast:  case QTabBar::TriangularEast:  rect.setRight(rect.left() + width - 1); break;
                    default:                                                   rect.setTop(rect.bottom() - width + 1); break;
                }
                return rect;
            }

            static void shorten(QAction *action)
            {
                if (!action || action->isSeparator())
                    return;
                const QString tip = action->toolTip();   // made from the text unless set
                const QString words = toToolbarLabels::shown(action->iconText(), toIcons::name(action->icon()));
                if (words != action->iconText())
                {
                    action->setIconText(words);
                    action->setToolTip(tip);
                }
            }

            const int m_extent;
            const toLook::Theme m_theme;
            Qt::ToolButtonStyle m_buttons;
    };
}

int toIconSizeStyle::toolbarIconExtent()
{
    // (the Modern theme's medium is 20: one size for every toolbar, with room around it)
    static const int extents[] = { 16, 24, 32 }, modern[] = { 16, 20, 32 };
    const int index = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ToolbarIconSizeInt).toInt();
    return (toLook::theme() == toLook::Theme::System ? extents : modern)[qBound(0, index, 2)];
}

static QString InUse;

QString toIconSizeStyle::styleInUse()
{
    return InUse;
}

bool toIconSizeStyle::setStyle(const QString &name)
{
    QString key = name;
    // the Modern theme names the style where the system has one made for it
    if (toLook::modern() && !toLook::modernStyle().isEmpty())
        key = toLook::modernStyle();
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    // The workspace has colors of its own, light or dark whatever the system
    // is. The styles of Windows and macOS draw lists, scroll bars and boxes
    // in the system's colors and pass over the palette; Fusion draws with
    // the palette it is given.
    if (toLook::theme() == toLook::Theme::Flow)
        key = QStringLiteral("Fusion");
#endif
    if (key.isEmpty())
    {
        const QStyle *current = QApplication::style();
        if (const QProxyStyle *proxy = qobject_cast<const QProxyStyle*>(current))
            current = proxy->baseStyle();
        key = current->name();
    }
    // KDE's Union style draws from a theme of its own and passes over the
    // palette as well: it goes only with the system's own colors
    if (key.contains(QLatin1String("union"), Qt::CaseInsensitive)
        && (toLook::theme() == toLook::Theme::Flow || toLook::appearance() != toLook::Appearance::System))
        key = QStringLiteral("Fusion");
    if (!QStyleFactory::keys().contains(key, Qt::CaseInsensitive))
        return false;

    // A new style object, so that every widget is told the style changed and
    // toolbars take the new icon size
    InUse = key;
    QApplication::setStyle(new toIconSizeProxy(key));
    AltWatch::install();
    return true;
}
