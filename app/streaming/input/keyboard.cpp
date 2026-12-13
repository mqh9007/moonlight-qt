#include "streaming/session.h"

#include <Limelight.h>
#include "SDL_compat.h"
#include "keyboardstate.h"
#include "mousemodestatus.h"

#define VK_0 0x30
#define VK_A 0x41

// These are real Windows VK_* codes
#ifndef VK_F1
#define VK_F1 0x70
#define VK_F13 0x7C
#define VK_NUMPAD0 0x60
#endif

namespace {
constexpr SDL_Scancode modifierScancodes[] = { SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL,
                                               SDL_SCANCODE_LALT,  SDL_SCANCODE_RALT,
                                               SDL_SCANCODE_LGUI,  SDL_SCANCODE_RGUI };
constexpr SDL_Keymod modifierMasks[] = { KMOD_LCTRL, KMOD_RCTRL, KMOD_LALT,
                                         KMOD_RALT,  KMOD_LGUI,  KMOD_RGUI };
constexpr SDL_Keymod shortcutModifiers = SDL_Keymod(KMOD_CTRL | KMOD_ALT | KMOD_SHIFT | KMOD_GUI);

SDL_Keycode shortcutKeycode(int qtKey)
{
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return SDLK_a + qtKey - Qt::Key_A;
    }
    if (qtKey >= Qt::Key_Space && qtKey <= Qt::Key_AsciiTilde) {
        return qtKey;
    }
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F12) {
        return SDLK_F1 + qtKey - Qt::Key_F1;
    }
    if (qtKey >= Qt::Key_F13 && qtKey <= Qt::Key_F24) {
        return SDLK_F13 + qtKey - Qt::Key_F13;
    }
    switch (qtKey) {
    case Qt::Key_Escape:
        return SDLK_ESCAPE;
    case Qt::Key_Tab:
        return SDLK_TAB;
    case Qt::Key_Backspace:
        return SDLK_BACKSPACE;
    case Qt::Key_Return:
        return SDLK_RETURN;
    case Qt::Key_Enter:
        return SDLK_KP_ENTER;
    case Qt::Key_Insert:
        return SDLK_INSERT;
    case Qt::Key_Delete:
        return SDLK_DELETE;
    case Qt::Key_Pause:
        return SDLK_PAUSE;
    case Qt::Key_Home:
        return SDLK_HOME;
    case Qt::Key_End:
        return SDLK_END;
    case Qt::Key_Left:
        return SDLK_LEFT;
    case Qt::Key_Up:
        return SDLK_UP;
    case Qt::Key_Right:
        return SDLK_RIGHT;
    case Qt::Key_Down:
        return SDLK_DOWN;
    case Qt::Key_PageUp:
        return SDLK_PAGEUP;
    case Qt::Key_PageDown:
        return SDLK_PAGEDOWN;
    default:
        return SDLK_UNKNOWN;
    }
}

SDL_Scancode shortcutScancode(SDL_Keycode key)
{
    // Preserve layout fallback for Latin shortcut letters on non-Latin keyboards.
    if (key >= SDLK_a && key <= SDLK_z) {
        return SDL_Scancode(SDL_SCANCODE_A + key - SDLK_a);
    }
    if (key >= SDLK_1 && key <= SDLK_9) {
        return SDL_Scancode(SDL_SCANCODE_1 + key - SDLK_1);
    }
    return key == SDLK_0 ? SDL_SCANCODE_0 : SDL_GetScancodeFromKey(key);
}
}

