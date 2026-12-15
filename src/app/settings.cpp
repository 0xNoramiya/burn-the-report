// SPDX-License-Identifier: MIT
#include "settings.h"

#include <QDir>
#include <QStandardPaths>
#include <qtkeychain/keychain.h>

#include "imaging/presets.h"
#include "monid/lookup.h"

namespace btr {

namespace {
const QString kService = QStringLiteral("burn-the-report");
const QString kKeyName = QStringLiteral("openui-api-key");
const QString kMonidKeyName = QStringLiteral("monid-api-key");
}  // namespace

AppSettings::AppSettings(const QString& path, QObject* parent) : QObject(parent) {
    QString file = path;
    if (file.isEmpty()) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir);
        file = QDir(dir).filePath(QStringLiteral("settings.ini"));
    }
    s_ = std::make_unique<QSettings>(file, QSettings::IniFormat);
    key_ = qEnvironmentVariable("OPENUI_API_KEY");
    fromEnvironment_ = !key_.isEmpty();
    monidKey_ = qEnvironmentVariable("MONID_API_KEY");
    monidFromEnvironment_ = !monidKey_.isEmpty();
}

QString AppSettings::monidBaseUrl() const {
    return s_->value(QStringLiteral("monid/baseUrl"), QString::fromLatin1(monid::kBaseUrl)).toString();
}
void AppSettings::setMonidBaseUrl(const QString& v) {
    s_->setValue(QStringLiteral("monid/baseUrl"), v.trimmed());
    emit changed();
}

void AppSettings::setMonidKey(const QString& key) {
    monidKey_ = key.trimmed();
    keychainError_.clear();
    emit keyChanged();
    if (!keychain_) return;
    auto* job = new QKeychain::WritePasswordJob(kService, this);
    job->setKey(kMonidKeyName);
    job->setTextData(monidKey_);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() != QKeychain::NoError) {
            keychainError_ = tr("The Monid key could not be saved in the system keychain (%1). It is used for "
                                "this session only.")
                                 .arg(job->errorString());
            emit keyChanged();
        }
    });
    job->start();
}

void AppSettings::clearMonidKey() {
    monidKey_.clear();
    emit keyChanged();
    if (!keychain_) return;
    auto* job = new QKeychain::DeletePasswordJob(kService, this);
    job->setKey(kMonidKeyName);
    job->start();
}

QString AppSettings::folder() const { return QFileInfo(s_->fileName()).absolutePath(); }

QString AppSettings::baseUrl() const {
    return s_->value(QStringLiteral("endpoint/baseUrl"), llm::Endpoint().baseUrl).toString();
}
void AppSettings::setBaseUrl(const QString& v) {
    s_->setValue(QStringLiteral("endpoint/baseUrl"), v.trimmed());
    emit changed();
}
QString AppSettings::model() const {
    return s_->value(QStringLiteral("endpoint/model"), QString::fromLatin1(kDefaultModel)).toString();
}
void AppSettings::setModel(const QString& v) {
    s_->setValue(QStringLiteral("endpoint/model"), v.trimmed());
    emit changed();
}
QString AppSettings::theme() const { return s_->value(QStringLiteral("ui/theme"), QStringLiteral("dark")).toString(); }
void AppSettings::setTheme(const QString& v) {
    s_->setValue(QStringLiteral("ui/theme"), v);
    emit changed();
}
bool AppSettings::record() const { return s_->value(QStringLiteral("privacy/record"), true).toBool(); }
void AppSettings::setRecord(bool v) {
    s_->setValue(QStringLiteral("privacy/record"), v);
    emit changed();
}
bool AppSettings::visionTranscription() const {
    return s_->value(QStringLiteral("privacy/visionTranscription"), false).toBool();
}
void AppSettings::setVisionTranscription(bool v) {
    s_->setValue(QStringLiteral("privacy/visionTranscription"), v);
    emit changed();
}

QVariantList AppSettings::presets() const {
    QVariantList out;
    const int n = s_->beginReadArray(QStringLiteral("presets"));
    for (int i = 0; i < n; ++i) {
        s_->setArrayIndex(i);
        out << QVariantMap{{QStringLiteral("name"), s_->value(QStringLiteral("name"))},
                           {QStringLiteral("width"), s_->value(QStringLiteral("width")).toDouble()},
                           {QStringLiteral("level"), s_->value(QStringLiteral("level")).toDouble()}};
    }
    s_->endArray();
    if (!out.isEmpty()) return out;
    for (const Window& w : defaultPresets())
        out << QVariantMap{{QStringLiteral("name"), w.name},
                           {QStringLiteral("width"), w.width},
                           {QStringLiteral("level"), w.level}};
    return out;
}

void AppSettings::setPresets(const QVariantList& v) {
    s_->beginWriteArray(QStringLiteral("presets"), int(v.size()));
    for (int i = 0; i < v.size(); ++i) {
        const QVariantMap m = v.at(i).toMap();
        s_->setArrayIndex(i);
        s_->setValue(QStringLiteral("name"), m.value(QStringLiteral("name")).toString());
        s_->setValue(QStringLiteral("width"), std::max(1.0, m.value(QStringLiteral("width")).toDouble()));
        s_->setValue(QStringLiteral("level"), m.value(QStringLiteral("level")).toDouble());
    }
    s_->endArray();
    emit changed();
}

void AppSettings::resetPresets() {
    s_->remove(QStringLiteral("presets"));
    emit changed();
}

llm::Endpoint AppSettings::endpoint() const {
    llm::Endpoint e;
    e.baseUrl = baseUrl();
    e.model = model();
    e.apiKey = key_;
    return e;
}

void AppSettings::setApiKey(const QString& key) {
    key_ = key.trimmed();
    keychainError_.clear();
    emit keyChanged();
    if (!keychain_) return;
    auto* job = new QKeychain::WritePasswordJob(kService, this);
    job->setKey(kKeyName);
    job->setTextData(key_);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() != QKeychain::NoError) {
            keychainError_ = tr("The key could not be saved in the system keychain (%1). It is used for this "
                                "session only.")
                                 .arg(job->errorString());
            emit keyChanged();
        }
    });
    job->start();
}

void AppSettings::clearApiKey() {
    key_.clear();
    emit keyChanged();
    if (!keychain_) return;
    auto* job = new QKeychain::DeletePasswordJob(kService, this);
    job->setKey(kKeyName);
    job->start();
}

void AppSettings::loadKey() {
    if (!keychain_) return;
    if (!monidFromEnvironment_) {
        auto* job = new QKeychain::ReadPasswordJob(kService, this);
        job->setKey(kMonidKeyName);
        connect(job, &QKeychain::Job::finished, this, [this, job] {
            if (job->error() == QKeychain::NoError) monidKey_ = job->textData();
            emit keyChanged();
        });
        job->start();
    }
    if (fromEnvironment_) return;
    auto* job = new QKeychain::ReadPasswordJob(kService, this);
    job->setKey(kKeyName);
    connect(job, &QKeychain::Job::finished, this, [this, job] {
        if (job->error() == QKeychain::NoError) {
            key_ = job->textData();
        } else if (job->error() != QKeychain::EntryNotFound) {
            keychainError_ = tr("The system keychain is not available (%1).").arg(job->errorString());
        }
        emit keyChanged();
    });
    job->start();
}

}  // namespace btr
