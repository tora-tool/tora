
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

#include "widgets/toabout.h"
#include "core/toupdater.h"
#include "core/toconf.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"
#include "core/toraversion.h"


#include <QtCore/QFile>

#include "core/tomemory.h"

toAbout::toAbout(QWidget* parent, const char* name, bool modal, unsigned tab)
    : QDialog(parent)
{
    if (name)
        setObjectName(name);
    if (modal)
        setWindowModality(Qt::WindowModal);

    setupUi(this);

    // the form's own title was "About ...", shown as is in every build but Debug
    setWindowTitle(tr("About TOra %1").arg(QString::fromLatin1(TORAVERSION)));

    // About Tab
    {
    	QFile f(":/widgets/toabout.html");
    	const bool opened = f.open(QFile::ReadOnly);
    	QString AboutText = opened ? QString::fromUtf8(f.readAll()) : QString();
    	QString buffer = AboutText.arg(QString::fromLatin1(TORAVERSION));
    	textBrowserAbout->setHtml(buffer);
    }

    // License Tab: TOra is under version 3; files written for 4.x are under
    // version 2 or later and the join graph's KGraphViewer code under
    // version 2 only, so both texts are shown
    {
        auto read = [](const QString &name)
        {
            QFile f(name);
            return f.open(QFile::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };
        QString version2 = read(QStringLiteral(":/widgets/gpl-2.0-standalone.html"));
        const qsizetype body = version2.indexOf(QLatin1String("<body>"));
        const qsizetype end = version2.lastIndexOf(QLatin1String("</body>"));
        if (body >= 0 && end > body)
            version2 = version2.mid(body + 6, end - body - 6);
        const QString note = tr("TOra is free software: you can redistribute it and/or modify it under the "
                                "terms of the GNU General Public License, version 3, as published by the Free "
                                "Software Foundation, with an exception that permits linking the Oracle client "
                                "libraries. Some of its parts are also available under version 2, whose text "
                                "follows the text of version 3.");
        textBrowserLicense->setHtml(QStringLiteral("<p>%1</p><h2>%2</h2><pre>%3</pre><h2>%4</h2>%5")
                                    .arg(note.toHtmlEscaped(),
                                         tr("GNU General Public License, version 3"),
                                         read(QStringLiteral(":/widgets/gpl-3.0.txt")).toHtmlEscaped(),
                                         tr("GNU General Public License, version 2"),
                                         version2));
    }

    // Copyright Tab
    {

    }

    // Version Tab
    {
        QString version;
#if defined(HAVE_GITREVISION_H)
        version.append("<center><table>");
        QString format = QString("<tr><td align=\"right\">%1:<td align=\"left\">%2");
        version.append(format.arg("GITVERSION").arg(GITVERSION));
        version.append(format.arg("GITVERSION_MAJOR").arg(GITVERSION_MAJOR));
        version.append(format.arg("GITVERSION_MINOR").arg(GITVERSION_MINOR));
        version.append(format.arg("GIT_BUILD_TYPE").arg(GIT_BUILD_TYPE));
        version.append(format.arg("GITVERSION_COUNT").arg(GITVERSION_COUNT));
        version.append(format.arg("GITVERSION_SHA1").arg(GITVERSION_SHA1));
        version.append(format.arg("GITVERSION_SHORT").arg(GITVERSION_SHORT));
        version.append(format.arg("GIT_BRANCH").arg(GIT_BRANCH));
        version.append(format.arg("BUILD_TAG").arg(BUILD_TAG));
        version.append(format.arg("BUILD_DATE").arg(BUILD_DATE));
        version.append("</table>");
#else
        version = TORAVERSION;
#endif
        QFont fixed(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfCodeFont).toString()));
        textBrowserVersion->setFont(fixed);
        textBrowserUpdate->setFont(fixed);
        textBrowserVersion->setHtml(version);
        textBrowserUpdate->setVisible(toUpdater::Enabled);
        updateButton->setVisible(toUpdater::Enabled);

        textBrowserUpdate->setOpenExternalLinks(true);
        updateButton->setText(tr("Check for Updates"));
        updateButton->setToolTip(tr("Ask GitHub for the newest release of TOra"));
        toUpdater &tu = toUpdaterSingle::Instance();
        if (!tu.version().isEmpty())
            updateVersionTab(tu.version());   // what the last check found
        connect(&tu, &toUpdater::updatingChanged, this, &toAbout::updateVersionTab);
        connect(&tu, &toUpdater::updatingFinished, this, &toAbout::updateVersionTab);
        // check() takes "force", which a click must not set from the button's state
        connect(updateButton, &QPushButton::clicked, this, [this, &tu]()
        {
            textBrowserUpdate->setPlainText(tr("Asking GitHub..."));
            tu.check();
        });
    }

    // Memory tab
    {
        QString usage("Memory usage: %1 M");
        textBrowserMemory->setPlainText(usage.arg(QString::number((qulonglong)getCurrentRSS())));
    }

    aboutTabs->setCurrentIndex(tab);
}

toAbout::~toAbout()
{
}

void toAbout::updateVersionTab(QString version)
{
	// Markdown from toReleaseCheck; HTML in a release's notes is not run
	textBrowserUpdate->document()->setMarkdown(version, QTextDocument::MarkdownNoHTML);
}

void toAbout::checkForUpdates()
{
	textBrowserUpdate->setPlainText(tr("Asking GitHub..."));
	toUpdaterSingle::Instance().check();
}
