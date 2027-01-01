#include "support/Fixture.h"

#include "capture/HistoryStrip.h"
#include "capture/QrCodes.h"
#include "trim/Timeline.h"
#include "ui/Motion.h"

#include <QApplication>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTabBar>
#include <QVariantAnimation>

#include <qpa/qplatformdrag.h>

namespace {

// 离屏模式每秒刷新 60 次，一帧不到 17 毫秒。
constexpr int kFrameTime = 17;

QWidget *anyHistoryStrip()
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && window->objectName() == "historyStrip")
            return window;
    }
    return nullptr;
}

} // namespace

// 界面里的过渡动画：历史横条、截图浮层面板、ToolTip、设置窗口、拼图和剪辑窗口。
class AnimationTest : public Fixture {
    Q_OBJECT

private slots:
    void historyStripAnimatesOpenAndClose();
    void interruptedHistoryStripDoesNotJump();
    void historyCardHoverAndCopiedAnimate();
    void interruptedHoverDoesNotJump();
    void toolbarFadesInOnce();
    void slowFirstFrameIsNotSkipped_data();
    void slowFirstFrameIsNotSkipped();
    void previewStartIsNotSkipped_data() { slowFirstFrameIsNotSkipped_data(); }
    void previewStartIsNotSkipped();
    void capturePanelsFadeIn();
    void shadowsFollowPanels();
    void toolTipFadesInAndOut();
    void settingsSidebarGlidesAndPagesFade();
    void resizingFinishesPageSwitch();
    void collageDropHintAndSuggestionFade();
    void trimTransitionsAreSmooth();

private:
    // animation 刚开始播。window 这时第一次重画用 100 毫秒，返回动画的第一步走到了多少毫秒。
    int firstStepAfterSlowPaint(const QVariantAnimation *animation, QWidget *window);
};

// 历史横条打开时从顶部滑下并更早显实玻璃，收起时向上轻快退场；截图前立即收起，不会进到画面里。
void AnimationTest::historyStripAnimatesOpenAndClose()
{
    m_archive->add(plainFrame().image);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    m_session.reset();

    for (const bool glass : {true, false}) {
        glassSupported = glass;
        // Windows 带 DWM 毛玻璃的窗口设透明会变灰，只做滑动；其他情况同步渐显渐隐。
        const bool fades =
#ifdef Q_OS_WIN
            !glass;
#else
            true;
#endif
        HistoryStrip::toggle(*m_archive);
        QWidget *strip = historyStrip();
        QVERIFY(strip);
        const int targetY = strip->screen()->availableGeometry().top() + 10;
        // 刚开始在目标位置上方，支持透明渐变时从 0 起步。
        QVERIFY(targetY - strip->y() >= 18);
        QCOMPARE(strip->windowOpacity(), fades ? 0.0 : 1.0);
        auto *openAnim = runningAnimation(strip, "stasisMotion");
        QVERIFY(openAnim && openAnim->duration() >= 220);
        openAnim->setCurrentTime(openAnim->duration() / 4);
        const int earlyY = strip->y();
        const qreal earlyOpacity = strip->windowOpacity();
        QVERIFY(earlyY > targetY - 20 && earlyY < targetY);
        QVERIFY(fades ? (earlyOpacity > 0.2 && earlyOpacity < 1.0) : qFuzzyCompare(earlyOpacity, 1.0));
        // 渐显比位移更早到位：50% 进度时玻璃已完全显实，窗口仍在轻缓落位。
        openAnim->setCurrentTime(openAnim->duration() / 2);
        QCOMPARE(strip->windowOpacity(), 1.0);
        QVERIFY(strip->y() < targetY);
        // 很快到达最终位置并完全不透明。
        QTRY_COMPARE_WITH_TIMEOUT(strip->windowOpacity(), 1.0, 600);
        QTRY_COMPARE_WITH_TIMEOUT(strip->y(), targetY, 600);

        // 点关闭按钮收起：马上脱离激活并不可交互，随后平滑收起并销毁。
        QTest::mouseClick(strip->findChild<QAbstractButton *>("close"), Qt::LeftButton);
        QVERIFY(!historyStrip());
        QVERIFY(anyHistoryStrip() == strip);
        QVERIFY(!strip->isEnabled());
        auto *closeAnim = runningAnimation(strip, "stasisMotion");
        QVERIFY(closeAnim);
        closeAnim->setCurrentTime(closeAnim->duration() / 2);
        QVERIFY(strip->y() < targetY);
        QVERIFY(fades ? (strip->windowOpacity() > 0.0 && strip->windowOpacity() < 1.0)
                      : qFuzzyCompare(strip->windowOpacity(), 1.0));
        QTRY_VERIFY_WITH_TIMEOUT(!anyHistoryStrip(), 500);
    }

    // 刚打开还没画完首帧就立刻关闭，不会被首帧回调重新拉回展开动画。
    HistoryStrip::toggle(*m_archive);
    QVERIFY(historyStrip());
    HistoryStrip::toggle(*m_archive);
    QVERIFY(!historyStrip());
    QTRY_VERIFY_WITH_TIMEOUT(!anyHistoryStrip(), 500);

    // 截图前调用 closeUnpinned() 必须马上消失，不等淡出。
    HistoryStrip::toggle(*m_archive);
    finishFades(historyStrip());
    HistoryStrip::closeUnpinned();
    QVERIFY(!anyHistoryStrip());
}

