#include "autokeycontroller.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QStringConverter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>
#include <Qt>

#include <algorithm>
#include <windows.h>

namespace
{
constexpr int kHotkeyId = 1;
constexpr UINT kDefaultHotkeyVirtualKey = VK_NUMPAD4;
constexpr int kMaxBoundWindows = 5;
constexpr auto kHotkeySettingsKey = "hotkey/virtualKey";
constexpr auto kCharacterNamesSettingsKey = "autobind/characterNames";
constexpr auto kSyncedKeysSettingsKey = "sync/keys";
constexpr auto kRoundRobinKeysSettingsKey = "sync/roundRobinKeys";

LPARAM makeMouseLParam(const HWND target, const POINT &screenPoint)
{
    POINT clientPoint = screenPoint;
    ScreenToClient(target, &clientPoint);
    return MAKELPARAM(clientPoint.x, clientPoint.y);
}

LPARAM makeKeyLParam(const UINT virtualKey, const bool isKeyUp)
{
    const UINT scanCode = MapVirtualKeyW(virtualKey, MAPVK_VK_TO_VSC);
    LPARAM lParam = 1 | (static_cast<LPARAM>(scanCode) << 16);
    if (isKeyUp) {
        lParam |= (1LL << 30) | (1LL << 31);
    }

    return lParam;
}

QString safeFileName(QString value)
{
    value.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    value.replace(QLatin1Char(' '), QLatin1Char('_'));
    if (value.isEmpty()) {
        return QStringLiteral("window");
    }
    return value.left(60);
}

void activateWindowForCapture(const HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) {
        return;
    }

    if (IsIconic(hwnd)) {
        ShowWindow(hwnd, SW_RESTORE);
    }

    keybd_event(VK_MENU, 0, 0, 0);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
    SetForegroundWindow(hwnd);
    Sleep(180);
}

QImage drawRoiOverlay(const QImage &image, const QRect &roi)
{
    if (image.isNull()) {
        return {};
    }

    QImage marked = image.copy();
    if (!roi.isValid()) {
        return marked;
    }

    QPainter painter(&marked);
    painter.setRenderHint(QPainter::Antialiasing, false);
    QPen pen(QColor(255, 64, 64));
    pen.setWidth(3);
    painter.setPen(pen);
    painter.drawRect(roi.adjusted(1, 1, -2, -2));
    return marked;
}
}

AutoKeyController *AutoKeyController::s_instance = nullptr;

