#include "keyboardshortcuts.h"

#include <QSettings>
#include <algorithm>

namespace {
const char* const layoutKey = "keyboardshortcuts/layout";
const char* const mappingsKey = "keyboardshortcuts/modifiers";
const char* const legacySwapKey = "swapwinaltkeys";

struct ActionInfo
{
    const char* id;
    const char* name;
    char defaultStreamKey;
};

constexpr ActionInfo actions[] = {
    { "disconnect", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Disconnect"), 'Q' },
    { "releaseMouse", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Capture or release mouse"), 'Z' },
    { "fullscreen", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle fullscreen"), 'X' },
    { "statistics", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle performance stats"), 'S' },
    { "mouseMode", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle mouse mode"), 'M' },
    { "localCursor", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle local cursor"), 'C' },
    { "minimize", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Minimize stream"), 'D' },
    { "pasteClipboard", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Paste clipboard"), 'V' },
    { "pointerLock", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle pointer region lock"), 'L' },
    { "quit", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Quit Moonlight"), 'E' },
    { "keyboardGrab", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle system keyboard capture"),
      'K' },
    { "overlay", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle overlay menu"), 'O' },
    { "sunshineCursor", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Toggle Sunshine cursor"), 'N' },
    { "cancelReconnect", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Cancel reconnect"), 0 },
    { "searchSettings", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Search settings"), 0 },
    { "addPc", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Add PC manually"), 0 },
    { "help", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Open help"), 0 },
    { "openSettings", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Open settings"), 0 },
    { "deletePc", QT_TRANSLATE_NOOP("KeyboardShortcuts", "Delete selected PC"), 0 },
};
static_assert(std::size(actions) == KeyboardShortcuts::Count);

QString shortcutKey(int action)
{
    return QStringLiteral("keyboardshortcuts/bindings/") + QString::fromLatin1(actions[action].id);
}

bool sameScope(int a, int b)
{
    return (a < KeyboardShortcuts::SearchSettings) == (b < KeyboardShortcuts::SearchSettings);
}

bool supportedCombination(int action, int combination)
{
    const int key = combination & ~Qt::KeyboardModifierMask;
    const int modifiers = combination & Qt::KeyboardModifierMask;
    if (!key || key == Qt::Key_unknown || (modifiers & Qt::KeypadModifier)) {
        return false;
    }
    if (action < KeyboardShortcuts::SearchSettings && !KeyboardShortcuts::supportsStreamKey(key)) {
        return false;
    }
    // Keep typing and ordinary navigation available. F-keys and the existing
    // contextual reconnect/delete shortcuts can be used without modifiers.
    return (modifiers &
            (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier | Qt::ShiftModifier)) ||
           (key >= Qt::Key_F1 && key <= Qt::Key_F24) ||
           (action == KeyboardShortcuts::CancelReconnect && key == Qt::Key_Escape) ||
           (action == KeyboardShortcuts::DeletePc && key == Qt::Key_Delete);
}
}

KeyboardShortcuts* KeyboardShortcuts::get()
{
    static KeyboardShortcuts instance;
    return &instance;
}

KeyboardShortcuts::KeyboardShortcuts(QObject* parent) : QObject(parent)
{
    QSettings settings;
    m_Layout = qBound(int(Automatic), settings.value(QLatin1String(layoutKey)).toInt(), int(Mac));
    const auto mappings = settings.value(QLatin1String(mappingsKey)).toList();
    if (mappings.size() == ModifierCount) {
        auto map = defaultModifierMap();
        unsigned int used = 0;
        for (int i = 0; i < ModifierCount; ++i) {
            bool ok;
            const int target = mappings[i].toInt(&ok);
            if (!ok || target < 0 || target >= ModifierCount || (used & (1u << target))) {
                break;
            }
            used |= 1u << target;
            map[i] = static_cast<ModifierKey>(target);
        }
        if (used == (1u << ModifierCount) - 1) {
            m_ModifierMap = map;
            m_CustomModifierMap = true;
        }
    }

    for (int action = 0; action < Count; ++action) {
        const auto binding = QKeySequence::fromString(
            settings.value(shortcutKey(action)).toString(), QKeySequence::PortableText);
        if (binding.count() == 1 && supportedCombination(action, combinedKey(binding))) {
            m_Overrides[action] = binding;
        }
    }
}

KeyboardShortcuts::ModifierMap KeyboardShortcuts::defaultModifierMap(bool swapAltWin)
{
    // Apple keyboards used with Windows: Control -> Ctrl, Option -> Alt,
    // Command -> Windows logo, preserving the side of each key.
    return swapAltWin
               ? ModifierMap{ LeftControl, RightControl, LeftWin, RightWin, LeftAlt, RightAlt }
               : ModifierMap{ LeftControl, RightControl, LeftAlt, RightAlt, LeftWin, RightWin };
}

KeyboardShortcuts::ModifierMap KeyboardShortcuts::modifierMap(bool legacySwapAltWin) const
{
    return m_CustomModifierMap ? m_ModifierMap : defaultModifierMap(legacySwapAltWin);
}

Qt::KeyboardModifiers KeyboardShortcuts::swapControlAndMetaOnMac(Qt::KeyboardModifiers modifiers)
{
#ifdef Q_OS_DARWIN
    const auto converted = modifiers & ~(Qt::ControlModifier | Qt::MetaModifier);
    return converted |
           (modifiers.testFlag(Qt::ControlModifier) ? Qt::MetaModifier : Qt::NoModifier) |
           (modifiers.testFlag(Qt::MetaModifier) ? Qt::ControlModifier : Qt::NoModifier);
#else
    return modifiers;
#endif
}

int KeyboardShortcuts::combinedKey(const QKeySequence& sequence)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return sequence.isEmpty() ? 0 : sequence[0].toCombined();
#else
    return sequence.isEmpty() ? 0 : sequence[0];
#endif
}

bool KeyboardShortcuts::supportsStreamKey(int key)
{
    return (key >= Qt::Key_Space && key <= Qt::Key_AsciiTilde) ||
           (key >= Qt::Key_F1 && key <= Qt::Key_F24) ||
           (key >= Qt::Key_Escape && key <= Qt::Key_Pause) ||
           (key >= Qt::Key_Home && key <= Qt::Key_PageDown);
}

QList<QKeySequence> KeyboardShortcuts::defaults(Action action)
{
    if (const char key = actions[action].defaultStreamKey) {
        return { QKeySequence(int(swapControlAndMetaOnMac(Qt::ControlModifier | Qt::AltModifier |
                                                          Qt::ShiftModifier)) |
                              key) };
    }
    switch (action) {
    case CancelReconnect:
        return { QKeySequence(Qt::Key_Escape) };
    case SearchSettings:
        return { QKeySequence(Qt::CTRL | Qt::Key_K) };
    case AddPc:
        return QKeySequence::keyBindings(QKeySequence::New);
    case Help:
        return QKeySequence::keyBindings(QKeySequence::HelpContents);
    case OpenSettings:
        return QKeySequence::keyBindings(QKeySequence::Preferences);
    case DeletePc:
        return { QKeySequence(Qt::Key_Delete) };
    default:
        return {};
    }
}

QList<QKeySequence> KeyboardShortcuts::bindings(Action action) const
{
    return m_Overrides[action].isEmpty() ? defaults(action)
                                         : QList<QKeySequence>{ m_Overrides[action] };
}

QString KeyboardShortcuts::format(int combination, bool macLayout)
{
    const auto modifiers =
        swapControlAndMetaOnMac(Qt::KeyboardModifiers(combination & Qt::KeyboardModifierMask));
    QStringList parts;
    if (modifiers.testFlag(Qt::ControlModifier)) {
        parts.append(macLayout ? QStringLiteral("⌃") : QStringLiteral("Ctrl"));
    }
    if (modifiers.testFlag(Qt::AltModifier)) {
        parts.append(macLayout ? QStringLiteral("⌥") : QStringLiteral("Alt"));
    }
    if (modifiers.testFlag(Qt::ShiftModifier)) {
        parts.append(macLayout ? QStringLiteral("⇧") : QStringLiteral("Shift"));
    }
    if (modifiers.testFlag(Qt::MetaModifier)) {
        parts.append(macLayout ? QStringLiteral("⌘") : QStringLiteral("Win"));
    }
    parts.append(
        QKeySequence(combination & ~Qt::KeyboardModifierMask).toString(QKeySequence::PortableText));
    return parts.join(macLayout ? QString() : QStringLiteral("+"));
}

bool KeyboardShortcuts::usesMacLabels() const
{
#ifdef Q_OS_DARWIN
    return m_Layout != Windows;
#else
    return m_Layout == Mac;
#endif
}

void KeyboardShortcuts::setLayout(int layout)
{
    if (layout < Automatic || layout > Mac || layout == m_Layout) {
        return;
    }
    m_Layout = layout;
    QSettings().setValue(QLatin1String(layoutKey), layout);
    emit changed();
}

QString KeyboardShortcuts::label(Action action) const
{
    QStringList result;
    for (const auto& sequence : bindings(action)) {
        result.append(format(combinedKey(sequence), usesMacLabels()));
    }
    return result.join(QStringLiteral(" / "));
}

QStringList KeyboardShortcuts::labels() const
{
    QStringList result;
    for (int action = 0; action < Count; ++action) {
        result.append(label(static_cast<Action>(action)));
    }
    return result;
}

QVariantList KeyboardShortcuts::desktopBindings() const
{
    QVariantList result;
    for (int action = 0; action < Count; ++action) {
        QVariantList sequences;
        if (action >= SearchSettings) {
            for (const auto& sequence : bindings(static_cast<Action>(action))) {
                sequences.append(QVariant::fromValue(sequence));
            }
        }
        result.append(QVariant(sequences));
    }
    return result;
}

QVariantList KeyboardShortcuts::modifierMappings() const
{
    QVariantList result;
    const bool legacySwap = QSettings().value(QLatin1String(legacySwapKey), false).toBool();
    for (const auto target : modifierMap(legacySwap)) {
        result.append(int(target));
    }
    return result;
}

QStringList KeyboardShortcuts::modifierNames() const
{
    if (usesMacLabels()) {
        return { tr("Left Control"), tr("Right Control"), tr("Left Option"),
                 tr("Right Option"), tr("Left Command"),  tr("Right Command") };
    }
    return { tr("Left Ctrl"), tr("Right Ctrl"), tr("Left Alt"),
             tr("Right Alt"), tr("Left Win"),   tr("Right Win") };
}

QString KeyboardShortcuts::appSwitchLabel() const
{
#ifdef Q_OS_DARWIN
    return format(int(Qt::CTRL) | int(Qt::Key_Tab), usesMacLabels());
#else
    return format(int(Qt::ALT) | int(Qt::Key_Tab), usesMacLabels());
#endif
}

QString KeyboardShortcuts::actionName(int action) const
{
    return action >= 0 && action < Count ? tr(actions[action].name) : QString();
}

QString KeyboardShortcuts::setBinding(int action, int key, int modifiers)
{
    if (key == Qt::Key_Backtab) {
        key = Qt::Key_Tab;
        modifiers |= Qt::ShiftModifier;
    }
    if (action < SearchSettings && (modifiers & Qt::ShiftModifier) && key < 128) {
        // SDL keycodes represent the key without Shift. Qt can report the
        // shifted character when entering a shortcut on the settings page.
        constexpr QLatin1String shifted("~!@#$%^&*()_+{}|:\"<>?");
        constexpr QLatin1String unshifted("`1234567890-=[]\\;',./");
        const int index = shifted.indexOf(QChar(key));
        if (index >= 0) {
            key = unshifted[index].unicode();
        }
    }
    const int combination = key | modifiers;
    if (action < 0 || action >= Count || !supportedCombination(action, combination)) {
        return tr("Use a modifier with a key, or use a function key.");
    }
    const QKeySequence sequence(combination);
    for (int other = 0; other < Count; ++other) {
        if (other != action && sameScope(action, other) &&
            bindings(static_cast<Action>(other)).contains(sequence)) {
            return tr("This shortcut is already assigned to %1.").arg(actionName(other));
        }
    }
    m_Overrides[action] = sequence;
    QSettings().setValue(shortcutKey(action), sequence.toString(QKeySequence::PortableText));
    emit changed();
    return {};
}

void KeyboardShortcuts::setModifierMapping(int source, int target)
{
    if (source < 0 || source >= ModifierCount || target < 0 || target >= ModifierCount) {
        return;
    }
    const bool legacySwap = QSettings().value(QLatin1String(legacySwapKey), false).toBool();
    auto map = modifierMap(legacySwap);
    const auto other = std::find(map.begin(), map.end(), static_cast<ModifierKey>(target));
    std::swap(map[source], *other);
    m_ModifierMap = map;
    m_CustomModifierMap = true;
    QSettings().setValue(QLatin1String(mappingsKey), modifierMappings());
    emit changed();
}

void KeyboardShortcuts::reset()
{
    m_Overrides = {};
    m_Layout = Automatic;
    m_ModifierMap = defaultModifierMap();
    m_CustomModifierMap = true;
    QSettings settings;
    settings.remove(QStringLiteral("keyboardshortcuts"));
    settings.setValue(QLatin1String(mappingsKey), modifierMappings());
    emit changed();
}
