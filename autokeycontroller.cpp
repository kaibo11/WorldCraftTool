#include "autokeycontroller.h"

#include <QCoreApplication>
#include <QRandomGenerator>
#include <QSettings>
#include <Qt>

#include <algorithm>
#include <windows.h>

namespace
{
constexpr int kHotkeyId = 1;
constexpr UINT kDefaultHotkeyVirtualKey = VK_NUMPAD4;
constexpr int kMaxBoundWindows = 5;
constexpr auto kHotkeySettingsKey = "hotkey/virtualKey";
constexpr auto kSyncedKeysSettingsKey = "sync/keys";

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

AutoKeyController *AutoKeyController::s_instance = nullptr;

AutoKeyController::AutoKeyController(QObject *parent)
    : QObject(parent)
{
    s_instance = this;

    m_hotkeyVirtualKey = loadHotkeySetting();
    loadSyncedKeysSetting();
    loadPreDecorationsSetting();
    loadPreOnlySetting();

    QCoreApplication::instance()->installNativeEventFilter(this);

    if (!registerHotkey(m_hotkeyVirtualKey)) {
        m_hotkeyVirtualKey = kDefaultHotkeyVirtualKey;
        if (!registerHotkey(m_hotkeyVirtualKey)) {
            return;
        }

        saveHotkeySetting();
        updateStatus(QStringLiteral("保存的热键不可用，已回退到 %1。")
                         .arg(hotkeyTextForVirtualKey(m_hotkeyVirtualKey)));
        return;
    }

    installKeyboardHook();

    m_sendTimer.setSingleShot(true);
    connect(&m_sendTimer, &QTimer::timeout, this, &AutoKeyController::processSendQueue);

    m_repeatTimer.setInterval(33);  // 约 30Hz，模拟 Windows 自动重复速率
    connect(&m_repeatTimer, &QTimer::timeout, this, &AutoKeyController::onRepeatTimeout);

    m_bindingActive = true;
    emit bindingActiveChanged();
    updateStatus(hotkeyInstructionText());

    loadBoundWindowsAndRebind();
}

AutoKeyController::~AutoKeyController()
{
    QCoreApplication::instance()->removeNativeEventFilter(this);
    removeKeyboardHook();
    UnregisterHotKey(nullptr, kHotkeyId);
    s_instance = nullptr;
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

int AutoKeyController::boundCount() const
{
    return m_boundWindows.size();
}

bool AutoKeyController::bindingActive() const
{
    return m_bindingActive;
}

bool AutoKeyController::syncEnabled() const
{
    return m_syncEnabled;
}

QString AutoKeyController::boundWindowsText() const
{
    if (m_boundWindows.isEmpty()) {
        return QStringLiteral("尚未绑定窗口");
    }

    QStringList lines;
    for (int i = 0; i < m_boundWindows.size(); ++i) {
        const HWND hwnd = m_boundWindows.at(i);
        const QString title = IsWindow(hwnd) ? windowTitle(hwnd) : QStringLiteral("(窗口已失效)");
        lines.append(QStringLiteral("%1. %2").arg(i + 1).arg(title));
    }
    return lines.join(QStringLiteral("\n"));
}

void AutoKeyController::beginHotkeyCapture()
{
    setCapturingHotkey(true);
    updateStatus(QStringLiteral("请在本窗口按下一个键，作为新的绑定热键。"));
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
        updateStatus(QStringLiteral("该键不支持，请尝试字母、数字、功能键、方向键或小键盘键。"));
        return;
    }

    setCapturingHotkey(false);
    setHotkeyVirtualKey(virtualKey);
}

void AutoKeyController::resetBindings()
{
    m_boundWindows.clear();
    m_bindingActive = true;
    emit boundCountChanged();
    emit bindingActiveChanged();
    QSettings settings;
    settings.beginGroup(QStringLiteral("bound"));
    settings.remove(QStringLiteral(""));
    settings.endGroup();
    updateStatus(QStringLiteral("已重置全部绑定。切换到魔兽窗口后按 %1 开始绑定。").arg(hotkeyText()));
}

void AutoKeyController::finishBinding()
{
    if (!m_bindingActive) {
        return;
    }
    m_bindingActive = false;
    emit bindingActiveChanged();
    saveBoundWindowsSetting();
    if (m_boundWindows.size() >= 2) {
        updateStatus(QStringLiteral("绑定流程结束（共 %1 个窗口）。1号窗口按同步键将转发到其他窗口。").arg(m_boundWindows.size()));
    } else {
        updateStatus(QStringLiteral("绑定流程结束，但绑定窗口数不足 2 个，无法同步。请重置后重新绑定。"));
    }
}

bool AutoKeyController::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
    Q_UNUSED(eventType);
    Q_UNUSED(result);

