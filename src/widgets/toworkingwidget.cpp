
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "widgets/toworkingwidget.h"
#include "core/toicons.h"
#include "core/tolook.h"
#include <QApplication>
#include <QSet>
#include "core/tologger.h"

#include <QPushButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QtCore/QEvent>
#include <QtCore/QTimer>


namespace
{
    // Before there is a model, the waiting widget covers the whole result
    // viewport. Color that surface as well as its delayed status banner.
    class WorkingLook final : public QObject
    {
    public:
        WorkingLook(QWidget *cover, QWidget *banner)
            : QObject(cover), m_cover(cover), m_banner(banner),
              m_original(cover->palette()), m_originalBanner(banner->palette())
        {
            cover->installEventFilter(this);
            // its own palette keeps the application's change from reaching
            // it: one watcher of the application tells every cover
            static QObject *const watcher = []()
            {
                struct Watcher : QObject
                {
                    bool eventFilter(QObject *watched, QEvent *event) override
                    {
                        if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange)
                            for (WorkingLook *look : std::as_const(all()))
                                QMetaObject::invokeMethod(look, &WorkingLook::apply, Qt::QueuedConnection);
                        return false;
                    }
                };
                Watcher *one = new Watcher;
                one->setParent(qApp);
                qApp->installEventFilter(one);
                return one;
            }();
            Q_UNUSED(watcher);
            all().insert(this);
            apply();
        }

    private:
        ~WorkingLook() override
        {
            all().remove(this);
        }

        static QSet<WorkingLook*> &all()
        {
            static QSet<WorkingLook*> looks;
            return looks;
        }

        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
                QMetaObject::invokeMethod(this, &WorkingLook::apply, Qt::QueuedConnection);
            return false;
        }

        void apply()
        {
            const bool flow = toLook::theme() == toLook::Theme::Flow;
            const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
            if (flow == m_flow && dark == m_dark)
                return;
            m_flow = flow;
            m_dark = dark;
            QPalette cover = m_original, banner = m_originalBanner;
            if (flow)
            {
                cover = QApplication::palette();
                cover.setColor(QPalette::Window, QColor(dark ? "#091523" : "#ffffff"));
                cover.setColor(QPalette::Base, cover.color(QPalette::Window));
                banner = cover;
                banner.setColor(QPalette::Window, QColor(dark ? "#182b40" : "#e6f0f8"));
                banner.setColor(QPalette::WindowText, QColor(dark ? "#ffbd59" : "#945000"));
            }
            else if (dark)
            {
                // the other looks in Dark: upstream's white cover and yellow banner stood out of the dark grid
                cover = QApplication::palette();
                cover.setColor(QPalette::Window, cover.color(QPalette::Base));
                banner = QApplication::palette();
                banner.setColor(QPalette::Window, banner.color(QPalette::AlternateBase));
            }
            m_cover->setPalette(cover);
            m_banner->setPalette(banner);
        }

        QWidget *m_cover, *m_banner;
        const QPalette m_original, m_originalBanner;
        bool m_flow = false, m_dark = false;
    };
}

toWorkingWidget::toWorkingWidget(QWidget * parent)
    : QWidget(parent)
{
    CurrentType = Interactive;

    setAutoFillBackground(true);
    setPalette(QPalette(Qt::white));

    HWorking = new QWidget(this);
    HWorking->setAutoFillBackground(true);
    HWorking->setPalette(QPalette(QColor(241, 241, 169)));
    new WorkingLook(this, HWorking);

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);

    QHBoxLayout *hbox = new QHBoxLayout;

    WorkingLabel = new QLabel(tr("Waiting..."), HWorking);
    WorkingLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    hbox->addWidget(WorkingLabel);

    WorkingStop = new QPushButton(toIcons::icon("stop"), tr("Stop"), HWorking);
    WorkingStop->setAutoFillBackground(true);
    WorkingStop->setBackgroundRole(QPalette::Window);
    WorkingStop->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);
    WorkingStop->setEnabled(false);

    connect(WorkingStop, &QAbstractButton::clicked, this, &toWorkingWidget::stopWorking);

    hbox->addWidget(WorkingStop);

    HWorking->setLayout(hbox);

    vbox->addWidget(HWorking);
    vbox->addStretch(0);

    setLayout(vbox);
    hide();
}

