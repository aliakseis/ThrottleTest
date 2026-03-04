#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QElapsedTimer>
#include <QDebug>
#include <QUrl>

///////////////////////////////////////////////////////////////
// ThrottledNetworkReply
///////////////////////////////////////////////////////////////

class ThrottledNetworkReply : public QNetworkReply
{
    Q_OBJECT

public:
    ThrottledNetworkReply(QNetworkReply* original,
                          int speedLimitKBps,
                          QObject* parent = nullptr)
        : QNetworkReply(parent),
          m_original(original),
          m_speedLimit(speedLimitKBps),
          m_bytesSent(0)
    {
        Q_ASSERT(original);

        original->setParent(this);

        // Mirror metadata
        setOperation(original->operation());
        setRequest(original->request());
        setUrl(original->url());
        for (const auto &h : original->rawHeaderList())
            setRawHeader(h, original->rawHeader(h));

        open(QIODevice::ReadOnly | QIODevice::Unbuffered);

        connect(original, &QNetworkReply::readyRead,
                this, &ThrottledNetworkReply::onReadyRead);

        connect(original, &QNetworkReply::finished,
                this, &ThrottledNetworkReply::onFinished);

        connect(original, &QNetworkReply::errorOccurred,
                this, &ThrottledNetworkReply::errorOccurred);

        m_elapsed.start();
        m_timer.setInterval(20);
        connect(&m_timer, &QTimer::timeout,
                this, &ThrottledNetworkReply::onTimer);
    }

    void abort() override
    {
        if (m_original)
            m_original->abort();
    }

    qint64 bytesAvailable() const override
    {
        return m_buffer.size() + QNetworkReply::bytesAvailable();
    }

protected:
    qint64 readData(char* data, qint64 maxlen) override
    {
        qint64 len = qMin(maxlen, (qint64)m_buffer.size());
        memcpy(data, m_buffer.constData(), len);
        m_buffer.remove(0, len);
        return len;
    }

private slots:
    /*
    void onReadyRead()
    {
        m_buffer += m_original->readAll();

        if (!m_timer.isActive())
            m_timer.start();
    }
    */
    void onReadyRead()
    {
        if (!m_timer.isActive())
            m_timer.start();
    }

    /*
    void onTimer()
    {
        if (m_speedLimit <= 0)
        {
            emit readyRead();
            return;
        }

        qint64 elapsedMs = m_elapsed.elapsed();

        // speedLimit is KB/s (same semantics as your original)
        qint64 allowedBytes =
            (m_speedLimit * 1024LL * elapsedMs) / 1000LL;

        qint64 canSend =
            allowedBytes - m_bytesSent;

        if (canSend <= 0)
            return;

        qint64 toEmit =
            qMin(canSend, (qint64)m_buffer.size());

        if (toEmit <= 0)
            return;

        m_bytesSent += toEmit;

        emit readyRead();

        if (m_buffer.isEmpty() && m_original->isFinished())
        {
            m_timer.stop();
            emit finished();
        }
    }
    */

    void onTimer()
    {
        if (m_speedLimit <= 0)
        {
            // unlimited mode
            m_buffer += m_original->readAll();
            if (!m_buffer.isEmpty())
                emit readyRead();
            return;
        }

        qint64 elapsedMs = m_elapsed.elapsed();

        qint64 allowedBytes =
            (m_speedLimit * 1024LL * elapsedMs) / 1000LL;

        qint64 canSend =
            allowedBytes - m_bytesSent;

        if (canSend <= 0)
            return;

        qint64 available =
            m_original->bytesAvailable();

        qint64 toRead =
            qMin(canSend, available);

        if (toRead <= 0)
            return;

        QByteArray chunk =
            m_original->read(toRead);

        m_bytesSent += chunk.size();
        m_buffer += chunk;

        emit readyRead();

        if (m_original->isFinished() &&
            m_original->bytesAvailable() == 0)
        {
            m_timer.stop();
            emit finished();
        }
    }

    void onFinished()
    {
        if (m_buffer.isEmpty())
            emit finished();
    }

private:
    QNetworkReply* m_original;
    QByteArray     m_buffer;
    QTimer         m_timer;
    QElapsedTimer  m_elapsed;
    int            m_speedLimit;   // KB/s
    qint64         m_bytesSent;
};

///////////////////////////////////////////////////////////////
// ThrottledNetworkAccessManager
///////////////////////////////////////////////////////////////

class ThrottledNetworkAccessManager : public QNetworkAccessManager
{
    Q_OBJECT

public:
    explicit ThrottledNetworkAccessManager(int speedLimitKBps,
                                           QObject* parent = nullptr)
        : QNetworkAccessManager(parent),
          m_speedLimit(speedLimitKBps)
    {}

protected:
    QNetworkReply* createRequest(Operation op,
                                 const QNetworkRequest &req,
                                 QIODevice *outgoingData) override
    {
        QNetworkReply* original =
            QNetworkAccessManager::createRequest(op, req, outgoingData);

        return new ThrottledNetworkReply(original,
                                         m_speedLimit,
                                         this);
    }

private:
    int m_speedLimit; // KB/s
};

///////////////////////////////////////////////////////////////
// main
///////////////////////////////////////////////////////////////

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const int speedLimitKBps = 50; // 50 KB/s

    ThrottledNetworkAccessManager manager(speedLimitKBps);

    QUrl url("https://ash-speed.hetzner.com/100MB.bin");

    QNetworkReply* reply =
        manager.get(QNetworkRequest(url));

    QElapsedTimer timer;
    timer.start();

    qint64 totalReceived = 0;

    QObject::connect(reply, &QNetworkReply::readyRead, [&]() {
        QByteArray data = reply->readAll();
        totalReceived += data.size();

        double seconds = timer.elapsed() / 1000.0;
        double kbps = (totalReceived / 1024.0) / seconds;

        qDebug() << "Received:" << totalReceived
                 << "bytes | Avg speed:"
                 << kbps << "KB/s";
    });

    QObject::connect(reply, &QNetworkReply::finished, [&]() {
        qDebug() << "Finished.";
        app.quit();
    });

    return app.exec();
}

#include "main.moc"