#ifndef THREADSAFECACHE_H
#define THREADSAFECACHE_H

#include <QCache>
#include <QMutex>
#include <QMutexLocker>
#include <optional>
#include <QBuffer>
#include <QNetworkReply>

static constexpr qsizetype k_default_size = 64 * 1024 * 1024;

template<typename K, typename V>
class ThreadSafeCache
{
public:
    explicit ThreadSafeCache(qsizetype maxBytes = k_default_size)
        : m_cache(maxBytes) {}

    std::optional<V> get(const K& key)
    {
        QMutexLocker locker(&m_mutex);
        if (const V *ptr = m_cache.object(key)) {
            return *ptr;
        }
        return std::nullopt;
    }

    bool insert(const K& key, V value, qsizetype bytes)
    {
        QMutexLocker locker(&m_mutex);
        return m_cache.insert(key, new V(std::move(value)), bytes);
    }

    bool remove(const K& key)
    {
        QMutexLocker locker(&m_mutex);
        return m_cache.remove(key);
    }

    void clear()
    {
        QMutexLocker locker(&m_mutex);
        m_cache.clear();
    }
private:
    mutable QMutex m_mutex;
    QCache<K, V> m_cache;
};

class CachedNetworkReply : public QNetworkReply
{
public:
    explicit CachedNetworkReply(QByteArray data, QObject *parent = nullptr)
        : QNetworkReply(parent), m_buffer(new QBuffer(this))
    {
        setOperation(QNetworkAccessManager::GetOperation);
        setError(NoError, QString());
        setFinished(true);
        m_buffer->setData(std::move(data));
        m_buffer->open(QIODevice::ReadOnly);
        open(QIODevice::ReadOnly);
    }

    void abort() override {}
    qint64 bytesAvailable() const override { return m_buffer->bytesAvailable() + QIODevice::bytesAvailable(); }
    bool isSequential() const override { return true; }

protected:
    qint64 readData(char *data, qint64 maxSize) override { return m_buffer->read(data, maxSize); }

private:
    QBuffer *m_buffer;
};



#endif // THREADSAFECACHE_H
