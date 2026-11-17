// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/nav_items.hpp"

#include <QImage>
#include <QPainter>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSvgRenderer>
#include <cmath>

#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

const std::vector<RailItem>& navItems() {
    static const std::vector<RailItem> items = [] {
        std::vector<RailItem> all = railItems();
        all.push_back({"Settings", Dest::Kind::Settings, "settings"});
        return all;
    }();
    return items;
}

NavTab::NavTab(const RailItem& item, QQuickItem* parent)
    : Pressable(parent),
      kind_(item.kind),
      icon_(new Icon(item.icon, colors::OnBgMuted, navMetrics::TAB_ICON, this)),
      label_(new Text(item.label, type::body(), colors::OnBgMuted, this)) {
    setHeight(navMetrics::TAB_HEIGHT);
    layout();
}

void NavTab::setSelected(bool selected) {
    selected_ = selected;
    const QColor tint = selected ? colors::OnBg : colors::OnBgMuted;
    icon_->setColor(tint);
    label_->setColor(tint);
}

void NavTab::setLabel(bool shown) {
    labelShown_ = shown;
    layout();
}

void NavTab::layout() {
    using namespace navMetrics;
    const bool label = labelShown_ && kind_ != Dest::Kind::Settings && kind_ != Dest::Kind::Search;
    icon_->setPosition(QPointF(TAB_PAD, (TAB_HEIGHT - TAB_ICON) / 2));
    label_->setVisible(label);
    label_->setPosition(QPointF(TAB_PAD + TAB_ICON + TAB_LABEL_GAP, std::round((TAB_HEIGHT - label_->implicitHeight()) / 2)));
    setWidth(TAB_PAD + TAB_ICON + (label ? TAB_LABEL_GAP + label_->implicitWidth() : 0) + TAB_PAD);
}

RailButton::RailButton(const RailItem& item, GlassPrefs& prefs, QQuickItem* parent)
    : Pressable(parent), kind_(item.kind), hover_(new RoundedRect(this)) {
    using namespace navMetrics;
    setSize(QSizeF(RAIL_BUTTON, RAIL_BUTTON));
    hover_->setSize(size());
    hover_->setRadius(10);
    icon_ = new Icon(item.icon, colors::OnBgMuted, RAIL_ICON, this);
    icon_->setPosition(QPointF((RAIL_BUTTON - RAIL_ICON) / 2, (RAIL_BUTTON - RAIL_ICON) / 2));
    enableSquish(prefs);
    connect(this, &Pressable::hoveredChanged, this, [this] { restyle(); });
    restyle();
}

void RailButton::setSelected(bool selected) {
    selected_ = selected;
    restyle();
}

void RailButton::restyle() {
    hover_->setColor(hovered() ? colors::white(0.08) : QColor(Qt::transparent));
    icon_->setColor(selected_ || hovered() ? colors::OnBg : colors::OnBgMuted);
}