    const auto msg = static_cast<MSG *>(message);
    if (msg->message == WM_HOTKEY && msg->wParam == kHotkeyId) {
        handleBindHotkey();
        return true;
    }

    return false;
}

void AutoKeyController::switchToBoundWindow(const int index)
{
    if (index < 0 || index >= m_boundWindows.size()) {
        return;
    }
    const HWND target = m_boundWindows.at(index);
    if (!IsWindow(target)) {
        return;
    }

    const HWND current = GetForegroundWindow();
    if (current == target) {
        return; // 已是前台
    }

    // 最小化则先恢复
    if (IsIconic(target)) {
        ShowWindow(target, SW_RESTORE);
    }

    // 解除 Windows 前台锁定：模拟一次 Alt 键按下再松开
    keybd_event(VK_MENU, 0, 0, 0);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);

    SetForegroundWindow(target);
}

void AutoKeyController::handleBindHotkey()
{
    if (!m_bindingActive) {
        updateStatus(QStringLiteral("绑定已结束。点击「重置绑定」可重新开始绑定流程。"));
        return;
    }

    if (m_boundWindows.size() >= kMaxBoundWindows) {
        finishBinding();
        return;
    }

    const HWND foregroundWindow = GetForegroundWindow();
    if (foregroundWindow == nullptr) {
        updateStatus(QStringLiteral("未检测到前台窗口，请重试。"));
        return;
    }

    DWORD processId = 0;
    GetWindowThreadProcessId(foregroundWindow, &processId);
    if (processId == GetCurrentProcessId()) {
        updateStatus(QStringLiteral("请先切换到魔兽窗口，再按 %1 进行绑定。").arg(hotkeyText()));
        return;
    }

    if (m_boundWindows.contains(foregroundWindow)) {
        updateStatus(QStringLiteral("该窗口已绑定（第 %1 个），请切换到其他魔兽窗口。")
                        .arg(m_boundWindows.indexOf(foregroundWindow) + 1));
        return;
    }

    m_boundWindows.append(foregroundWindow);
    const int count = m_boundWindows.size();
    const QString title = windowTitle(foregroundWindow);
    emit boundCountChanged();

    if (count >= kMaxBoundWindows) {
        finishBinding();
    } else {
        updateStatus(QStringLiteral("已绑定第 %1 个窗口 \"%2\"，还需 %3 个。可点「停止绑定」提前结束。")
                        .arg(count).arg(title).arg(kMaxBoundWindows - count));
    }
}

void AutoKeyController::installKeyboardHook()
{
    if (m_keyboardHook != nullptr) {
        return;
    }
    m_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, lowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
}

void AutoKeyController::removeKeyboardHook()
{
    if (m_keyboardHook != nullptr) {
        UnhookWindowsHookEx(m_keyboardHook);
        m_keyboardHook = nullptr;
    }
}

void AutoKeyController::forwardKeyToBoundWindows(const unsigned int virtualKey, const bool isKeyDown, const bool isKeyUp)
{
    if (!m_syncEnabled || m_bindingActive || m_boundWindows.size() < 2) {
        return;
    }

    if (!m_syncedKeys.contains(virtualKey)) {
        return;
    }

    const HWND foregroundWindow = GetForegroundWindow();
    if (foregroundWindow != m_boundWindows.first()) {
        return;
    }

    const bool preOnly = m_preOnlyKeys.contains(virtualKey);

    if (isKeyDown) {
        auto preIt = m_preDecorations.constFind(virtualKey);
        if (preIt != m_preDecorations.constEnd()) {
            for (const unsigned int preVk : preIt.value()) {
                enqueueBroadcast(preVk, true, 150);   // 前置键 keydown，按住至少 150ms
                enqueueBroadcast(preVk, false, 0);    // 前置键 keyup
            }
        }
        if (!preOnly) {
            enqueueBroadcast(virtualKey, true, 0);   // 原按键 keydown
        }
    }
    if (isKeyUp && !preOnly) {
        enqueueBroadcast(virtualKey, false, 0);  // 原按键 keyup
    }
}

