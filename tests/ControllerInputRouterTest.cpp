#include <QtTest>
#include <QSignalSpy>

#include "core/ControllerInputRouter.h"

class ControllerInputRouterTest : public QObject
{
    Q_OBJECT

private slots:
    void mapsAnalogStickDirections();
    void detectsTriggerThreshold();
    void recognizesLeftAndRightStickClickMappings();
    void handlesExtremeAnalogAxisValues();
    void respectsAnalogDeadZone();
    void emitsButtonActionsOnlyOnPressEdges();
    void emitsDetailsOnlyOnPressEdges();
    void emitsNavigationImmediatelyAndRepeatsAtCadence();
    void acceleratesHeldNavigationWhenEnabled();
    void keepsDefaultNavigationCadenceWhenAccelerationDisabled();
    void changingDirectionNavigatesImmediately();
    void releasingDirectionResetsRepeatTimer();
    void suspendedInputDoesNotEmitActions();
    void heldButtonsDoNotFireWhenInputResumes();
    void emitsInputEnabledChangeOnlyWhenStateChanges();
    void gameSessionSuspendsNavigationWithoutChangingPreference();
    void heldButtonsDoNotFireWhenGameSessionEnds();
    void resolvesActionsFromCustomMappings();
    void resolvesNavigationFromCustomMappings();
    void supportsMultipleInputsForOneAction();
    void detectsOnlyNewlyPressedInputs();
};

