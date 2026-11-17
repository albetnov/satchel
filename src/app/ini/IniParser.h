#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantList>
#include <QVector>

#include <cstdint>
#include <optional>

struct IniComment {
    QString delimiter;
    QString text;
    QString rawLine;
    qsizetype lineIndex = -1;
};

class IniSetting final {
  public:
    QString key() const;
    QString value() const;
    QString section() const;
    qsizetype lineIndex() const;
    std::optional<IniComment> comment() const;
    QVector<IniComment> leadingComments() const;
    QVector<IniComment> trailingComments() const;

  private:
    friend class IniParser;
    QString m_key;
    QString m_value;
    QString m_section;
    qsizetype m_lineIndex = -1;
    std::optional<IniComment> m_comment;
    QVector<IniComment> m_leadingComments;
    QVector<IniComment> m_trailingComments;
};

struct IniAstNode {
    enum class Type : std::uint8_t { SectionHeader, Comment, Setting, Blank, Other };

    Type type = Type::Other;
    qsizetype lineIndex = -1;
    QString rawLine;
    std::optional<IniComment> comment;
    std::optional<IniSetting> setting;
};

struct IniSection {
    QString name;
    qsizetype lineIndex = -1;
    QString rawHeader;
    QVector<IniAstNode> nodes;
};

class IniDocument final {
  public:
    const QVector<IniAstNode>& preamble() const;
    const QVector<IniSection>& sections() const;
    // Returns the first matching key in source order, optionally restricted to a section.
    const IniSetting* get(const QString& key, const QString& section = {}) const;
    QVariantList toVariantSections() const;
    QByteArray toDot() const;

  private:
    friend class IniParser;
    QVector<IniAstNode> m_preamble;
    QVector<IniSection> m_sections;
};

class IniParser final {
  public:
    static IniDocument parse(const QString& text);
    static QVariantList parseSections(const QString& text);
    static QString replaceValue(const QString& text, qsizetype lineIndex, const QString& value);
};