// 横条还没有完全打开就收起，从现在的位置和不透明度接着走。
void AnimationTest::interruptedHistoryStripDoesNotJump()
{
    m_archive->add(plainFrame().image);
    QThreadPool::globalInstance()->waitForDone();
    m_session.reset();
    glassSupported = false;
    for (const int percent : {15, 30, 60}) {
        HistoryStrip::toggle(*m_archive);
        QWidget *strip = historyStrip();
        QCoreApplication::processEvents();
        auto *opening = runningAnimation(strip, "stasisMotion");
        QVERIFY(opening);
        opening->setCurrentTime(opening->duration() * percent / 100);
        const qreal opacity = strip->windowOpacity();
        const int y = strip->y();
        HistoryStrip::toggle(*m_archive);
        auto *closing = runningAnimation(strip, "stasisMotion");
        QVERIFY(closing);
        closing->setCurrentTime(1);
        QVERIFY2(std::abs(strip->windowOpacity() - opacity) < 0.05,
                 qPrintable(QString("%1 → %2").arg(opacity).arg(strip->windowOpacity())));
        QVERIFY2(std::abs(strip->y() - y) <= 1, qPrintable(QString("%1 → %2").arg(y).arg(strip->y())));
        finishFades(strip);
        QTRY_VERIFY(!anyHistoryStrip());
    }
}

// 悬停历史卡片时操作栏微幅上浮淡入、离开时下沉淡出；定住后点图，“已复制”遮罩淡入再淡出。
void AnimationTest::historyCardHoverAndCopiedAnimate()
{
    m_archive->add(plainFrame().image);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    m_session.reset();

    HistoryStrip::toggle(*m_archive);
    QWidget *strip = historyStrip();
    finishFades(strip);
    auto *card = strip->findChild<QAbstractButton *>("historyCard");
    QVERIFY(card);
    const QImage idle = card->grab().toImage();

    const QPoint center = card->mapTo(strip, card->rect().center());
    QTest::mouseMove(strip->windowHandle(), {1, 1});
    QTest::mouseMove(strip->windowHandle(), center);
    QCoreApplication::processEvents();
    QWidget *bar = card->findChild<QAbstractButton *>("pin")->parentWidget();
    QVERIFY(bar->isVisible());
    auto *barFade = runningAnimation(bar, "stasisFade");
    QVERIFY(barFade);
    QVERIFY(qobject_cast<QGraphicsOpacityEffect *>(bar->graphicsEffect()));
    const int barStartY = bar->y();
    QTRY_VERIFY_WITH_TIMEOUT(!bar->graphicsEffect(), 400);
    finishFades(card);
    QVERIFY(bar->y() < barStartY);
    const QImage hovered = card->grab().toImage();
    QVERIFY(hovered != idle);

    // 移开鼠标：真实操作栏立刻隐藏，卡片上保留柔和下沉淡出过渡，结束后回到静息画面。
    QTest::mouseMove(strip->windowHandle(), {1, 1});
    QCoreApplication::processEvents();
    QVERIFY(!bar->isVisible());
    auto *leaveAnim = runningAnimation(card, "stasisMotion");
    QVERIFY(leaveAnim);
    leaveAnim->setCurrentTime(leaveAnim->duration() / 2);
    const QImage leaving = card->grab().toImage();
    QVERIFY(leaving != idle && leaving != hovered);
    finishFades(card);
    QCOMPARE(card->grab().toImage(), idle);

    // 定住后点图，“已复制”平滑淡入并在定时结束后淡出。
    QTest::mouseClick(strip->findChild<QAbstractButton *>("keepOpen"), Qt::LeftButton);
    QTest::mouseClick(card, Qt::LeftButton, {}, {20, 20});
    QVERIFY(runningAnimation(card, "stasisMotion"));
    QTRY_VERIFY_WITH_TIMEOUT(!runningAnimation(card, "stasisMotion"), 400);
    QTRY_VERIFY_WITH_TIMEOUT(!card->property("copied").toBool(), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!runningAnimation(card, "stasisMotion"), 500);
}

// 鼠标快速离开又回到卡片上，边框从现在的亮度接着变。
void AnimationTest::interruptedHoverDoesNotJump()
{
    m_archive->add(plainFrame().image);
    QThreadPool::globalInstance()->waitForDone();
    m_session.reset();
    HistoryStrip::toggle(*m_archive);
    QWidget *strip = historyStrip();
    QCoreApplication::processEvents();
    finishFades(strip);
    auto *card = strip->findChild<QAbstractButton *>("historyCard");
    const auto border = [card] { return card->grab().toImage().pixelColor(card->width() / 2, 0).lightness(); };
    const QPointF center = card->rect().center();
    const auto enter = [&] {
        QEnterEvent event(center, center, card->mapToGlobal(center));
        QApplication::sendEvent(card, &event);
    };
    const int idle = border();
    enter();
    finishFades(card);
    const int hovered = border();
    QVERIFY(std::abs(hovered - idle) > 10);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(card, &leave);
    auto *leaving = runningAnimation(card, "stasisMotion");
    QVERIFY(leaving);
    leaving->setCurrentTime(leaving->duration() / 2);
    const int halfway = border();
    QVERIFY(halfway != idle && halfway != hovered);
    enter();
    QVERIFY2(std::abs(border() - halfway) <= 1, qPrintable(QString("%1 → %2").arg(halfway).arg(border())));
}