AutoKeyController::AutoKeyController(QObject *parent)
    : QObject(parent)
{
    s_instance = this;

    m_hotkeyVirtualKey = loadHotkeySetting();
    loadCharacterNamesSetting();
    loadSyncedKeysSetting();
    loadRoundRobinKeysSetting();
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
    installMouseHook();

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
    removeMouseHook();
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

QVariantList AutoKeyController::characterNames() const
{
    QVariantList out;
    out.reserve(m_characterNames.size());
    for (const QString &name : m_characterNames) {
        out.append(name);
    }
    return out;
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
    m_activeSyncTargets.clear();
    m_repeatTargets.clear();
    m_repeatTimer.stop();
    m_nextRoundRobinIndex = 1;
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
        updateStatus(QStringLiteral("绑定流程结束（共 %1 个窗口）。可在同步键设置中为每个键分别选择广播或轮询。")
                         .arg(m_boundWindows.size()));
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

void AutoKeyController::applyBoundWindows(const QVector<HWND> &boundWindows, const bool stopBindingWhenEnough)
{
    m_boundWindows = boundWindows;
    m_activeSyncTargets.clear();
    m_repeatTargets.clear();
    m_repeatTimer.stop();
    m_nextRoundRobinIndex = 1;

    if (stopBindingWhenEnough && m_boundWindows.size() >= 2) {
        m_bindingActive = false;
    } else {
        m_bindingActive = m_boundWindows.size() < kMaxBoundWindows;
    }

    emit boundCountChanged();
    emit bindingActiveChanged();
    saveBoundWindowsSetting();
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

QVector<int> AutoKeyController::allSecondaryTargetIndexes() const
{
    QVector<int> targets;
    for (int i = 1; i < m_boundWindows.size(); ++i) {
        if (IsWindow(m_boundWindows.at(i))) {
            targets.append(i);
        }
    }
    return targets;
}

QVector<int> AutoKeyController::activeTargetsForVirtualKey(const unsigned int virtualKey, const bool isPress)
{
    if (!m_roundRobinKeys.contains(virtualKey)) {
        return allSecondaryTargetIndexes();
    }

    if (!isPress) {
        const QVector<int> targets = m_activeSyncTargets.take(virtualKey);
        return targets;
    }

    const auto existing = m_activeSyncTargets.constFind(virtualKey);
    if (existing != m_activeSyncTargets.constEnd()) {
        return existing.value();
    }

    const QVector<int> availableTargets = allSecondaryTargetIndexes();
    if (availableTargets.isEmpty()) {
        return {};
    }

    if (m_nextRoundRobinIndex < 1 || m_nextRoundRobinIndex >= m_boundWindows.size()) {
        m_nextRoundRobinIndex = 1;
    }

    int chosenIndex = -1;
    for (int offset = 0; offset < availableTargets.size(); ++offset) {
        const int candidate = 1 + ((m_nextRoundRobinIndex - 1 + offset) % availableTargets.size());
        if (availableTargets.contains(candidate)) {
            chosenIndex = candidate;
            break;
        }
    }

    if (chosenIndex == -1) {
        chosenIndex = availableTargets.first();
    }

    m_nextRoundRobinIndex = chosenIndex + 1;
    if (m_nextRoundRobinIndex >= m_boundWindows.size()) {
        m_nextRoundRobinIndex = 1;
    }

    const QVector<int> targets{chosenIndex};
    m_activeSyncTargets.insert(virtualKey, targets);
    return targets;
}

bool AutoKeyController::isValidSyncModeValue(const int mode)
{
    return mode == 0 || mode == 1;
}

bool AutoKeyController::isLikelyWowProcessName(const QString &processName)
{
    return processName.contains(QStringLiteral("wow"), Qt::CaseInsensitive);
}

QString AutoKeyController::normalizeOcrText(const QString &text)
{
    QString normalized;
    normalized.reserve(text.size());
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber()) {
            normalized.append(ch);
        }
    }
    return normalized;
}

QRect AutoKeyController::autoBindNameRegion(const QSize &imageSize)
{
    const int width = imageSize.width();
    const int height = imageSize.height();
    const int x = static_cast<int>(width * 0.28);
    const int y = static_cast<int>(height * 0.63);
    const int w = static_cast<int>(width * 0.22);
    const int h = static_cast<int>(height * 0.12);
    return QRect(x, y, w, h).intersected(QRect(QPoint(0, 0), imageSize));
}

QString AutoKeyController::processNameForWindow(const HWND hwnd)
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

QImage AutoKeyController::captureWindowClientImage(const HWND hwnd)
{
    RECT rect = {};
    if (!GetClientRect(hwnd, &rect)) {
        return {};
    }

    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return {};
    }

    const HDC windowDc = GetDC(hwnd);
    if (!windowDc) {
        return {};
    }

    const HDC memoryDc = CreateCompatibleDC(windowDc);
    if (!memoryDc) {
        ReleaseDC(hwnd, windowDc);
        return {};
    }

    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(windowDc, &bitmapInfo, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        DeleteDC(memoryDc);
        ReleaseDC(hwnd, windowDc);
        return {};
    }

    const HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
    bool copied = PrintWindow(hwnd, memoryDc, PW_CLIENTONLY);
    if (!copied) {
        copied = BitBlt(memoryDc, 0, 0, width, height, windowDc, 0, 0, SRCCOPY | CAPTUREBLT);
    }

    QImage image;
    if (copied) {
        image = QImage(static_cast<const uchar *>(bits), width, height, width * 4, QImage::Format_ARGB32).copy();
    }

    SelectObject(memoryDc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memoryDc);
    ReleaseDC(hwnd, windowDc);
    return image;
}

QImage AutoKeyController::captureWindowClientImageFromScreen(const HWND hwnd)
{
    RECT clientRect = {};
    if (!GetClientRect(hwnd, &clientRect)) {
        return {};
    }

    POINT topLeft{clientRect.left, clientRect.top};
    POINT bottomRight{clientRect.right, clientRect.bottom};
    if (!ClientToScreen(hwnd, &topLeft) || !ClientToScreen(hwnd, &bottomRight)) {
        return {};
    }

    const int width = bottomRight.x - topLeft.x;
    const int height = bottomRight.y - topLeft.y;
    if (width <= 0 || height <= 0) {
        return {};
    }

    const HDC screenDc = GetDC(nullptr);
    if (!screenDc) {
        return {};
    }

    const HDC memoryDc = CreateCompatibleDC(screenDc);
    if (!memoryDc) {
        ReleaseDC(nullptr, screenDc);
        return {};
    }

    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = width;
    bitmapInfo.bmiHeader.biHeight = -height;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(screenDc, &bitmapInfo, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        DeleteDC(memoryDc);
        ReleaseDC(nullptr, screenDc);
        return {};
    }

    const HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
    const bool copied = BitBlt(memoryDc, 0, 0, width, height, screenDc, topLeft.x, topLeft.y, SRCCOPY | CAPTUREBLT);

    QImage image;
    if (copied) {
        image = QImage(static_cast<const uchar *>(bits), width, height, width * 4, QImage::Format_ARGB32).copy();
    }

    SelectObject(memoryDc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memoryDc);
    ReleaseDC(nullptr, screenDc);
    return image;
}