void SdlInputHandler::performSpecialKeyCombo(KeyCombo combo)
{
    switch (combo) {
    case KeyComboQuit:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected quit key combo");

        // Push a quit event to the main loop
        SDL_Event event;
        event.type = SDL_QUIT;
        event.quit.timestamp = SDL_GetTicks();
        SDL_PushEvent(&event);
        break;

    case KeyComboUngrabInput:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected mouse capture toggle combo");

        // Stop handling future input
        setCaptureActive(!isCaptureActive());

        // Force raise all keys to ensure they aren't stuck,
        // since we won't get their key up events.
        raiseAllKeys();
        if (!Session::get()->m_ConnectionInterrupted && !Session::get()->isReconnecting()) {
            const bool captured = isCaptureActive();
            QString message =
                captured
                    ? QCoreApplication::translate("MouseModeStatus", "Mouse captured.")
                    : QCoreApplication::translate(
                          "MouseModeStatus", "Mouse released. Click the stream to resume control.");
            const bool showHint = captured && appendRelativeOverlayHint(message);
            Session::get()->showStreamingToast(message, showHint ? 5000 : 2000);
        }
        break;

    case KeyComboToggleFullScreen:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected full-screen toggle combo");
        Session::s_ActiveSession->toggleFullscreen();

        // Force raise all keys just be safe across this full-screen/windowed
        // transition just in case key events get lost.
        raiseAllKeys();
        break;

    case KeyComboToggleStatsOverlay:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected stats toggle combo");

        // Toggle the stats overlay
        Session::get()->getOverlayManager().setOverlayState(Overlay::OverlayDebug,
                                                            !Session::get()->getOverlayManager().isOverlayEnabled(Overlay::OverlayDebug));
        break;

    case KeyComboToggleMouseMode: {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected mouse mode toggle combo");

        // Uncapture input
        setCaptureActive(false);

        // Toggle mouse mode
        m_MouseMode =
            StreamingPreferences::toggleMouseInputMode(m_MouseMode, m_LastAbsoluteMouseMode);
        const int cursorResult = synchronizeLocalCursorMode();

        // Recapture input
        setCaptureActive(true);
        showMouseModeNotification(true, cursorResult);
        break;
    }

    case KeyComboToggleCursorHide:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected show mouse combo");

        if (isAbsoluteMouseMode()) {
            m_MouseMode = StreamingPreferences::toggleMouseCursorMode(m_MouseMode);
            m_LastAbsoluteMouseMode = m_MouseMode;
            const int cursorResult = synchronizeLocalCursorMode();
            if (isCaptureActive()) {
                applyCapturedCursorState();
            }
            showMouseModeNotification(false, cursorResult);
        } else {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Cursor can only be shown in remote desktop mouse mode");
            if (!Session::get()->m_ConnectionInterrupted && !Session::get()->isReconnecting()) {
                Session::get()->showStreamingToast(
                    QCoreApplication::translate(
                        "MouseModeStatus", "Switch to absolute mouse mode to use a local cursor."),
                    3500);
            }
        }
        break;

    case KeyComboToggleMinimize:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected minimize combo");
        Session::s_ActiveSession->minimizeStreamingWindow();
        break;

    case KeyComboPasteText:
    {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected type clipboard text combo");

        // Force raise all keys to ensure that none of them interfere
        // with the text we're going to type.
        raiseAllKeys();

        char* text;
        if (SDL_HasClipboardText() && (text = SDL_GetClipboardText()) != nullptr) {
            // Sending both CR and LF will lead to two newlines in the destination for
            // each newline in the source, so we fix up any CRLFs into just a single LF.
            for (char* c = text; *c != 0; c++) {
                if (*c == '\r' && *(c + 1) == '\n') {
                    // We're using strlen() rather than strlen() - 1 since we need to add 1
                    // to copy the null terminator which is not included in strlen()'s count.
                    memmove(c, c + 1, strlen(c));
                }
            }

            // Send this text to the PC
            LiSendUtf8TextEvent(text, (unsigned int)strlen(text));

            // SDL_GetClipboardText() allocates, so we must free
            SDL_free((void*)text);
        }
        else {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "No text in clipboard to paste!");
        }
        break;
    }

    case KeyComboTogglePointerRegionLock:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected pointer region lock toggle combo");
        m_PointerRegionLockActive = !m_PointerRegionLockActive;

        // Remember that the user changed this manually, so we don't mess with it anymore
        // during windowed <-> full-screen transitions.
        m_PointerRegionLockToggledByUser = true;

        // Apply the new region lock
        updatePointerRegionLock();
        break;

    case KeyComboQuitAndExit:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected quitAndExit key combo");

        // Indicate that we want to exit afterwards
        Session::get()->setShouldExit(true);

        // Push a quit event to the main loop
        SDL_Event quitExitEvent;
        quitExitEvent.type = SDL_QUIT;
        quitExitEvent.quit.timestamp = SDL_GetTicks();
        SDL_PushEvent(&quitExitEvent);
        break;

    case KeyComboToggleKeyboardGrab:
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Detected keyboard grab toggle combo");

        // Toggle the system key capture mode
        if (isSystemKeyCaptureActive()) {
            m_CaptureSystemKeysMode = StreamingPreferences::CSK_OFF;
        }
        else {
            m_CaptureSystemKeysMode = StreamingPreferences::CSK_ALWAYS;
        }

        updateKeyboardGrabState();
        break;

    case KeyComboOverlay:
        Session::get()->toggleQtOverlayMenu();
        break;

    case KeyComboSunshineCursor:
        m_PendingHostCursorShortcut = true;
        break;

    default:
        Q_UNREACHABLE();
    }
}