// 工具栏正在淡入时，后台找完了二维码，要重新摆放面板。工具栏接着淡入，不会从头再来。
void AnimationTest::toolbarFadesInOnce()
{
    open({plainFrame()});
    QSignalSpy found(m_overlay->findChild<QrCodes *>(), &QrCodes::found);
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    auto *fade = runningAnimation(toolbar(), "stasisFade");
    QVERIFY(fade);
    // 放慢，找完的时候还没有播完。
    fade->setDuration(60'000);
    fade->setCurrentTime(30'000);
    const auto opacity = [this] {
        const auto *effect = qobject_cast<QGraphicsOpacityEffect *>(toolbar()->graphicsEffect());
        return effect ? effect->opacity() : 1.0;
    };
    const qreal before = opacity();
    QVERIFY(before > 0.5);
    QVERIFY(found.count() == 1 || found.wait());
    QVERIFY2(opacity() >= before, qPrintable(QString("%1 → %2").arg(before).arg(opacity())));
}

void AnimationTest::slowFirstFrameIsNotSkipped_data()
{
    QTest::addColumn<bool>("othersPlaying");
    QTest::newRow("没有别的动画") << false;
    QTest::newRow("别的动画正在播") << true;
}

// 工具栏第一次画出来很慢时，淡入从画出来以后才开始走，不会一出现就快要播完。
void AnimationTest::slowFirstFrameIsNotSkipped()
{
    QFETCH(bool, othersPlaying);
    open({plainFrame()});
    ui::Motion other(m_overlay, 0.0);
    if (othersPlaying) {
        other.play(1.0, 60'000, QEasingCurve::Linear);
        QTRY_VERIFY(other.value() > 0);
    }
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const auto *fade = runningAnimation(toolbar(), "stasisFade");
    QVERIFY(fade && fade->currentTime() == 0);
    const int firstStep = firstStepAfterSlowPaint(fade, m_overlay);
    QVERIFY2(firstStep > 0 && firstStep <= kFrameTime, qPrintable(QString("第一步就走到了 %1 毫秒").arg(firstStep)));
}

// 预览框开始移动时画得很慢，也从画出来以后才开始走，不会一下子跳过大半路。
void AnimationTest::previewStartIsNotSkipped()
{
    QFETCH(bool, othersPlaying);
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);
    ui::Motion other(m_overlay, 0.0);
    if (othersPlaying) {
        other.play(1.0, 60'000, QEasingCurve::Linear);
        QTRY_VERIFY(other.value() > 0);
    }
    // 用滚轮扩大到整条帖子，马上开始移动。
    turnWheel(m_overlay, kInPost, 1);
    const auto *motion = m_session->findChild<QVariantAnimation *>();
    QVERIFY(motion->state() == QAbstractAnimation::Running && motion->currentTime() == 0);
    const int firstStep = firstStepAfterSlowPaint(motion, m_overlay);
    QVERIFY2(firstStep > 0 && firstStep <= kFrameTime, qPrintable(QString("第一步就走到了 %1 毫秒").arg(firstStep)));
    QTRY_COMPARE(shownArea(), kPost);
}

int AnimationTest::firstStepAfterSlowPaint(const QVariantAnimation *animation, QWidget *window)
{
    struct SlowPaint : QObject {
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::UpdateRequest && !std::exchange(painted, true))
                QThread::msleep(100);
            return false;
        }
        bool painted = false;
    } slowPaint;
    window->installEventFilter(&slowPaint);
    int firstStep = 0;
    connect(animation, &QVariantAnimation::valueChanged, &slowPaint, [&] {
        if (!firstStep)
            firstStep = animation->currentTime();
    });
    return QTest::qWaitFor([&] { return firstStep > 0; }) && slowPaint.painted ? firstStep : 0;
}

// 截图界面的工具栏淡入，二级菜单和三级菜单按向左退场再向左入场的顺序切换，选色面板窗口淡入。
void AnimationTest::capturePanelsFadeIn()
{
    const QPoint firstQr(300, 160);
    const QPoint secondQr(500, 160);
    open({qrFrame({{firstQr, "https://example.com"}, {secondQr, "第二个二维码内容"}})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(runningAnimation(toolbar(), "stasisFade"));
    QTRY_VERIFY_WITH_TIMEOUT(!toolbar()->graphicsEffect(), 400);

    // 已经显示的工具栏不会在移动或刷新时重复淡入。
    dragBy(toolbar()->findChild<QWidget *>("dragHandle"), {20, 10});
    QVERIFY(!runningAnimation(toolbar(), "stasisFade"));

    const auto slideOverlay = [this](ui::PanelLayer layer) {
        return m_overlay->findChild<QWidget *>(QString("stasisSlide%1").arg(int(layer)), Qt::FindDirectChildrenOnly);
    };

    // 二维码卡片：打开向左滑入，切到另一个二维码先向左淡出再向左淡入，移开向左淡出。
    QVERIFY(openQrCard(firstQr));
    QWidget *qrSlide = slideOverlay(ui::PanelLayer::QrCard);
    QVERIFY(qrSlide && qrSlide->isVisible());
    auto *qrOpen = runningAnimation(qrSlide, "stasisMotion");
    QVERIFY(qrOpen);
    qrOpen->setCurrentTime(qrOpen->duration());
    QVERIFY(!qrCard()->graphicsEffect());
    hover(m_overlay, secondQr);
    qrSlide = slideOverlay(ui::PanelLayer::QrCard);
    QVERIFY(qrSlide && qrSlide->isVisible());
    auto *qrSwitch = runningAnimation(qrSlide, "stasisMotion");
    QVERIFY(qrSwitch && qrSwitch->duration() >= 180);
    qrSwitch->setCurrentTime(qrSwitch->duration() / 4);
    const QImage qrStage1 = qrSlide->grab().toImage();
    qrSwitch->setCurrentTime(qrSwitch->duration() * 3 / 4);
    const QImage qrStage2 = qrSlide->grab().toImage();
    QVERIFY(qrStage1 != qrStage2);
    qrSwitch->setCurrentTime(qrSwitch->duration());
    QVERIFY(!qrCard()->graphicsEffect());
    hover(m_overlay, {400, 330});
    QVERIFY(!qrCard());
    qrSlide = slideOverlay(ui::PanelLayer::QrCard);
    QVERIFY(qrSlide && qrSlide->isVisible());
    auto *qrClose = runningAnimation(qrSlide, "stasisMotion");
    QVERIFY(qrClose);
    qrClose->setCurrentTime(qrClose->duration());

    // 二级属性栏打开时从右向左淡入，位置马上就位。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QWidget *secondary = slideOverlay(ui::PanelLayer::Secondary);
    QVERIFY(secondary && secondary->isVisible());
    QVERIFY(qobject_cast<QGraphicsOpacityEffect *>(propertyBar()->graphicsEffect()));
    auto *barOpen = runningAnimation(secondary, "stasisMotion");
    QVERIFY(barOpen);
    barOpen->setCurrentTime(barOpen->duration() / 2);
    const QImage openMid = secondary->grab().toImage();
    barOpen->setCurrentTime(barOpen->duration());
    QVERIFY(!propertyBar()->graphicsEffect());
    QVERIFY(!secondary->isVisible());

    // 从矩形切换到箭头：底板在深色遮罩上全程保持 100% 实心并保留圆角，内部按钮紧凑向左衔接，不会空心闪动。
    const QRect rectBarGeo = propertyBar()->geometry();
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    const QRect arrowBarGeo = propertyBar()->geometry();
    secondary = slideOverlay(ui::PanelLayer::Secondary);
    QVERIFY(secondary && secondary->isVisible());
    // 切换形变严格限制在新旧菜单并集范围内，不再向外甩出。
    QCOMPARE(secondary->geometry(), rectBarGeo | arrowBarGeo);
    auto *barSwitch = runningAnimation(secondary, "stasisMotion");
    QVERIFY(barSwitch && barSwitch->duration() >= 180);
    const auto renderSlide = [](QWidget *overlay) {
        const qreal dpr = overlay->devicePixelRatioF();
        QImage image(overlay->size() * dpr, QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(dpr);
        image.fill(Qt::transparent);
        overlay->render(&image, {}, {}, QWidget::RenderFlags());
        return image;
    };
    const qreal dpr = secondary->devicePixelRatioF();
    const QPoint overlapCenter = ((rectBarGeo & arrowBarGeo).center() - secondary->geometry().topLeft());
    const QPoint rectTopLeftCorner = rectBarGeo.topLeft() - secondary->geometry().topLeft();
    // 全程每个节点上，重叠区域底板都是完全实心（alpha == 255），不会透出深色遮罩造成闪动。
    for (int step = 0; step < 10; ++step) {
        barSwitch->setCurrentTime(barSwitch->duration() * step / 10);
        const QImage frame = renderSlide(secondary);
        QCOMPARE(qAlpha(frame.pixel(qRound(overlapCenter.x() * dpr), qRound(overlapCenter.y() * dpr))), 255);
    }
    // 起步时保留圆角透明外角，且早、中、晚各阶段画面平滑递进。
    barSwitch->setCurrentTime(0);
    const QImage atStart = renderSlide(secondary);
    QCOMPARE(qAlpha(atStart.pixel(qRound(rectTopLeftCorner.x() * dpr), 0)), 0);
    barSwitch->setCurrentTime(barSwitch->duration() * 15 / 100);
    const QImage stage1 = renderSlide(secondary);
    barSwitch->setCurrentTime(barSwitch->duration() * 35 / 100);
    const QImage handoff = renderSlide(secondary);
    barSwitch->setCurrentTime(barSwitch->duration() * 65 / 100);
    const QImage stage2 = renderSlide(secondary);
    QVERIFY(stage1 != atStart && stage1 != handoff && handoff != stage2 && stage1 != openMid);
    barSwitch->setCurrentTime(barSwitch->duration());
    QVERIFY(!propertyBar()->graphicsEffect());

    // 动画中途连续切工具，不会卡住或留下透明效果。
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(openTool(toolSpec(Tool::Text)));
    secondary = slideOverlay(ui::PanelLayer::Secondary);
    QVERIFY(secondary && secondary->isVisible());
    finishFades(m_overlay);
    QVERIFY(!propertyBar()->graphicsEffect());

    // 同一个工具下拖动工具栏或切换样式不重新触发换菜单滑动。
    dragBy(toolbar()->findChild<QWidget *>("dragHandle"), {-15, 0});
    QVERIFY(!slideOverlay(ui::PanelLayer::Secondary));

    // 工具二级菜单 ↔ 延时截图二级菜单：两段式向左切换，收起时向左淡出。
    QTest::keyClick(m_overlay, Qt::Key_T);
    auto *delayMenu = m_overlay->findChild<CaptureToolbar *>("delayMenu");
    QVERIFY(delayMenu && delayMenu->isVisible());
    secondary = slideOverlay(ui::PanelLayer::Secondary);
    QVERIFY(secondary && secondary->isVisible());
    QVERIFY(runningAnimation(secondary, "stasisMotion")->duration() >= 180);
    finishFades(m_overlay);
    QVERIFY(!delayMenu->graphicsEffect());

    QVERIFY(openTool(toolSpec(Tool::Text)));
    QVERIFY(!delayMenu->isVisible());
    secondary = slideOverlay(ui::PanelLayer::Secondary);
    QVERIFY(secondary && secondary->isVisible());
    QVERIFY(runningAnimation(secondary, "stasisMotion")->duration() >= 180);
    finishFades(m_overlay);

    // 三级菜单：描边菜单打开向左滑入；再次移到同一按钮上不重播；点击字体框时衔接为两段式向左切换。
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    QWidget *tertiary = slideOverlay(ui::PanelLayer::Tertiary);
    QVERIFY(tertiary && tertiary->isVisible());
    finishFades(m_overlay);
    QVERIFY(!outlineMenu()->graphicsEffect());
    // 已经展开时从菜单回到按钮，不重复播滑入动画。
    pointAt(outlineMenu());
    pointAt(variantButtons()[0]);
    QVERIFY(!runningAnimation(m_overlay, "stasisMotion"));

    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QVERIFY(!outlineMenu());
    QVERIFY(fontList());
    tertiary = slideOverlay(ui::PanelLayer::Tertiary);
    QVERIFY(tertiary && tertiary->isVisible());
    auto *tertiarySwitch = runningAnimation(tertiary, "stasisMotion");
    QVERIFY(tertiarySwitch && tertiarySwitch->duration() >= 180);
    tertiarySwitch->setCurrentTime(tertiarySwitch->duration());
    QVERIFY(!fontList()->graphicsEffect());

    // 收起字体列表：向左淡出。
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Escape);
    QVERIFY(!fontList());
    tertiary = slideOverlay(ui::PanelLayer::Tertiary);
    QVERIFY(tertiary && tertiary->isVisible());
    QVERIFY(runningAnimation(tertiary, "stasisMotion"));
    finishFades(m_overlay);

    // 描边菜单展开时切走或收起工具，二级和三级菜单一起向左淡出；中途隐藏选区立即停掉。
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    closeTool();
    QVERIFY(!propertyBar()->isVisible());
    QVERIFY(!outlineMenu());
    QVERIFY(slideOverlay(ui::PanelLayer::Secondary) && slideOverlay(ui::PanelLayer::Secondary)->isVisible());
    QVERIFY(slideOverlay(ui::PanelLayer::Tertiary) && slideOverlay(ui::PanelLayer::Tertiary)->isVisible());
    finishFades(m_overlay);

    // 选色面板作为弹出窗口淡入。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    finishFades(m_overlay);
    QWidget *picker = openColorPicker();
    QVERIFY(picker);
    QVERIFY(picker->windowOpacity() < 1.0);
    QVERIFY(runningAnimation(picker, "stasisWindowFade"));
    QTRY_COMPARE_WITH_TIMEOUT(picker->windowOpacity(), 1.0, 400);
    picker->close();
}

// 面板淡入、滑动和切换时，阴影和面板一起出现、一起消失，动画结束的那一下浓淡不变。
void AnimationTest::shadowsFollowPanels()
{
    open({plainFrame()});
    // 选区在上面，字体列表在下面放得下。
    drag(m_overlay, {100, 80}, {600, 200});
    // animation 依次走到开头、中间和快要结束时，以及结束以后，pos 处的阴影有多浓。
    const auto follow = [this](QVariantAnimation *animation, const QPoint &pos) {
        QList<int> shadows;
        const int duration = animation->duration();
        for (const int time : {0, duration / 4, duration - 1, duration}) {
            animation->setCurrentTime(time);
            shadows.append(shadowAt(m_overlay, pos));
        }
        return shadows;
    };
    const auto text = [](const QList<int> &shadows) {
        QStringList numbers;
        for (const int shadow : shadows)
            numbers.append(QString::number(shadow));
        return numbers.join(u'，');
    };
    const auto appears = [](const QList<int> &shadows, int before) {
        return std::abs(shadows[0] - before) <= 1 && shadows[1] > before + 2 && shadows[3] >= before + 10
            && std::abs(shadows[3] - shadows[2]) <= 1;
    };
    const auto slide = [this](ui::PanelLayer layer) {
        return runningAnimation(
            m_overlay->findChild<QWidget *>(QString("stasisSlide%1").arg(int(layer)), Qt::FindDirectChildrenOnly),
            "stasisMotion");
    };

    auto *fade = runningAnimation(toolbar(), "stasisFade");
    QVERIFY(fade);
    QList<int> shadows = follow(fade, belowPanel(toolbar()));
    QVERIFY2(appears(shadows, 0), qPrintable(text(shadows)));

    // 二级菜单滑入。它的下面原来有一点工具栏的阴影。
    const QPoint below(toolbar()->geometry().right() - 60, toolbar()->geometry().bottom() + 4 + 40 + 6);
    const int before = shadowAt(m_overlay, below);
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(belowPanel(propertyBar()).y(), below.y());
    shadows = follow(slide(ui::PanelLayer::Secondary), below);
    QVERIFY2(appears(shadows, before), qPrintable(text(shadows)));
    const int opened = shadows.last();

    // 换工具时，两块菜单都盖住的地方一直有阴影。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    shadows = follow(slide(ui::PanelLayer::Secondary), below);
    for (const int shadow : shadows)
        QVERIFY2(std::abs(shadow - opened) <= 1, qPrintable(text(shadows)));

    // 三级菜单从描边换成更高的字体列表，阴影跟着列表的下边往下移。
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    finishFades(m_overlay);
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QVERIFY(fontList());
    shadows = follow(slide(ui::PanelLayer::Tertiary), belowPanel(fontList()));
    QVERIFY2(shadows[0] <= 1 && std::ranges::is_sorted(shadows) && shadows[3] >= 10 && shadows[3] - shadows[2] <= 1,
             qPrintable(text(shadows)));

    // 收起时和菜单一起淡出。
    closeTool();
    finishFades(m_overlay);
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    finishFades(m_overlay);
    QCOMPARE(shadowAt(m_overlay, below), opened);
    closeTool();
    shadows = follow(slide(ui::PanelLayer::Secondary), below);
    QVERIFY2(std::abs(shadows[0] - opened) <= 1 && shadows[1] < opened && std::abs(shadows[2] - before) <= 1
                 && shadows[3] == before,
             qPrintable(text(shadows)));

    // 重新框选时面板马上收起，阴影也是。
    const QPoint belowToolbar = belowPanel(toolbar());
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 140});
    QVERIFY(!toolbar()->isVisible());
    QCOMPARE(shadowAt(m_overlay, belowToolbar), 0);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 140});
}

