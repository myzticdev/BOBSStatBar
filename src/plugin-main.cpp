#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/bmem.h>
#include <media-io/video-io.h>

#include <QAction>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPointer>
#include <QSettings>
#include <QStatusBar>
#include <QStorageInfo>
#include <QTimer>
#include <QVBoxLayout>
#include <array>
#include "metrics.hpp"

OBS_DECLARE_MODULE()
MODULE_EXPORT const char *obs_module_name(void) { return "BOBSStatBar"; }
MODULE_EXPORT const char *obs_module_description(void) { return "Four compact statistics beside the original OBS status indicators."; }

namespace {
constexpr std::array<const char *, 4> keys{"disk", "render", "renderLag", "encodeLag"};
constexpr std::array<const char *, 4> captions{
    "Available recording disk space", "Average frame render time",
    "Frames missed due to rendering lag", "Frames skipped due to encoding lag"};
using sbplus::Level;

QString settingsPath()
{
    char *folder = obs_module_config_path("");
    if (!folder)
        return {};
    QString path = QString::fromUtf8(folder);
    bfree(folder);
    if (!QDir().mkpath(path))
        return {};
    return QDir(path).filePath("settings.ini");
}

QString recordingPath()
{
    config_t *cfg = obs_frontend_get_profile_config();
    if (!cfg)
        return {};
    auto get = [cfg](const char *section, const char *key) {
        const char *value = config_get_string(cfg, section, key);
        return value ? QString::fromUtf8(value) : QString();
    };
    if (get("Output", "Mode").compare("Advanced", Qt::CaseInsensitive) != 0)
        return get("SimpleOutput", "FilePath");
    if (get("AdvOut", "RecType").compare("Standard", Qt::CaseInsensitive) == 0)
        return get("AdvOut", "RecFilePath");
    if (!config_get_bool(cfg, "AdvOut", "FFOutputToFile"))
        return {};
    return get("AdvOut", "FFFilePath");
}

QString diskText(qint64 bytes)
{
    const double gb = double(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1024)
        return QString("%1 TB").arg(gb / 1024, 0, 'f', 1);
    if (gb >= 1)
        return QString("%1 GB").arg(gb, 0, 'f', 1);
    return QString("%1 MB").arg(gb * 1024, 0, 'f', 1);
}

QString lagText(const QString &prefix, const sbplus::Counts &count)
{
    return QString("%1: %2/%3 (%4%)").arg(prefix)
        .arg(count.missed).arg(count.total).arg(count.percent(), 0, 'f', 1);
}

class StatsPanel final : public QWidget {
    std::array<QLabel *, 4> labels{};
    std::array<bool, 4> enabled{true, true, true, true};
    sbplus::Counter rendering, encoding;
    QTimer timer;
    QString configFile;
    bool warnings = true;
    QPointer<QStatusBar> bar;
    QPointer<QHBoxLayout> parentLayout;
    bool fallback = false;
public:
    explicit StatsPanel(QStatusBar *statusBar)
        : QWidget(statusBar), configFile(settingsPath()), bar(statusBar)
    {
        setObjectName("statusBarPlus");
        setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        for (size_t i = 0; i < labels.size(); ++i) {
            labels[i] = new QLabel(this);
            labels[i]->setObjectName(QString("statusBarPlus_%1").arg(keys[i]));
            labels[i]->setContentsMargins(6, 0, 6, 0);
            labels[i]->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Preferred);
            layout->addWidget(labels[i]);
        }
        if (!configFile.isEmpty()) {
            QSettings settings(configFile, QSettings::IniFormat);
            for (size_t i = 0; i < enabled.size(); ++i)
                enabled[i] = settings.value(keys[i], true).toBool();
            warnings = settings.value("warnings", true).toBool();
        }

        // OBS 32.2.2 has an expanding message frame immediately before all
        // native status controls. Add our own widget at the end of that frame.
        // Never remove, reparent or replace any native label/control.
        auto *messageFrame = statusBar->findChild<QFrame *>("messageFrame");
        auto *nativeLayout = messageFrame ? qobject_cast<QHBoxLayout *>(messageFrame->layout()) : nullptr;
        if (nativeLayout) {
            parentLayout = nativeLayout;
            nativeLayout->addWidget(this);
        } else {
            fallback = true;
            statusBar->insertPermanentWidget(0, this);
        }
        applyVisibility();
        refresh();
        connect(&timer, &QTimer::timeout, this, [this] { refresh(); });
        timer.start(1000);
    }
    ~StatsPanel() override
    {
        timer.stop();
        if (fallback && bar)
            bar->removeWidget(this);
        else if (parentLayout)
            parentLayout->removeWidget(this);
    }
    void applyVisibility()
    {
        bool any = false;
        for (size_t i = 0; i < enabled.size(); ++i) {
            labels[i]->setVisible(enabled[i]);
            any |= enabled[i];
        }
        setVisible(any);
    }
    void reset()
    {
        rendering.reset();
        encoding.reset();
        refresh();
    }
    void configure()
    {
        QDialog dialog(window());
        dialog.setWindowTitle("BOBSStatBar");
        auto *layout = new QVBoxLayout(&dialog);
        std::array<QCheckBox *, 4> checks{};
        for (size_t i = 0; i < checks.size(); ++i) {
            checks[i] = new QCheckBox(captions[i], &dialog);
            checks[i]->setChecked(enabled[i]);
            layout->addWidget(checks[i]);
        }
        auto *colors = new QCheckBox("Color performance warnings", &dialog);
        colors->setChecked(warnings);
        layout->addWidget(colors);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted)
            return;
        for (size_t i = 0; i < enabled.size(); ++i)
            enabled[i] = checks[i]->isChecked();
        warnings = colors->isChecked();
        if (!configFile.isEmpty()) {
            QSettings settings(configFile, QSettings::IniFormat);
            for (size_t i = 0; i < enabled.size(); ++i)
                settings.setValue(keys[i], enabled[i]);
            settings.setValue("warnings", warnings);
            settings.sync();
        }
        applyVisibility();
        refresh();
    }
