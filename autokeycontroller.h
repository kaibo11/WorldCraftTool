#pragma once

#include <QAbstractNativeEventFilter>
#include <QMap>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>

#include <windows.h>

struct SendTask {
    unsigned int virtualKey = 0;
    bool isKeyDown = false;
    int minDelayAfterMs = 0;
};

class AutoKeyController final : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
    Q_PROPERTY(bool capturingHotkey READ capturingHotkey NOTIFY capturingHotkeyChanged)
    Q_PROPERTY(QString hotkeyText READ hotkeyText NOTIFY hotkeyTextChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(int boundCount READ boundCount NOTIFY boundCountChanged)
    Q_PROPERTY(QString boundWindowsText READ boundWindowsText NOTIFY boundCountChanged)
    Q_PROPERTY(bool bindingActive READ bindingActive NOTIFY bindingActiveChanged)
    Q_PROPERTY(bool syncEnabled READ syncEnabled NOTIFY syncEnabledChanged)
    Q_PROPERTY(QVariantList syncedKeys READ syncedKeys NOTIFY syncedKeysChanged)
    Q_PROPERTY(QString syncedKeysDisplay READ syncedKeysDisplay NOTIFY syncedKeysChanged)

public:
    explicit AutoKeyController(QObject *parent = nullptr);
    ~AutoKeyController() override;

    bool capturingHotkey() const;
    QString hotkeyText() const;
    QString statusText() const;
    int boundCount() const;
    QString boundWindowsText() const;
    bool bindingActive() const;
    bool syncEnabled() const;
    QVariantList syncedKeys() const;
    QString syncedKeysDisplay() const;

    Q_INVOKABLE void beginHotkeyCapture();
    Q_INVOKABLE void cancelHotkeyCapture();
    Q_INVOKABLE void setHotkeyFromQtKey(int qtKey, int qtModifiers);
    Q_INVOKABLE void resetBindings();
    Q_INVOKABLE void finishBinding();
    Q_INVOKABLE bool isSynced(unsigned int virtualKey) const;
    Q_INVOKABLE void toggleSyncedKey(unsigned int virtualKey);
    Q_INVOKABLE void setSynced(unsigned int virtualKey, bool synced);
    Q_INVOKABLE QVariantList preDecorations(unsigned int virtualKey) const;
    Q_INVOKABLE void addPreDecoration(unsigned int targetVk, unsigned int preVk);
    Q_INVOKABLE void removePreDecoration(unsigned int targetVk, int index);
    Q_INVOKABLE void clearPreDecorations(unsigned int targetVk);
    Q_INVOKABLE bool isPreOnly(unsigned int virtualKey) const;
    Q_INVOKABLE void setPreOnly(unsigned int virtualKey, bool preOnly);
    Q_INVOKABLE QString keyLabel(unsigned int virtualKey) const;

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

signals:
    void capturingHotkeyChanged();
    void hotkeyTextChanged();
    void statusTextChanged();
    void boundCountChanged();
    void syncedKeysChanged();
    void preDecorationsChanged();
    void preOnlyChanged();
    void bindingActiveChanged();
    void syncEnabledChanged();

private:
    void handleBindHotkey();
    void switchToBoundWindow(int index);
    unsigned int loadHotkeySetting() const;
    bool registerHotkey(unsigned int virtualKey);
    void saveHotkeySetting() const;
    void setCapturingHotkey(bool capturing);
    void setHotkeyVirtualKey(unsigned int virtualKey);
    void updateStatus(const QString &statusText);
    QString hotkeyInstructionText() const;
    static unsigned int virtualKeyFromQtKey(int qtKey, int qtModifiers);
    static QString hotkeyTextForVirtualKey(unsigned int virtualKey);
    QString windowTitle(HWND windowHandle) const;
    void installKeyboardHook();
    void removeKeyboardHook();
    void forwardKeyToBoundWindows(unsigned int virtualKey, bool isKeyDown, bool isKeyUp);
    void enqueueBroadcast(unsigned int virtualKey, bool isKeyDown, int minDelayAfterMs = 0);
    void processSendQueue();
    void onRepeatTimeout();
    static LRESULT CALLBACK lowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam);
    void loadSyncedKeysSetting();
    void saveSyncedKeysSetting() const;
    void loadPreDecorationsSetting();
    void savePreDecorationsSetting(unsigned int virtualKey) const;
    void loadPreOnlySetting();
    void saveBoundWindowsSetting() const;
    void loadBoundWindowsAndRebind();
    static BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam);

    bool m_capturingHotkey = false;
    unsigned int m_hotkeyVirtualKey = 0;
    QString m_statusText;
    QVector<HWND> m_boundWindows;
    bool m_bindingActive = false;
    bool m_syncEnabled = true;
    HHOOK m_keyboardHook = nullptr;
    QSet<unsigned int> m_syncedKeys;
    QMap<unsigned int, QVector<unsigned int>> m_preDecorations;
    QSet<unsigned int> m_preOnlyKeys;
    QQueue<SendTask> m_sendQueue;
    QTimer m_sendTimer;
    QTimer m_repeatTimer;
    unsigned int m_repeatKey = 0;
    QSet<unsigned int> m_keysDown;

    static AutoKeyController *s_instance;
};
