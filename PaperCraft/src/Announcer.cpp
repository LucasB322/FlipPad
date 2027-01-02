#include "Announcer.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QStringList>
#include <QWindow>

#include <utility>

#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
#if defined(Q_OS_ANDROID)
#include <functional>
#include <QFuture>
#include <QJniObject>
#include <QVariant>
#elif defined(Q_OS_IOS)
#include <CoreFoundation/CoreFoundation.h>
extern "C" { // da UIKit, que o Qt já liga
extern uint32_t UIAccessibilityAnnouncementNotification;
void UIAccessibilityPostNotification(uint32_t notification, const void* argument);
}
#elif defined(Q_OS_WIN)
#include <atomic>
#include <windows.h>
#include <oleauto.h>
#elif defined(PAPERCRAFT_HAS_DBUS)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QVariantMap>
#endif
#endif

namespace flippad::papercraft {

#if defined(Q_OS_WIN) && QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
namespace {

// A notificação do UI Automation precisa de um "provedor" que diga de qual janela ela vem. Este é o menor possível: responde só
// pela janela. A interface é a IRawElementProviderSimple, declarada aqui para não depender da versão do SDK; as funções são
// procuradas na hora (no Windows anterior ao 10 1709 não existem, e então não há o que fazer).
const IID kProviderId = {0xd6dd68d1, 0x86fd, 0x4332, {0x86, 0x66, 0x9a, 0xbe, 0xde, 0xa2, 0xd2, 0x4c}};

struct RawProvider : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_ProviderOptions(int* options) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPatternProvider(int pattern, IUnknown** provider) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(int property, VARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(RawProvider** provider) = 0;
    virtual ~RawProvider() = default; // (depois dos métodos do COM: a ordem deles é a do Windows)
};

using HostFromWindow = HRESULT(WINAPI*)(HWND, RawProvider**);
using RaiseNotification = HRESULT(WINAPI*)(RawProvider*, int, int, BSTR, BSTR);
using ClientsListening = BOOL(WINAPI*)();

struct Automation {
    HostFromWindow host = nullptr;
    RaiseNotification raise = nullptr;
    ClientsListening listening = nullptr;
    Automation()
    {
        if (HMODULE dll = LoadLibraryW(L"uiautomationcore.dll")) {
            host = reinterpret_cast<HostFromWindow>(reinterpret_cast<void*>(GetProcAddress(dll, "UiaHostProviderFromHwnd")));
            raise = reinterpret_cast<RaiseNotification>(reinterpret_cast<void*>(GetProcAddress(dll, "UiaRaiseNotificationEvent")));
            listening = reinterpret_cast<ClientsListening>(reinterpret_cast<void*>(GetProcAddress(dll, "UiaClientsAreListening")));
        }
    }
};

const Automation& automation()
{
    static const Automation functions;
    return functions;
}

class WindowProvider final : public RawProvider {
public:
    explicit WindowProvider(HWND window) : window_(window) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override
    {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (!IsEqualIID(id, IID_IUnknown) && !IsEqualIID(id, kProviderId))
            return E_NOINTERFACE;
        *out = static_cast<RawProvider*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ULONG(++count_); }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const long left = --count_;
        if (left == 0)
            delete this;
        return ULONG(left);
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(int* options) override
    {
        if (!options)
            return E_POINTER;
        *options = 2; // ProviderOptions_ServerSideProvider
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(int, IUnknown** provider) override
    {
        if (!provider)
            return E_POINTER;
        *provider = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(int, VARIANT* value) override
    {
        if (!value)
            return E_POINTER;
        VariantInit(value);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(RawProvider** provider) override
    {
        if (!provider)
            return E_POINTER;
        return automation().host(window_, provider);
    }

private:
    HWND window_;
    std::atomic<long> count_{1};
};

} // namespace
#endif

Announcer::Announcer(QObject* parent) : QObject(parent)
{
    wait_.setSingleShot(true);
    wait_.setInterval(140);
    connect(&wait_, &QTimer::timeout, this, &Announcer::deliver);
}

Announcer* Announcer::instance()
{
    static QPointer<Announcer> one;
    if (!one)
        one = new Announcer(QCoreApplication::instance());
    return one;
}

void Announcer::say(const QString& text, const QString& subject)
{
    if (text.trimmed().isEmpty())
        return;
    constexpr qsizetype most = 3; // mais do que isso ninguém acompanha: ficam os últimos
    next_.removeIf([&](const Notice& n) { return n.subject == subject; });
    next_.append({subject, text});
    if (next_.size() > most)
        next_.removeFirst();
    wait_.start();
}

void Announcer::sayNow(const QString& text)
{
    if (text.trimmed().isEmpty())
        return;
    next_ = {{QString(), text}};
    wait_.stop();
    deliver();
}

void Announcer::forget()
{
    next_.clear();
    wait_.stop();
}

void Announcer::deliver()
{
    QStringList parts;
    for (const Notice& n : std::as_const(next_))
        parts << n.text;
    next_.clear();
    last_ = parts.join(QStringLiteral(". "));
    if (enabled_ && QAccessible::isActive())
        toReader(last_);
    emit said(last_);
}

void Announcer::toReader(const QString& text)
{
    QWindow* window = QGuiApplication::focusWindow();
    if (!window && !QGuiApplication::topLevelWindows().isEmpty())
        window = QGuiApplication::topLevelWindows().constFirst();
    if (!window)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QAccessibleAnnouncementEvent event(window, text);
    QAccessible::updateAccessibility(&event);
#elif defined(Q_OS_ANDROID)
    // o aviso é de uma View, na linha de interface do Android
    const std::function<QVariant()> speak = [text]() -> QVariant {
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        const QJniObject androidWindow = activity.isValid() ? activity.callObjectMethod("getWindow", "()Landroid/view/Window;") : QJniObject();
        const QJniObject view = androidWindow.isValid() ? androidWindow.callObjectMethod("getDecorView", "()Landroid/view/View;") : QJniObject();
        if (view.isValid()) {
            const QJniObject words = QJniObject::fromString(text);
            view.callMethod<void>("announceForAccessibility", "(Ljava/lang/CharSequence;)V", words.object<jstring>());
        }
        return {};
    };
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread(speak);
#elif defined(Q_OS_IOS)
    const CFStringRef words = text.toCFString();
    UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification, words);
    CFRelease(words);
#elif defined(Q_OS_WIN)
    const Automation& uia = automation();
    if (!uia.raise || !uia.host || (uia.listening && !uia.listening()))
        return;
    auto* provider = new WindowProvider(reinterpret_cast<HWND>(window->winId()));
    const std::wstring words = text.toStdWString();
    BSTR shown = SysAllocStringLen(words.data(), UINT(words.size())), activity = SysAllocString(L"FlipPad.Aviso");
    uia.raise(provider, 4 /* NotificationKind_Other */, 3 /* NotificationProcessing_MostRecent */, shown, activity);
    SysFreeString(shown);
    SysFreeString(activity);
    provider->Release();
#elif defined(PAPERCRAFT_HAS_DBUS)
    // o Qt já está neste barramento, com a conexão chamada "a11y"; o sinal sai do objeto da janela
    QDBusConnection bus(QStringLiteral("a11y"));
    QAccessibleInterface* iface = QAccessible::queryAccessibleInterface(window);
    if (!bus.isConnected() || !iface)
        return;
    QDBusMessage signal = QDBusMessage::createSignal(QStringLiteral("/org/a11y/atspi/accessible/%1").arg(QAccessible::uniqueId(iface)),
                                                     QStringLiteral("org.a11y.atspi.Event.Object"), QStringLiteral("Announcement"));
    signal << QString() << 1 /* educado: não interrompe */ << 0 << QVariant::fromValue(QDBusVariant(text)) << QVariantMap();
    bus.send(signal);
#endif
}

} // namespace flippad::papercraft
