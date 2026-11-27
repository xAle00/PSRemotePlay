// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "psnaccounts.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QtEndian>

namespace {
const auto kList = QStringLiteral("psn_accounts");

// The keys the rest of the application reads
const auto kAuth = QStringLiteral("settings/psn_auth_token");
const auto kRefresh = QStringLiteral("settings/psn_refresh_token");
const auto kExpiry = QStringLiteral("settings/psn_auth_token_expiry");
const auto kId = QStringLiteral("settings/psn_account_id");
const auto kOnline = QStringLiteral("settings/psn_online_id");

int indexOf(const QList<PsnAccountStore::Account> &list, const QString &id)
{
    for (int i = 0; i < list.size(); i++) {
        if (list[i].id == id)
            return i;
    }
    return -1;
}
}

QList<PsnAccountStore::Account> PsnAccountStore::accounts() const
{
    QList<Account> result;
    const int count = settings->beginReadArray(kList);
    for (int i = 0; i < count; i++) {
        settings->setArrayIndex(i);
        Account account;
        account.id = settings->value("account_id").toString();
        account.online_id = settings->value("online_id").toString();
        account.auth_token = settings->value("auth_token").toString();
        account.refresh_token = settings->value("refresh_token").toString();
        account.expiry = settings->value("expiry").toString();
        account.picture = settings->value("picture").toString();
        account.own_picture = settings->value("own_picture", false).toBool();
        account.needs_sign_in = settings->value("needs_sign_in", false).toBool();
        if (!account.id.isEmpty())
            result.append(account);
    }
    settings->endArray();
    return result;
}

void PsnAccountStore::write(const QList<Account> &list)
{
    settings->remove(kList);
    settings->beginWriteArray(kList, list.size());
    for (int i = 0; i < list.size(); i++) {
        settings->setArrayIndex(i);
        const Account &account = list[i];
        settings->setValue("account_id", account.id);
        settings->setValue("online_id", account.online_id);
        settings->setValue("auth_token", account.auth_token);
        settings->setValue("refresh_token", account.refresh_token);
        settings->setValue("expiry", account.expiry);
        settings->setValue("picture", account.picture);
        settings->setValue("own_picture", account.own_picture);
        settings->setValue("needs_sign_in", account.needs_sign_in);
    }
    settings->endArray();
}

QString PsnAccountStore::activeId() const
{
    if (settings->value(kAuth).toString().isEmpty() || settings->value(kRefresh).toString().isEmpty())
        return QString();
    return settings->value(kId).toString();
}

bool PsnAccountStore::find(const QString &id, Account &out) const
{
    const auto list = accounts();
    const int index = indexOf(list, id);
    if (index < 0)
        return false;
    out = list[index];
    return true;
}

void PsnAccountStore::saveActive()
{
    const QString id = activeId();
    if (id.isEmpty())
        return;
    auto list = accounts();
    int index = indexOf(list, id);
    if (index < 0) {
        Account added;
        added.id = id;
        list.append(added);
        index = list.size() - 1;
    }
    Account &account = list[index];
    account.auth_token = settings->value(kAuth).toString();
    account.refresh_token = settings->value(kRefresh).toString();
    account.expiry = settings->value(kExpiry).toString();
    const QString online_id = settings->value(kOnline).toString();
    if (!online_id.isEmpty())
        account.online_id = online_id;
    account.needs_sign_in = false;
    write(list);
}

void PsnAccountStore::writeActive(const Account &account)
{
    settings->setValue(kAuth, account.auth_token);
    settings->setValue(kRefresh, account.refresh_token);
    settings->setValue(kExpiry, account.expiry);
    settings->setValue(kId, account.id);
    settings->setValue(kOnline, account.online_id);
}

void PsnAccountStore::clearActive()
{
    for (const QString &key : { kAuth, kRefresh, kExpiry, kId, kOnline })
        settings->setValue(key, QString());
}

bool PsnAccountStore::activate(const QString &id)
{
    // Keep the newest tokens of the account being left
    saveActive();
    Account account;
    if (!find(id, account) || account.needs_sign_in)
        return false;
    writeActive(account);
    return true;
}

void PsnAccountStore::restore(const QString &id)
{
    // No saveActive() here: the keys hold a mix of two accounts
    Account account;
    if (!id.isEmpty() && find(id, account) && !account.needs_sign_in)
        writeActive(account);
    else
        clearActive();
}

void PsnAccountStore::remove(const QString &id)
{
    const bool was_active = activeId() == id;
    auto list = accounts();
    const int index = indexOf(list, id);
    if (index >= 0) {
        list.removeAt(index);
        write(list);
    }
    if (!was_active)
        return;
    clearActive();
    for (const Account &other : list) {
        if (!other.needs_sign_in) {
            writeActive(other);
            return;
        }
    }
}

void PsnAccountStore::markNeedsSignIn(const QString &id)
{
    auto list = accounts();
    const int index = indexOf(list, id);
    if (index < 0)
        return;
    list[index].needs_sign_in = true;
    write(list);
}

void PsnAccountStore::setPicture(const QString &id, const QString &file, bool own)
{
    auto list = accounts();
    const int index = indexOf(list, id);
    if (index < 0)
        return;
    list[index].picture = file;
    list[index].own_picture = own;
    write(list);
}

namespace PsnProfile {

QString numericAccountId(const QString &base64_id)
{
    const QByteArray bytes = QByteArray::fromBase64(base64_id.toLatin1());
    if (bytes.size() != 8)
        return QString();
    return QString::number(qFromLittleEndian<quint64>(bytes.constData()));
}

QUrl avatarUrl(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    // {"avatars":[{"size":"xl","url":...}]} or {"profile":{"avatarUrls":[{"size":"xl","avatarUrl":...}]}}
    QJsonArray entries = root.value("avatars").toArray();
    QString url_key = QStringLiteral("url");
    if (entries.isEmpty()) {
        entries = root.value("profile").toObject().value("avatarUrls").toArray();
        url_key = QStringLiteral("avatarUrl");
    }
    const QStringList preference = { "s", "m", "l", "xl" };
    QUrl best;
    int best_rank = -2;
    for (const auto &value : entries) {
        const QJsonObject entry = value.toObject();
        const int rank = preference.indexOf(entry.value("size").toString());
        QUrl url(entry.value(url_key).toString());
        if (url.scheme() == QLatin1String("http"))
            url.setScheme(QStringLiteral("https"));
        if (url.scheme() == QLatin1String("https") && !url.host().isEmpty() && rank > best_rank) {
            best = url;
            best_rank = rank;
        }
    }
    return best;
}

QImage roundPicture(const QImage &source, int size)
{
    if (source.isNull() || size <= 0)
        return QImage();
    // Centre square, then a circle with a smooth edge
    const int side = qMin(source.width(), source.height());
    const QImage square = source.copy((source.width() - side) / 2, (source.height() - side) / 2, side, side)
                              .scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage result(size, size, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QBrush(square));
    painter.drawEllipse(0, 0, size, size);
    painter.end();
    return result;
}

}