// ToolTip 出现时淡入，离开时淡出，中途移到相邻按钮时取消淡出不闪烁，点击时立刻收起。
void AnimationTest::toolTipFadesInAndOut()
{
    const auto tipWindow = []() -> QWidget * {
        for (QWidget *window : QApplication::topLevelWidgets()) {
            if (window->objectName() == "toolTip" && window->isVisible())
                return window;
        }
        return nullptr;
    };
    pointAt(buttonIn(toolbar(), "箭头"));
    QTRY_VERIFY_WITH_TIMEOUT(tipWindow(), 2000);
    QWidget *tip = tipWindow();
    QVERIFY(runningAnimation(tip, "stasisWindowFade"));
    QTRY_COMPARE_WITH_TIMEOUT(tip->windowOpacity(), 1.0, 400);
    QTRY_VERIFY_WITH_TIMEOUT(!runningAnimation(tip, "stasisWindowFade"), 400);

    // 已经完全显示时移到相邻按钮，直接换内容不重新淡入闪烁。
    pointAt(buttonIn(toolbar(), "矩形"));
    QTRY_COMPARE_WITH_TIMEOUT(tip->findChild<QLabel *>()->text(), "矩形", 400);
    QVERIFY(!runningAnimation(tip, "stasisWindowFade"));
    QCOMPARE(tip->windowOpacity(), 1.0);

    // 移到空白处触发延时淡出，在淡出途中移到另一个按钮，立刻恢复到不透明。
    pointAt(m_overlay);
    QTRY_VERIFY_WITH_TIMEOUT(runningAnimation(tip, "stasisWindowFade"), 400);
    QTRY_VERIFY_WITH_TIMEOUT(tip->windowOpacity() < 0.9, 300);
    pointAt(buttonIn(toolbar(), "箭头"));
    QTRY_COMPARE_WITH_TIMEOUT(tip->windowOpacity(), 1.0, 400);
    QVERIFY(tip->isVisible());

    // 真正移走后淡出并隐藏。
    pointAt(m_overlay);
    QTRY_VERIFY_WITH_TIMEOUT(!tip->isVisible(), 500);

    // 点击按钮时马上隐藏，不淡出。
    pointAt(buttonIn(toolbar(), "箭头"));
    QTRY_VERIFY_WITH_TIMEOUT(tipWindow(), 2000);
    clickButton(toolbar(), "箭头");
    QVERIFY(!tip->isVisible());
}

