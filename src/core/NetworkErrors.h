#pragma once

#include <QNetworkReply>
#include <QString>

// Plain words for a failed network request, for messages people read.
// The raw Qt text ("Host github.com not found") still goes to the log.
// Returns an empty string for failures that aren't about the connection
// (HTTP errors and the like), so callers keep their own wording for those.
inline QString plainNetworkError(QNetworkReply::NetworkError error, const QString &site)
{
    const QString name = site.isEmpty() ? QStringLiteral("the server") : site;
    switch (error) {
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::UnknownNetworkError:
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::ProxyNotFoundError:
        return QStringLiteral("Couldn't reach %1. Check your internet connection and try again.").arg(name);
    case QNetworkReply::TimeoutError:
    case QNetworkReply::ProxyTimeoutError:
        return QStringLiteral("%1 took too long to answer. Check your internet connection and try again.").arg(name);
    case QNetworkReply::SslHandshakeFailedError:
        return QStringLiteral("Couldn't make a secure connection to %1. Check your internet connection and try again.").arg(name);
    default:
        return {};
    }
}
