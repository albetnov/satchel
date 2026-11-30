#include "ScriptHookTraceParser.h"

#include <QRegularExpression>
#include <algorithm>

namespace diagnostics {
namespace {
bool isScriptError(const QString& line) {
    return line.contains(QStringLiteral("[Error] [SCRIPT]"), Qt::CaseInsensitive) &&
           line.contains(QStringLiteral("caused an error!"), Qt::CaseInsensitive);
}

QString moduleFrom(const QString& text) {
    static const QRegularExpression modulePattern(QStringLiteral("([^\\\\/\\s:]+\\.asi)\\b"),
                                                  QRegularExpression::CaseInsensitiveOption);
    const auto match = modulePattern.match(text);
    return match.hasMatch() ? match.captured(1) : QString{};
}

QString exceptionFrom(const QString& text) {
    static const QRegularExpression exceptionPattern(
        QStringLiteral("Exception Type:\\s*([^\\s\\r\\n]+)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto match = exceptionPattern.match(text);
    return match.hasMatch() ? match.captured(1) : QStringLiteral("ScriptHook script error");
}
} // namespace

QList<ScriptHookIncident> parseScriptHookIncidents(const QStringList& lines) {
    QList<ScriptHookIncident> incidents;
    for (qsizetype index = 0; index < lines.size(); ++index) {
        const bool exceptionMarker =
            lines.at(index).contains(QStringLiteral("Exception Caught"), Qt::CaseInsensitive);
        if (exceptionMarker) {
            const qsizetype lookback = qMax<qsizetype>(0, index - 30);
            bool isClosingMarker = false;
            for (qsizetype previous = lookback; previous < index; ++previous) {
                if (!lines.at(previous).contains(QStringLiteral("Exception Caught"),
                                                 Qt::CaseInsensitive))
                    continue;
                if (index + 1 < lines.size() && isScriptError(lines.at(index + 1)))
                    isClosingMarker = true;
                break;
            }
            if (isClosingMarker)
                continue;
        }
        if (!exceptionMarker && !isScriptError(lines.at(index)))
            continue;

        const qsizetype first =
            isScriptError(lines.at(index)) ? qMax<qsizetype>(0, index - 16) : index;
        qsizetype last = qMin<qsizetype>(lines.size() - 1, index + 30);
        if (!isScriptError(lines.at(index))) {
            for (qsizetype probe = index + 1; probe <= last; ++probe) {
                if (isScriptError(lines.at(probe))) {
                    last = probe;
                    break;
                }
                if (lines.at(probe).contains(QStringLiteral("Exception Caught"),
                                             Qt::CaseInsensitive)) {
                    last = probe + 1 < lines.size() && isScriptError(lines.at(probe + 1))
                               ? probe + 1
                               : probe - 1;
                    break;
                }
            }
        }

        QStringList excerptLines;
        for (qsizetype line = first; line <= last; ++line)
            excerptLines.append(lines.at(line));
        const QString excerpt = excerptLines.join(QLatin1Char('\n')).trimmed();
        const bool hasException =
            excerpt.contains(QStringLiteral("Exception Type:"), Qt::CaseInsensitive);
        const bool hasAccessViolation =
            excerpt.contains(QStringLiteral("ACCESS_VIOLATION"), Qt::CaseInsensitive);
        const bool hasScriptError =
            excerpt.contains(QStringLiteral("[Error] [SCRIPT]"), Qt::CaseInsensitive);
        if (!hasException && !hasAccessViolation && !hasScriptError)
            continue;

        ScriptHookIncident incident;
        incident.moduleName = moduleFrom(excerpt);
        incident.exceptionType = exceptionFrom(excerpt);
        incident.excerpt = excerpt.left(16000);
        incident.firstLine = static_cast<int>(first + 1);
        incident.lastLine = static_cast<int>(last + 1);
        const bool duplicate = std::any_of(
            incidents.cbegin(), incidents.cend(), [&incident](const ScriptHookIncident& prior) {
                return prior.firstLine == incident.firstLine &&
                       prior.moduleName.compare(incident.moduleName, Qt::CaseInsensitive) == 0;
            });
        if (!duplicate)
            incidents.append(incident);
    }
    return incidents;
}

TraceExcerpt recentScriptHookTrace(const QStringList& lines, const QString& source) {
    constexpr qsizetype maxLines = 100;
    constexpr qsizetype maxCharacters = 24000;
    const qsizetype first = qMax<qsizetype>(0, lines.size() - maxLines);
    QStringList tail;
    qsizetype characters = 0;
    for (qsizetype index = first; index < lines.size(); ++index) {
        const QString& line = lines.at(index);
        if (characters + line.size() > maxCharacters)
            break;
        tail.append(line);
        characters += line.size() + 1;
    }
    return {source, static_cast<int>(first + 1), tail.join(QLatin1Char('\n'))};
}
} // namespace diagnostics