void AutoKeyController::enqueueBroadcast(const unsigned int virtualKey, const bool isKeyDown, const int minDelayAfterMs)
{
    m_sendQueue.enqueue(SendTask{virtualKey, isKeyDown, minDelayAfterMs});
    if (!m_sendTimer.isActive()) {
        processSendQueue();
    }
}

void AutoKeyController::processSendQueue()
{
    m_repeatTimer.stop();

    if (m_sendQueue.isEmpty()) {
        m_sendTimer.stop();
        return;
    }

    const SendTask task = m_sendQueue.dequeue();
    for (int i = 1; i < m_boundWindows.size(); ++i) {
        const HWND target = m_boundWindows.at(i);
        if (!IsWindow(target)) {
            continue;
        }
        if (task.isKeyDown) {
            PostMessageW(target, WM_KEYDOWN, task.virtualKey, makeKeyLParam(task.virtualKey, false));
        } else {
            PostMessageW(target, WM_KEYUP, task.virtualKey, makeKeyLParam(task.virtualKey, true));
        }
    }

    if (!m_sendQueue.isEmpty() || task.minDelayAfterMs > 0) {
        const int baseDelay = QRandomGenerator::global()->bounded(30, 101);
        const int delay = qMax(baseDelay, task.minDelayAfterMs);

        // 前置键按住期间持续重发 keydown，模拟 Windows 自动重复
        if (task.isKeyDown && task.minDelayAfterMs > 0) {
            m_repeatKey = task.virtualKey;
            m_repeatTimer.start();
        }

        m_sendTimer.start(delay);
    }
}

void AutoKeyController::onRepeatTimeout()
{
    for (int i = 1; i < m_boundWindows.size(); ++i) {
        const HWND target = m_boundWindows.at(i);
        if (!IsWindow(target)) {
            continue;
        }
        PostMessageW(target, WM_KEYDOWN, m_repeatKey, makeKeyLParam(m_repeatKey, false));
    }
}

