#include "IniParser.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>

namespace {
struct ParsedAssignment {
    QString key;
    QString value;
    std::optional<IniComment> inlineComment;
};

QString dotEscape(QString value) {
    value.replace('\\', QStringLiteral("\\\\"));
    value.replace('"', QStringLiteral("\\\""));
    value.replace('\r', QStringLiteral("\\r"));
    value.replace('\n', QStringLiteral("\\n"));
    return value;
}

bool parseSection(const QString& line, QString* name) {
    static const QRegularExpression sectionPattern(
        QStringLiteral("^\\x{FEFF}?\\s*\\[([^]\\r\\n]+)\\]\\s*(?:(?:;|#|//).*)?$"));
    const auto match = sectionPattern.match(line);
    if (!match.hasMatch())
        return false;
    *name = match.captured(1).trimmed();
    return !name->isEmpty();
}

std::optional<IniComment> parseCommentLine(const QString& line, qsizetype lineIndex) {
    const QString trimmed = line.trimmed();
    QString delimiter;
    if (trimmed.startsWith(QStringLiteral("//")))
        delimiter = QStringLiteral("//");
    else if (trimmed.startsWith(QLatin1Char(';')))
        delimiter = QStringLiteral(";");
    else if (trimmed.startsWith(QLatin1Char('#')))
        delimiter = QStringLiteral("#");
    else
        return std::nullopt;

    const qsizetype delimiterIndex = line.indexOf(delimiter);
    return IniComment{delimiter, line.mid(delimiterIndex + delimiter.size()).trimmed(), line,
                      lineIndex};
}

std::optional<ParsedAssignment> parseAssignment(const QString& line, qsizetype lineIndex) {
    if (parseCommentLine(line, lineIndex))
        return std::nullopt;

    const qsizetype equalsIndex = line.indexOf(QLatin1Char('='));
    if (equalsIndex < 0)
        return std::nullopt;

    ParsedAssignment assignment;
    assignment.key = line.left(equalsIndex).trimmed();
    if (lineIndex == 0 && assignment.key.startsWith(QChar(0xfeff)))
        assignment.key.remove(0, 1);
    if (assignment.key.isEmpty())
        return std::nullopt;

    QString rawValue = line.mid(equalsIndex + 1);
    qsizetype commentIndex = -1;
    QString commentDelimiter;
    for (qsizetype index = 1; index < rawValue.size(); ++index) {
        if (!rawValue.at(index - 1).isSpace())
            continue;
        if (rawValue.at(index) == QLatin1Char('#') || rawValue.at(index) == QLatin1Char(';')) {
            commentIndex = index;
            commentDelimiter = rawValue.mid(index, 1);
            break;
        }
        if (rawValue.mid(index, 2) == QStringLiteral("//")) {
            commentIndex = index;
            commentDelimiter = QStringLiteral("//");
            break;
        }
    }

    if (commentIndex >= 0) {
        const QString commentLine = rawValue.mid(commentIndex);
        assignment.inlineComment =
            IniComment{commentDelimiter, commentLine.mid(commentDelimiter.size()).trimmed(),
                       commentLine, lineIndex};
        rawValue.truncate(commentIndex);
    }
    assignment.value = rawValue.trimmed();
    return assignment;
}

QString nodeLabel(const IniAstNode& node) {
    const QString prefix = QStringLiteral("L%1: ").arg(node.lineIndex + 1);
    switch (node.type) {
    case IniAstNode::Type::SectionHeader:
        return prefix + node.rawLine.trimmed();
    case IniAstNode::Type::Comment:
        if (!node.comment)
            return prefix + node.rawLine;
        return prefix + node.comment->delimiter + QLatin1Char(' ') + node.comment->text;
    case IniAstNode::Type::Setting: {
        if (!node.setting)
            return prefix + node.rawLine;
        QString label = prefix + node.setting->key() + QLatin1Char('=') + node.setting->value();
        if (const auto comment = node.setting->comment())
            label += QStringLiteral("  ") + comment->delimiter + QLatin1Char(' ') + comment->text;
        return label;
    }
    case IniAstNode::Type::Blank:
        return prefix + QStringLiteral("<blank>");
    case IniAstNode::Type::Other:
        return prefix + QStringLiteral("<other> ") + node.rawLine;
    }
    return prefix + node.rawLine;
}

QVector<IniComment> commentsAdjacentTo(const QVector<IniAstNode>& nodes, qsizetype settingIndex,
                                       int direction) {
    QVector<IniComment> comments;
    for (qsizetype index = settingIndex + direction;
         index >= 0 && index < nodes.size() && nodes.at(index).type == IniAstNode::Type::Comment;
         index += direction) {
        const auto& comment = nodes.at(index).comment;
        if (comment)
            comments.append(*comment);
    }
    if (direction < 0)
        std::reverse(comments.begin(), comments.end());
    return comments;
}
} // namespace

