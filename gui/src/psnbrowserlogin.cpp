// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "psnbrowserlogin.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QGuiApplication>
#include <QUrlQuery>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <uiautomation.h>
#include <vector>
#endif

namespace {
constexpr int kPollMs = 700;
// Generous: signing in can involve codes sent by mail or an authenticator
constexpr int kTimeoutPolls = 10 * 60 * 1000 / kPollMs;

#if defined(Q_OS_WIN)
// Top level windows of Chromium browsers and Firefox mentioning the redirect page
std::vector<HWND> redirectWindows()
{
    std::vector<HWND> found;
    EnumWindows([](HWND window, LPARAM param) -> BOOL {
        if (!IsWindowVisible(window))
            return TRUE;
        wchar_t window_class[64] = {};
        GetClassNameW(window, window_class, 64);
        const QString class_name = QString::fromWCharArray(window_class);
        if (class_name != QLatin1String("Chrome_WidgetWin_1") && class_name != QLatin1String("MozillaWindowClass"))
            return TRUE;
        wchar_t title[512] = {};
        GetWindowTextW(window, title, 512);
        if (QString::fromWCharArray(title).contains(QLatin1String("redirect"), Qt::CaseInsensitive))
            reinterpret_cast<std::vector<HWND> *>(param)->push_back(window);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
#endif
}

PsnBrowserLogin::PsnBrowserLogin(QObject *parent)
    : QObject(parent)
{
    poll_timer.setInterval(kPollMs);
    connect(&poll_timer, &QTimer::timeout, this, &PsnBrowserLogin::poll);
}

PsnBrowserLogin::~PsnBrowserLogin()
{
    cancel();
}

bool PsnBrowserLogin::isRedirect(const QUrl &url, const QUrl &redirect_page)
{
    return url.scheme() == redirect_page.scheme()
        && url.host() == redirect_page.host()
        && url.port() == redirect_page.port()
        && url.path() == redirect_page.path()
        && !QUrlQuery(url).queryItemValue(QStringLiteral("code")).isEmpty();
}

QUrl PsnBrowserLogin::fromAddressBar(const QString &text, const QUrl &redirect_page)
{
    QString address = text.trimmed();
    if (!address.contains(QLatin1String("://")))
        address.prepend(redirect_page.scheme() + QStringLiteral("://"));
    const QUrl url(address);
    return isRedirect(url, redirect_page) ? url : QUrl();
}

QString PsnBrowserLogin::logPath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("psn-signin.log"));
}

void PsnBrowserLogin::note(const QString &event)
{
    QFile file(logPath());
    QDir().mkpath(QFileInfo(file).absolutePath());
    const auto mode = file.size() > 100 * 1024 ? QIODevice::Truncate : QIODevice::Append;
    if (file.open(QIODevice::WriteOnly | mode))
        file.write(QStringLiteral("%1  %2\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate), event).toUtf8());
}

void PsnBrowserLogin::start(const QUrl &redirect_page)
{
    cancel();
    redirect = redirect_page;
    polls = 0;
    logged_windows = -1;
    logged_fields = -1;
    note(QStringLiteral("sign-in started (build %1 %2)").arg(QLatin1String(__DATE__), QLatin1String(__TIME__)));
    clipboard_connection = connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, [this]() {
        const QUrl url(QGuiApplication::clipboard()->text().trimmed());
        const bool matches = isRedirect(url, redirect);
        note(matches ? QStringLiteral("clipboard changed: it is the redirect address")
                     : QStringLiteral("clipboard changed: not the redirect address"));
        if (matches)
            finishWith(url);
    });
    poll_timer.start();
}

void PsnBrowserLogin::cancel()
{
    poll_timer.stop();
    QObject::disconnect(clipboard_connection);
#if defined(Q_OS_WIN)
    if (automation) {
        static_cast<IUIAutomation *>(automation)->Release();
        automation = nullptr;
        CoUninitialize();
    }
#endif
}

void PsnBrowserLogin::poll()
{
    if (++polls > kTimeoutPolls) {
        note(QStringLiteral("gave up: timed out"));
        cancel();
        emit stopped(tr("The sign-in took too long."));
        return;
    }
    const QUrl url = readBrowserWindows();
    if (url.isValid())
        finishWith(url);
}

QUrl PsnBrowserLogin::readBrowserWindows()
{
    QUrl result;
#if defined(Q_OS_WIN)
    const std::vector<HWND> windows = redirectWindows();
    if (static_cast<int>(windows.size()) != logged_windows) {
        logged_windows = static_cast<int>(windows.size());
        note(QStringLiteral("browser windows with \"redirect\" in the title: %1").arg(logged_windows));
    }
    if (windows.empty())
        return result;

    if (!automation) {
        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
            return result;
        IUIAutomation *created = nullptr;
        if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_IUIAutomation, reinterpret_cast<void **>(&created)))) {
            CoUninitialize();
            return result;
        }
        automation = created;
    }
    auto *uia = static_cast<IUIAutomation *>(automation);

    // The address bar is a text field
    VARIANT edit_type;
    VariantInit(&edit_type);
    edit_type.vt = VT_I4;
    edit_type.lVal = UIA_EditControlTypeId;
    IUIAutomationCondition *is_edit = nullptr;
    if (FAILED(uia->CreatePropertyCondition(UIA_ControlTypePropertyId, edit_type, &is_edit)))
        return result;

    for (HWND window : windows) {
        IUIAutomationElement *root = nullptr;
        if (FAILED(uia->ElementFromHandle(window, &root)) || !root)
            continue;
        IUIAutomationElementArray *fields = nullptr;
        int count = 0;
        if (SUCCEEDED(root->FindAll(TreeScope_Descendants, is_edit, &fields)) && fields)
            fields->get_Length(&count);
        if (count != logged_fields) {
            logged_fields = count;
            note(QStringLiteral("text fields readable in that window: %1").arg(count));
        }
        for (int i = 0; i < count && !result.isValid(); i++) {
            IUIAutomationElement *field = nullptr;
            if (FAILED(fields->GetElement(i, &field)) || !field)
                continue;
            VARIANT value;
            VariantInit(&value);
            if (SUCCEEDED(field->GetCurrentPropertyValue(UIA_ValueValuePropertyId, &value))
                && value.vt == VT_BSTR && value.bstrVal)
                result = fromAddressBar(QString::fromWCharArray(value.bstrVal), redirect);
            VariantClear(&value);
            field->Release();
        }
        if (fields)
            fields->Release();
        root->Release();
        if (result.isValid())
            break;
    }
    is_edit->Release();
#endif
    return result;
}

void PsnBrowserLogin::finishWith(const QUrl &redirect_url)
{
    const QUrl result = redirect_url;
    note(QStringLiteral("redirect address received"));
    cancel();
    emit captured(result);
}
