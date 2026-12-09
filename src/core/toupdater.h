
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

#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QUrl>
#include <QtCore/QSet>

#include "core/tosingleton.h"

class QNetworkReply;
class QNetworkAccessManager;

class toUpdater : public QObject
{
    Q_OBJECT

public:
	/** Whether TOra looks for a newer version: in the releases of
	 * tora-tool/tora on GitHub (core/toreleasecheck). While off, check()
	 * does nothing and the dialogs hide what belongs to it. */
	static constexpr bool Enabled = true;

	toUpdater();
	virtual ~toUpdater();

	QString version() const { return m_version; };
public slots:
	void check(bool force = true);

signals:
	void updatingChanged(QString);
	/** What the check found, as Markdown (toReleaseCheck::describe), or why
	 *  there is no answer */
	void updatingFinished(QString);
	/** A check found a version newer than this one */
	void newerVersion(QString version);

private slots:
	//void doRequest();
	void replyFinished(QNetworkReply* reply);

private:
	bool m_updated;
	bool m_mode;
	QNetworkAccessManager *m_qnam;
	QUrl m_originalUrl;
	QUrl m_urlRedirectedTo;
	QSet<QUrl> m_oldUrls;
	QString m_version;

	QNetworkAccessManager* createQNAM();
	QUrl redirectUrl(const QUrl& possibleRedirectUrl);
};

class toUpdaterSingle: public toSingleton<toUpdater, toSingletonNoDestroy> {};
