#include "onlinegallery.h"

#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <algorithm>

namespace {
constexpr int margin = 6;
constexpr int captionGap = 4;
constexpr int padding = 2 * margin;

QSize autoCellSize(const QSize &area, int count, double ratio, int footer) {
    // Compare the actual image area at every possible column count. If a full
    // page won't fit legibly, keep useful previews and let the user scroll.
    const int minimum = ratio < 1.0 ? 125 : 190;
    const int maxColumns = qBound(1, area.width() / (minimum + padding), count);
    int columns = 1;
    double bestWidth = 0;
    for (int n = 1; n <= maxColumns; ++n) {
        const int rows = (count + n - 1) / n;
        const double width = qMin(double(area.width() / n - padding), (area.height() / rows - footer) * ratio);
        if (width > bestWidth) {
            bestWidth = width;
            columns = n;
        }
    }
    if (bestWidth < minimum) columns = maxColumns;
    const int rows = (count + columns - 1) / columns;
    const int width = qMax(padding + 1, area.width() / columns);
    const int natural = qRound(qMin(width - padding, 640) / ratio) + footer;
    const int height = qBound(qMin(natural, qCeil(minimum / ratio) + footer),
                              area.height() / rows, natural + 36);
    return QSize(width, height);
}

// Draw from the original preview at each size. QIcon alone won't enlarge a
// small bitmap, and resampling a previous resize progressively loses detail.
class PreviewDelegate final : public QStyledItemDelegate {
public:
    explicit PreviewDelegate(QListWidget *view) : QStyledItemDelegate(view), gallery(view) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return gallery->gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        painter->save();
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const auto tile = option.rect.adjusted(2, 2, -2, -2);
        if (selected) painter->fillRect(tile, option.palette.highlight());
        else if (option.state.testFlag(QStyle::State_MouseOver)) painter->fillRect(tile, option.palette.alternateBase());
        QRect content = option.rect.adjusted(margin, margin, -margin, -margin);
        const int line = option.fontMetrics.height();
        const auto frame = content.adjusted(0, 0, 0, -line - captionGap);
        const auto pixmap = index.data(Qt::DecorationRole).value<QPixmap>();
        if (!pixmap.isNull()) {
            QRect image(QPoint(), pixmap.size().scaled(frame.size(), Qt::KeepAspectRatio));
            image.moveCenter(frame.center());
            content.setBottom(image.bottom() + captionGap + line);
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            painter->drawPixmap(image, pixmap);
        }
        painter->setPen(selected ? option.palette.highlightedText().color() : option.palette.text().color());
        const auto caption = option.fontMetrics.elidedText(index.data().toString(), Qt::ElideRight, content.width());
        painter->drawText(content, Qt::AlignBottom | Qt::AlignHCenter, caption);
        painter->restore();
    }
private:
    QListWidget *gallery;
};
}

OnlineGallery::OnlineGallery(QWidget *parent) : QListWidget(parent) {
    setObjectName("onlineGallery");
    setViewMode(QListView::IconMode);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setUniformItemSizes(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setItemDelegate(new PreviewDelegate(this));
}

void OnlineGallery::setColumns(int columns) {
    requestedColumns = columns;
    auto *anchor = currentItem();
    if (!anchor || !viewport()->rect().intersects(visualItemRect(anchor)))
        anchor = itemAt(1, 1);
    fitPage();
    if (anchor) scrollToItem(anchor);
}

void OnlineGallery::resizeEvent(QResizeEvent *event) {
    QListWidget::resizeEvent(event);
    fitPage();
}

void OnlineGallery::fitPage() {
    if (!count()) return;
    QList<double> ratios;
    for (int i = 0; i < count(); ++i) {
        const auto size = item(i)->data(DimensionsRole).toSize();
        if (!size.isEmpty()) ratios.append(double(size.width()) / size.height());
    }
    if (ratios.isEmpty()) return;
    std::sort(ratios.begin(), ratios.end());
    // One portrait in a landscape search shouldn't force an entire page of tall rows.
    const double ratio = qBound(0.6, ratios.at(ratios.size() / 2), 5.4);
    // QListView reserves a scroll bar when wrapping icons, even before it
    // appears. A stable width also avoids a resize loop at column boundaries.
    auto area = maximumViewportSize();
    area.rwidth() -= verticalScrollBar()->sizeHint().width() + 1;
    const int footer = padding + captionGap + fontMetrics().height();
    QSize cell;
    if (requestedColumns > 0) {
        const int width = qMax(padding + 1, area.width() / qMin(requestedColumns, count()));
        const int height = qRound((width - padding) / ratio) + footer;
        cell = QSize(width, qMin(height, qMax(footer + 1, area.height())));
    } else {
        cell = autoCellSize(area, count(), ratio, footer);
    }
    if (cell == gridSize()) return;
    setGridSize(cell);
    scheduleDelayedItemsLayout();
}
