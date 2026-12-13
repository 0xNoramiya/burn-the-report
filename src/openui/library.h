// SPDX-License-Identifier: MIT
// The domain library on top of openui-qt's default library: the components a report becomes, the
// local tools, the prompt options with the domain rules, and the program the app writes before
// the model answers.
#pragma once

#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class OpenUILibrary;

namespace btr {
struct Study;

namespace lib {

/// The components of the "Report workspace" group, in prompt order.
const QStringList& componentNames();
/// Components whose text the guard checks (everything in the rail).
const QStringList& cardComponents();

/// Adds the components to `library` (whose base should be the default library). `delegates` is the
/// folder of the QML delegates, e.g. qrc:/qt/qml/BurnTheReport/delegates/.
void registerComponents(OpenUILibrary& library, const QString& delegates);

/// The local tools, as the prompt lists them (name, description, inputSchema, outputSchema).
QJsonArray toolSpecs();
/// Actions the app accepts from the renderer: these, and continue_conversation (@ToAssistant).
const QStringList& allowedActions();

/// Prompt options: the preamble, the domain rules, a worked example, edit mode, tools.
QVariantMap promptOptions();

/// The program the app renders at import, before the model answers: the $variables, the viewer,
/// the report pane, the series strip (from the listSeries query) and an empty rail. The model's
/// first reply is merged into it, so the viewer keeps running while cards stream in.
QString baseProgram(const Study& study);

}  // namespace lib
}  // namespace btr
