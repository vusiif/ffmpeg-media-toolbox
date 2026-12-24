#include "ImagePage.h"

#include <QHBoxLayout>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "ElaComboBox.h"
#include "ElaPivot.h"
#include "ElaText.h"
#include "i18n/TrId.h"
#include "image/ImageBatchTab.h"
#include "image/ImageConvertTab.h"
#include "image/ImageEffectsTab.h"
#include "image/ImageToolsTab.h"
#include "magick/MagickLocator.h"

ImagePage::ImagePage(FFmpegLocator *locator,
                     FFmpegCommandBuilder *builder,
                     JobQueue *queue,
                     MagickLocator *magickLocator,
                     QWidget *parent)
    : QWidget(parent)
    , m_locator(locator)
    , m_builder(builder)
    , m_queue(queue)
    , m_magickLocator(magickLocator)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(30, 24, 30, 24);
    root->setSpacing(14);

    // Header Row: Title + Engine Selector + Status Pill
    auto *headerRow = new QHBoxLayout();
    headerRow->setSpacing(12);

    m_titleLabel = new ElaText(QString(), 13, this);
    m_titleLabel->setTextPixelSize(28);
    headerRow->addWidget(m_titleLabel);
    headerRow->addStretch();

    m_engineCaption = new ElaText(QString(), 13, this);
    m_engineCombo = new ElaComboBox(this);
    m_engineCombo->addItems({QString(), QString(), QString()});
    connect(m_engineCombo, QOverload<int>::of(&ElaComboBox::currentIndexChanged),
            this, &ImagePage::onEngineChanged);

    m_statusPill = new ElaText(QString(), 12, this);
    m_statusPill->setAlignment(Qt::AlignCenter);

    headerRow->addWidget(m_engineCaption);
    headerRow->addWidget(m_engineCombo);
    headerRow->addWidget(m_statusPill);
    root->addLayout(headerRow);

    // Segmented Navigation Switcher
    m_pivot = new ElaPivot(this);
    m_pivot->setPivotSpacing(16);
    m_pivot->setMarkWidth(90);
    root->addWidget(m_pivot);

    m_stackedWidget = new QStackedWidget(this);
    connect(m_pivot, &ElaPivot::pivotClicked, m_stackedWidget, &QStackedWidget::setCurrentIndex);
    root->addWidget(m_stackedWidget, 1);

    m_convertTab = new ImageConvertTab(m_locator, m_builder, m_queue, m_magickLocator, this);
    m_batchTab = new ImageBatchTab(m_locator, m_builder, m_queue, m_magickLocator, this);
    m_effectsTab = new ImageEffectsTab(m_locator, m_builder, m_queue, m_magickLocator, this);
    m_toolsTab = new ImageToolsTab(m_locator, m_builder, m_queue, m_magickLocator, this);

    m_stackedWidget->addWidget(m_convertTab);
    m_stackedWidget->addWidget(m_batchTab);
    m_stackedWidget->addWidget(m_effectsTab);
    m_stackedWidget->addWidget(m_toolsTab);

    if (m_magickLocator) {
        connect(m_magickLocator, &MagickLocator::pathsChanged,
                this, &ImagePage::updateMagickStatus);
    }

    retranslateUi();
}

void ImagePage::onEngineChanged(int index)
{
    if (m_convertTab) m_convertTab->setEngineMode(index);
    if (m_batchTab) m_batchTab->setEngineMode(index);
    if (m_effectsTab) m_effectsTab->setEngineMode(index);
    if (m_toolsTab) m_toolsTab->setEngineMode(index);
}

void ImagePage::updateMagickStatus()
{
    const bool ready = m_magickLocator && m_magickLocator->isValid();
    if (ready) {
        m_statusPill->setText(trId("magick.status.ready"));
        m_statusPill->setStyleSheet(QStringLiteral(
            "color: #0e7a0d; background: rgba(14, 122, 13, 0.12); border-radius: 10px; padding: 3px 10px;"));
    } else {
        m_statusPill->setText(trId("magick.status.notFound"));
        m_statusPill->setStyleSheet(QStringLiteral(
            "color: #9e6b00; background: rgba(196, 130, 0, 0.14); border-radius: 10px; padding: 3px 10px;"));
    }
}

void ImagePage::retranslateUi()
{
    const int currentIdx = m_pivot->getCurrentIndex();
    if (!m_convertTabTitle.isEmpty()) {
        m_pivot->removePivot(m_convertTabTitle);
        m_pivot->removePivot(m_batchTabTitle);
        m_pivot->removePivot(m_effectsTabTitle);
        m_pivot->removePivot(m_toolsTabTitle);
    }
    m_convertTabTitle = trId("image.tab.convert");
    m_batchTabTitle = trId("image.tab.batch");
    m_effectsTabTitle = trId("image.tab.effects");
    m_toolsTabTitle = trId("image.tab.tools");
    m_pivot->appendPivot(m_convertTabTitle);
    m_pivot->appendPivot(m_batchTabTitle);
    m_pivot->appendPivot(m_effectsTabTitle);
    m_pivot->appendPivot(m_toolsTabTitle);
    if (currentIdx >= 0 && currentIdx < m_stackedWidget->count()) {
        m_pivot->setCurrentIndex(currentIdx);
    }

    m_titleLabel->setText(trId("image.title"));
    m_engineCaption->setText(trId("image.engine.label") + QStringLiteral(":"));
    m_engineCombo->setItemText(0, trId("magick.engine.auto"));
    m_engineCombo->setItemText(1, trId("magick.engine.imagemagick"));
    m_engineCombo->setItemText(2, trId("magick.engine.ffmpeg"));

    updateMagickStatus();

    if (m_convertTab) m_convertTab->retranslateUi();
    if (m_batchTab) m_batchTab->retranslateUi();
    if (m_effectsTab) m_effectsTab->retranslateUi();
    if (m_toolsTab) m_toolsTab->retranslateUi();
}