void AutoKeyController::loadRoundRobinKeysSetting()
{
    const QSettings settings;
    const QVariantList list = settings.value(QLatin1String(kRoundRobinKeysSettingsKey)).toList();
    for (const QVariant &v : list) {
        bool ok = false;
        const unsigned int vk = v.toUInt(&ok);
        if (ok && vk != 0) {
            m_roundRobinKeys.insert(vk);
        }
    }
}

QString AutoKeyController::characterName(const int index) const
{
    if (index < 0 || index >= m_characterNames.size()) {
        return {};
    }
    return m_characterNames.at(index);
}

void AutoKeyController::setCharacterName(const int index, const QString &name)
{
    if (index < 0 || index >= m_characterNames.size()) {
        return;
    }

    const QString trimmed = name.trimmed();
    if (m_characterNames.at(index) == trimmed) {
        return;
    }

    m_characterNames[index] = trimmed;
    saveCharacterNamesSetting();
    emit characterNamesChanged();
}

void AutoKeyController::autoBindWindows()
{
    bool hasConfiguredName = false;
    for (const QString &name : m_characterNames) {
        if (!name.trimmed().isEmpty()) {
            hasConfiguredName = true;
            break;
        }
    }

    if (!hasConfiguredName) {
        updateStatus(QStringLiteral("请先填写至少一个角色名，再执行一键绑定。"));
        return;
    }

    QString scanError;
    const QVector<AutoBindScanItem> items = collectAutoBindScanItems(&scanError);
    if (items.isEmpty()) {
        updateStatus(scanError.isEmpty()
                         ? QStringLiteral("未找到可识别的魔兽窗口。")
                         : scanError);
        return;
    }

    QVector<HWND> matchedWindows(m_characterNames.size(), nullptr);
    QStringList unmatchedNames;

    for (const AutoBindScanItem &item : items) {
        if (item.normalizedText.isEmpty()) {
            continue;
        }

        for (int i = 0; i < m_characterNames.size(); ++i) {
            if (matchedWindows.at(i) != nullptr) {
                continue;
            }

            const QString expected = m_characterNames.at(i).trimmed();
            if (expected.isEmpty()) {
                continue;
            }

            const QString expectedNormalized = normalizeOcrText(expected);
            if (expectedNormalized.isEmpty()) {
                continue;
            }

            if (item.normalizedText.contains(expectedNormalized) || expectedNormalized.contains(item.normalizedText)) {
                matchedWindows[i] = item.hwnd;
                break;
            }
        }
    }

    QVector<HWND> boundWindows;
    boundWindows.reserve(m_characterNames.size());
    for (int i = 0; i < m_characterNames.size(); ++i) {
        const QString expected = m_characterNames.at(i).trimmed();
        if (expected.isEmpty()) {
            continue;
        }

        const HWND matched = matchedWindows.at(i);
        if (matched != nullptr) {
            boundWindows.append(matched);
        } else {
            unmatchedNames.append(expected);
        }
    }

    if (boundWindows.isEmpty()) {
        updateStatus(QStringLiteral("一键绑定失败：没有识别到任何目标角色名。\n未找到角色：%1\n请点击“测试识别”或“导出识别截图”查看当前截图与 OCR 结果。")
                         .arg(unmatchedNames.isEmpty()
                                  ? QStringLiteral("(未填写角色名)")
                                  : unmatchedNames.join(QStringLiteral("、"))));
        return;
    }

    applyBoundWindows(boundWindows, true);

    if (unmatchedNames.isEmpty()) {
        updateStatus(QStringLiteral("一键绑定完成，已按角色名顺序绑定 %1 个窗口。").arg(int(boundWindows.size())));
    } else {
        updateStatus(QStringLiteral("一键绑定完成，成功 %1 个。\n未找到角色：%2")
                         .arg(int(boundWindows.size()))
                         .arg(unmatchedNames.join(QStringLiteral("、"))));
    }
}