void SdlInputHandler::showMouseModeNotification(bool includeMouseMode, int cursorResult)
{
    Session* session = Session::get();
    if (session == nullptr || session->m_ConnectionInterrupted || session->isReconnecting()) {
        return;
    }

    const bool absolute = isAbsoluteMouseMode();
    const bool local = m_MouseMode == StreamingPreferences::MM_ABSOLUTE_LOCAL;
    QString message = MouseModeStatus::cursorMode(local);
    if (includeMouseMode) {
        message = MouseModeStatus::mouseMode(absolute) + QStringLiteral(" · ") + message;
    }
    const bool showOverlayHint = appendRelativeOverlayHint(message);
    int duration = showOverlayHint ? 5000 : 2000;
    if (cursorResult != LI_CURSOR_MODE_OK && cursorResult != LI_CURSOR_MODE_ERR_UNSUPPORTED) {
        message +=
            QStringLiteral("\n") +
            QCoreApplication::translate("MouseModeStatus", "Failed to send cursor mode request.");
        duration = showOverlayHint ? 5000 : 4000;
    } else if (local && cursorResult == LI_CURSOR_MODE_ERR_UNSUPPORTED &&
               !m_CursorFallbackHintShown) {
        m_CursorFallbackHintShown = true;
        message +=
            QStringLiteral("\n") +
            QCoreApplication::translate("MouseModeStatus",
                                        "This host does not support cursor shape synchronization.");
        duration = 4000;
    } else if (!local && !showOverlayHint && session->supportsSunshineCursorShortcut() &&
               !m_HostCursorHintShown) {
        m_HostCursorHintShown = true;
        message +=
            QStringLiteral("\n") +
            QCoreApplication::translate(
                "MouseModeStatus",
                "If the desktop cursor is missing, press %1 to toggle the Sunshine video cursor.")
                .arg(KeyboardShortcuts::get()->label(KeyboardShortcuts::SunshineCursor));
        duration = 5000;
    }
    session->showStreamingToast(message, duration);
}

bool SdlInputHandler::appendRelativeOverlayHint(QString& message)
{
    Session* session = Session::get();
    if (session == nullptr || session->m_Toast == nullptr || !session->isStreamingWindowVisible() ||
        !session->isStreamingWindowFocused() || !session->qtOverlayParentGeometry().isValid()) {
        return false;
    }
    if (!MouseModeStatus::takeOverlayShortcutHint(!isAbsoluteMouseMode(),
                                                  session->m_Preferences->overlayMenuPosition !=
                                                      StreamingPreferences::OMP_DISABLED,
                                                  m_OverlayShortcutHintShown)) {
        return false;
    }
    message +=
        QStringLiteral("\n") + MouseModeStatus::overlayShortcutHint(
                                   KeyboardShortcuts::get()->label(KeyboardShortcuts::Overlay));
    return true;
}

void SdlInputHandler::showRelativeOverlayHintIfNeeded()
{
    Session* session = Session::get();
    if (session == nullptr || session->m_ConnectionInterrupted || session->isReconnecting() ||
        !isCaptureActive()) {
        return;
    }
    QString message = MouseModeStatus::mouseMode(false);
    if (appendRelativeOverlayHint(message)) {
        session->showStreamingToast(message, 5000);
    }
}