QString IniSetting::key() const { return m_key; }
QString IniSetting::value() const { return m_value; }
QString IniSetting::section() const { return m_section; }
qsizetype IniSetting::lineIndex() const { return m_lineIndex; }
std::optional<IniComment> IniSetting::comment() const { return m_comment; }
QVector<IniComment> IniSetting::leadingComments() const { return m_leadingComments; }
QVector<IniComment> IniSetting::trailingComments() const { return m_trailingComments; }

const QVector<IniAstNode>& IniDocument::preamble() const { return m_preamble; }
const QVector<IniSection>& IniDocument::sections() const { return m_sections; }

const IniSetting* IniDocument::get(const QString& key, const QString& section) const {
    if (section.isEmpty()) {
        for (const IniAstNode& node : m_preamble) {
            if (node.type == IniAstNode::Type::Setting && node.setting) {
                const IniSetting* setting = &*node.setting;
                if (setting->key() == key)
                    return setting;
            }
        }
    }
    for (const IniSection& group : m_sections) {
        if (!section.isEmpty() && group.name != section)
            continue;
        for (const IniAstNode& node : group.nodes) {
            if (node.type == IniAstNode::Type::Setting && node.setting) {
                const IniSetting* setting = &*node.setting;
                if (setting->key() == key)
                    return setting;
            }
        }
    }
    return nullptr;
}

QVariantList IniDocument::toVariantSections() const {
    QVariantList result;
    const auto appendEntries = [&result](const QString& name, const QVector<IniAstNode>& nodes) {
        QVariantList entries;
        for (const IniAstNode& node : nodes) {
            if (node.type != IniAstNode::Type::Setting || !node.setting)
                continue;
            QString inlineComment;
            if (const auto comment = node.setting->comment()) {
                inlineComment = comment->delimiter;
                if (!comment->text.isEmpty())
                    inlineComment += QLatin1Char(' ') + comment->text;
            }
            entries.append(QVariantMap{{"lineIndex", node.setting->lineIndex()},
                                       {"key", node.setting->key()},
                                       {"value", node.setting->value()},
                                       {"comment", inlineComment}});
        }
        if (!entries.isEmpty())
            result.append(QVariantMap{{"name", name}, {"entries", entries}});
    };
    appendEntries(QStringLiteral("General"), m_preamble);
    for (const IniSection& section : m_sections)
        appendEntries(section.name, section.nodes);
    return result;
}

QByteArray IniDocument::toDot() const {
    QString dot = QStringLiteral(
        "digraph IniAst {\n  rankdir=TB;\n  node [shape=box, fontname=\"sans-serif\"];\n");
    int nodeId = 0;
    auto emitNodes = [&dot, &nodeId](const QVector<IniAstNode>& nodes, const QString& clusterId,
                                     const QString& clusterLabel) {
        dot += QStringLiteral("  subgraph cluster_%1 {\n    label=\"%2\";\n")
                   .arg(clusterId, dotEscape(clusterLabel));
        dot += QStringLiteral("    color=\"#9aa4b2\";\n");
        QStringList ids;
        QHash<qsizetype, QString> commentIds;
        for (const IniAstNode& node : nodes) {
            const QString id = QStringLiteral("n%1").arg(nodeId++);
            ids.append(id);
            if (node.type == IniAstNode::Type::Comment)
                commentIds.insert(node.lineIndex, id);
            dot += QStringLiteral("    %1 [label=\"%2\"];\n").arg(id, dotEscape(nodeLabel(node)));
        }
        for (qsizetype index = 1; index < ids.size(); ++index)
            dot += QStringLiteral("    %1 -> %2 [style=invis, weight=10];\n")
                       .arg(ids.at(index - 1), ids.at(index));
        for (qsizetype index = 0; index < nodes.size(); ++index) {
            const IniAstNode& node = nodes.at(index);
            if (node.type != IniAstNode::Type::Setting)
                continue;
            for (const IniComment& comment : node.setting->leadingComments()) {
                if (commentIds.contains(comment.lineIndex))
                    dot += QStringLiteral("    %1 -> %2 [label=\"leading\", color=\"#5978a5\", "
                                          "style=dashed, constraint=false];\n")
                               .arg(ids.at(index), commentIds.value(comment.lineIndex));
            }
            for (const IniComment& comment : node.setting->trailingComments()) {
                if (commentIds.contains(comment.lineIndex))
                    dot += QStringLiteral("    %1 -> %2 [label=\"trailing\", color=\"#b27336\", "
                                          "style=dashed, constraint=false];\n")
                               .arg(ids.at(index), commentIds.value(comment.lineIndex));
            }
        }
        dot += QStringLiteral("  }\n");
    };

    if (!m_preamble.isEmpty())
        emitNodes(m_preamble, QStringLiteral("preamble"), QStringLiteral("Preamble"));
    for (qsizetype sectionIndex = 0; sectionIndex < m_sections.size(); ++sectionIndex) {
        const IniSection& section = m_sections.at(sectionIndex);
        IniAstNode header;
        header.type = IniAstNode::Type::SectionHeader;
        header.lineIndex = section.lineIndex;
        header.rawLine = section.rawHeader;
        QVector<IniAstNode> nodes{header};
        nodes += section.nodes;
        emitNodes(nodes, QStringLiteral("section_%1").arg(sectionIndex),
                  QStringLiteral("[%1]").arg(section.name));
    }
    dot += QStringLiteral("}\n");
    return dot.toUtf8();
}

