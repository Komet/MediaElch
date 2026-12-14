#include "ExportTemplateWidget.h"

#include "globals/Manager.h"
#include "ui_ExportTemplateWidget.h"

#include "export/ExportTemplateLoader.h"
#include "ui/UiUtils.h"

ExportTemplateWidget::ExportTemplateWidget(QWidget* parent) : QWidget(parent), ui(new Ui::ExportTemplateWidget)
{
    ui->setupUi(this);
#ifdef Q_OS_MACOS
    QFont smallFont = ui->description->font();
    smallFont.setPointSize(smallFont.pointSize() - 1);
    ui->description->setFont(smallFont);
#endif
}

ExportTemplateWidget::~ExportTemplateWidget()
{
    delete ui;
}

void ExportTemplateWidget::setExportTemplate(ExportTemplate* exportTemplate)
{
    m_exportTemplate = exportTemplate;
    ui->authors->setText(tr("by %1").arg(exportTemplate->authors().join(" and ")));
    ui->name->setText(exportTemplate->name());
    if (!exportTemplate->website().isEmpty()) {
        ui->website->setText(exportTemplate->website());
    } else {
        ui->website->setText(tr("No website available."));
    }
    ui->description->setText(exportTemplate->description());
    ui->version->setText(tr("Version %1").arg(exportTemplate->version()));

    if (exportTemplate->updateAvailable()) {
        ui->btnInstall->setText(tr("Update"));
        mediaelch::ui::setButtonStyle(ui->btnInstall, mediaelch::ui::ButtonStyle::Warning);
    } else if (exportTemplate->isInstalled()) {
        ui->btnInstall->setText(tr("Uninstall"));
        mediaelch::ui::setButtonStyle(ui->btnInstall, mediaelch::ui::ButtonStyle::Danger);
    } else if (exportTemplate->isRemote()) {
        ui->btnInstall->setText(tr("Install"));
        mediaelch::ui::setButtonStyle(ui->btnInstall, mediaelch::ui::ButtonStyle::Success);
    }
}

void ExportTemplateWidget::onBtnInstall()
{
    if (m_exportTemplate->updateAvailable()) {
        Manager::instance()->exportTemplateLoader()->installTemplate(m_exportTemplate);
        ui->btnInstall->setEnabled(false);
        ui->btnInstall->setText(tr("Updating..."));
    } else if (!m_exportTemplate->isInstalled() && m_exportTemplate->isRemote()) {
        Manager::instance()->exportTemplateLoader()->installTemplate(m_exportTemplate);
        ui->btnInstall->setEnabled(false);
        ui->btnInstall->setText(tr("Installing..."));
    } else if (m_exportTemplate->isInstalled()) {
        Manager::instance()->exportTemplateLoader()->uninstallTemplate(m_exportTemplate);
        ui->btnInstall->setEnabled(false);
        ui->btnInstall->setText(tr("Uninstalling..."));
    }
}
