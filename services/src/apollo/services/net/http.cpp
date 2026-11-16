// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/net/http.hpp"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThreadStorage>
#include <QTimer>
#include <QUrl>

#include "apollo/error.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/text.hpp"

namespace apollo::services {

namespace {

// One manager per thread: QNetworkAccessManager may only be used from the thread that made it.
// QThreadStorage deletes it when the thread ends (for the main thread, with the QCoreApplication).
QNetworkAccessManager& manager() {
    static QThreadStorage<QNetworkAccessManager*> perThread;
    if (!perThread.hasLocalData()) perThread.setLocalData(new QNetworkAccessManager);
    return *perThread.localData();
}

QByteArray bytes(const std::string& s) { return QByteArray(s.data(), static_cast<qsizetype>(s.size())); }

}  // namespace

std::optional<std::string> HttpReply::header(std::string_view name) const {
    for (const auto& [key, value] : headers) {
        if (ascii::lowerAscii(key) == ascii::lowerAscii(std::string(name))) return value;
    }
    return std::nullopt;
}

std::string HttpClient::encodeQuery(const Pairs& pairs) {
    std::string out;
    for (const auto& [key, value] : pairs) {
        if (!out.empty()) out += '&';
        out += QUrl::toPercentEncoding(QString::fromStdString(key)).toStdString();
        out += '=';
        out += QUrl::toPercentEncoding(QString::fromStdString(value)).toStdString();
    }
    return out;
}

HttpReply HttpClient::send(const HttpRequest& request) {
    throwIfStopped();
    QUrl url(QString::fromStdString(request.url));
    if (!url.isValid()) throw ApiError{"Bad URL: " + request.url};
    if (!request.query.empty()) url.setQuery(QString::fromStdString(encodeQuery(request.query)), QUrl::StrictMode);

    QNetworkRequest req(url);
    for (const auto& [key, value] : request.headers) req.setRawHeader(bytes(key), bytes(value));

    QNetworkReply* reply = manager().sendCustomRequest(req, bytes(request.method), bytes(request.body));
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

    bool timedOut = false;
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &loop, [&] {
        timedOut = true;
        reply->abort();
    });
    deadline.start(request.timeout);

    // Poll the current job's stop token; QNetworkReply has no way to wait on it directly.
    std::stop_token stop = currentStop();
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (stop.stop_requested()) reply->abort();
    });
    if (stop.stop_possible()) poll.start(50);

    if (!reply->isFinished()) loop.exec();
    deadline.stop();
    poll.stop();

    HttpReply out;
    QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    out.status = status.isValid() ? status.toInt() : 0;
    QNetworkReply::NetworkError error = reply->error();
    QString errorText = reply->errorString();
    QByteArray body = reply->readAll();
    for (const auto& [key, value] : reply->rawHeaderPairs()) out.headers.emplace_back(key.toStdString(), value.toStdString());
    reply->deleteLater();

    throwIfStopped();
    if (timedOut) throw ApiError{"Timed out: " + request.url};
    // With a status the server answered; HTTP errors are the caller's to judge.
    if (out.status == 0 && error != QNetworkReply::NoError) throw ApiError{errorText.toStdString()};
    out.body = body.toStdString();
    return out;
}

HttpReply HttpClient::get(const std::string& url, const Pairs& query, const Pairs& headers) {
    return send({.method = "GET", .url = url, .query = query, .headers = headers});
}

HttpReply HttpClient::postForm(const std::string& url, const Pairs& form, const Pairs& headers) {
    HttpRequest req{.method = "POST", .url = url, .headers = headers, .body = encodeQuery(form)};
    req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
    return send(req);
}

}  // namespace apollo::services