void ControllerInputRouterTest::mapsAnalogStickDirections()
{
    QCOMPARE(ControllerInputRouter::directionFromAxes(-20000, 0), QStringLiteral("left"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(20000, 0), QStringLiteral("right"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(0, -20000), QStringLiteral("up"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(0, 20000), QStringLiteral("down"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(12000, 22000), QStringLiteral("down"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(-22000, 12000), QStringLiteral("left"));
}

void ControllerInputRouterTest::detectsTriggerThreshold()
{
    QVERIFY(!ControllerInputRouter::triggerPressed(0));
    QVERIFY(!ControllerInputRouter::triggerPressed(15999));
    QVERIFY(ControllerInputRouter::triggerPressed(16000));
    QVERIFY(ControllerInputRouter::triggerPressed(32767));
    QVERIFY(!ControllerInputRouter::triggerPressed(100, 200));
    QVERIFY(ControllerInputRouter::triggerPressed(200, 200));
}

void ControllerInputRouterTest::recognizesLeftAndRightStickClickMappings()
{
    const QVariantMap profile{
        {QStringLiteral("select"), QVariantList{QStringLiteral("leftstick-click")}},
        {QStringLiteral("back"), QVariantList{QStringLiteral("rightstick-click")}}
    };
    QVERIFY(ControllerInputRouter::actionPressed(
        profile, QStringLiteral("select"), {QStringLiteral("leftstick-click")}));
    QVERIFY(ControllerInputRouter::actionPressed(
        profile, QStringLiteral("back"), {QStringLiteral("rightstick-click")}));
    QCOMPARE(ControllerInputRouter::firstNewInput(
        {QStringLiteral("leftstick-click")}, {}), QStringLiteral("leftstick-click"));
    QCOMPARE(ControllerInputRouter::firstNewInput(
        {QStringLiteral("rightstick-click")}, {}), QStringLiteral("rightstick-click"));
}

void ControllerInputRouterTest::handlesExtremeAnalogAxisValues()
{
    // SDL axes are signed 16-bit values; both extrema must be safe.
    QCOMPARE(ControllerInputRouter::directionFromAxes(-32768, 0), QStringLiteral("left"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(32767, 0), QStringLiteral("right"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(0, -32768), QStringLiteral("up"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(0, 32767), QStringLiteral("down"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(-32768, 32767), QStringLiteral("left"));
}

void ControllerInputRouterTest::respectsAnalogDeadZone()
{
    QCOMPARE(ControllerInputRouter::directionFromAxes(15999, 0), QString());
    QCOMPARE(ControllerInputRouter::directionFromAxes(0, -16000), QString());
    QCOMPARE(ControllerInputRouter::directionFromAxes(16001, 0), QStringLiteral("right"));
    QCOMPARE(ControllerInputRouter::directionFromAxes(0, -16001), QStringLiteral("up"));
}

void ControllerInputRouterTest::emitsDetailsOnlyOnPressEdges()
{
    ControllerInputRouter router;
    QSignalSpy details(&router, &ControllerInputRouter::detailsRequested);
    QSignalSpy select(&router, &ControllerInputRouter::selectRequested);

    router.processFrame({}, false, false, false, false, false, 0, true);
    router.processFrame({}, false, false, false, false, false, 16, true);
    QCOMPARE(details.count(), 1);
    QCOMPARE(select.count(), 0);

    router.processFrame({}, false, false, false, false, false, 32, false);
    router.processFrame({}, false, false, false, false, false, 48, true);
    QCOMPARE(details.count(), 2);

    // Omitting the argument means not pressed, as for existing callers.
    router.processFrame({}, false, false, false, false, false, 64);
    router.processFrame({}, false, false, false, false, false, 80, true);
    QCOMPARE(details.count(), 3);

    // Search (Y) fires once per press, like Details.
    QSignalSpy search(&router, &ControllerInputRouter::searchRequested);
    router.processFrame({}, false, false, false, false, false, 96, false, true);
    router.processFrame({}, false, false, false, false, false, 112, false, true);
    QCOMPARE(search.count(), 1);
    router.processFrame({}, false, false, false, false, false, 128, false, false);
    router.processFrame({}, false, false, false, false, false, 144, false, true);
    QCOMPARE(search.count(), 2);

    // Done on the on-screen keyboard (R2 / RT), also once per press.
    QSignalSpy keyboardDone(&router, &ControllerInputRouter::keyboardDoneRequested);
    router.processFrame({}, false, false, false, false, false, 160, false, false, true);
    router.processFrame({}, false, false, false, false, false, 176, false, false, true);
    QCOMPARE(keyboardDone.count(), 1);
    QCOMPARE(search.count(), 2);

    // The toolbar (View / Select), once per press.
    QSignalSpy toolbar(&router, &ControllerInputRouter::toolbarRequested);
    router.processFrame({}, false, false, false, false, false, 192, false, false, false, true);
    router.processFrame({}, false, false, false, false, false, 208, false, false, false, true);
    QCOMPARE(toolbar.count(), 1);
    QCOMPARE(keyboardDone.count(), 1);
}

void ControllerInputRouterTest::emitsButtonActionsOnlyOnPressEdges()
{
    ControllerInputRouter router;
    QSignalSpy select(&router, &ControllerInputRouter::selectRequested);
    QSignalSpy back(&router, &ControllerInputRouter::backRequested);
    QSignalSpy menu(&router, &ControllerInputRouter::menuRequested);
    QSignalSpy previous(&router, &ControllerInputRouter::previousSectionRequested);
    QSignalSpy next(&router, &ControllerInputRouter::nextSectionRequested);

    router.processFrame({}, true, true, true, true, true, 0);
    router.processFrame({}, true, true, true, true, true, 16);
    QCOMPARE(select.count(), 1);
    QCOMPARE(back.count(), 1);
    QCOMPARE(menu.count(), 1);
    QCOMPARE(previous.count(), 1);
    QCOMPARE(next.count(), 1);

    router.processFrame({}, false, false, false, false, false, 32);
    router.processFrame({}, true, true, true, true, true, 48);
    QCOMPARE(select.count(), 2);
    QCOMPARE(back.count(), 2);
    QCOMPARE(menu.count(), 2);
    QCOMPARE(previous.count(), 2);
    QCOMPARE(next.count(), 2);
}

void ControllerInputRouterTest::emitsNavigationImmediatelyAndRepeatsAtCadence()
{
    ControllerInputRouter router;
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    router.processFrame("down", false, false, false, false, false, 0);
    router.processFrame("down", false, false, false, false, false, 100);
    QCOMPARE(navigation.count(), 1);

    router.processFrame("down", false, false, false, false, false, 219);
    QCOMPARE(navigation.count(), 1);
    router.processFrame("down", false, false, false, false, false, 220);
    QCOMPARE(navigation.count(), 2);
    QCOMPARE(navigation.at(1).at(0).toString(), QStringLiteral("down"));
}

void ControllerInputRouterTest::acceleratesHeldNavigationWhenEnabled()
{
    ControllerInputRouter router;
    router.setNavigationAccelerationEnabled(true);
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    router.processFrame("down", false, false, false, false, false, 0);
    router.processFrame("down", false, false, false, false, false, 279);
    QCOMPARE(navigation.count(), 1);
    router.processFrame("down", false, false, false, false, false, 280);
    QCOMPARE(navigation.count(), 2);

    // At 500 ms the repeat interval changes to 150 ms. The prior
    // navigation was at 280 ms, so the shorter interval is already due.
    router.processFrame("down", false, false, false, false, false, 500);
    QCOMPARE(navigation.count(), 3);
    router.processFrame("down", false, false, false, false, false, 649);
    QCOMPARE(navigation.count(), 3);
    router.processFrame("down", false, false, false, false, false, 650);
    QCOMPARE(navigation.count(), 4);

    // At 900 ms the interval becomes 75 ms. The first poll at 974 ms
    // emits because 324 ms have elapsed since the previous event at 650 ms.
    router.processFrame("down", false, false, false, false, false, 974);
    QCOMPARE(navigation.count(), 5);
    router.processFrame("down", false, false, false, false, false, 1048);
    QCOMPARE(navigation.count(), 5);
    router.processFrame("down", false, false, false, false, false, 1049);
    QCOMPARE(navigation.count(), 6);
}

void ControllerInputRouterTest::keepsDefaultNavigationCadenceWhenAccelerationDisabled()
{
    ControllerInputRouter router;
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    router.processFrame("down", false, false, false, false, false, 0);
    router.processFrame("down", false, false, false, false, false, 219);
    QCOMPARE(navigation.count(), 1);
    router.processFrame("down", false, false, false, false, false, 220);
    QCOMPARE(navigation.count(), 2);
}

void ControllerInputRouterTest::changingDirectionNavigatesImmediately()
{
    ControllerInputRouter router;
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    router.processFrame("left", false, false, false, false, false, 0);
    router.processFrame("right", false, false, false, false, false, 10);

    QCOMPARE(navigation.count(), 2);
    QCOMPARE(navigation.at(0).at(0).toString(), QStringLiteral("left"));
    QCOMPARE(navigation.at(1).at(0).toString(), QStringLiteral("right"));
}

void ControllerInputRouterTest::releasingDirectionResetsRepeatTimer()
{
    ControllerInputRouter router;
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    router.processFrame("up", false, false, false, false, false, 0);
    router.processFrame({}, false, false, false, false, false, 100);
    router.processFrame("up", false, false, false, false, false, 101);

    QCOMPARE(navigation.count(), 2);
}

void ControllerInputRouterTest::suspendedInputDoesNotEmitActions()
{
    ControllerInputRouter router;
    QSignalSpy select(&router, &ControllerInputRouter::selectRequested);
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    router.setInputEnabled(false);
    router.processFrame("up", true, false, false, false, false, 0);
    QCOMPARE(select.count(), 0);
    QCOMPARE(navigation.count(), 0);
}

void ControllerInputRouterTest::heldButtonsDoNotFireWhenInputResumes()
{
    ControllerInputRouter router;
    QSignalSpy select(&router, &ControllerInputRouter::selectRequested);

    router.setInputEnabled(false);
    router.processFrame({}, true, false, false, false, false, 0);
    router.setInputEnabled(true);
    router.processFrame({}, true, false, false, false, false, 16);
    QCOMPARE(select.count(), 0);

    router.processFrame({}, false, false, false, false, false, 32);
    router.processFrame({}, true, false, false, false, false, 48);
    QCOMPARE(select.count(), 1);
}

void ControllerInputRouterTest::emitsInputEnabledChangeOnlyWhenStateChanges()
{
    ControllerInputRouter router;
    QSignalSpy changed(&router, &ControllerInputRouter::inputEnabledChanged);

    router.setInputEnabled(true);
    QCOMPARE(changed.count(), 0);
    router.setInputEnabled(false);
    router.setInputEnabled(false);
    router.setInputEnabled(true);
    QCOMPARE(changed.count(), 2);
}


void ControllerInputRouterTest::gameSessionSuspendsNavigationWithoutChangingPreference()
{
    ControllerInputRouter router;
    QSignalSpy select(&router, &ControllerInputRouter::selectRequested);
    QSignalSpy navigation(&router, &ControllerInputRouter::navigationRequested);

    QVERIFY(router.inputEnabled());
    QVERIFY(router.navigationActive());

    router.setGameSessionActive(true);
    QVERIFY(router.inputEnabled());
    QVERIFY(!router.navigationActive());
    router.processFrame("up", true, false, false, false, false, 0);
    QCOMPARE(select.count(), 0);
    QCOMPARE(navigation.count(), 0);

    router.setGameSessionActive(false);
    QVERIFY(router.inputEnabled());
    QVERIFY(router.navigationActive());
    router.processFrame("up", false, false, false, false, false, 16);
    QCOMPARE(navigation.count(), 1);

    router.setInputEnabled(false);
    router.setGameSessionActive(true);
    router.setGameSessionActive(false);
    QVERIFY(!router.inputEnabled());
    QVERIFY(!router.navigationActive());
    router.processFrame("down", true, false, false, false, false, 32);
    QCOMPARE(select.count(), 0);
    QCOMPARE(navigation.count(), 1);
}

void ControllerInputRouterTest::heldButtonsDoNotFireWhenGameSessionEnds()
{
    ControllerInputRouter router;
    QSignalSpy select(&router, &ControllerInputRouter::selectRequested);

    router.setGameSessionActive(true);
    router.processFrame({}, true, false, false, false, false, 0);
    router.setGameSessionActive(false);
    router.processFrame({}, true, false, false, false, false, 16);
    QCOMPARE(select.count(), 0);

    router.processFrame({}, false, false, false, false, false, 32);
    router.processFrame({}, true, false, false, false, false, 48);
    QCOMPARE(select.count(), 1);
}

void ControllerInputRouterTest::resolvesActionsFromCustomMappings()
{
    const QVariantMap profile{
        {QStringLiteral("select"), QVariantList{QStringLiteral("x")}},
        {QStringLiteral("back"), QVariantList{QStringLiteral("y")}}
    };

    QVERIFY(ControllerInputRouter::actionPressed(
        profile, QStringLiteral("select"), {QStringLiteral("x")}));
    QVERIFY(!ControllerInputRouter::actionPressed(
        profile, QStringLiteral("select"), {QStringLiteral("a")}));
    QVERIFY(ControllerInputRouter::actionPressed(
        profile, QStringLiteral("back"), {QStringLiteral("y")}));
}

void ControllerInputRouterTest::resolvesNavigationFromCustomMappings()
{
    const QVariantMap profile{
        {QStringLiteral("navigateUp"), QVariantList{QStringLiteral("x")}},
        {QStringLiteral("navigateDown"), QVariantList{QStringLiteral("b")}},
        {QStringLiteral("navigateLeft"), QVariantList{QStringLiteral("leftstick-left")}},
        {QStringLiteral("navigateRight"), QVariantList{QStringLiteral("dpad-right")}}
    };

    QCOMPARE(ControllerInputRouter::directionFromProfile(
                 profile, {QStringLiteral("x")}), QStringLiteral("up"));
    QCOMPARE(ControllerInputRouter::directionFromProfile(
                 profile, {QStringLiteral("leftstick-left")}), QStringLiteral("left"));
    QCOMPARE(ControllerInputRouter::directionFromProfile(
                 profile, {QStringLiteral("dpad-right")}), QStringLiteral("right"));
    QVERIFY(ControllerInputRouter::directionFromProfile(profile, {}).isEmpty());
}

void ControllerInputRouterTest::detectsOnlyNewlyPressedInputs()
{
    QCOMPARE(ControllerInputRouter::firstNewInput(
                 {QStringLiteral("a")}, {}),
             QStringLiteral("a"));
    QVERIFY(ControllerInputRouter::firstNewInput(
                {QStringLiteral("a")}, {QStringLiteral("a")}).isEmpty());
    QCOMPARE(ControllerInputRouter::firstNewInput(
                 {QStringLiteral("a"), QStringLiteral("dpad-up")},
                 {QStringLiteral("a")}),
             QStringLiteral("dpad-up"));
    QVERIFY(ControllerInputRouter::firstNewInput({}, {}).isEmpty());
}

void ControllerInputRouterTest::supportsMultipleInputsForOneAction()
{
    const QVariantMap profile{
        {QStringLiteral("select"), QVariantList{
             QStringLiteral("a"), QStringLiteral("rightshoulder"),
             QStringLiteral("lefttrigger")}}
    };

    QVERIFY(ControllerInputRouter::actionPressed(
        profile, QStringLiteral("select"), {QStringLiteral("rightshoulder")}));
    QVERIFY(ControllerInputRouter::actionPressed(
        profile, QStringLiteral("select"), {QStringLiteral("lefttrigger")}));
}

QTEST_GUILESS_MAIN(ControllerInputRouterTest)
#include "ControllerInputRouterTest.moc"