// 设置窗口的左侧选中底色条平滑滑动，右侧整页（包括底部滚动区和卡片）一起交叉淡入淡出，快捷键页标签同样平滑切换。
void AnimationTest::settingsSidebarGlidesAndPagesFade()
{
    openSettings();
    auto *menu = m_settings->findChild<QListWidget *>();
    auto *pages = m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly);
    QVERIFY(menu && pages);
    const QRect bodyArea(0, 96, pages->width(), 220);
    const QImage beforeBody = pages->grab(bodyArea).toImage();

    const QImage atFirst = menu->viewport()->grab().toImage();
    const auto appearance = menu->findItems("外观", Qt::MatchExactly).first();
    QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(appearance).center());
    auto *slide = runningAnimation(menu, "stasisMotion");
    QVERIFY(slide);
    slide->setCurrentTime(slide->duration() / 2);
    const QImage halfway = menu->viewport()->grab().toImage();
    slide->setCurrentTime(slide->duration());
    const QImage atLast = menu->viewport()->grab().toImage();
    QVERIFY(halfway != atFirst && halfway != atLast);

    // 右侧整页（包含滚动内容区）按类似工具栏的左右方向衔接过渡：旧页先向左滑出，新页从右向左滑入。
    auto *crossfade = pages->findChild<QWidget *>("stasisCrossfade", Qt::FindDirectChildrenOnly);
    QVERIFY(crossfade && crossfade->isVisible());
    auto *pageAnim = runningAnimation(crossfade, "stasisMotion");
    QVERIFY(pageAnim);
    const auto leftEdge = [](const QImage &image) {
        const QRgb background = image.pixel(0, 0);
        for (int x = 0; x < image.width(); ++x) {
            for (int y = 0; y < image.height(); ++y) {
                if (image.pixel(x, y) != background)
                    return x;
            }
        }
        return image.width();
    };
    pageAnim->setCurrentTime(pageAnim->duration() * 15 / 100);
    const QImage earlyBody = pages->grab(bodyArea).toImage();
    pageAnim->setCurrentTime(pageAnim->duration() * 32 / 100);
    const QImage midBody = pages->grab(bodyArea).toImage();
    pageAnim->setCurrentTime(pageAnim->duration() * 46 / 100);
    const QImage lateBody = pages->grab(bodyArea).toImage();
    pageAnim->setCurrentTime(pageAnim->duration());
    QVERIFY(!crossfade->isVisible());
    const QImage afterBody = pages->grab(bodyArea).toImage();
    QVERIFY(beforeBody != afterBody);
    QVERIFY(midBody != beforeBody && midBody != afterBody);
    QVERIFY(leftEdge(earlyBody) < leftEdge(beforeBody));
    QVERIFY(leftEdge(lateBody) > leftEdge(afterBody));

    // 动画中途连续切页，新的交叉淡入淡出会顺畅接管旧的过渡；且过渡层完全不透明，每帧重绘时不重复重画底下的滚动页。
    const auto general = menu->findItems("通用", Qt::MatchExactly).first();
    const auto shortcuts = menu->findItems("快捷键", Qt::MatchExactly).first();
    QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(general).center());
    QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(shortcuts).center());
    struct PaintCounter : QObject {
        int count = 0;
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::Paint)
                ++count;
            return false;
        }
    } underPaints;
    QWidget *shortcutsPage = pages->currentWidget();
    shortcutsPage->installEventFilter(&underPaints);
    for (QWidget *child : shortcutsPage->findChildren<QWidget *>())
        child->installEventFilter(&underPaints);
    QCoreApplication::processEvents();
    underPaints.count = 0;
    auto *shortcutsCrossfade = pages->findChild<QWidget *>("stasisCrossfade", Qt::FindDirectChildrenOnly);
    QVERIFY(shortcutsCrossfade && shortcutsCrossfade->isVisible());
    auto *shortcutsAnim = runningAnimation(shortcutsCrossfade, "stasisMotion");
    QVERIFY(shortcutsAnim);
    shortcutsAnim->setCurrentTime(shortcutsAnim->duration() / 2);
    QCoreApplication::processEvents();
    QCOMPARE(underPaints.count, 0);
    finishFades(m_settings.get());
    auto *tabs = m_settings->findChild<QTabBar *>();
    auto *tabStack = pages->currentWidget()->findChild<QStackedWidget *>();
    QVERIFY(tabs && tabStack);
    const QImage tabStart = tabs->grab().toImage();
    QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(1).center());
    auto *tabSlide = runningAnimation(tabs, "stasisMotion");
    QVERIFY(tabSlide && tabSlide->duration() >= 220);
    tabSlide->setCurrentTime(tabSlide->duration() / 2);
    const QImage tabMid = tabs->grab().toImage();
    tabSlide->setCurrentTime(tabSlide->duration());
    const QImage tabEnd = tabs->grab().toImage();
    QVERIFY(tabMid != tabStart && tabMid != tabEnd);
    auto *tabCrossfade = tabStack->findChild<QWidget *>("stasisCrossfade", Qt::FindDirectChildrenOnly);
    QVERIFY(tabCrossfade && tabCrossfade->isVisible());
    finishFades(m_settings.get());
    QVERIFY(!tabCrossfade->isVisible());
}