void toWorkingWidget::show()
{
    if (CurrentType == Interactive)
        HWorking->hide();
    QWidget::show();
}

void toWorkingWidget::forceShow()
{
    HWorking->show();
}

void toWorkingWidget::stopWorking()
{
    emit stop();
}

void toWorkingWidget::setText(const QString & text)
{
    WorkingLabel->setText(text);
    WorkingStop->setEnabled(true);
}

void toWorkingWidget::setType(WorkingWidgetType type)
{
    CurrentType = type;
    bool e = (type == Interactive);
    WorkingStop->setEnabled(e);
    WorkingStop->setVisible(e);
    WorkingStop->blockSignals(!e);
}

toWorkingWidgetNew::toWorkingWidgetNew(QWidget * parent)
    : QWidget(parent)
{
    CurrentType = Interactive;

    setAutoFillBackground(true);
    setPalette(QPalette(Qt::white));

    HWorking = new QWidget(this);
    HWorking->setAutoFillBackground(true);
    HWorking->setPalette(QPalette(QColor(241, 241, 169)));
    new WorkingLook(this, HWorking);

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);

    QHBoxLayout *hbox = new QHBoxLayout;

    WorkingLabel = new QLabel(tr("Waiting..."), HWorking);
    WorkingLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    hbox->addWidget(WorkingLabel);

    WorkingStop = new QPushButton(toIcons::icon("stop"), tr("Stop"), HWorking);
    WorkingStop->setAutoFillBackground(true);
    WorkingStop->setBackgroundRole(QPalette::Window);
    WorkingStop->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);
    WorkingStop->setEnabled(CurrentType == Interactive);

    connect(WorkingStop, &QAbstractButton::clicked, this, &toWorkingWidgetNew::stopWorking);

    hbox->addWidget(WorkingStop);

    HWorking->setLayout(hbox);

    vbox->addWidget(HWorking);
    vbox->addStretch(0);

    setLayout(vbox);
    hide();

}

void toWorkingWidgetNew::show()
{
    if (CurrentType == Interactive)
        HWorking->hide();
    QWidget::show();
}

void toWorkingWidgetNew::forceShow()
{
    HWorking->show();
}

void toWorkingWidgetNew::stopWorking()
{
    emit stop();
}

void toWorkingWidgetNew::setText(const QString & text)
{
    WorkingLabel->setText(text);
    WorkingStop->setEnabled(true);
}

void toWorkingWidgetNew::setType(WorkingWidgetType type)
{
    CurrentType = type;
    bool e = (type == Interactive);
    WorkingStop->setEnabled(e);
    WorkingStop->setVisible(e);
    WorkingStop->blockSignals(!e);
}

bool toWorkingWidgetNew::eventFilter(QObject *obj, QEvent *event)
{
    auto type = event->type();
    switch (event->type())
    {
        case QEvent::Paint:
            setGeometry(parentWidget()->frameGeometry());
            show();
            TLOG(4, toDecorator, __HERE__) << "Paint" << std::endl;
            return true;
        case QEvent::Resize:
        case QEvent::Move:
            setGeometry(parentWidget()->frameGeometry());
            repaint();
            event->ignore();
            TLOG(4, toDecorator, __HERE__) << "Resize/Move" << std::endl;
            return true;
        default:
            // standard event processing
            return QWidget::eventFilter(obj, event);
    }
}

void toWorkingWidgetNew::display()
{
    parentWidget()->installEventFilter(this);
    QTimer::singleShot(300, this, &toWorkingWidgetNew::forceShow);
    TLOG(4, toDecorator, __HERE__) << "display" << std::endl;
}

void toWorkingWidgetNew::undisplay()
{
    parentWidget()->removeEventFilter(this);
    if (isVisible())
    {
        hide();
        parentWidget()->repaint();
        TLOG(4, toDecorator, __HERE__) << "undisplay(1)" << std::endl;
    }
    TLOG(4, toDecorator, __HERE__) << "undisplay(2)" << std::endl;
}