namespace {
// apollo_mark.xml: a 108 viewport with the path group scaled by 0.5 and moved by 4.
const char* const MARK_SVG =
    "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 108 108\">"
    "<g transform=\"translate(4 4) scale(0.5)\"><path fill=\"#fff\" fill-rule=\"evenodd\" d=\""
    "M58,100L84.33,93.10L100,12L115.67,93.10L142,100L115.67,106.90L113.69,117.12L107.31,119.06L100.39,121.03L94.1"
    "6,122.69L87.70,124.31L84.33,106.90ZM194.09,75.25L194.42,76.04L194.68,76.85L194.89,77.68L195.02,78.52L195.10,"
    "79.38L195.11,79.97L195.07,80.86L194.97,81.77L194.80,82.69L194.65,83.31L194.38,84.26L194.04,85.21L193.63,86.1"
    "9L193.17,87.17L192.63,88.17L192.04,89.17L191.38,90.19L190.66,91.21L189.87,92.25L189.03,93.29L188.12,94.34L18"
    "7.16,95.40L185.41,97.17L183.51,98.96L181.01,101.12L178.29,103.28L175.36,105.45L172.75,107.25L169.45,109.41L1"
    "66.55,111.19L162.90,113.32L159.08,115.41L155.77,117.14L151.67,119.17L147.42,121.17L143.04,123.12L138.54,125."
    "01L133.94,126.85L130.03,128.33L126.06,129.77L121.24,131.43L116.36,133.01L111.43,134.52L106.48,135.94L101.50,"
    "137.27L97.35,138.32L92.38,139.48L88.25,140.38L83.33,141.36L78.45,142.24L73.63,143.02L68.89,143.69L65,144.16L"
    "60.42,144.63L55.94,144.99L52.31,145.20L48.07,145.35L43.97,145.39L40.67,145.33L37.48,145.20L33.82,144.93L30.3"
    "4,144.56L27.04,144.07L23.95,143.47L21.53,142.89L20.15,142.51L18.83,142.10L17.56,141.66L16.34,141.20L15.19,14"
    "0.71L14.09,140.20L13.05,139.66L12.07,139.10L11.15,138.51L10.30,137.90L9,136.83L8.53,136.39L7.88,135.70L7.30,"
    "135L6.77,134.27L6.31,133.52L5.91,132.75L5.58,131.96L5.32,131.15L5.11,130.32L5.02,129.76L4.92,128.90L4.90,128"
    ".32L4.90,127.74L4.96,126.84L5.08,125.93L5.27,125L5.73,123.43L6.37,121.81L7.18,120.17L7.76,119.16L8.39,118.15"
    "L9.09,117.13L9.86,116.10L11.27,114.36L12.84,112.60L14.59,110.83L16.49,109.04L18.99,106.88L21.24,105.08L23.64"
    ",103.27L26.19,101.47L28.87,99.67L31.70,97.88L35.25,95.74L38.35,93.98L41.57,92.24L44.90,90.52L49.03,88.49L53."
    "30,86.50L56.96,84.88L60.70,83.30L64.52,81.76L68.40,80.26L72.34,78.80L76.34,77.39L80.51,75.99L78.56,86.08L72."
    "19,88.31L68.65,89.61L65.62,90.77L30.37,100L39.86,102.49L36.08,104.60L32.66,106.64L29.49,108.67L26.59,110.68L"
    "23.96,112.67L21.61,114.62L20.40,115.73L19.56,116.54L18.52,117.62L17.81,118.41L16.94,119.46L16.18,120.48L15.6"
    "7,121.24L15.09,122.23L14.60,123.20L14.31,123.91L14.08,124.60L13.86,125.51L13.76,126.17L13.72,127.03L13.77,12"
    "7.66L13.91,128.47L14.17,129.25L14.42,129.82L14.86,130.54L15.25,131.07L16.04,131.90L16.99,132.68L18.09,133.40"
    "L19.35,134.07L20.76,134.68L22.33,135.23L24.04,135.72L26.28,136.24L28.31,136.59L30.92,136.94L33.24,137.16L35."
    "69,137.32L38.26,137.42L40.95,137.45L43.75,137.42L46.65,137.32L49.66,137.16L52.77,136.94L55.96,136.65L59.90,1"
    "36.23L63.96,135.72L67.41,135.22L70.92,134.67L74.50,134.06L78.11,133.39L81.78,132.67L85.47,131.89L89.20,131.0"
    "5L93.69,129.99L97.45,129.04L101.21,128.05L104.98,127.02L108.73,125.94L112.46,124.81L116.18,123.65L119.86,122"
    ".45L123.50,121.22L127.81,119.69L131.35,118.39L134.82,117.06L138.91,115.43L142.23,114.05L145.47,112.65L148.63"
    ",111.23L151.69,109.80L154.65,108.35L158.07,106.61L160.80,105.16L162.90,103.99L165.41,102.53L167.34,101.36L16"
    "9.40,100.06L169.63,100L169.53,99.97L172.20,98.18L174.95,96.18L176.74,94.77L178.39,93.38L179.88,92L181.23,90."
    "65L182.64,89.06L183.64,87.77L184.49,86.51L185.17,85.29L185.69,84.09L186.05,82.94L186.24,81.83L186.27,80.76L1"
    "86.21,80.13L186.09,79.53L185.97,79.13L185.75,78.56L185.48,78L185.26,77.63L184.60,76.76L183.78,75.94L182.81,7"
    "5.17L181.67,74.46L180.38,73.80L178.94,73.20L177.34,72.66L175.60,72.18L173.72,71.76L171.69,71.41L169.53,71.11"
    "L167.23,70.87L164.81,70.70L162.26,70.60L159.05,70.55L156.25,70.58L153.35,70.68L150.34,70.84L147.23,71.06L144"
    ".04,71.35L140.76,71.69L137.41,72.10L133.98,72.57L130.49,73.10L126.94,73.69L123.34,74.34L119.32,75.11L117.65,"
    "66.46L121.55,65.76L124.77,65.23L127.96,64.75L131.90,64.21L135.77,63.75L138.83,63.44L142.58,63.12L145.52,62.9"
    "2L149.12,62.74L151.93,62.65L154.68,62.61L157.36,62.62L160.62,62.71L163.14,62.84L166.18,63.07L168.52,63.30L17"
    "1.34,63.67L173.49,64.02L175.55,64.42L178,64.99L180.30,65.63L182.03,66.19L184.05,66.96L185.55,67.63L186.95,68"
    ".34L188.24,69.09L189.70,70.10L190.75,70.95L191.69,71.84L192.12,72.30L192.70,73L193.39,73.98L193.69,74.48ZM10"
    "8.78,142.57L100,188L92.02,146.68L95.78,145.85L99.34,145.02L103.79,143.91Z"
    "\"/></g></svg>";
}  // namespace

ApolloMark::ApolloMark(double size, QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setSize(QSizeF(size, size));
}

QSGNode* ApolloMark::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGImageNode*>(old);
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        const double ratio = window()->effectiveDevicePixelRatio();
        QImage image(static_cast<int>(std::ceil(width() * ratio)), static_cast<int>(std::ceil(height() * ratio)),
                     QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        QSvgRenderer(QByteArray(MARK_SVG)).render(&painter);
        painter.end();
        node->setTexture(window()->createTextureFromImage(image));
    }
    node->setRect(boundingRect());
    return node;
}

}  // namespace apollo::ui
