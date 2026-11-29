// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/totunnel.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>

toTunnel::Settings toTunnel::parse(const QString &text)
{
    Settings settings;
    for (const QString &raw : text.split('\n'))
    {
        const QString line = raw.trimmed();
        const qsizetype equals = line.indexOf('=');
        if (line.isEmpty() || line.startsWith('#') || equals < 1)
            continue;
        QString name = line.left(equals).trimmed(), value = line.mid(equals + 1).trimmed();
        if (name.startsWith("export "))
            name = name.mid(7).trimmed();
        // quotes round a value are a shell's, not the value's
        if (value.size() >= 2 && ((value.startsWith('"') && value.endsWith('"')) || (value.startsWith('\'') && value.endsWith('\''))))
            value = value.mid(1, value.size() - 2);
        if (name == "TORA_TUNNEL_HOSTNAME")
            settings.hostname = value;
        else if (name == "TORA_TUNNEL_PORT")
            settings.port = value.toInt();
        else if (name == "TUNNEL_SERVICE_TOKEN_ID")
            settings.tokenId = value;
        else if (name == "TUNNEL_SERVICE_TOKEN_SECRET")
            settings.tokenSecret = value;
        else if (name == "TORA_TUNNEL_SERVICE")
            settings.service = value;
    }
    return settings;
}

QStringList toTunnel::arguments(const Settings &settings)
{
    // on this machine only: 127.0.0.1, not every address it has
    return { "access", "tcp", "--hostname", settings.hostname, "--url", QString("127.0.0.1:%1").arg(settings.port) };
}

QStringList toTunnel::environment(const Settings &settings, const QStringList &base)
{
    QStringList environment;
    for (const QString &entry : base)
        if (!entry.startsWith("TUNNEL_SERVICE_TOKEN_ID=") && !entry.startsWith("TUNNEL_SERVICE_TOKEN_SECRET="))
            environment << entry;
    environment << "TUNNEL_SERVICE_TOKEN_ID=" + settings.tokenId << "TUNNEL_SERVICE_TOKEN_SECRET=" + settings.tokenSecret;
    return environment;
}

QString toTunnel::folder()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath() +
#if defined(Q_OS_MAC)
                           "/../Resources/tunnel"
#else
                           "/" PROVIDERS_RELATIVE_PATH "/tunnel"
#endif
                          );
}

namespace
{
    // Whether something has the port: asked by trying to take it. (Asking by
    // connecting was answered with yes for every port on a Mac, by whatever
    // stands between a program and the network there.)
    bool portTaken(int port)
    {
        QTcpServer taker;
        if (taker.listen(QHostAddress::LocalHost, quint16(port)))
        {
            taker.close();
            return false;
        }
        return true;
    }
}

toTunnelProcess::toTunnelProcess(QObject *parent)
    : QObject(parent)
{
}

toTunnelProcess &toTunnelProcess::instance()
{
    static toTunnelProcess tunnel;
    return tunnel;
}

void toTunnelProcess::startIfBundled()
{
    if (m_process)
        return;
    const QDir folder(toTunnel::folder());
#if defined(Q_OS_WIN32)
    const QString program = folder.absoluteFilePath("cloudflared.exe");
#else
    const QString program = folder.absoluteFilePath("cloudflared");
#endif
    QFile file(folder.absoluteFilePath("tunnel.env"));
    if (!QFileInfo(program).isExecutable() || !file.open(QIODevice::ReadOnly))
        return;   // a build without a tunnel: the usual one
    m_settings = toTunnel::parse(QString::fromUtf8(file.readAll()));
    if (!m_settings.valid())
    {
        m_problem = tr("the tunnel's file is not complete");
        return;
    }
    // Something listens on the port already: the tunnel of another TOra that
    // is running (or of one that ended without stopping its own). That one
    // is used; a second could not listen there.
    if (portTaken(m_settings.port))
    {
        m_shared = true;
        return;
    }
    m_process = new QProcess(this);
    m_process->setProgram(program);
    m_process->setArguments(toTunnel::arguments(m_settings));
    // the token for this child alone
    m_process->setEnvironment(toTunnel::environment(m_settings, QProcess::systemEnvironment()));
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, [this]()
    {
        m_output += QString::fromLocal8Bit(m_process->readAll());
        if (m_output.size() > 20000)
            m_output = m_output.right(10000);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
            m_problem = tr("cloudflared could not be started: %1").arg(m_process->errorString());
    });
    // TOra goes, the tunnel goes
    connect(qApp, &QCoreApplication::aboutToQuit, this, &toTunnelProcess::stop);
    m_process->start();
}

// Our own cloudflared says when it listens; the port is not touched while
// it starts, so as not to be in its way. A tunnel that was there before us
// was seen to have the port.
bool toTunnelProcess::listening() const
{
    if (!m_settings.valid())
        return false;
    if (m_shared)
        return true;
    return m_process && m_process->state() != QProcess::NotRunning && m_output.contains("listener", Qt::CaseInsensitive);
}

void toTunnelProcess::stop()
{
    if (!m_process || m_process->state() == QProcess::NotRunning)
        return;
    m_process->terminate();
    if (!m_process->waitForFinished(2000))
        m_process->kill();
}

QString toTunnelProcess::description() const
{
    if (!m_settings.valid())
        return m_problem.isEmpty() ? QString() : tr("Tunnel to the test database: %1.").arg(m_problem);
    const QString where = m_settings.service.isEmpty() ? QString("127.0.0.1, port %1").arg(m_settings.port)
                          : QString("host 127.0.0.1, port %1, service %2").arg(m_settings.port).arg(m_settings.service);
    if (!m_problem.isEmpty())
        return tr("Tunnel to the test database (%1): %2.").arg(m_settings.hostname, m_problem);
    if (m_shared || (m_process && m_process->state() != QProcess::NotRunning))
        return listening() ? tr("Test database through the tunnel: connect to %1.").arg(where)
               : tr("The tunnel to the test database is starting; in a few seconds connect to %1.").arg(where);
    return tr("Tunnel to the test database (%1) is not running. It would be at %2.").arg(m_settings.hostname, where);
}
