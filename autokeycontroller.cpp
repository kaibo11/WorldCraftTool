#include "autokeycontroller.h"

#include <QCoreApplication>
#include <QSettings>
#include <Qt>

#include <windows.h>

namespace
{
constexpr int kHotkeyId = 1;
constexpr UINT kDefaultHotkeyVirtualKey = VK_NUMPAD4;
constexpr WPARAM kSendVirtualKey = '1';
constexpr DWORD kTargetProcessIdCurrent = 0;
constexpr auto kHotkeySettingsKey = "hotkey/virtualKey";

LPARAM makeKeyLParam(const UINT virtualKey, const bool isKeyUp)
{
    const UINT scanCode = MapVirtualKeyW(virtualKey, MAPVK_VK_TO_VSC);
    LPARAM lParam = 1 | (static_cast<LPARAM>(scanCode) << 16);
    if (isKeyUp) {
        lParam |= (1LL << 30) | (1LL << 31);
    }

    return lParam;
}
}

AutoKeyController::AutoKeyController(QObject *parent)
    : QObject(parent)
{
    m_hotkeyVirtualKey = loadHotkeySetting();

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        if (m_targetWindow == nullptr) {
            return;
        }

        const auto targetWindow = static_cast<HWND>(m_targetWindow);
        if (!IsWindow(targetWindow)) {
            m_timer.stop();
            m_targetWindow = nullptr;
            updateStatus(QStringLiteral("Target window is no longer valid. Press %1 again on the target window.").arg(hotkeyText()));
            return;
        }

        sendKeyOne();
        const QString title = windowTitle(m_targetWindow);
        updateStatus(QStringLiteral("Sending key 1 to locked window \"%1\" once per second, even in background.").arg(title));
    });

    QCoreApplication::instance()->installNativeEventFilter(this);

    if (!registerHotkey(m_hotkeyVirtualKey)) {
        m_hotkeyVirtualKey = kDefaultHotkeyVirtualKey;
        if (!registerHotkey(m_hotkeyVirtualKey)) {
            return;
        }

        saveHotkeySetting();
        updateStatus(QStringLiteral("Saved hotkey was unavailable, so the app fell back to %1.")
                         .arg(hotkeyTextForVirtualKey(m_hotkeyVirtualKey)));
        return;
    }

    updateStatus(hotkeyInstructionText());
}

AutoKeyController::~AutoKeyController()
{
    QCoreApplication::instance()->removeNativeEventFilter(this);
    UnregisterHotKey(nullptr, kHotkeyId);
}

bool AutoKeyController::capturingHotkey() const
{
    return m_capturingHotkey;
}

QString AutoKeyController::hotkeyText() const
{
    return hotkeyTextForVirtualKey(m_hotkeyVirtualKey);
}

QString AutoKeyController::statusText() const
{
    return m_statusText;
}

void AutoKeyController::beginHotkeyCapture()
{
    setCapturingHotkey(true);
    updateStatus(QStringLiteral("Press a key in this window to set a new global hotkey."));
}

void AutoKeyController::cancelHotkeyCapture()
{
    setCapturingHotkey(false);
    updateStatus(hotkeyInstructionText());
}

void AutoKeyController::setHotkeyFromQtKey(const int qtKey, const int qtModifiers)
{
    if (!m_capturingHotkey) {
        return;
    }

    const UINT virtualKey = virtualKeyFromQtKey(qtKey, qtModifiers);
    if (virtualKey == 0) {
        setCapturingHotkey(false);
        updateStatus(QStringLiteral("That key is not supported. Try letters, numbers, function keys, arrows, or numpad keys."));
        return;
    }

    setCapturingHotkey(false);
    setHotkeyVirtualKey(virtualKey);
}

bool AutoKeyController::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
    Q_UNUSED(eventType);
    Q_UNUSED(result);

    const auto msg = static_cast<MSG *>(message);
    if (msg->message == WM_HOTKEY && msg->wParam == kHotkeyId) {
        handleHotkey();
        return true;
    }

    return false;
}

void AutoKeyController::handleHotkey()
{
    const HWND foregroundWindow = GetForegroundWindow();
    if (foregroundWindow == nullptr) {
        updateStatus(QStringLiteral("No foreground window detected. Try again."));
        return;
    }

    DWORD processId = kTargetProcessIdCurrent;
    GetWindowThreadProcessId(foregroundWindow, &processId);
    if (processId == GetCurrentProcessId()) {
        updateStatus(QStringLiteral("Focus the target program window before pressing %1.").arg(hotkeyText()));
        return;
    }

    if (m_timer.isActive() && m_targetWindow == foregroundWindow) {
        m_timer.stop();
        m_targetWindow = nullptr;
        updateStatus(QStringLiteral("Stopped. Focus a target window and press %1 to start again.").arg(hotkeyText()));
        return;
    }

    m_targetWindow = foregroundWindow;
    m_timer.start();

    const QString title = windowTitle(m_targetWindow);
    updateStatus(QStringLiteral("Locked window \"%1\". Key 1 will be sent once per second in background.").arg(title));
}