private:
    void put(size_t index, const QString &text, const QString &tip, Level level = Level::Normal)
    {
        auto *label = labels[index];
        if (label->text() != text)
            label->setText(text);
        label->setToolTip(tip);
        // Normal text inherits the OBS theme; only warnings override the color.
        QString css;
        if (warnings && level == Level::Warning)
            css = "color: #d9a521;";
        else if (warnings && level == Level::Danger)
            css = "color: #eb5c5c;";
        if (label->styleSheet() != css)
            label->setStyleSheet(css);
    }
    void refresh()
    {
        video_t *video = obs_get_video();
        if (video) {
            auto renderCounts = rendering.update(obs_get_lagged_frames(), obs_get_total_frames());
            auto encodeCounts = encoding.update(video_output_get_skipped_frames(video),
                                                video_output_get_total_frames(video));
            put(2, lagText("Render Lag", renderCounts),
                "Frames missed due to rendering lag (missed / total rendered).",
                sbplus::lagLevel(renderCounts.percent()));
            put(3, lagText("Encode Lag", encodeCounts),
                "Frames skipped due to encoding lag (skipped / total video frames).",
                sbplus::lagLevel(encodeCounts.percent()));
            const double ms = double(obs_get_average_frame_time_ns()) / 1000000.0;
            struct obs_video_info info{};
            const double budget = obs_get_video_info(&info) && info.fps_num
                ? 1000.0 * info.fps_den / info.fps_num : 0.0;
            put(1, QString("Render: %1 ms").arg(ms, 0, 'f', 1),
                QString("Average time to render a frame; budget %1 ms.").arg(budget, 0, 'f', 2),
                sbplus::renderLevel(ms, budget));
        } else {
            rendering.reset();
            encoding.reset();
            put(1, "Render: -- ms", "Video is not initialized.");
            put(2, "Render Lag: --/--", "Video is not initialized.");
            put(3, "Encode Lag: --/--", "Video is not initialized.");
        }

        // QStorageInfo uses the actual recording volume and available bytes.
        // An absent/network-only path is shown as unknown, not the system drive.
        const QString path = recordingPath();
        QFileInfo file(path);
        QString directory = file.isDir() ? file.absoluteFilePath() : file.absolutePath();
        if (path.isEmpty() || !QDir(directory).exists()) {
            put(0, "Disk: --", "Recording folder is missing or not configured.");
            return;
        }
        QStorageInfo storage(directory);
        if (!storage.isValid() || !storage.isReady() || storage.bytesAvailable() < 0) {
            put(0, "Disk: --", "Recording volume is unavailable.");
            return;
        }
        const qint64 bytes = storage.bytesAvailable();
        put(0, QString("Disk: %1").arg(diskText(bytes)),
            QString("Free space available at %1").arg(directory), sbplus::diskLevel(uint64_t(bytes)));
    }
};

QPointer<StatsPanel> panel;
QPointer<QAction> settingsAction, resetAction;

void cleanup()
{
    delete settingsAction.data();
    delete resetAction.data();
    delete panel.data();
}

void initialize()
{
    if (panel)
        return;
    auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
    if (!main)
        return;
    auto *statusBar = main->findChild<QStatusBar *>("statusbar");
    if (!statusBar) {
        blog(LOG_WARNING, "[status-bar-plus] Native status bar not found; skipping UI.");
        return;
    }
    panel = new StatsPanel(statusBar);
    settingsAction = static_cast<QAction *>(obs_frontend_add_tools_menu_qaction("BOBSStatBar Settings"));
    resetAction = static_cast<QAction *>(obs_frontend_add_tools_menu_qaction("BOBSStatBar: Reset Counters"));
    if (settingsAction)
        QObject::connect(settingsAction, &QAction::triggered, panel.data(), [] { if (panel) panel->configure(); });
    if (resetAction)
        QObject::connect(resetAction, &QAction::triggered, panel.data(), [] { if (panel) panel->reset(); });
    blog(LOG_INFO, "[status-bar-plus] Four statistics attached to OBS status bar.");
}

void frontendEvent(enum obs_frontend_event event, void *)
{
    switch (event) {
    case OBS_FRONTEND_EVENT_FINISHED_LOADING: initialize(); break;
    case OBS_FRONTEND_EVENT_EXIT: cleanup(); break;
    default: break;
    }
}
}

bool obs_module_load(void)
{
    obs_frontend_add_event_callback(frontendEvent, nullptr);
    return true;
}

void obs_module_unload(void)
{
    obs_frontend_remove_event_callback(frontendEvent, nullptr);
    cleanup();
}