// 切换页面或标签的中途改变窗口大小，马上看到新大小下的样子，按原来大小抓下的画面不会留在上面。
void AnimationTest::resizingFinishesPageSwitch()
{
    openSettings();
    const auto *menu = m_settings->findChild<QListWidget *>();
    auto *pages = m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly);
    auto *tabs = m_settings->findChild<QTabBar *>();
    const auto resizeHalfway = [&](const QObject *switched, int width, int height) {
        auto *motion = runningAnimation(switched, "stasisMotion");
        QVERIFY(motion);
        motion->setCurrentTime(motion->duration() / 2);
        m_settings->windowHandle()->resize(width, height);
        // 里层调整好以后外层才调整。
        for (int i = 0; i < 3; ++i)
            QCoreApplication::processEvents();
        const QImage resized = pages->grab().toImage();
        finishFades(m_settings.get());
        QCoreApplication::processEvents();
        QCOMPARE(difference(resized, pages->grab().toImage()), "");
    };
    const auto choosePage = [&](const QString &name) {
        const QListWidgetItem *item = menu->findItems(name, Qt::MatchExactly).first();
        QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(item).center());
        return pages->findChild<QWidget *>("stasisCrossfade", Qt::FindDirectChildrenOnly);
    };
    resizeHalfway(choosePage("截图"), 1000, 640);
    resizeHalfway(choosePage("工具栏"), 700, 500);
    resizeHalfway(choosePage("快捷键"), 1200, 700);
    for (const int width : {700, 1100}) {
        QTest::mouseClick(tabs, Qt::LeftButton, {}, tabs->tabRect(1 - tabs->currentIndex()).center());
        resizeHalfway(tabs, width, 640);
    }
}