void AutoKeyController::testAutoBindRecognition()
{
    QString scanError;
    const QVector<AutoBindScanItem> items = collectAutoBindScanItems(false, &scanError);
    if (items.isEmpty()) {
        updateStatus(scanError.isEmpty()
                         ? QStringLiteral("测试识别失败：没有找到可识别的魔兽窗口。")
                         : scanError);
        return;
    }

    QStringList lines;
    lines.reserve(items.size());
    for (int i = 0; i < items.size(); ++i) {
        const AutoBindScanItem &item = items.at(i);
        const QString recognized = item.recognizedText.isEmpty()
            ? QStringLiteral("(空)")
            : item.recognizedText.simplified();
        lines.append(QStringLiteral("%1. %2 -> %3")
                         .arg(i + 1)
                         .arg(item.windowTitle.isEmpty() ? QStringLiteral("无标题窗口") : item.windowTitle)
                         .arg(recognized));
    }

    updateStatus(QStringLiteral("测试识别完成，共扫描 %1 个窗口：\n%2")
                     .arg(items.size())
                     .arg(lines.join(QStringLiteral("\n"))));
}

void AutoKeyController::testAutoBindRecognitionForeground()
{
    QString scanError;
    const QVector<AutoBindScanItem> items = collectAutoBindScanItems(true, &scanError);
    if (items.isEmpty()) {
        updateStatus(scanError.isEmpty()
                         ? QStringLiteral("前台测试识别失败：没有找到可识别的魔兽窗口。")
                         : scanError);
        return;
    }

    QStringList lines;
    lines.reserve(items.size());
    for (int i = 0; i < items.size(); ++i) {
        const AutoBindScanItem &item = items.at(i);
        const QString recognized = item.recognizedText.isEmpty()
            ? QStringLiteral("(空)")
            : item.recognizedText.simplified();
        lines.append(QStringLiteral("%1. %2 -> %3")
                         .arg(i + 1)
                         .arg(item.windowTitle.isEmpty() ? QStringLiteral("无标题窗口") : item.windowTitle)
                         .arg(recognized));
    }

    updateStatus(QStringLiteral("前台测试识别完成，共扫描 %1 个窗口：\n%2")
                     .arg(items.size())
                     .arg(lines.join(QStringLiteral("\n"))));
}

void AutoKeyController::exportAutoBindDebug()
{
    QString scanError;
    const QVector<AutoBindScanItem> items = collectAutoBindScanItems(false, &scanError);
    if (items.isEmpty()) {
        updateStatus(scanError.isEmpty()
                         ? QStringLiteral("导出失败：没有找到可识别的魔兽窗口。")
                         : scanError);
        return;
    }

    const QString folderPath = exportAutoBindDebugFiles(items);
    if (folderPath.isEmpty()) {
        updateStatus(QStringLiteral("导出失败：无法创建调试目录或写入文件。"));
        return;
    }

    updateStatus(QStringLiteral("已导出识别截图、ROI 红框标注与 OCR 结果：%1").arg(folderPath));
}

void AutoKeyController::saveRoundRobinKeysSetting() const
{
    QSettings settings;
    QVariantList list;
    list.reserve(m_roundRobinKeys.size());
    for (const unsigned int vk : m_roundRobinKeys) {
        list.append(vk);
    }
    settings.setValue(QLatin1String(kRoundRobinKeysSettingsKey), list);
    settings.sync();
}

void AutoKeyController::loadCharacterNamesSetting()
{
    const QSettings settings;
    const QVariantList list = settings.value(QLatin1String(kCharacterNamesSettingsKey)).toList();

    m_characterNames.clear();
    m_characterNames.reserve(kMaxBoundWindows);
    for (int i = 0; i < kMaxBoundWindows; ++i) {
        if (i < list.size()) {
            m_characterNames.append(list.at(i).toString().trimmed());
        } else {
            m_characterNames.append(QString());
        }
    }
}

void AutoKeyController::saveCharacterNamesSetting() const
{
    QSettings settings;
    QVariantList list;
    list.reserve(m_characterNames.size());
    for (const QString &name : m_characterNames) {
        list.append(name.trimmed());
    }
    settings.setValue(QLatin1String(kCharacterNamesSettingsKey), list);
    settings.sync();
}

