// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fake_http_server.hpp"

#include <QHostAddress>
#include <QMetaObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <stdexcept>

namespace apollo::test {

namespace {

std::string decode(const QString& s) {
    QString plusAsSpace = s;
    plusAsSpace.replace('+', ' ');
    return QUrl::fromPercentEncoding(plusAsSpace.toUtf8()).toStdString();
}

void addParams(const QString& encoded, std::vector<std::pair<std::string, std::string>>& out) {
    for (const QString& part : encoded.split('&', Qt::SkipEmptyParts)) {
        qsizetype eq = part.indexOf('=');
        if (eq < 0) out.emplace_back(decode(part), "");
        else out.emplace_back(decode(part.left(eq)), decode(part.mid(eq + 1)));
    }
}

// Parses one complete request from `data`; returns false while more bytes are needed.
bool parse(const QByteArray& data, FakeRequest& out) {
    qsizetype end = data.indexOf("\r\n\r\n");
    if (end < 0) return false;
    QList<QByteArray> lines = data.left(end).split('\n');
    QList<QByteArray> first = lines.value(0).trimmed().split(' ');
    out.method = first.value(0).toStdString();
    QByteArray target = first.value(1);
    for (qsizetype i = 1; i < lines.size(); ++i) {
        qsizetype colon = lines[i].indexOf(':');
        if (colon < 0) continue;
        out.headers[lines[i].left(colon).trimmed().toLower().toStdString()] = lines[i].mid(colon + 1).trimmed().toStdString();
    }
    qsizetype length = 0;
    if (auto it = out.headers.find("content-length"); it != out.headers.end()) length = std::stoll(it->second);
    if (data.size() < end + 4 + length) return false;
    out.body = data.mid(end + 4, length).toStdString();

    qsizetype q = target.indexOf('?');
    out.path = QUrl::fromPercentEncoding(q < 0 ? target : target.left(q)).toStdString();
    if (q >= 0) addParams(QString::fromUtf8(target.mid(q + 1)), out.params);
    auto type = out.headers.find("content-type");
    if (type != out.headers.end() && type->second.starts_with("application/x-www-form-urlencoded")) {
        addParams(QString::fromStdString(out.body), out.params);
    }
    return true;
}

QByteArray reasonLine(int status) {
    return QByteArray("HTTP/1.1 ") + QByteArray::number(status) + (status < 400 ? " OK" : " Error");
}

}  // namespace

std::string FakeRequest::param(const std::string& name) const {
    for (const auto& [key, value] : params) {
        if (key == name) return value;
    }
    return "";
}

FakeHttpServer::FakeHttpServer(Handler handler) : handler_(std::move(handler)), thread_(std::make_unique<QThread>()) {
    // The server and its sockets live on thread_, so they keep answering while the test thread blocks.
    server_ = new QTcpServer;
    server_->moveToThread(thread_.get());
    thread_->start();
    QMetaObject::invokeMethod(server_, [this] {
        if (!server_->listen(QHostAddress::LocalHost, 0)) qFatal("FakeHttpServer: listen failed");
        port_ = server_->serverPort();
        QObject::connect(server_, &QTcpServer::newConnection, server_, [this] {
            while (QTcpSocket* socket = server_->nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer] {
                    buffer->append(socket->readAll());
                    FakeRequest request;
                    if (!parse(*buffer, request)) return;
                    buffer->clear();
                    FakeResponse response = handle(request);
                    auto answer = [socket, response] {
                        QByteArray out = reasonLine(response.status) + "\r\n";
                        for (const auto& [key, value] : response.headers) {
                            out += QByteArray::fromStdString(key) + ": " + QByteArray::fromStdString(value) + "\r\n";
                        }
                        out += "Content-Length: " + QByteArray::number(qsizetype(response.body.size())) + "\r\n";
                        out += "Connection: close\r\n\r\n";
                        out += QByteArray::fromStdString(response.body);
                        socket->write(out);
                        socket->disconnectFromHost();
                    };
                    if (response.delay.count() > 0) QTimer::singleShot(response.delay, socket, answer);
                    else answer();
                });
            }
        });
    }, Qt::BlockingQueuedConnection);
}

FakeHttpServer::~FakeHttpServer() {
    QMetaObject::invokeMethod(server_, [this] { server_->close(); }, Qt::BlockingQueuedConnection);
    thread_->quit();
    thread_->wait();
    delete server_;  // safe once its thread has finished
}

std::string FakeHttpServer::url() const { return "http://127.0.0.1:" + std::to_string(port_); }

std::vector<FakeRequest> FakeHttpServer::requests() const {
    std::lock_guard lock(mutex_);
    return requests_;
}

void FakeHttpServer::setHandler(Handler handler) {
    std::lock_guard lock(mutex_);
    handler_ = std::move(handler);
}

FakeResponse FakeHttpServer::handle(const FakeRequest& request) {
    Handler handler;
    {
        std::lock_guard lock(mutex_);
        requests_.push_back(request);
        handler = handler_;
    }
    return handler(request);
}

}  // namespace apollo::test