// 拼图窗口的拖放遮罩和“合成一张”顶部提示条都有淡入过渡。
void AnimationTest::collageDropHintAndSuggestionFade()
{
    openCollage();
    QMimeData data;
    data.setImageData(collagePicture({200, 120}, 0));
    const QPoint center = collage::collageWindow()->rect().center();
    QVERIFY(QWindowSystemInterface::handleDrag(collage::collageWindow()->windowHandle(), &data, center, Qt::CopyAction,
                                               Qt::LeftButton, {})
                .isAccepted());
    QWidget *hint = collage::collageWindow()->findChild<QWidget *>("dropHint");
    QVERIFY(hint->isVisible());
    auto *hintAnim = runningAnimation(hint, "stasisMotion");
    QVERIFY(hintAnim);
    const QImage early = hint->grab().toImage();
    hintAnim->setCurrentTime(hintAnim->duration());
    QVERIFY(hint->grab().toImage() != early);
    QCOMPARE(hint->grab().toImage().pixelColor(2, hint->height() / 2), accentColor());
    QWindowSystemInterface::handleDrag(collage::collageWindow()->windowHandle(), nullptr, {}, Qt::IgnoreAction, {}, {});

    // 加入两张有重叠的图，顶部提示条淡入。
    const QImage full = collagePicture({240, 320}, 1);
    collage::showCollage({full.copy(0, 0, 240, 200), full.copy(0, 120, 240, 200)});
    QWidget *suggestion = collage::collageWindow()->findChild<QWidget *>("suggestion");
    QVERIFY(suggestion->isVisible());
    QVERIFY(runningAnimation(suggestion, "stasisFade"));
    QTRY_VERIFY_WITH_TIMEOUT(!suggestion->graphicsEffect(), 400);
}