QVector<AutoBindScanItem> AutoKeyController::collectAutoBindScanItems(const bool useForegroundCapture,
                                                                      QString *errorMessage) const
{
    struct EnumContext {
        QVector<HWND> *windows = nullptr;
    };

    auto enumProc = [](const HWND hwnd, const LPARAM lParam) -> BOOL {
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) {
            return TRUE;
        }

        const QString processName = AutoKeyController::processNameForWindow(hwnd);
        if (!AutoKeyController::isLikelyWowProcessName(processName)) {
            return TRUE;
        }

        auto *ctx = reinterpret_cast<EnumContext *>(lParam);
        if (!ctx || !ctx->windows) {
            return TRUE;
        }

        ctx->windows->append(hwnd);
        return TRUE;
    };

    QVector<HWND> windows;
    EnumContext ctx;
    ctx.windows = &windows;
    EnumWindows(enumProc, reinterpret_cast<LPARAM>(&ctx));

    if (windows.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("未找到可识别的魔兽窗口。请确认魔兽窗口未最小化，并且正在以窗口化或无边框模式运行。");
        }
        return {};
    }

    QVector<AutoBindScanItem> items;
    items.reserve(windows.size());
    const HWND previousForeground = useForegroundCapture ? GetForegroundWindow() : nullptr;
    for (const HWND hwnd : windows) {
        items.append(scanWindowForAutoBind(hwnd, useForegroundCapture));
    }

    if (useForegroundCapture && previousForeground && IsWindow(previousForeground)) {
        activateWindowForCapture(previousForeground);
    }

    return items;
}

QString AutoKeyController::exportAutoBindDebugFiles(const QVector<AutoBindScanItem> &items) const
{
    const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (baseDir.isEmpty()) {
        return {};
    }

    const QString folderPath = QDir(baseDir).filePath(
        QStringLiteral("worldcraftautobind_debug_%1")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"))));

    QDir dir;
    if (!dir.mkpath(folderPath)) {
        return {};
    }

    QFile summaryFile(QDir(folderPath).filePath(QStringLiteral("summary.txt")));
    if (!summaryFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return {};
    }

    QTextStream stream(&summaryFile);
    stream.setEncoding(QStringConverter::Utf8);
    stream << "AutoBind Debug Export\n";
    stream << "Count: " << items.size() << "\n\n";

    for (int i = 0; i < items.size(); ++i) {
        const AutoBindScanItem &item = items.at(i);
        const QString prefix = QStringLiteral("%1_%2")
                                   .arg(i + 1, 2, 10, QLatin1Char('0'))
                                   .arg(safeFileName(item.windowTitle));
        const QString fullPath = QDir(folderPath).filePath(prefix + QStringLiteral("_full.png"));
        const QString markedPath = QDir(folderPath).filePath(prefix + QStringLiteral("_full_marked.png"));
        const QString roiPath = QDir(folderPath).filePath(prefix + QStringLiteral("_roi.png"));
        const QString textPath = QDir(folderPath).filePath(prefix + QStringLiteral("_ocr.txt"));

        if (!item.fullImage.isNull()) {
            item.fullImage.save(fullPath);
            drawRoiOverlay(item.fullImage, item.roiRect).save(markedPath);
        }
        if (!item.roiImage.isNull()) {
            item.roiImage.save(roiPath);
        }

        QFile textFile(textPath);
        if (textFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream textStream(&textFile);
            textStream.setEncoding(QStringConverter::Utf8);
            textStream << item.recognizedText;
        }

        stream << "[" << (i + 1) << "]\n";
        stream << "Title: " << item.windowTitle << "\n";
        stream << "Process: " << item.processName << "\n";
        stream << "Recognized: " << item.recognizedText << "\n";
        stream << "Normalized: " << item.normalizedText << "\n";
        stream << "FullImage: " << QFileInfo(fullPath).fileName() << "\n";
        stream << "MarkedImage: " << QFileInfo(markedPath).fileName() << "\n";
        stream << "RoiImage: " << QFileInfo(roiPath).fileName() << "\n";
        stream << "RoiRect: " << item.roiRect.x() << "," << item.roiRect.y()
               << "," << item.roiRect.width() << "," << item.roiRect.height() << "\n";
        stream << "TextFile: " << QFileInfo(textPath).fileName() << "\n\n";
    }

    return folderPath;
}

AutoBindScanItem AutoKeyController::scanWindowForAutoBind(const HWND hwnd, const bool useForegroundCapture) const
{
    AutoBindScanItem item;
    item.hwnd = hwnd;
    item.windowTitle = windowTitle(hwnd);
    item.processName = processNameForWindow(hwnd);
    if (useForegroundCapture) {
        activateWindowForCapture(hwnd);
        item.fullImage = captureWindowClientImageFromScreen(hwnd);
    } else {
        item.fullImage = captureWindowClientImage(hwnd);
    }
    if (item.fullImage.isNull()) {
        return item;
    }

    item.roiRect = autoBindNameRegion(item.fullImage.size());
    if (!item.roiRect.isValid()) {
        return item;
    }

    item.roiImage = item.fullImage.copy(item.roiRect).convertToFormat(QImage::Format_ARGB32);
    QImage ocrImage = item.roiImage.scaled(item.roiImage.width() * 3,
                                           item.roiImage.height() * 3,
                                           Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation);

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        return item;
    }

    const QString imagePath = QDir(tempDir.path()).filePath(QStringLiteral("ocr_target.png"));
    if (!ocrImage.save(imagePath)) {
        return item;
    }

    item.recognizedText = recognizeTextFromImageFile(imagePath);
    item.normalizedText = normalizeOcrText(item.recognizedText);
    return item;
}

