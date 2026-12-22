#include "wallhaven.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <algorithm>

WallhavenProvider::WallhavenProvider(QWidget *parent) : OnlineProvider(parent) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *content = new QHBoxLayout;
    auto *dimensions = new QHBoxLayout;
    layout->addLayout(content);
    layout->addLayout(dimensions);

    for (const auto &label : {tr("General"), tr("Anime"), tr("People")}) {
        auto *box = new QCheckBox(label, this);
        box->setObjectName(QStringLiteral("wallhavenCategory%1").arg(categories.size()));
        content->addWidget(box);
        categories.append(box);
        connect(box, &QCheckBox::clicked, this, [this, box] {
            if (std::none_of(categories.begin(), categories.end(), [](auto *c) { return c->isChecked(); })) {
                box->setChecked(true);
                return;
            }
            emit filtersChanged();
        });
    }
    auto choice = [this](QHBoxLayout *row, const QString &key, const QString &label) {
        auto *box = new QComboBox(this);
        box->setObjectName("wallhaven_" + key);
        box->setAccessibleName(label);
        box->setToolTip(label);
        row->addWidget(box);
        choices.insert(key, box);
        return box;
    };
    content->addSpacing(12);
    auto *rating = choice(content, "purity", tr("Content rating"));
    rating->addItem(tr("SFW only"), "100");
    rating->addItem(tr("SFW + Sketchy"), "110");
    rating->addItem(tr("Sketchy only"), "010");
    rating->setToolTip(tr("SFW means safe for work. Sketchy may include suggestive images."));
    content->addStretch();
    content->addWidget(new QLabel(tr("Sort by"), this));
    auto *sort = choice(content, "sorting", tr("Sort by"));
    sort->addItem(tr("Automatic"), "");
    sort->setToolTip(tr("Automatic shows the latest uploads or sorts by relevance when you search."));
    sort->addItem(tr("Date added"), "date_added");
    sort->addItem(tr("Relevance"), "relevance");
    sort->addItem(tr("Views"), "views");
    sort->addItem(tr("Favorites"), "favorites");
    sort->addItem(tr("Hot"), "hot");
    sort->addItem(tr("Toplist"), "toplist");
    sort->addItem(tr("Random"), "random");
    auto *period = choice(content, "topRange", tr("Toplist period"));
    period->addItem(tr("1 day"), "1d");
    period->addItem(tr("3 days"), "3d");
    period->addItem(tr("1 week"), "1w");
    period->addItem(tr("1 month"), "1M");
    period->addItem(tr("3 months"), "3M");
    period->addItem(tr("6 months"), "6M");
    period->addItem(tr("1 year"), "1y");
    auto *order = choice(content, "order", tr("Sort order"));
    order->addItem(tr("Descending"), "desc");
    order->addItem(tr("Ascending"), "asc");

    auto *ratio = choice(dimensions, "ratios", tr("Aspect ratio"));
    ratio->setObjectName("wallhavenRatio");
    ratio->addItem(tr("Any ratio"), "");
    ratio->addItem(tr("Ultrawide (21:9)"), "21x9");
    ratio->addItem(tr("Dual (32:9)"), "32x9");
    ratio->addItem(tr("Triple (48:9)"), "48x9");
    for (QString value : {"16x9", "16x10", "9x16", "10x16", "9x18", "1x1", "3x2", "4x3", "5x4"})
        ratio->addItem(QString(value).replace('x', ':'), value);

    dimensions->addSpacing(12);
    auto *match = choice(dimensions, "match", tr("Resolution matching"));
    match->addItem(tr("At least"), "minimum");
    match->addItem(tr("Exactly"), "exact");
    auto *resolution = choice(dimensions, "resolution", tr("Resolution"));
    resolution->addItem(tr("Any resolution"), "");
    for (QString size : {"1280x720", "1920x1080", "1920x1200", "2560x1080", "2560x1440",
                         "2560x1600", "3440x1440", "3840x1080", "3840x1600", "3840x2160",
                         "5120x1440", "5120x2160", "5760x1080", "7680x1440", "7680x2160",
                         "7680x4320", "11520x2160"})
        resolution->addItem(QString(size).replace("x", " × "), size);
    dimensions->addStretch();
    auto *color = choice(dimensions, "colors", tr("Dominant color"));
    color->addItem(tr("Any color"), "");
    for (QString hex : {"660000", "990000", "cc0000", "cc3333", "ea4c88", "993399", "663399",
                        "333399", "0066cc", "0099cc", "66cccc", "77cc33", "669900", "336600",
                        "666600", "999900", "cccc33", "ffff00", "ffcc33", "ff9900", "ff6600",
                        "cc6633", "996633", "663300", "000000", "999999", "cccccc", "ffffff", "424153"}) {
        QPixmap swatch(16, 16);
        swatch.fill(QColor("#" + hex));
        color->addItem(QIcon(swatch), "#" + hex, hex);
    }

    restoreFilters({});
    for (auto *box : std::as_const(choices)) {
        connect(box, &QComboBox::currentIndexChanged, this, [this] {
            updateControls();
            emit filtersChanged();
        });
    }
}

void WallhavenProvider::updateControls() {
    const auto sort = choices["sorting"]->currentData().toString();
    choices["topRange"]->setVisible(sort == "toplist");
    choices["order"]->setEnabled(sort != "random");
    choices["match"]->setEnabled(choices["resolution"]->currentIndex() > 0);
}

QVariantMap WallhavenProvider::filters() const {
    QString mask;
    for (auto *box : categories) mask += box->isChecked() ? '1' : '0';
    QVariantMap values{{"categories", mask}};
    for (auto it = choices.cbegin(); it != choices.cend(); ++it)
        values.insert(it.key(), it.value()->currentData());
    return values;
}

void WallhavenProvider::restoreFilters(const QVariantMap &values) {
    static const QRegularExpression maskPattern(QStringLiteral("\\A[01]{3}\\z"));
    auto mask = values.value("categories").toString();
    if (!maskPattern.match(mask).hasMatch() || mask == "000") mask = "111";
    for (int i = 0; i < categories.size(); ++i) categories.at(i)->setChecked(mask.at(i) == '1');
    for (auto it = choices.cbegin(); it != choices.cend(); ++it) {
        auto *box = it.value();
        const QSignalBlocker blocker(box);
        const int index = box->findData(values.value(it.key()).toString());
        box->setCurrentIndex(index >= 0 ? index : (it.key() == "topRange" ? box->findData("1M") : 0));
    }
    updateControls();
}

void WallhavenProvider::beginSearch(const QString &query) {
    searchText = query;
    applied = filters();
    randomSeed.clear();
}

QUrl WallhavenProvider::pageUrl(int page) const {
    return Wallhaven::searchUrl(searchText, applied, page, randomSeed);
}

OperationResult WallhavenProvider::readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage, int) {
    return Wallhaven::parsePage(bytes, items, lastPage, applied.value("purity").toString(), &randomSeed);
}