void SdlInputHandler::requestHostCursorToggle()
{
    sendHostCursorShortcut((SDL_GetModState() & shortcutModifiers) != 0);
}

void SdlInputHandler::sendHostCursorShortcut(bool modifiersHeld)
{
    Session* session = Session::get();
    if (session == nullptr || session->m_ConnectionInterrupted || session->isReconnecting() ||
        !session->supportsSunshineCursorShortcut()) {
        return;
    }
    const auto result = KeyboardState::sendHostCursorShortcut(
        m_KeysDown, m_ForwardedKeys, modifiersHeld,
        [](short key, char action) { return LiSendKeyboardEvent2(key, action, 0, 0); });
    const QString message =
        result == KeyboardState::ShortcutResult::Queued
            ? QCoreApplication::translate("MouseModeStatus",
                                          "Requested Sunshine video cursor toggle.")
        : result == KeyboardState::ShortcutResult::ModifierHeld
            ? QCoreApplication::translate("MouseModeStatus",
                                          "Release modifier keys before using this action.")
            : QCoreApplication::translate("MouseModeStatus",
                                          "Failed to send cursor toggle request.");
    session->showStreamingToast(message,
                                result == KeyboardState::ShortcutResult::Queued ? 2000 : 4000);
}

SdlInputHandler::KeyCombo SdlInputHandler::matchSpecialKeyCombo(const SDL_KeyboardEvent& event,
                                                                bool reconnecting) const
{
    if (event.repeat || event.state != SDL_PRESSED) {
        return KeyComboMax;
    }
    const auto mod = event.keysym.mod;
    const auto modifiers = KeyboardShortcuts::swapControlAndMetaOnMac(
        (mod & KMOD_CTRL ? Qt::ControlModifier : Qt::NoModifier) |
        (mod & KMOD_ALT ? Qt::AltModifier : Qt::NoModifier) |
        (mod & KMOD_SHIFT ? Qt::ShiftModifier : Qt::NoModifier) |
        (mod & KMOD_GUI ? Qt::MetaModifier : Qt::NoModifier));
    auto fallback = KeyComboMax;
    for (int i = 0; i < KeyComboMax; ++i) {
        const int binding = m_SpecialKeyCombos[i];
        if (!binding || (binding & int(Qt::KeyboardModifierMask)) != int(modifiers) ||
            (i == KeyComboCancelReconnect && !reconnecting)) {
            continue;
        }
        if (i == KeyComboSunshineCursor &&
            (!Session::get() || !Session::get()->supportsSunshineCursorShortcut())) {
            continue;
        }
        const auto key = shortcutKeycode(binding & ~Qt::KeyboardModifierMask);
        if (key == SDLK_UNKNOWN) {
            continue;
        }
        if (event.keysym.sym == key) {
            return static_cast<KeyCombo>(i);
        }
        const auto scan = shortcutScancode(key);
        if (fallback == KeyComboMax && scan != SDL_SCANCODE_UNKNOWN &&
            event.keysym.scancode == scan) {
            fallback = static_cast<KeyCombo>(i);
        }
    }
    return fallback;
}

bool SdlInputHandler::handleSpecialKeyEvent(const SDL_KeyboardEvent& event)
{
    const auto scan = event.keysym.scancode;
    if (event.state == SDL_RELEASED) {
        return m_ConsumedShortcutKeys.remove(scan);
    }
    if (event.repeat) {
        return m_ConsumedShortcutKeys.contains(scan);
    }
    m_ConsumedShortcutKeys.remove(scan);
    const auto combo = matchSpecialKeyCombo(event);
    if (combo == KeyComboMax) {
        return false;
    }
    m_ConsumedShortcutKeys.insert(scan);
    performSpecialKeyCombo(combo);
    if (m_PendingHostCursorShortcut && !(event.keysym.mod & shortcutModifiers)) {
        m_PendingHostCursorShortcut = false;
        sendHostCursorShortcut(false);
    }
    return true;
}