void AutoKeyController::installKeyboardHook()
{
    if (m_keyboardHook != nullptr) {
        return;
    }
    m_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, lowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
}

void AutoKeyController::installMouseHook()
{
    if (m_mouseHook != nullptr) {
        return;
    }
    m_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, lowLevelMouseProc, GetModuleHandleW(nullptr), 0);
}

void AutoKeyController::removeKeyboardHook()
{
    if (m_keyboardHook != nullptr) {
        UnhookWindowsHookEx(m_keyboardHook);
        m_keyboardHook = nullptr;
    }
}

void AutoKeyController::removeMouseHook()
{
    if (m_mouseHook != nullptr) {
        UnhookWindowsHookEx(m_mouseHook);
        m_mouseHook = nullptr;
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

    QVector<int> targetIndexes;
    if (isKeyDown) {
        targetIndexes = activeTargetsForVirtualKey(virtualKey, true);
    } else if (isKeyUp) {
        targetIndexes = activeTargetsForVirtualKey(virtualKey, false);
    }

    if (targetIndexes.isEmpty()) {
        return;
    }

    const bool preOnly = m_preOnlyKeys.contains(virtualKey);

    if (isKeyDown) {
        auto preIt = m_preDecorations.constFind(virtualKey);
        if (preIt != m_preDecorations.constEnd()) {
            for (const unsigned int preVk : preIt.value()) {
                enqueueBroadcast(preVk, true, targetIndexes, 150);   // 前置键 keydown，按住至少 150ms
                enqueueBroadcast(preVk, false, targetIndexes, 0);    // 前置键 keyup
            }
        }
        if (!preOnly) {
            enqueueBroadcast(virtualKey, true, targetIndexes, 0);   // 原按键 keydown
        }
    }
    if (isKeyUp && !preOnly) {
        enqueueBroadcast(virtualKey, false, targetIndexes, 0);  // 原按键 keyup
    }
}

void AutoKeyController::forwardMouseToBoundWindows(const unsigned int virtualKey, const bool isButtonDown, const POINT screenPoint)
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

    const QVector<int> targetIndexes = activeTargetsForVirtualKey(virtualKey, isButtonDown);
    if (targetIndexes.isEmpty()) {
        return;
    }

    for (const int targetIndex : targetIndexes) {
        if (targetIndex <= 0 || targetIndex >= m_boundWindows.size()) {
            continue;
        }

        const HWND target = m_boundWindows.at(targetIndex);
        if (!IsWindow(target)) {
            continue;
        }

        const LPARAM lParam = makeMouseLParam(target, screenPoint);
        switch (virtualKey) {
        case VK_MBUTTON:
            PostMessageW(target,
                         isButtonDown ? WM_MBUTTONDOWN : WM_MBUTTONUP,
                         isButtonDown ? MK_MBUTTON : 0,
                         lParam);
            break;
        case VK_XBUTTON1:
            PostMessageW(target,
                         isButtonDown ? WM_XBUTTONDOWN : WM_XBUTTONUP,
                         MAKEWPARAM(0, XBUTTON1),
                         lParam);
            break;
        case VK_XBUTTON2:
            PostMessageW(target,
                         isButtonDown ? WM_XBUTTONDOWN : WM_XBUTTONUP,
                         MAKEWPARAM(0, XBUTTON2),
                         lParam);
            break;
        default:
            break;
        }
    }
}

void AutoKeyController::enqueueBroadcast(const unsigned int virtualKey, const bool isKeyDown, const QVector<int> &targetIndexes, const int minDelayAfterMs)
{
    m_sendQueue.enqueue(SendTask{virtualKey, isKeyDown, targetIndexes, minDelayAfterMs});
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
    for (const int targetIndex : task.targetIndexes) {
        if (targetIndex <= 0 || targetIndex >= m_boundWindows.size()) {
            continue;
        }

        const HWND target = m_boundWindows.at(targetIndex);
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
            m_repeatTargets = task.targetIndexes;
            m_repeatTimer.start();
        }

        m_sendTimer.start(delay);
    }
}

