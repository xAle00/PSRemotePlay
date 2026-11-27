// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>

/**
 * Gets the OAuth redirect address of a PSN sign-in without the user pasting it.
 *
 * The user signs in with their own everyday browser: Riflesso doesn't launch,
 * configure or automate a browser. While a sign-in is in progress it looks for
 * the redirect address in two places:
 *  - on Windows, the address bar of browser windows whose title contains
 *    "redirect", read through UI Automation (the accessibility interface);
 *    other windows are not inspected;
 *  - the clipboard, so that copying the address is enough anywhere else.
 * Only an address that matches the redirect page is kept.
 *
 * The address carries a one time authorization code: it's never logged.
 */
class PsnBrowserLogin : public QObject
{
    Q_OBJECT

public:
    explicit PsnBrowserLogin(QObject *parent = nullptr);
    ~PsnBrowserLogin() override;

    /** True if `url` is exactly the redirect page and carries a code. */
    static bool isRedirect(const QUrl &url, const QUrl &redirect_page);

    /** An address as a browser shows it, which may leave the scheme out. */
    static QUrl fromAddressBar(const QString &text, const QUrl &redirect_page);

    /**
     * Appends a line to the sign-in diagnostic log. Only ever pass fixed text,
     * counts and sanitized errors: no addresses, titles, codes or tokens.
     */
    static void note(const QString &event);
    static QString logPath();

    /** Starts looking for the address. The caller opens the sign-in page. */
    void start(const QUrl &redirect_page);
    void cancel();

signals:
    void captured(const QUrl &redirect_url);
    /** The sign-in ended without an address. */
    void stopped(const QString &reason);

private:
    void poll();
    QUrl readBrowserWindows();
    void finishWith(const QUrl &redirect_url);

    QTimer poll_timer;
    QUrl redirect;
    int polls = 0;
    // Last values written to the log, so it only records changes
    int logged_windows = -1;
    int logged_fields = -1;
    QMetaObject::Connection clipboard_connection;
    // IUIAutomation, kept for the duration of a sign-in
    void *automation = nullptr;
};