LRESULT CALLBACK AutoKeyController::lowLevelKeyboardProc(const int code, const WPARAM wParam, const LPARAM lParam)
{
    if (code == HC_ACTION && s_instance != nullptr) {
        const auto *kb = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lParam);
        const UINT vk = kb->vkCode;

        // F10 切换同步开关
        if (vk == VK_F10) {
            const bool isKeyDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            if (isKeyDown) {
                s_instance->m_syncEnabled = !s_instance->m_syncEnabled;
                emit s_instance->syncEnabledChanged();
                s_instance->updateStatus(s_instance->m_syncEnabled
                    ? QStringLiteral("同步已开启。")
                    : QStringLiteral("同步已停止（按 F10 重新开启）。"));
            }
            return 1; // 拦截
        }

        // Numpad 1-5 切换到对应绑定窗口
        if (vk >= VK_NUMPAD1 && vk <= VK_NUMPAD5) {
            const bool isKeyDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            if (isKeyDown) {
                s_instance->switchToBoundWindow(static_cast<int>(vk - VK_NUMPAD1));
            }
            return 1; // 拦截，不传给游戏
        }

        if (s_instance->m_syncedKeys.contains(vk)) {
            const bool isKeyDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            const bool isKeyUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
            if (isKeyDown) {
                // 有前置装饰的键：忽略 Windows 自动重复的 keydown，只处理首次按下
                const auto preIt = s_instance->m_preDecorations.constFind(vk);
                const bool hasPre = (preIt != s_instance->m_preDecorations.constEnd()) && !preIt.value().isEmpty();
                if (hasPre) {
                    if (s_instance->m_keysDown.contains(vk)) {
                        return CallNextHookEx(nullptr, code, wParam, lParam);
                    }
                    s_instance->m_keysDown.insert(vk);
                }
                s_instance->forwardKeyToBoundWindows(vk, true, false);
            } else if (isKeyUp) {
                s_instance->m_keysDown.remove(vk);
                s_instance->forwardKeyToBoundWindows(vk, false, true);
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

bool AutoKeyController::registerHotkey(const UINT virtualKey)
{
    UnregisterHotKey(nullptr, kHotkeyId);

    if (!RegisterHotKey(nullptr, kHotkeyId, MOD_NOREPEAT, virtualKey)) {
        updateStatus(QStringLiteral("注册热键 %1 失败，可能已被占用或需要管理员权限。")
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

QVariantList AutoKeyController::syncedKeys() const
{
    QList<unsigned int> keys = m_syncedKeys.values();
    std::sort(keys.begin(), keys.end());
    QVariantList out;
    out.reserve(keys.size());
    for (const unsigned int vk : keys) {
        out.append(vk);
    }
    return out;
}

QString AutoKeyController::syncedKeysDisplay() const
{
    if (m_syncedKeys.isEmpty()) {
        return QStringLiteral("无");
    }

    QList<unsigned int> keys = m_syncedKeys.values();
    std::sort(keys.begin(), keys.end());
    QStringList parts;
    parts.reserve(keys.size());
    for (const unsigned int vk : keys) {
        parts.append(hotkeyTextForVirtualKey(vk));
    }
    return parts.join(QStringLiteral(", "));
}

bool AutoKeyController::isSynced(const unsigned int virtualKey) const
{
    return m_syncedKeys.contains(virtualKey);
}

void AutoKeyController::toggleSyncedKey(const unsigned int virtualKey)
{
    setSynced(virtualKey, !m_syncedKeys.contains(virtualKey));
}

void AutoKeyController::setSynced(const unsigned int virtualKey, const bool synced)
{
    const bool wasSynced = m_syncedKeys.contains(virtualKey);
    if (synced == wasSynced) {
        return;
    }

    if (synced) {
        m_syncedKeys.insert(virtualKey);
    } else {
        m_syncedKeys.remove(virtualKey);
    }

    saveSyncedKeysSetting();
    emit syncedKeysChanged();
}

void AutoKeyController::loadSyncedKeysSetting()
{
    const QSettings settings;
    const QVariantList list = settings.value(QLatin1String(kSyncedKeysSettingsKey)).toList();
    if (list.isEmpty()) {
        for (unsigned int vk = '1'; vk <= '9'; ++vk) {
            m_syncedKeys.insert(vk);
        }
        return;
    }

    for (const QVariant &v : list) {
        bool ok = false;
        const unsigned int vk = v.toUInt(&ok);
        if (ok && vk != 0) {
            m_syncedKeys.insert(vk);
        }
    }
}

void AutoKeyController::saveSyncedKeysSetting() const
{
    QSettings settings;
    QVariantList list;
    list.reserve(m_syncedKeys.size());
    for (const unsigned int vk : m_syncedKeys) {
        list.append(vk);
    }
    settings.setValue(QLatin1String(kSyncedKeysSettingsKey), list);
    settings.sync();
}

QVariantList AutoKeyController::preDecorations(const unsigned int virtualKey) const
{
    QVariantList out;
    auto it = m_preDecorations.constFind(virtualKey);
    if (it != m_preDecorations.constEnd()) {
        out.reserve(it.value().size());
        for (const unsigned int vk : it.value()) {
            out.append(vk);
        }
    }
    return out;
}

void AutoKeyController::addPreDecoration(const unsigned int targetVk, const unsigned int preVk)
{
    m_preDecorations[targetVk].append(preVk);
    savePreDecorationsSetting(targetVk);
    emit preDecorationsChanged();
}

void AutoKeyController::removePreDecoration(const unsigned int targetVk, const int index)
{
    auto it = m_preDecorations.find(targetVk);
    if (it == m_preDecorations.end() || index < 0 || index >= it.value().size()) {
        return;
    }
    it.value().remove(index);
    if (it.value().isEmpty()) {
        m_preDecorations.erase(it);
    }
    savePreDecorationsSetting(targetVk);
    emit preDecorationsChanged();
}

void AutoKeyController::clearPreDecorations(const unsigned int targetVk)
{
    if (!m_preDecorations.contains(targetVk)) {
        return;
    }
    m_preDecorations.remove(targetVk);
    savePreDecorationsSetting(targetVk);
    emit preDecorationsChanged();
}

bool AutoKeyController::isPreOnly(const unsigned int virtualKey) const
{
    return m_preOnlyKeys.contains(virtualKey);
}

void AutoKeyController::setPreOnly(const unsigned int virtualKey, const bool preOnly)
{
    if (preOnly) {
        if (m_preOnlyKeys.contains(virtualKey)) {
            return;
        }
        m_preOnlyKeys.insert(virtualKey);
    } else {
        if (!m_preOnlyKeys.remove(virtualKey)) {
            return;
        }
    }
    QSettings settings;
    settings.beginGroup(QStringLiteral("preonly"));
    if (preOnly) {
        settings.setValue(QString::number(virtualKey), true);
    } else {
        settings.remove(QString::number(virtualKey));
    }
    settings.endGroup();
    emit preOnlyChanged();
}

QString AutoKeyController::keyLabel(const unsigned int virtualKey) const
{
    return hotkeyTextForVirtualKey(virtualKey);
}

void AutoKeyController::loadPreDecorationsSetting()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("decorations/pre"));
    const QStringList keys = settings.childKeys();
    for (const QString &key : keys) {
        bool ok = false;
        const unsigned int vk = key.toUInt(&ok);
        if (!ok) {
            continue;
        }
        const QVariantList list = settings.value(key).toList();
        QVector<unsigned int> pre;
        pre.reserve(list.size());
        for (const QVariant &v : list) {
            bool ok2 = false;
            const unsigned int preVk = v.toUInt(&ok2);
            if (ok2 && preVk != 0) {
                pre.append(preVk);
            }
        }
        if (!pre.isEmpty()) {
            m_preDecorations[vk] = std::move(pre);
        }
    }
    settings.endGroup();
}

void AutoKeyController::savePreDecorationsSetting(const unsigned int virtualKey) const
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("decorations/pre"));
    const QString key = QString::number(virtualKey);
    auto it = m_preDecorations.constFind(virtualKey);
    if (it == m_preDecorations.constEnd() || it.value().isEmpty()) {
        settings.remove(key);
    } else {
        QVariantList list;
        list.reserve(it.value().size());
        for (const unsigned int preVk : it.value()) {
            list.append(preVk);
        }
        settings.setValue(key, list);
    }
    settings.endGroup();
    settings.sync();
}

void AutoKeyController::loadPreOnlySetting()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("preonly"));
    const QStringList keys = settings.childKeys();
    for (const QString &key : keys) {
        bool ok = false;
        const unsigned int vk = key.toUInt(&ok);
        if (ok && settings.value(key).toBool()) {
            m_preOnlyKeys.insert(vk);
        }
    }
    settings.endGroup();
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
        updateStatus(QStringLiteral("绑定热键仍为 %1。").arg(hotkeyText()));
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
    updateStatus(QStringLiteral("绑定热键已改为 %1。%2").arg(hotkeyText(), hotkeyInstructionText()));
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
    return QStringLiteral("切换到魔兽窗口后按 %1 绑定窗口，最多绑定 %2 个。绑定满后，1号窗口按 1-9 会同步到其他窗口。")
        .arg(hotkeyText()).arg(kMaxBoundWindows);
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

QString AutoKeyController::windowTitle(HWND windowHandle) const
{
    const int length = GetWindowTextLengthW(windowHandle);
    if (length <= 0) {
        return QStringLiteral("无标题窗口");
    }

    wchar_t *buffer = new wchar_t[length + 1];
    buffer[0] = L'\0';
    GetWindowTextW(windowHandle, buffer, length + 1);
    const QString title = QString::fromWCharArray(buffer);
    delete[] buffer;
    return title;
}

static QString processNameForWindow(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) {
        return {};
    }
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) {
        return {};
    }
    wchar_t buf[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    if (!QueryFullProcessImageNameW(process, 0, buf, &size)) {
        CloseHandle(process);
        return {};
    }
    CloseHandle(process);
    const QString path = QString::fromWCharArray(buf);
    const int slash = path.lastIndexOf(QLatin1Char('\\'));
    return slash >= 0 ? path.mid(slash + 1) : path;
}

