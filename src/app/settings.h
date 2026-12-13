// SPDX-License-Identifier: MIT
// Settings, in the OS app-data folder (settings.ini). The API key is never written there: it lives
// in the OS keychain through QtKeychain, or comes from OPENUI_API_KEY for development and CI.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QObject>
#include <QSettings>
#include <QVariantList>
#include <memory>

#include "llm/client.h"

namespace btr {

class AppSettings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("App.settings")
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY changed)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY changed)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)  // dark, light, system
    Q_PROPERTY(bool record READ record WRITE setRecord NOTIFY changed)
    Q_PROPERTY(bool visionTranscription READ visionTranscription WRITE setVisionTranscription NOTIFY changed)
    Q_PROPERTY(QVariantList presets READ presets WRITE setPresets NOTIFY changed)  // [{name, width, level}]
    Q_PROPERTY(bool hasKey READ hasKey NOTIFY keyChanged)
    Q_PROPERTY(bool keyFromEnvironment READ keyFromEnvironment CONSTANT)
    Q_PROPERTY(bool local READ local NOTIFY changed)
    Q_PROPERTY(QString keychainError READ keychainError NOTIFY keyChanged)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    Q_PROPERTY(QString defaultModel READ defaultModel CONSTANT)
    Q_PROPERTY(QString faithfulModel READ faithfulModel CONSTANT)

public:
    static constexpr const char* kDefaultModel = llm::kDefaultModel;

    /// `path`: the settings file; empty for app-data/settings.ini.
    explicit AppSettings(const QString& path = {}, QObject* parent = nullptr);

    [[nodiscard]] QString baseUrl() const;
    void setBaseUrl(const QString& v);
    [[nodiscard]] QString model() const;
    [[nodiscard]] static QString defaultModel() { return QString::fromLatin1(llm::kDefaultModel); }
    [[nodiscard]] static QString faithfulModel() { return QString::fromLatin1(llm::kFaithfulModel); }
    void setModel(const QString& v);
    [[nodiscard]] QString theme() const;
    void setTheme(const QString& v);
    [[nodiscard]] bool record() const;
    void setRecord(bool v);
    [[nodiscard]] bool visionTranscription() const;
    void setVisionTranscription(bool v);
    [[nodiscard]] QVariantList presets() const;
    void setPresets(const QVariantList& v);
    Q_INVOKABLE void resetPresets();
    [[nodiscard]] bool hasKey() const { return !key_.isEmpty(); }
    [[nodiscard]] bool keyFromEnvironment() const { return fromEnvironment_; }
    [[nodiscard]] bool local() const { return endpoint().isLocal(); }
    [[nodiscard]] QString keychainError() const { return keychainError_; }
    [[nodiscard]] QString folder() const;

    /// Stores the key in the keychain (and uses it at once).
    Q_INVOKABLE void setApiKey(const QString& key);
    Q_INVOKABLE void clearApiKey();
    /// Reads the key from the keychain; `keyChanged` when done.
    void loadKey();
    /// Whether the keychain is used at all (tests and --demo turn it off).
    void setKeychainEnabled(bool on) { keychain_ = on; }

    [[nodiscard]] llm::Endpoint endpoint() const;

signals:
    void changed();
    void keyChanged();

private:
    std::unique_ptr<QSettings> s_;
    QString key_;
    bool fromEnvironment_ = false;
    bool keychain_ = true;
    QString keychainError_;
};

}  // namespace btr
