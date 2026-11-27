#include "networktileprovider.h"
#include "servermeta.h"
#include "mapGL.h"
#include "tileformat.h"

NetworkTileProvider::NetworkTileProvider(QObject *parent)
    : TileProvider{parent}, NetworkService(this) {}

NetworkTileProvider::~NetworkTileProvider()
{
    cancelAll();
}

void NetworkTileProvider::load(const QVector<uint64_t> &keys, quint64 generation)
{
    if (isStale(generation)) {
        return;
    }

    // новая очередь: только то, чего нет ни в хранилище, ни в полёте
    QSet<uint64_t> wanted;
    wanted.reserve(keys.size());
    m_queue.clear();
    for (const uint64_t key : keys) {
        wanted.insert(key);
        if (m_inFlight.contains(key) || m_missing.contains(key) || alreadyHaveRaster(key)) {
            continue;
        }
        m_queue.push_back(key);
    }

    QList<uint64_t> stale;
    for (auto it = m_inFlight.cbegin(); it != m_inFlight.cend(); ++it) {
        if (!wanted.contains(it.key())) {
            stale.push_back(it.key());
        }
    }
    for (const uint64_t key : std::as_const(stale)) {
        cancelReq(key);
    }

    processQueue();
}

void NetworkTileProvider::processQueue()
{
    while (m_inFlight.size() < mapGL::server::k_max_requested_tile && !m_queue.isEmpty()) {
        const uint64_t key = m_queue.takeFirst();
        if (m_inFlight.contains(key) || m_missing.contains(key) || alreadyHaveRaster(key)) {
            continue;
        }
        sendReqForGetTile(key);
    }
}

void NetworkTileProvider::onReplyFinished(uint64_t key, QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_inFlight.value(key) == reply) {
        m_inFlight.remove(key);
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (status == 404 || status == 204) {
        m_missing.insert(key);
        emit failedTile(key, QStringLiteral("HTTP %1: тайла нет на сервере").arg(status));
    } else if (reply->error() != QNetworkReply::NoError) {
        emit failedTile(key, QStringLiteral("HTTP %1: %2").arg(status).arg(reply->errorString()));
    } else if (status != 200) {
        emit failedTile(key, QStringLiteral("HTTP %1: неожиданный ответ").arg(status));
    } else {
        QByteArray bytes = reply->readAll();
        if (bytes.isEmpty()) {
            emit failedTile(key, QStringLiteral("HTTP %1: пустой ответ").arg(status));
        } else {
            m_network_cache.insert(key, bytes, bytes.size());
            const QByteArray format = mapGL::format::fromMimeType(
                reply->header(QNetworkRequest::ContentTypeHeader).toByteArray());
            emit readyTileRaster(mapGL::TileMeta{key, mapGL::RawTile{std::move(bytes), quality(), format}});
        }
    }

    processQueue();
}