struct RebindMatchItem {
    QString targetTitle;
    QString targetProcess;
    HWND foundHwnd = nullptr;
};

struct RebindContext {
    QVector<RebindMatchItem> *items = nullptr;
    int matchedCount = 0;
};

BOOL CALLBACK AutoKeyController::enumWindowsProc(const HWND hwnd, const LPARAM lParam)
{
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    if (GetWindowTextLengthW(hwnd) == 0) {
        return TRUE;
    }

    auto *ctx = reinterpret_cast<RebindContext *>(lParam);
    if (!ctx || !ctx->items) {
        return TRUE;
    }

    const QString title = [hwnd]() -> QString {
        const int len = GetWindowTextLengthW(hwnd);
        if (len <= 0) return {};
        wchar_t *buf = new wchar_t[len + 1];
        buf[0] = L'\0';
        GetWindowTextW(hwnd, buf, len + 1);
        QString s = QString::fromWCharArray(buf);
        delete[] buf;
        return s;
    }();
    if (title.isEmpty()) {
        return TRUE;
    }

    const QString procName = processNameForWindow(hwnd);

    for (auto &item : *ctx->items) {
        if (item.foundHwnd != nullptr) {
            continue;
        }
        if (item.targetTitle == title && item.targetProcess == procName) {
            item.foundHwnd = hwnd;
            ctx->matchedCount++;
            if (ctx->matchedCount >= ctx->items->size()) {
                return FALSE;
            }
            break;
        }
    }

    return TRUE;
}

