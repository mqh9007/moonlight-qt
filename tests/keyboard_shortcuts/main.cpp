#include "settings/keyboardshortcuts.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

class PreferenceStub : public QObject
{
    Q_OBJECT

signals:
    void languageChanged();
};

namespace {
QQuickItem* findItem(QQuickItem* item, const QString& name)
{
    if (item->objectName() == name) {
        return item;
    }
    for (auto* child : item->childItems()) {
        if (auto* result = findItem(child, name)) {
            return result;
        }
    }
    return nullptr;
}
}

class KeyboardShortcutsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDirectory.isValid());
        QCoreApplication::setOrganizationName("MoonlightTests");
        QCoreApplication::setApplicationName("KeyboardShortcuts");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
    }

    void init() { QSettings().clear(); }

    void recordsAndPersistsBindings()
    {
        KeyboardShortcuts settings;
        settings.setLayout(KeyboardShortcuts::Windows);
        QCOMPARE(settings.label(KeyboardShortcuts::Overlay), QStringLiteral("Ctrl+Alt+Shift+O"));
        QVERIFY(
            settings.setBinding(KeyboardShortcuts::Overlay, Qt::Key_F6, Qt::NoModifier).isEmpty());
        QCOMPARE(settings.label(KeyboardShortcuts::Overlay), QStringLiteral("F6"));

        QVERIFY(!settings.setBinding(KeyboardShortcuts::Disconnect, Qt::Key_F6, Qt::NoModifier)
                     .isEmpty());
        QVERIFY(settings.setBinding(KeyboardShortcuts::OpenSettings, Qt::Key_F6, Qt::NoModifier)
                    .isEmpty());
        QVERIFY(
            !settings.setBinding(KeyboardShortcuts::Help, Qt::Key_F6, Qt::NoModifier).isEmpty());

        KeyboardShortcuts reopened;
        QCOMPARE(reopened.layout(), int(KeyboardShortcuts::Windows));
        QCOMPARE(reopened.label(KeyboardShortcuts::Overlay), QStringLiteral("F6"));
        QCOMPARE(reopened.label(KeyboardShortcuts::OpenSettings), QStringLiteral("F6"));
        reopened.reset();
        QVERIFY(reopened.label(KeyboardShortcuts::Overlay) != QStringLiteral("F6"));
        QCOMPARE(KeyboardShortcuts().layout(), int(KeyboardShortcuts::Automatic));
    }

    void displayLayoutPreservesPhysicalBinding()
    {
        KeyboardShortcuts settings;
        const auto original = settings.bindings(KeyboardShortcuts::Disconnect);
        settings.setLayout(KeyboardShortcuts::Mac);
        QCOMPARE(settings.label(KeyboardShortcuts::Disconnect), QStringLiteral("⌃⌥⇧Q"));
        settings.setLayout(KeyboardShortcuts::Windows);
        QCOMPARE(settings.label(KeyboardShortcuts::Disconnect), QStringLiteral("Ctrl+Alt+Shift+Q"));
        QCOMPARE(settings.bindings(KeyboardShortcuts::Disconnect), original);
    }

    void modifierMappingsMigrateSwapAndReset()
    {
        QSettings().setValue(QStringLiteral("swapwinaltkeys"), true);
        KeyboardShortcuts settings;
        auto map = settings.modifierMap(true);
        QCOMPARE(map[KeyboardShortcuts::LeftAlt], KeyboardShortcuts::LeftWin);
        QCOMPARE(map[KeyboardShortcuts::RightAlt], KeyboardShortcuts::RightWin);

        settings.setModifierMapping(KeyboardShortcuts::LeftWin, KeyboardShortcuts::RightControl);
        map = KeyboardShortcuts().modifierMap(true);
        QCOMPARE(map[KeyboardShortcuts::LeftWin], KeyboardShortcuts::RightControl);
        QCOMPARE(map[KeyboardShortcuts::RightControl], KeyboardShortcuts::LeftAlt);
        QCOMPARE(map[KeyboardShortcuts::RightWin], KeyboardShortcuts::RightAlt);

        settings.reset();
        QCOMPARE(KeyboardShortcuts().modifierMap(true), KeyboardShortcuts::defaultModifierMap());
    }

    void embeddedChineseTranslations()
    {
        QTranslator translator;
        QVERIFY(translator.load(QStringLiteral(":/languages/qml_zh_CN")));
        QVERIFY(QCoreApplication::installTranslator(&translator));

        KeyboardShortcuts settings;
        QCOMPARE(settings.actionName(KeyboardShortcuts::SearchSettings),
                 QStringLiteral("搜索设置"));
        QCOMPARE(QCoreApplication::translate("ShortcutSettingsPage", "Restore defaults"),
                 QStringLiteral("恢复默认"));
        QVERIFY(QCoreApplication::removeTranslator(&translator));
        QVERIFY(translator.load(QStringLiteral(":/languages/qml_zh_TW")));
        QVERIFY(!translator.translate("ShortcutSettingsPage", "Modifier mapping").isEmpty());
    }

    void settingsPageRecordsAndTriggersShortcut()
    {
        auto settings = KeyboardShortcuts::get();
        settings->reset();
        qmlRegisterSingletonType<KeyboardShortcuts>("KeyboardShortcuts", 1, 0, "KeyboardShortcuts",
                                                    [](QQmlEngine*, QJSEngine*) -> QObject* {
                                                        auto instance = KeyboardShortcuts::get();
                                                        QQmlEngine::setObjectOwnership(
                                                            instance, QQmlEngine::CppOwnership);
                                                        return instance;
                                                    });

        qmlRegisterSingletonType<PreferenceStub>(
            "StreamingPreferences", 1, 0, "StreamingPreferences",
            [](QQmlEngine*, QJSEngine*) -> QObject* { return new PreferenceStub; });
        qmlRegisterModule("SdlGamepadKeyNavigation", 1, 0);
        qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import "qrc:/gui/settings"
            import KeyboardShortcuts 1.0
            Window {
                id: window
                width: 750
                height: 700
                visible: true
                property int activations: 0
                ShortcutSettingsPage { width: parent.width }
                Shortcut {
                    sequences: KeyboardShortcuts.desktopBindings[KeyboardShortcuts.SearchSettings]
                    onActivated: window.activations++
                }
            }
        )",
                          QUrl("qrc:/test.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        const QScopedPointer<QQuickWindow> window(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY2(window, qPrintable(component.errorString()));
        QVERIFY(QTest::qWaitForWindowActive(window.data()));

        const QString name = QStringLiteral("shortcut-%1").arg(KeyboardShortcuts::SearchSettings);
        auto* button = findItem(window->contentItem(), name);
        QVERIFY(button);
        const auto buttonCenter =
            button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
        QTest::mouseClick(window.data(), Qt::LeftButton, Qt::NoModifier, buttonCenter);
        QTRY_VERIFY(window->activeFocusItem() != button);
        QTest::keyClick(window.data(), Qt::Key_F6);
        QTRY_COMPARE(settings->label(KeyboardShortcuts::SearchSettings), QStringLiteral("F6"));
        QCOMPARE(window->property("activations").toInt(), 0);
        QTest::keyClick(window.data(), Qt::Key_F6);
        QTRY_COMPARE(window->property("activations").toInt(), 1);
    }

private:
    QTemporaryDir settingsDirectory;
};

QTEST_MAIN(KeyboardShortcutsTest)
#include "main.moc"
