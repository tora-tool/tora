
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

#include "core/toupdater.h"
#include "core/toreleasecheck.h"
#include <QtCore/QRegularExpression>
#include "core/tosingletonimpl.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"
#include "core/toraversion.h"

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>

#include <QtCore/QUrl>
#include <QtCore/QMetaEnum>
#include <QtCore/QPointer>
#include <QtCore/QUrl>
#include <QtCore/QDebug>
#include <QtCore/QDate>
#include <QtCore/QCoreApplication>

toUpdater::toUpdater()
    : QObject()
    , m_updated(false)
    , m_mode(true)
{
	m_qnam = createQNAM();
	m_originalUrl = toReleaseCheck::releasesUrl();
}

toUpdater::~toUpdater()
{
	if(m_qnam)
		m_qnam->deleteLater();
	m_qnam = NULL;
}

QNetworkAccessManager* toUpdater::createQNAM()
{
	QNetworkAccessManager* qnam = new QNetworkAccessManager(this);

	/* We'll handle the finished reply in replyFinished */
	connect(qnam, &QNetworkAccessManager::finished, this, &toUpdater::replyFinished);
	return qnam;
}

void toUpdater::check(bool force)
{
	if (!Enabled)
		return;

	bool useUpdates = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::UpdatesCheckBool).toBool();
	QDate lastChecked = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::UpdateLastDate).toDate();
	int updateState = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::UpdateStateInt).toInt();

	// At start, once a day: a check that never finished (TOra closed while
	// it ran, or it crashed in the network library) is tried again the next
	// day, not never again
	// a test runs offline: it asks only when it means to, from a list of its own
	const bool testing = QCoreApplication::arguments().contains("--smoke-test") || QCoreApplication::arguments().contains("--check-actions");
	if (!force && testing)
		return;
	const QString testList = QString::fromLocal8Bit(qgetenv("TORA_UPDATE_URL"));
	m_originalUrl = testList.isEmpty() ? QUrl(toReleaseCheck::releasesUrl()) : QUrl(testList);

	if ( (!force && !useUpdates) // check during startup and check for updates is off
			|| (!force && updateState == 2) // update crashed (wrong ver. of OpenSSL loaded)
			|| (!force && lastChecked.isValid() && lastChecked.daysTo(QDate::currentDate()) < 1)
	)
		return;
	m_version.clear();
	m_oldUrls.clear();
	m_urlRedirectedTo.clear();

	m_mode = force;
#if defined(QT_DEBUG) && 0
	m_version = QString("toUpdater::doRequest doing request to %1").arg(m_originalUrl.toString());
#endif
	/* Let's just create network request for this predefined URL... */
	QNetworkRequest request;
	request.setUrl(m_originalUrl);
	request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
	request.setRawHeader("User-Agent", QByteArray("TOra/") + QByteArray(TORAVERSION));   // GitHub's API wants one
	request.setRawHeader("Accept", "application/vnd.github+json");
	request.setTransferTimeout(20000);

	/* ...and ask the manager to do the request. */
	toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::UpdateStateInt, 1);
	toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::UpdateLastDate, QDate::currentDate());
	toConfigurationNewSingle::Instance().saveAll();
	this->m_qnam->get(request);
}

void toUpdater::replyFinished(QNetworkReply* reply)
{
	// No ignoreSslErrors(): what the answer says is shown with its links, so
	// it has to come from GitHub
	toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::UpdateStateInt, 0);
	if (reply->error() != QNetworkReply::NoError)
	{
		// where GitHub is out of reach (a company network) that is all there is to say
		m_version = tr("TOra could not reach GitHub to look for a newer version (%1).").arg(reply->errorString());
		reply->deleteLater();
		reply = NULL;
		m_updated = true;
		emit updatingFinished(m_version);
		return;
	}

	int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	if (reply->url().isLocalFile())
		statusCode = 200;   // a test's file
	switch (statusCode) {
	case 301:
	case 302:
	case 307:
	{
		qDebug() << "redirected: " << reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();

		/*
		 * Reply is finished!
		 * We'll ask for the reply about the Redirection attribute
		 * http://doc.trolltech.com/qnetworkrequest.html#Attribute-enum
		 */
		QVariant possibleRedirectUrl = reply->attribute(QNetworkRequest::RedirectionTargetAttribute);

		/* We'll deduct if the redirection is valid in the redirectUrl function */
		m_urlRedirectedTo = this->redirectUrl(possibleRedirectUrl.toUrl());
		break;
	}
	case 200:
	{
		const QByteArray body = reply->readAll();
		const bool prereleases = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::UpdatesPrereleaseBool).toBool();
		QString problem;
		const toReleaseCheck::Release newest = toReleaseCheck::newest(body, prereleases, toReleaseCheck::platform(), &problem);
		const QString running = QString::fromLatin1(TORAVERSION);
		m_version = problem.isEmpty() ? toReleaseCheck::describe(newest, running) : problem;

		/* ...so this can be cleared. */
		m_urlRedirectedTo.clear();
		m_updated = true;
		emit updatingFinished(m_version);
		if (problem.isEmpty() && !newest.version.isEmpty() && toReleaseCheck::compare(newest.version, running) > 0)
			emit newerVersion(newest.version);
		toConfigurationNewSingle::Instance().saveAll();
		break;
	}
	default:
		m_version = tr("GitHub answered the check for a newer version with HTTP %1.").arg(statusCode);
		reply->deleteLater();
		reply = NULL;
		m_updated = true;
		emit updatingFinished(m_version);
		return;
	}

	/* If the URL is not empty, we're being redirected. */
	if(!m_urlRedirectedTo.isEmpty())
	{
		QString text = QString("QNAMRedirect::replyFinished: Redirected to %1\n").arg(m_urlRedirectedTo.toString());
#if defined(QT_DEBUG) && 0
		m_version.append(text);
#endif

		/* We'll do another request to the redirection url. */
		QNetworkRequest request;
		request.setUrl(m_urlRedirectedTo);
		request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
		request.setRawHeader("User-Agent", "TOraUpdater");
		this->m_qnam->get(request);
		emit updatingChanged(m_version);
	} else {
		emit updatingFinished(m_version);
	}
	/* Clean up. */
	reply->deleteLater();
	reply = NULL;
}

QUrl toUpdater::redirectUrl(const QUrl& possibleRedirectUrl)
{
	QUrl redirectUrl;
	/*
	 * Check if the URL is non-empty and that we aren't being fooled into a infinite redirect loop.
	 */
	if(!possibleRedirectUrl.isEmpty() && !m_oldUrls.contains(possibleRedirectUrl) && m_oldUrls.size() < 5)
	{
		m_oldUrls.insert(possibleRedirectUrl);
		redirectUrl = possibleRedirectUrl;
	}
	return redirectUrl;
}



// The only instance, see core/tosingleton.h
template class toSingleton<toUpdater, toSingletonNoDestroy>;