void AutoKeyController::saveBoundWindowsSetting() const
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("bound"));
    settings.setValue(QStringLiteral("count"), m_boundWindows.size());
    for (int i = 0; i < m_boundWindows.size(); ++i) {
        const HWND hwnd = m_boundWindows.at(i);
        settings.setValue(QStringLiteral("hwnd_%1").arg(i), reinterpret_cast<qulonglong>(hwnd));
        settings.setValue(QStringLiteral("title_%1").arg(i), windowTitle(hwnd));
        settings.setValue(QStringLiteral("process_%1").arg(i), processNameForWindow(hwnd));
    }
    settings.endGroup();
}

void AutoKeyController::loadBoundWindowsAndRebind()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("bound"));
    const int count = settings.value(QStringLiteral("count"), 0).toInt();
    if (count <= 0) {
        settings.endGroup();
        return;
    }

    // 读取保存的窗口信息
    struct SavedWindow {
        qulonglong savedHwnd = 0;
        QString title;
        QString process;
        HWND hwnd = nullptr;
    };
    QVector<SavedWindow> saved;
    saved.reserve(count);
    for (int i = 0; i < count; ++i) {
        SavedWindow sw;
        sw.savedHwnd = settings.value(QStringLiteral("hwnd_%1").arg(i)).toULongLong();
        sw.title = settings.value(QStringLiteral("title_%1").arg(i)).toString();
        sw.process = settings.value(QStringLiteral("process_%1").arg(i)).toString();
        if (sw.title.isEmpty() || sw.process.isEmpty()) {
            continue;
        }
        saved.append(sw);
    }
    settings.endGroup();

    if (saved.isEmpty()) {
        return;
    }

    // 第一步：用保存的 HWND 直接验证（HWND 在窗口未关闭时保持有效）
    for (auto &sw : saved) {
        const HWND hwnd = reinterpret_cast<HWND>(sw.savedHwnd);
        if (hwnd && IsWindow(hwnd) && windowTitle(hwnd) == sw.title) {
            sw.hwnd = hwnd;
        }
    }

    // 第二步：HWND 失效的，用 EnumWindows 按标题+进程名找回
    bool needEnum = false;
    for (const auto &sw : saved) {
        if (sw.hwnd == nullptr) {
            needEnum = true;
            break;
        }
    }
    if (needEnum) {
        // 收集需要找回的条目
        QVector<RebindMatchItem> items;
        for (int i = 0; i < saved.size(); ++i) {
            if (saved[i].hwnd == nullptr) {
                RebindMatchItem item;
                item.targetTitle = saved[i].title;
                item.targetProcess = saved[i].process;
                items.append(item);
            }
        }
        RebindContext ctx;
        ctx.items = &items;
        ctx.matchedCount = 0;
        EnumWindows(&AutoKeyController::enumWindowsProc, reinterpret_cast<LPARAM>(&ctx));

        // 把找回的结果填回
        int itemIdx = 0;
        for (auto &sw : saved) {
            if (sw.hwnd == nullptr) {
                sw.hwnd = items[itemIdx].foundHwnd;
                ++itemIdx;
            }
        }
    }

    // 按保存顺序组装绑定列表
    m_boundWindows.clear();
    for (const auto &sw : saved) {
        if (sw.hwnd != nullptr) {
            m_boundWindows.append(sw.hwnd);
        }
    }

    if (m_boundWindows.isEmpty()) {
        return;
    }

    if (m_boundWindows.size() >= 2) {
        m_bindingActive = false;
        emit bindingActiveChanged();
        emit boundCountChanged();
        updateStatus(QStringLiteral("已自动找回 %1 个窗口并绑定，进入同步模式。")
                         .arg(m_boundWindows.size()));
    } else {
        m_bindingActive = true;
        emit bindingActiveChanged();
        emit boundCountChanged();
        updateStatus(QStringLiteral("已找回 %1 个窗口，还需手动绑定更多。")
                         .arg(m_boundWindows.size()));
    }
}