IniDocument IniParser::parse(const QString& text) {
    IniDocument document;
    QStringList lines = text.split('\n', Qt::KeepEmptyParts);
    if (text.endsWith(QLatin1Char('\n')))
        lines.removeLast();
    if (text.isEmpty())
        lines.clear();
    IniSection* currentSection = nullptr;

    for (qsizetype index = 0; index < lines.size(); ++index) {
        const QString& line = lines.at(index);
        QString sectionName;
        if (parseSection(line, &sectionName)) {
            IniSection section;
            section.name = std::move(sectionName);
            section.lineIndex = index;
            section.rawHeader = line;
            document.m_sections.append(std::move(section));
            currentSection = &document.m_sections.last();
            continue;
        }

        IniAstNode node;
        node.lineIndex = index;
        node.rawLine = line;
        if (const auto comment = parseCommentLine(line, index)) {
            node.type = IniAstNode::Type::Comment;
            node.comment = comment;
        } else if (line.trimmed().isEmpty()) {
            node.type = IniAstNode::Type::Blank;
        } else {
            if (const auto assignment = parseAssignment(line, index)) {
                IniSetting setting;
                setting.m_key = assignment->key;
                setting.m_value = assignment->value;
                setting.m_section = currentSection ? currentSection->name : QString{};
                setting.m_lineIndex = index;
                setting.m_comment = assignment->inlineComment;
                node.type = IniAstNode::Type::Setting;
                node.setting = std::move(setting);
            } else {
                node.type = IniAstNode::Type::Other;
            }
        }

        QVector<IniAstNode>& nodes = currentSection ? currentSection->nodes : document.m_preamble;
        nodes.append(std::move(node));
    }

    for (IniSection& section : document.m_sections) {
        for (qsizetype index = 0; index < section.nodes.size(); ++index) {
            IniAstNode& node = section.nodes[index];
            if (node.type != IniAstNode::Type::Setting || !node.setting)
                continue;
            IniSetting* setting = &*node.setting;
            setting->m_leadingComments = commentsAdjacentTo(section.nodes, index, -1);
            setting->m_trailingComments = commentsAdjacentTo(section.nodes, index, 1);
        }
    }
    return document;
}

QVariantList IniParser::parseSections(const QString& text) {
    return parse(text).toVariantSections();
}

QString IniParser::replaceValue(const QString& text, qsizetype lineIndex, const QString& value) {
    if (lineIndex < 0 || value.contains('\n') || value.contains('\r'))
        return text;

    QStringList lines = text.split('\n', Qt::KeepEmptyParts);
    if (text.endsWith(QLatin1Char('\n')))
        lines.removeLast();
    if (text.isEmpty())
        lines.clear();
    if (lineIndex >= lines.size())
        return text;

    for (qsizetype index = 0; index <= lineIndex; ++index) {
        if (index != lineIndex)
            continue;

        QString sectionName;
        if (parseSection(lines.at(index), &sectionName))
            return text;
        const auto assignment = parseAssignment(lines.at(index), index);
        if (!assignment)
            return text;

        const qsizetype equalsIndex = lines[index].indexOf(QLatin1Char('='));
        QString prefix = lines[index].left(equalsIndex + 1);
        qsizetype valueStart = equalsIndex + 1;
        while (valueStart < lines[index].size() && lines[index].at(valueStart).isSpace())
            ++valueStart;

        QString suffix = lines[index].mid(valueStart);
        QString preservedSuffix;
        if (assignment->inlineComment) {
            qsizetype delimiter = -1;
            for (qsizetype suffixIndex = 1; suffixIndex < suffix.size(); ++suffixIndex) {
                if (suffix.at(suffixIndex - 1).isSpace() &&
                    suffix.mid(suffixIndex, assignment->inlineComment->delimiter.size()) ==
                        assignment->inlineComment->delimiter) {
                    delimiter = suffixIndex;
                    break;
                }
            }
            if (delimiter >= 0) {
                qsizetype commentStart = delimiter;
                while (commentStart > 0 && suffix.at(commentStart - 1).isSpace())
                    --commentStart;
                preservedSuffix = suffix.mid(commentStart);
            }
        } else {
            qsizetype valueEnd = suffix.size();
            while (valueEnd > 0 && suffix.at(valueEnd - 1).isSpace())
                --valueEnd;
            preservedSuffix = suffix.mid(valueEnd);
        }
        prefix += lines[index].mid(equalsIndex + 1, valueStart - equalsIndex - 1);
        lines[index] = prefix + value + preservedSuffix;
        return lines.join('\n') +
               (text.endsWith(QLatin1Char('\n')) ? QStringLiteral("\n") : QString{});
    }
    return text;
}