void AutoKeyController::onRepeatTimeout()
{
    for (const int targetIndex : m_repeatTargets) {
        if (targetIndex <= 0 || targetIndex >= m_boundWindows.size()) {
            continue;
        }

        const HWND target = m_boundWindows.at(targetIndex);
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
            if (isKeyDown && s_instance->m_syncEnabled) {
                s_instance->switchToBoundWindow(static_cast<int>(vk - VK_NUMPAD1));
                return 1; // 仅同步开启时拦截，不传给游戏
            }
            return CallNextHookEx(nullptr, code, wParam, lParam);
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

LRESULT CALLBACK AutoKeyController::lowLevelMouseProc(const int code, const WPARAM wParam, const LPARAM lParam)
{
    if (code == HC_ACTION && s_instance != nullptr) {
        const auto *mouse = reinterpret_cast<const MSLLHOOKSTRUCT *>(lParam);

        UINT virtualKey = 0;
        bool isButtonDown = false;
        bool handled = true;

        switch (wParam) {
        case WM_MBUTTONDOWN:
            virtualKey = VK_MBUTTON;
            isButtonDown = true;
            break;
        case WM_MBUTTONUP:
            virtualKey = VK_MBUTTON;
            isButtonDown = false;
            break;
        case WM_XBUTTONDOWN:
            virtualKey = HIWORD(mouse->mouseData) == XBUTTON2 ? VK_XBUTTON2 : VK_XBUTTON1;
            isButtonDown = true;
            break;
        case WM_XBUTTONUP:
            virtualKey = HIWORD(mouse->mouseData) == XBUTTON2 ? VK_XBUTTON2 : VK_XBUTTON1;
            isButtonDown = false;
            break;
        default:
            handled = false;
            break;
        }

        if (handled) {
            s_instance->forwardMouseToBoundWindows(virtualKey, isButtonDown, mouse->pt);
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
        parts.append(QStringLiteral("%1(%2)")
                         .arg(hotkeyTextForVirtualKey(vk))
                         .arg(syncModeTextForValue(keySyncMode(vk))));
    }
    return parts.join(QStringLiteral(", "));
}

bool AutoKeyController::isSynced(const unsigned int virtualKey) const
{
    return m_syncedKeys.contains(virtualKey);
}

int AutoKeyController::keySyncMode(const unsigned int virtualKey) const
{
    return m_roundRobinKeys.contains(virtualKey) ? 1 : 0;
}

void AutoKeyController::toggleKeySyncMode(const unsigned int virtualKey)
{
    if (!m_syncedKeys.contains(virtualKey)) {
        return;
    }

    const int nextMode = keySyncMode(virtualKey) == 1 ? 0 : 1;
    if (nextMode == 1) {
        m_roundRobinKeys.insert(virtualKey);
    } else {
        m_roundRobinKeys.remove(virtualKey);
    }

    m_activeSyncTargets.remove(virtualKey);
    if (m_repeatKey == virtualKey) {
        m_repeatTargets.clear();
        m_repeatTimer.stop();
    }
    m_nextRoundRobinIndex = 1;
    saveRoundRobinKeysSetting();
    emit syncedKeysChanged();
    updateStatus(QStringLiteral("按键 %1 已切换为%2。")
                     .arg(hotkeyTextForVirtualKey(virtualKey))
                     .arg(syncModeTextForValue(nextMode)));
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
        m_roundRobinKeys.remove(virtualKey);
        m_activeSyncTargets.remove(virtualKey);
        if (m_repeatKey == virtualKey) {
            m_repeatTargets.clear();
            m_repeatTimer.stop();
        }
    }

    saveSyncedKeysSetting();
    saveRoundRobinKeysSetting();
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
    return QStringLiteral("切换到魔兽窗口后按 %1 绑定窗口，最多绑定 %2 个。每个同步键都可单独设置为广播或轮询。")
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
    case VK_MBUTTON:
        return QStringLiteral("鼠标中键");
    case VK_XBUTTON1:
        return QStringLiteral("鼠标侧键1");
    case VK_XBUTTON2:
        return QStringLiteral("鼠标侧键2");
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

QString AutoKeyController::syncModeTextForValue(const int mode)
{
    return mode == 1
        ? QStringLiteral("轮询")
        : QStringLiteral("广播");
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

QString AutoKeyController::recognizeTextFromImageFile(const QString &imagePath) const
{
    QProcess process;
    QString escapedImagePath = QDir::toNativeSeparators(imagePath);
    escapedImagePath.replace(QLatin1Char('\''), QStringLiteral("''"));

    QStringList arguments;
    arguments << QStringLiteral("-ExecutionPolicy")
              << QStringLiteral("Bypass")
              << QStringLiteral("-NoProfile")
              << QStringLiteral("-NonInteractive")
              << QStringLiteral("-Command")
              << QStringLiteral(
                     "$ErrorActionPreference='Stop';"
                     "[Console]::OutputEncoding=[System.Text.Encoding]::UTF8;"
                     "Add-Type -AssemblyName System.Runtime.WindowsRuntime | Out-Null;"
                     "$imagePath='%1';"
                     "$asyncOperationAsTask=[System.WindowsRuntimeSystemExtensions].GetMethods() | "
                     "Where-Object { "
                     "  $_.Name -eq 'AsTask' -and $_.IsGenericMethodDefinition "
                     "  -and $_.GetGenericArguments().Count -eq 1 -and $_.GetParameters().Count -eq 1 "
                     "  -and $_.ToString().Contains('IAsyncOperation') "
                     "  -and -not $_.ToString().Contains('WithProgress') } | "
                     "Select-Object -First 1;"
                     "if ($null -eq $asyncOperationAsTask) { throw 'Failed to resolve System.WindowsRuntimeSystemExtensions.AsTask<T>.'; }"
                     "function AwaitOperation($op, $resultType) {"
                     "  if ($null -eq $op) { return $null; }"
                     "  $method=$asyncOperationAsTask.MakeGenericMethod($resultType);"
                     "  $task=$method.Invoke($null, @($op));"
                     "  return $task.GetAwaiter().GetResult();"
                     "};"
                     "$storageFileType=[Windows.Storage.StorageFile,Windows.Storage,ContentType=WindowsRuntime];"
                     "$streamType=[Windows.Storage.Streams.IRandomAccessStream,Windows.Storage.Streams,ContentType=WindowsRuntime];"
                     "$decoderType=[Windows.Graphics.Imaging.BitmapDecoder,Windows.Graphics.Imaging,ContentType=WindowsRuntime];"
                     "$bitmapType=[Windows.Graphics.Imaging.SoftwareBitmap,Windows.Graphics.Imaging,ContentType=WindowsRuntime];"
                     "$ocrResultType=[Windows.Media.Ocr.OcrResult,Windows.Media.Ocr,ContentType=WindowsRuntime];"
                     "$file=AwaitOperation ($storageFileType::GetFileFromPathAsync($imagePath)) $storageFileType;"
                     "$stream=AwaitOperation ($file.OpenAsync([Windows.Storage.FileAccessMode]::Read)) $streamType;"
                     "$decoder=AwaitOperation ([Windows.Graphics.Imaging.BitmapDecoder,Windows.Graphics.Imaging,ContentType=WindowsRuntime]::CreateAsync($stream)) $decoderType;"
                     "$bitmap=AwaitOperation ($decoder.GetSoftwareBitmapAsync()) $bitmapType;"
                     "$engine=[Windows.Media.Ocr.OcrEngine,Windows.Media.Ocr,ContentType=WindowsRuntime]::TryCreateFromUserProfileLanguages();"
                     "if ($null -eq $engine) { Write-Output ''; exit 0; }"
                     "$result=AwaitOperation ($engine.RecognizeAsync($bitmap)) $ocrResultType;"
                     "Write-Output ($result.Text)")
                    .arg(escapedImagePath);

    process.start(QStringLiteral("powershell"), arguments);
    if (!process.waitForFinished(15000)) {
        process.kill();
        return {};
    }

    const QString output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    if (!output.isEmpty()) {
        return output;
    }

    return QString::fromUtf8(process.readAllStandardError()).trimmed();
}

QString AutoKeyController::recognizeCharacterNameFromWindow(const HWND hwnd) const
{
    const QImage image = captureWindowClientImage(hwnd);
    if (image.isNull()) {
        return {};
    }

    const QRect roi = autoBindNameRegion(image.size());
    if (!roi.isValid()) {
        return {};
    }

    QImage cropped = image.copy(roi).convertToFormat(QImage::Format_ARGB32);
    cropped = cropped.scaled(cropped.width() * 3, cropped.height() * 3, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        return {};
    }

    const QString imagePath = QDir(tempDir.path()).filePath(QStringLiteral("ocr_target.png"));
    if (!cropped.save(imagePath)) {
        return {};
    }

    return recognizeTextFromImageFile(imagePath);
}
