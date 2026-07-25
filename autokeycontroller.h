#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QString>
#include <QTimer>

class AutoKeyController final : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
    Q_PROPERTY(bool capturingHotkey READ capturingHotkey NOTIFY capturingHotkeyChanged)
    Q_PROPERTY(QString hotkeyText READ hotkeyText NOTIFY hotkeyTextChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    explicit AutoKeyController(QObject *parent = nullptr);
    ~AutoKeyController() override;

    bool capturingHotkey() const;
    QString hotkeyText() const;
    QString statusText() const;

    Q_INVOKABLE void beginHotkeyCapture();
    Q_INVOKABLE void cancelHotkeyCapture();
    Q_INVOKABLE void setHotkeyFromQtKey(int qtKey, int qtModifiers);

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

signals:
    void capturingHotkeyChanged();
    void hotkeyTextChanged();
    void statusTextChanged();

private:
    void handleHotkey();
    unsigned int loadHotkeySetting() const;
    bool registerHotkey(unsigned int virtualKey);
    void saveHotkeySetting() const;
    void sendKeyOne();
    void setCapturingHotkey(bool capturing);
    void setHotkeyVirtualKey(unsigned int virtualKey);
    void updateStatus(const QString &statusText);
    QString hotkeyInstructionText() const;
    static unsigned int virtualKeyFromQtKey(int qtKey, int qtModifiers);
    static QString hotkeyTextForVirtualKey(unsigned int virtualKey);
    QString windowTitle(void *windowHandle) const;

    QTimer m_timer;
    bool m_capturingHotkey = false;
    unsigned int m_hotkeyVirtualKey = 0;
    QString m_statusText;
    void *m_targetWindow = nullptr;
};