bool AutoKeyController::registerHotkey(const UINT virtualKey)
{
    UnregisterHotKey(nullptr, kHotkeyId);

    if (!RegisterHotKey(nullptr, kHotkeyId, MOD_NOREPEAT, virtualKey)) {
        updateStatus(QStringLiteral("Failed to register hotkey %1. It may already be in use or need administrator rights.")
                         .arg(hotkeyTextForVirtualKey(virtualKey)));
        return false;
    }

    return true;
}

UINT AutoKeyController::loadHotkeySetting() const
{
    const QSettings settings;
    bool ok = false;
    const uint storedVirtualKey = settings.value(QLatin1String(kHotkeySettingsKey), kDefaultHotkeyVirtualKey).toUInt(&ok);
    if (!ok || storedVirtualKey == 0) {
        return kDefaultHotkeyVirtualKey;
    }

    return storedVirtualKey;
}

void AutoKeyController::saveHotkeySetting() const
{
    QSettings settings;
    settings.setValue(QLatin1String(kHotkeySettingsKey), m_hotkeyVirtualKey);
    settings.sync();
}

void AutoKeyController::sendKeyOne()
{
    if (m_targetWindow == nullptr) {
        return;
    }

    const auto targetWindow = static_cast<HWND>(m_targetWindow);
    PostMessageW(targetWindow, WM_KEYDOWN, kSendVirtualKey, makeKeyLParam(kSendVirtualKey, false));
    PostMessageW(targetWindow, WM_KEYUP, kSendVirtualKey, makeKeyLParam(kSendVirtualKey, true));
}

void AutoKeyController::setCapturingHotkey(const bool capturing)
{
    if (m_capturingHotkey == capturing) {
        return;
    }

    m_capturingHotkey = capturing;
    emit capturingHotkeyChanged();
}

void AutoKeyController::setHotkeyVirtualKey(const UINT virtualKey)
{
    if (virtualKey == m_hotkeyVirtualKey) {
        updateStatus(QStringLiteral("Hotkey stays on %1.").arg(hotkeyText()));
        return;
    }

    const UINT previousVirtualKey = m_hotkeyVirtualKey;
    if (!registerHotkey(virtualKey)) {
        registerHotkey(previousVirtualKey);
        return;
    }

    m_hotkeyVirtualKey = virtualKey;
    saveHotkeySetting();
    emit hotkeyTextChanged();
    updateStatus(QStringLiteral("Hotkey changed to %1. %2").arg(hotkeyText(), hotkeyInstructionText()));
}

void AutoKeyController::updateStatus(const QString &statusText)
{
    if (m_statusText == statusText) {
        return;
    }

    m_statusText = statusText;
    emit statusTextChanged();
}

QString AutoKeyController::hotkeyInstructionText() const
{
    return QStringLiteral("Switch to the target window, then press %1 to start sending key 1 every second in background.")
        .arg(hotkeyText());
}

UINT AutoKeyController::virtualKeyFromQtKey(const int qtKey, const int qtModifiers)
{
    const bool isKeypad = (qtModifiers & Qt::KeypadModifier) != 0;

    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        if (isKeypad) {
            return static_cast<UINT>(VK_NUMPAD0 + (qtKey - Qt::Key_0));
        }

        return static_cast<UINT>('0' + (qtKey - Qt::Key_0));
    }

    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return static_cast<UINT>('A' + (qtKey - Qt::Key_A));
    }

    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F12) {
        return static_cast<UINT>(VK_F1 + (qtKey - Qt::Key_F1));
    }

    switch (qtKey) {
    case Qt::Key_Escape:
        return VK_ESCAPE;
    case Qt::Key_Tab:
        return VK_TAB;
    case Qt::Key_Backspace:
        return VK_BACK;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return VK_RETURN;
    case Qt::Key_Space:
        return VK_SPACE;
    case Qt::Key_Left:
        return VK_LEFT;
    case Qt::Key_Up:
        return VK_UP;
    case Qt::Key_Right:
        return VK_RIGHT;
    case Qt::Key_Down:
        return VK_DOWN;
    case Qt::Key_Home:
        return VK_HOME;
    case Qt::Key_End:
        return VK_END;
    case Qt::Key_PageUp:
        return VK_PRIOR;
    case Qt::Key_PageDown:
        return VK_NEXT;
    case Qt::Key_Insert:
        return VK_INSERT;
    case Qt::Key_Delete:
        return VK_DELETE;
    case Qt::Key_Clear:
        return VK_CLEAR;
    case Qt::Key_Minus:
        if (isKeypad) {
            return VK_SUBTRACT;
        }
        return VK_OEM_MINUS;
    case Qt::Key_Equal:
        return VK_OEM_PLUS;
    case Qt::Key_Comma:
        if (isKeypad) {
            return VK_DECIMAL;
        }
        return VK_OEM_COMMA;
    case Qt::Key_Period:
        if (isKeypad) {
            return VK_DECIMAL;
        }
        return VK_OEM_PERIOD;
    case Qt::Key_Slash:
        if (isKeypad) {
            return VK_DIVIDE;
        }
        return VK_OEM_2;
    case Qt::Key_Semicolon:
        return VK_OEM_1;
    case Qt::Key_Apostrophe:
        return VK_OEM_7;
    case Qt::Key_BracketLeft:
        return VK_OEM_4;
    case Qt::Key_BracketRight:
        return VK_OEM_6;
    case Qt::Key_Backslash:
        return VK_OEM_5;
    case Qt::Key_QuoteLeft:
        return VK_OEM_3;
    case Qt::Key_Asterisk:
        if (isKeypad) {
            return VK_MULTIPLY;
        }
        return VK_MULTIPLY;
    case Qt::Key_Plus:
        if (isKeypad) {
            return VK_ADD;
        }
        return VK_ADD;
    default:
        return 0;
    }
}

