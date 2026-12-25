#include "capture/CaptureHistory.h"

#include <QSettings>

#include <algorithm>
#include <memory>
#include <utility>

namespace stasis {

namespace {

constexpr auto kLimitKey = "history/limit";
constexpr int kDefaultLimit = 3;

} // namespace

int CaptureHistory::limit() const
{
    return QSettings().value(kLimitKey, kDefaultLimit).toInt();
}

void CaptureHistory::setLimit(int limit)
{
    QSettings().setValue(kLimitKey, limit);
    trim();
}

void CaptureHistory::add(CaptureMoment moment)
{
    // 窗口之后可能移走或者关闭，不能再问程序里面有哪些元素。
    for (platform::ScreenWindow &window : moment.windows)
        window.processId = 0;
    m_moments.append(std::move(moment));
    trim();
}

void CaptureHistory::trim()
{
    m_moments.remove(0, std::max<qsizetype>(m_moments.size() - limit(), 0));
}

QList<CaptureMoment> CaptureHistory::momentsOn(const QList<platform::ScreenFrame> &frames) const
{
    QList<CaptureMoment> moments;
    for (CaptureMoment moment : m_moments) {
        const auto isMissing = [&frames](const CaptureOverlay::Content &content) {
            return content.covered
                && std::ranges::none_of(
                       frames, [&](const QRect &screen) { return screen == content.geometry; },
                       &platform::ScreenFrame::geometry);
        };
        if (std::ranges::any_of(moment.screens, isMissing))
            continue;
        QList<CaptureOverlay::Content> screens;
        for (const platform::ScreenFrame &frame : frames) {
            const auto content = std::ranges::find(moment.screens, frame.geometry, &CaptureOverlay::Content::geometry);
            if (content != moment.screens.end())
                screens.append(*content);
            else
                // 画面在 CaptureOverlay::updateTextures() 里交给它。
                screens.append({frame.geometry, frame.image,
                                std::make_shared<annotation::MosaicTextures>(QList<annotation::Picture>())});
        }
        moment.screens = screens;
        moments.append(moment);
    }
    return moments;
}

} // namespace stasis