// 剪辑窗口：切页、底部进度条切换、播放按钮悬停与状态切换、时间轴提示气泡都有平滑过渡。
void AnimationTest::trimTransitionsAreSmooth()
{
    const QString path = QDir(m_recordingDir).filePath("示例.mp4");
    QFile file(path);
    QVERIFY(file.open(QFile::WriteOnly));
    file.write("mp4");
    file.close();
    m_session.reset();

    trim::showTrim({});
    trim::TrimWindow *trimWindow = nullptr;
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (auto *t = qobject_cast<trim::TrimWindow *>(w); t && t->isVisible())
            trimWindow = t;
    }
    QVERIFY(trimWindow);
    trim::showTrim(path);
    QVERIFY(runningAnimation(trimWindow, "stasisFade"));
    FakeVideo::open(42000);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    finishFades(trimWindow);

    auto *play = trimWindow->findChild<QAbstractButton *>("playButton");
    QVERIFY(play);
    // 悬停动画。
    const QImage idle = play->grab().toImage();
    QEnterEvent enter(play->rect().center(), play->rect().center(), play->mapToGlobal(play->rect().center()));
    QApplication::sendEvent(play, &enter);
    auto *hoverAnim = runningAnimation(play, "stasisMotion");
    QVERIFY(hoverAnim);
    hoverAnim->setCurrentTime(hoverAnim->duration());
    QVERIFY(play->grab().toImage() != idle);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(play, &leave);
    finishFades(play);

    // 播放/暂停图标过渡。
    const QImage paused = play->grab().toImage();
    QTest::mouseClick(play, Qt::LeftButton);
    auto *morph = runningAnimation(play, "stasisMotion");
    QVERIFY(morph);
    morph->setCurrentTime(morph->duration() / 2);
    const QImage mid = play->grab().toImage();
    morph->setCurrentTime(morph->duration());
    const QImage playing = play->grab().toImage();
    QVERIFY(mid != paused && mid != playing);

    // 时间轴拖动提示气泡淡入，且底部控制区↔进度区淡入切换。
    auto *timeline = trimWindow->findChild<trim::Timeline *>();
    QTest::mousePress(timeline, Qt::LeftButton, {}, {qRound(timeline->xOf(0)) - 6, 84});
    QTest::mouseMove(timeline, {qRound(timeline->xOf(5000)), 84});
    QVERIFY(runningAnimation(timeline, "stasisMotion"));
    QTest::mouseRelease(timeline, Qt::LeftButton, {}, {qRound(timeline->xOf(5000)), 84});

    QPushButton *save = nullptr;
    for (auto *b : trimWindow->findChildren<QPushButton *>()) {
        if (b->isVisible() && b->text() == "保存")
            save = b;
    }
    QVERIFY(save);
    QTest::mouseClick(save, Qt::LeftButton);
    auto *bottomFade = trimWindow->findChild<QWidget *>("stasisCrossfade");
    QVERIFY(bottomFade && bottomFade->isVisible());
    finishFades(trimWindow);
    QVERIFY(!bottomFade->isVisible());
    FakeVideoExport::finish();
    bottomFade = trimWindow->findChild<QWidget *>("stasisCrossfade");
    QVERIFY(bottomFade && bottomFade->isVisible());
    finishFades(trimWindow);
    QVERIFY(!bottomFade->isVisible());
}

static const bool registered = registerTest<AnimationTest>();

#include "AnimationTest.moc"