QString AutoKeyController::hotkeyTextForVirtualKey(const UINT virtualKey)
{
    if (virtualKey >= '0' && virtualKey <= '9') {
        return QString(QChar::fromLatin1(static_cast<char>(virtualKey)));
    }

    if (virtualKey >= 'A' && virtualKey <= 'Z') {
        return QString(QChar::fromLatin1(static_cast<char>(virtualKey)));
    }

    if (virtualKey >= VK_F1 && virtualKey <= VK_F12) {
        return QStringLiteral("F%1").arg(virtualKey - VK_F1 + 1);
    }

    switch (virtualKey) {
    case VK_ESCAPE:
        return QStringLiteral("Esc");
    case VK_TAB:
        return QStringLiteral("Tab");
    case VK_BACK:
        return QStringLiteral("Backspace");
    case VK_RETURN:
        return QStringLiteral("Enter");
    case VK_SPACE:
        return QStringLiteral("Space");
    case VK_LEFT:
        return QStringLiteral("Left");
    case VK_UP:
        return QStringLiteral("Up");
    case VK_RIGHT:
        return QStringLiteral("Right");
    case VK_DOWN:
        return QStringLiteral("Down");
    case VK_HOME:
        return QStringLiteral("Home");
    case VK_END:
        return QStringLiteral("End");
    case VK_PRIOR:
        return QStringLiteral("Page Up");
    case VK_NEXT:
        return QStringLiteral("Page Down");
    case VK_INSERT:
        return QStringLiteral("Insert");
    case VK_DELETE:
        return QStringLiteral("Delete");
    case VK_CLEAR:
        return QStringLiteral("Clear");
    case VK_OEM_MINUS:
        return QStringLiteral("-");
    case VK_OEM_PLUS:
        return QStringLiteral("=");
    case VK_OEM_COMMA:
        return QStringLiteral(",");
    case VK_OEM_PERIOD:
        return QStringLiteral(".");
    case VK_OEM_2:
        return QStringLiteral("/");
    case VK_OEM_1:
        return QStringLiteral(";");
    case VK_OEM_7:
        return QStringLiteral("'");
    case VK_OEM_4:
        return QStringLiteral("[");
    case VK_OEM_6:
        return QStringLiteral("]");
    case VK_OEM_5:
        return QStringLiteral("\\");
    case VK_OEM_3:
        return QStringLiteral("`");
    case VK_NUMPAD0:
        return QStringLiteral("Numpad 0");
    case VK_NUMPAD1:
        return QStringLiteral("Numpad 1");
    case VK_NUMPAD2:
        return QStringLiteral("Numpad 2");
    case VK_NUMPAD3:
        return QStringLiteral("Numpad 3");
    case VK_NUMPAD4:
        return QStringLiteral("Numpad 4");
    case VK_NUMPAD5:
        return QStringLiteral("Numpad 5");
    case VK_NUMPAD6:
        return QStringLiteral("Numpad 6");
    case VK_NUMPAD7:
        return QStringLiteral("Numpad 7");
    case VK_NUMPAD8:
        return QStringLiteral("Numpad 8");
    case VK_NUMPAD9:
        return QStringLiteral("Numpad 9");
    case VK_MULTIPLY:
        return QStringLiteral("Numpad *");
    case VK_ADD:
        return QStringLiteral("Numpad +");
    case VK_SUBTRACT:
        return QStringLiteral("Numpad -");
    case VK_DECIMAL:
        return QStringLiteral("Numpad .");
    case VK_DIVIDE:
        return QStringLiteral("Numpad /");
    default:
        return QStringLiteral("VK %1").arg(virtualKey);
    }
}

QString AutoKeyController::windowTitle(void *windowHandle) const
{
    const auto hwnd = static_cast<HWND>(windowHandle);
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0) {
        return QStringLiteral("Untitled Window");
    }

    wchar_t *buffer = new wchar_t[length + 1];
    buffer[0] = L'\0';
    GetWindowTextW(hwnd, buffer, length + 1);
    const QString title = QString::fromWCharArray(buffer);
    delete[] buffer;
    return title;
}
