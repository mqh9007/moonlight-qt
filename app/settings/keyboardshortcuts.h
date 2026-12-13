#pragma once

#include <QKeySequence>
#include <QObject>
#include <QStringList>
#include <QVariantList>

#include <array>

class KeyboardShortcuts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int layout READ layout WRITE setLayout NOTIFY changed)
    Q_PROPERTY(QStringList labels READ labels NOTIFY changed)
    Q_PROPERTY(QVariantList desktopBindings READ desktopBindings NOTIFY changed)
    Q_PROPERTY(QVariantList modifierMappings READ modifierMappings NOTIFY changed)
    Q_PROPERTY(QStringList modifierNames READ modifierNames NOTIFY changed)
    Q_PROPERTY(QString appSwitchLabel READ appSwitchLabel NOTIFY changed)

public:
    enum Action
    {
        Disconnect,
        ReleaseMouse,
        Fullscreen,
        Statistics,
        MouseMode,
        LocalCursor,
        Minimize,
        PasteClipboard,
        PointerLock,
        Quit,
        KeyboardGrab,
        Overlay,
        SunshineCursor,
        CancelReconnect,
        SearchSettings,
        AddPc,
        Help,
        OpenSettings,
        DeletePc,
        Count
    };
    Q_ENUM(Action)

    enum Layout
    {
        Automatic,
        Windows,
        Mac
    };
    Q_ENUM(Layout)

    // Physical modifier slots, also used for the Windows destination keys.
    enum ModifierKey
    {
        LeftControl,
        RightControl,
        LeftAlt,
        RightAlt,
        LeftWin,
        RightWin,
        ModifierCount
    };
    Q_ENUM(ModifierKey)
    using ModifierMap = std::array<ModifierKey, ModifierCount>;

    static KeyboardShortcuts* get();
    explicit KeyboardShortcuts(QObject* parent = nullptr);

    static ModifierMap defaultModifierMap(bool swapAltWin = false);
    ModifierMap modifierMap(bool legacySwapAltWin) const;
    static Qt::KeyboardModifiers swapControlAndMetaOnMac(Qt::KeyboardModifiers modifiers);
    static int combinedKey(const QKeySequence& sequence);
    static bool supportsStreamKey(int key);
    static QString format(int combination, bool macLayout);

    int layout() const { return m_Layout; }
    void setLayout(int layout);
    bool usesMacLabels() const;
    QStringList labels() const;
    QString label(Action action) const;
    QList<QKeySequence> bindings(Action action) const;
    QVariantList desktopBindings() const;
    QVariantList modifierMappings() const;
    QStringList modifierNames() const;
    QString appSwitchLabel() const;

    Q_INVOKABLE QString actionName(int action) const;
    Q_INVOKABLE QString setBinding(int action, int key, int modifiers);
    Q_INVOKABLE void setModifierMapping(int source, int target);
    Q_INVOKABLE void reset();

signals:
    void changed();

private:
    static QList<QKeySequence> defaults(Action action);
    int m_Layout = Automatic;
    ModifierMap m_ModifierMap = defaultModifierMap();
    bool m_CustomModifierMap = false;
    std::array<QKeySequence, Count> m_Overrides;
};
