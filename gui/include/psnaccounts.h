// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QSettings>
#include <QString>
#include <QUrl>

/**
 * Several saved PSN sign-ins.
 *
 * The rest of the application knows a single account, in the "settings/psn_*"
 * keys: those keep meaning "the account in use". This store keeps a copy of every
 * account signed in on this PC and moves one into those keys when switching.
 * Tokens are stored the same way the application already stored them.
 */
class PsnAccountStore
{
public:
    struct Account {
        QString id;            // base64 account ID, the key
        QString online_id;     // may be empty
        QString auth_token;
        QString refresh_token;
        QString expiry;
        QString picture;       // local PNG file, may be empty
        bool own_picture = false; // chosen by the user: never replaced automatically
        bool needs_sign_in = false;
    };

    explicit PsnAccountStore(QSettings *settings) : settings(settings) {}

    QList<Account> accounts() const;
    /** The account in the application's keys, empty if not signed in. */
    QString activeId() const;
    bool find(const QString &id, Account &out) const;

    /** Copies the account in use into the store, adding it if it's new. */
    void saveActive();
    /** Makes a saved account the one in use. */
    bool activate(const QString &id);
    /** Puts back a saved account after a sign-in that failed half way. */
    void restore(const QString &id);
    /** Forgets an account; if it was in use, another usable one takes over. */
    void remove(const QString &id);
    void markNeedsSignIn(const QString &id);
    void setPicture(const QString &id, const QString &file, bool own);

private:
    void write(const QList<Account> &accounts);
    void writeActive(const Account &account);
    void clearActive();

    QSettings *settings;
};

namespace PsnProfile {
/** The numeric account ID behind the base64 form, empty if it isn't one. */
QString numericAccountId(const QString &base64_id);
/** The largest avatar address in either profile response format. */
QUrl avatarUrl(const QByteArray &json);
/** A square, round masked picture ready to show; null if the data isn't an image. */
QImage roundPicture(const QImage &source, int size = 256);
}