void SdlInputHandler::handleKeyEvent(SDL_KeyboardEvent* event)
{
    short keyCode;
    char modifiers;
    char flags;
    bool shouldNotConvertToScanCodeOnServer = false;
    if (event->repeat) {
        return;
    }
    const bool capturesSystemKeys = isSystemKeyCaptureActive();
    modifiers = event->keysym.mod & KMOD_SHIFT ? MODIFIER_SHIFT : 0;
    auto scanCode = event->keysym.scancode;
    for (int source = 0; source < KeyboardShortcuts::ModifierCount; ++source) {
        const auto target = m_ModifierMap[source];
        // The OS may reserve a physical GUI shortcut. Keep the existing
        // capture requirement for physical GUI keys forwarded as Win.
        const bool blocked = source >= KeyboardShortcuts::LeftWin &&
                             target >= KeyboardShortcuts::LeftWin && !capturesSystemKeys;
        if (event->keysym.mod & modifierMasks[source] && !blocked) {
            constexpr char flags[] = { MODIFIER_CTRL, MODIFIER_CTRL, MODIFIER_ALT,
                                       MODIFIER_ALT,  MODIFIER_META, MODIFIER_META };
            modifiers |= flags[target];
        }
        if (event->keysym.scancode == modifierScancodes[source]) {
            if (blocked) {
                completeHostCursorShortcutOnRelease(*event);
                return;
            }
            scanCode = modifierScancodes[target];
        }
    }

    // Set keycode. We explicitly use scancode here because GFE will try to correct
    // for AZERTY layouts on the host but it depends on receiving VK_ values matching
    // a QWERTY layout to work.
    if (scanCode >= SDL_SCANCODE_1 && scanCode <= SDL_SCANCODE_9) {
        // SDL defines SDL_SCANCODE_0 > SDL_SCANCODE_9, so we need to handle that manually
        keyCode = (scanCode - SDL_SCANCODE_1) + VK_0 + 1;
    } else if (scanCode >= SDL_SCANCODE_A && scanCode <= SDL_SCANCODE_Z) {
        keyCode = (scanCode - SDL_SCANCODE_A) + VK_A;
    } else if (scanCode >= SDL_SCANCODE_F1 && scanCode <= SDL_SCANCODE_F12) {
        keyCode = (scanCode - SDL_SCANCODE_F1) + VK_F1;
    } else if (scanCode >= SDL_SCANCODE_F13 && scanCode <= SDL_SCANCODE_F24) {
        keyCode = (scanCode - SDL_SCANCODE_F13) + VK_F13;
    } else if (scanCode >= SDL_SCANCODE_KP_1 && scanCode <= SDL_SCANCODE_KP_9) {
        // SDL defines SDL_SCANCODE_KP_0 > SDL_SCANCODE_KP_9, so we need to handle that manually
        keyCode = (scanCode - SDL_SCANCODE_KP_1) + VK_NUMPAD0 + 1;
    } else {
        switch (scanCode) {
        case SDL_SCANCODE_BACKSPACE:
            keyCode = 0x08;
            break;
        case SDL_SCANCODE_TAB:
            keyCode = 0x09;
            break;
        case SDL_SCANCODE_CLEAR:
            keyCode = 0x0C;
            break;
        case SDL_SCANCODE_KP_ENTER:
            modifiers |= MODIFIER_EXTENDED;
            Q_FALLTHROUGH();
        case SDL_SCANCODE_RETURN:
            keyCode = 0x0D;
            break;
        case SDL_SCANCODE_PAUSE:
            keyCode = 0x13;
            break;
        case SDL_SCANCODE_CAPSLOCK:
            keyCode = 0x14;
            break;
        case SDL_SCANCODE_ESCAPE:
            keyCode = 0x1B;
            break;
        case SDL_SCANCODE_SPACE:
            keyCode = 0x20;
            break;
        case SDL_SCANCODE_PAGEUP:
            keyCode = 0x21;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_PAGEDOWN:
            keyCode = 0x22;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_END:
            keyCode = 0x23;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_HOME:
            keyCode = 0x24;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_LEFT:
            keyCode = 0x25;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_UP:
            keyCode = 0x26;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_RIGHT:
            keyCode = 0x27;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_DOWN:
            keyCode = 0x28;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_SELECT:
            keyCode = 0x29;
            break;
        case SDL_SCANCODE_EXECUTE:
            keyCode = 0x2B;
            break;
        case SDL_SCANCODE_PRINTSCREEN:
            keyCode = 0x2C;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_INSERT:
            keyCode = 0x2D;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_DELETE:
            keyCode = 0x2E;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_HELP:
            keyCode = 0x2F;
            break;
        case SDL_SCANCODE_KP_0:
            // See comment above about why we only handle SDL_SCANCODE_KP_0 here
            keyCode = VK_NUMPAD0;
            break;
        case SDL_SCANCODE_0:
            // See comment above about why we only handle SDL_SCANCODE_0 here
            keyCode = VK_0;
            break;
        case SDL_SCANCODE_KP_MULTIPLY:
            keyCode = 0x6A;
            break;
        case SDL_SCANCODE_KP_PLUS:
            keyCode = 0x6B;
            break;
        case SDL_SCANCODE_KP_COMMA:
            keyCode = 0x6C;
            break;
        case SDL_SCANCODE_KP_MINUS:
            keyCode = 0x6D;
            break;
        case SDL_SCANCODE_KP_PERIOD:
            keyCode = 0x6E;
            break;
        case SDL_SCANCODE_KP_DIVIDE:
            keyCode = 0x6F;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_NUMLOCKCLEAR:
            keyCode = 0x90;
            break;
        case SDL_SCANCODE_SCROLLLOCK:
            keyCode = 0x91;
            break;
        case SDL_SCANCODE_LSHIFT:
            keyCode = 0xA0;
            break;
        case SDL_SCANCODE_RSHIFT:
            keyCode = 0xA1;
            break;
        case SDL_SCANCODE_LCTRL:
            keyCode = 0xA2;
            break;
        case SDL_SCANCODE_RCTRL:
            keyCode = 0xA3;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_LALT:
            keyCode = 0xA4;
            break;
        case SDL_SCANCODE_RALT:
            keyCode = 0xA5;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_LGUI:
            keyCode = 0x5B;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_RGUI:
            keyCode = 0x5C;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_APPLICATION:
            keyCode = 0x5D;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_BACK:
            keyCode = 0xA6;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_FORWARD:
            keyCode = 0xA7;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_REFRESH:
            keyCode = 0xA8;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_STOP:
            keyCode = 0xA9;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_SEARCH:
            keyCode = 0xAA;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_BOOKMARKS:
            keyCode = 0xAB;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_AC_HOME:
            keyCode = 0xAC;
            modifiers |= MODIFIER_EXTENDED;
            break;
        case SDL_SCANCODE_SEMICOLON:
            keyCode = 0xBA;
            break;
        case SDL_SCANCODE_EQUALS:
            keyCode = 0xBB;
            break;
        case SDL_SCANCODE_COMMA:
            keyCode = 0xBC;
            break;
        case SDL_SCANCODE_MINUS:
            keyCode = 0xBD;
            break;
        case SDL_SCANCODE_PERIOD:
            keyCode = 0xBE;
            break;
        case SDL_SCANCODE_SLASH:
            keyCode = 0xBF;
            break;
        case SDL_SCANCODE_GRAVE:
            keyCode = 0xC0;
            break;
        case SDL_SCANCODE_LEFTBRACKET:
            keyCode = 0xDB;
            break;
        case SDL_SCANCODE_INTERNATIONAL3:
            shouldNotConvertToScanCodeOnServer = true;
            Q_FALLTHROUGH();
        case SDL_SCANCODE_BACKSLASH:
            keyCode = 0xDC;
            break;
        case SDL_SCANCODE_RIGHTBRACKET:
            keyCode = 0xDD;
            break;
        case SDL_SCANCODE_APOSTROPHE:
            keyCode = 0xDE;
            break;
        case SDL_SCANCODE_INTERNATIONAL1:
            shouldNotConvertToScanCodeOnServer = true;
            Q_FALLTHROUGH();
        case SDL_SCANCODE_NONUSBACKSLASH:
            keyCode = 0xE2;
            break;
        case SDL_SCANCODE_LANG1:
            keyCode = 0x1C;
            break;
        case SDL_SCANCODE_LANG2:
            keyCode = 0x1D;
            break;
        default:
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Unhandled button event: %d", scanCode);
            return;
        }
    }

    keyCode |= 0x8000;
    flags = shouldNotConvertToScanCodeOnServer ? SS_KBE_FLAG_NON_NORMALIZED : 0;

    const uint32_t keyState = KeyboardState::pack(keyCode, modifiers, flags);

    // Track the local physical state separately from keys forwarded during this
    // connection. A forwarded key remains in the latter set until a connection
    // boundary confirms that cleanup has been attempted.
    if (event->state == SDL_PRESSED) {
        m_KeysDown.insert(keyState);
    }
    else {
        m_KeysDown.remove(keyState);
    }

    const char keyAction = event->state == SDL_PRESSED ? KEY_ACTION_DOWN : KEY_ACTION_UP;

    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                 "Keyboard %s: scancode=%d sym=%d vk=0x%04x modifiers=0x%02x flags=0x%02x keysDown=%d",
                 event->state == SDL_PRESSED ? "down" : "up",
                 (int)event->keysym.scancode,
                 (int)event->keysym.sym,
                 (int)(0x8000 | keyCode),
                 (int)(unsigned char)modifiers,
                 (int)(unsigned char)flags,
                 (int)m_KeysDown.count());

    int rc = LiSendKeyboardEvent2(0x8000 | keyCode,
                                  keyAction,
                                  modifiers,
                                  flags);
    if (rc != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "LiSendKeyboardEvent2 failed: rc=%d action=%s scancode=%d vk=0x%04x keysDown=%d",
                    rc,
                    keyAction == KEY_ACTION_DOWN ? "down" : "up",
                    (int)event->keysym.scancode,
                    (int)(0x8000 | keyCode),
                    (int)m_KeysDown.count());
    } else if (event->state == SDL_PRESSED) {
        // LiSendKeyboardEvent2() only confirms that the event was accepted by
        // the client. Keep the key in the connection ledger until cleanup so a
        // later disconnect can release it even if the queued KEY_UP was lost.
        m_ForwardedKeys.insert(keyState);
    }
    completeHostCursorShortcutOnRelease(*event);
}

void SdlInputHandler::completeHostCursorShortcutOnRelease(const SDL_KeyboardEvent& event)
{
    // Sunshine needs its original host chord. Wait until the client
    // modifiers have been released so we do not disturb any keys it is holding.
    if (m_PendingHostCursorShortcut && event.state == SDL_RELEASED &&
        !(event.keysym.mod & shortcutModifiers)) {
        m_PendingHostCursorShortcut = false;
        sendHostCursorShortcut(false);
    }
}

void SdlInputHandler::raiseAllKeys(bool clearLocalKeys, bool includeForwardedKeys,
                                   bool clearForwardedKeys)
{
    if (clearLocalKeys) {
        m_ConsumedShortcutKeys.clear();
        m_PendingHostCursorShortcut = false;
    }
    QSet<uint32_t> pendingKeys = m_KeysDown;
    if (includeForwardedKeys) {
        pendingKeys.unite(m_ForwardedKeys);
    }
    if (pendingKeys.isEmpty()) {
        return;
    }

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Raising %d keys%s", (int)pendingKeys.count(),
                clearLocalKeys && (!includeForwardedKeys || clearForwardedKeys)
                    ? ""
                    : " (keeping state for retry)");

    const int failedCount = KeyboardState::raiseKeys(
        m_KeysDown, m_ForwardedKeys, clearLocalKeys, includeForwardedKeys, clearForwardedKeys,
        [](uint32_t keyDown) {
            const short code = KeyboardState::code(keyDown);
            int rc =
                LiSendKeyboardEvent2(code, KEY_ACTION_UP, KeyboardState::extendedModifier(keyDown),
                                     KeyboardState::flags(keyDown));
            if (rc != 0) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "LiSendKeyboardEvent2 failed while raising key: rc=%d vk=0x%04x", rc,
                            (int)(uint16_t)code);
            }
            return rc;
        });

    if (failedCount != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Keeping %d keys marked down for a later retry",
                    failedCount);
    }
}
