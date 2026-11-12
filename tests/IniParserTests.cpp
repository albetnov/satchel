#include "../src/app/ini/IniParser.h"

#include <QFile>
#include <QtTest>

namespace {
QString fixtureText() {
    QFile file(QStringLiteral(INI_TEST_FIXTURE));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.readAll());
}

qsizetype countType(const QVector<IniAstNode>& nodes, IniAstNode::Type type) {
    qsizetype count = 0;
    for (const IniAstNode& node : nodes) {
        if (node.type == type)
            ++count;
    }
    return count;
}

qsizetype countSettings(const IniDocument& document) {
    qsizetype count = 0;
    for (const IniSection& section : document.sections())
        count += countType(section.nodes, IniAstNode::Type::Setting);
    return count;
}

qsizetype countComments(const IniDocument& document) {
    qsizetype count = countType(document.preamble(), IniAstNode::Type::Comment);
    for (const IniSection& section : document.sections())
        count += countType(section.nodes, IniAstNode::Type::Comment);
    return count;
}

qsizetype countInlineComments(const IniDocument& document) {
    qsizetype count = 0;
    for (const IniSection& section : document.sections()) {
        for (const IniAstNode& node : section.nodes) {
            if (node.type == IniAstNode::Type::Setting && node.setting->comment())
                ++count;
        }
    }
    return count;
}
} // namespace

class IniParserTests final : public QObject {
    Q_OBJECT
  private slots:
    void parsesTheCompleteExampleAndComments() {
        const QString source = fixtureText();
        QVERIFY(!source.isEmpty());

        const IniDocument document = IniParser::parse(source);
        QCOMPARE(document.sections().size(), 1);
        QCOMPARE(document.sections().first().name, QStringLiteral("SETTINGS"));
        QCOMPARE(document.sections().first().nodes.size() + 1, source.count('\n'));
        QCOMPARE(countSettings(document), 598);
        QCOMPARE(countComments(document), 156);
        QCOMPARE(countInlineComments(document), 570);

        const IniSetting* version = document.get(QStringLiteral("BH_CONFIG_VERSION"));
        QVERIFY(version);
        QCOMPARE(version->value(), QStringLiteral("148"));
        QVERIFY(version->comment());
        QCOMPARE(version->comment()->delimiter, QStringLiteral("//"));
        QCOMPARE(version->comment()->text,
                 QStringLiteral("Internal INI schema version, managed by Bandit Hideouts."));

        const IniSetting* hotkey = document.get(QStringLiteral("DISABLE_HOTKEY"),
                                                QStringLiteral("SETTINGS"));
        QVERIFY(hotkey);
        QCOMPARE(hotkey->leadingComments().size(), 2);
        QCOMPARE(hotkey->leadingComments().first().text, QStringLiteral("Story Settings //"));
        QCOMPARE(hotkey->leadingComments().last().text, QStringLiteral("Disable Mod Hotkey //"));

        const IniSetting* reward = document.get(QStringLiteral("REWARD_AT_POST_OFFICE"));
        QVERIFY(reward);
        QCOMPARE(reward->trailingComments().size(), 2);

        const QString dotPath = QStringLiteral(INI_TEST_DOT);
        QFile dotFile(dotPath);
        QVERIFY(dotFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(dotFile.write(document.toDot()), document.toDot().size());
    }

    void recognizesAllCommentDelimitersAndPreservesUrls() {
        const QString source = QStringLiteral(
            "[Core]\n"
            "# heading\n"
            "alpha=one # hash comment\n"
            "; semicolon heading\n"
            "beta=two ; semicolon comment\n"
            "// section //\n"
            "gamma=https://example.test/path // slash comment\n"
            "delta=value;part\n"
            "not an assignment\n");

        const IniDocument document = IniParser::parse(source);
        QCOMPARE(countSettings(document), 4);
        QCOMPARE(countComments(document), 3);
        QCOMPARE(countInlineComments(document), 3);
        QCOMPARE(document.get(QStringLiteral("alpha"))->comment()->delimiter, QStringLiteral("#"));
        QCOMPARE(document.get(QStringLiteral("beta"))->comment()->delimiter, QStringLiteral(";"));
        const IniSetting* gamma = document.get(QStringLiteral("gamma"));
        QCOMPARE(gamma->value(), QStringLiteral("https://example.test/path"));
        QCOMPARE(gamma->comment()->delimiter, QStringLiteral("//"));
        QCOMPARE(document.get(QStringLiteral("delta"))->value(), QStringLiteral("value;part"));
        const QVector<IniAstNode>& nodes = document.sections().first().nodes;
        QCOMPARE(nodes.last().type, IniAstNode::Type::Other);
    }

    void commentsCanBeMissingAndValuesRemainEditable() {
        const QString source = QStringLiteral("[General]\nplain=value\ncommented=old   // keep me\nurl=https://example.test  // url note\n");
        const IniDocument document = IniParser::parse(source);
        const IniSetting* plain = document.get(QStringLiteral("plain"));
        QVERIFY(plain);
        QVERIFY(!plain->comment());
        QVERIFY(plain->leadingComments().isEmpty());
        QVERIFY(plain->trailingComments().isEmpty());

        const QString updated = IniParser::replaceValue(source, 2, QStringLiteral("new"));
        QVERIFY(updated.contains(QStringLiteral("commented=new   // keep me")));
        const IniDocument updatedDocument = IniParser::parse(updated);
        QCOMPARE(updatedDocument.get(QStringLiteral("commented"))->value(), QStringLiteral("new"));
        QCOMPARE(updatedDocument.get(QStringLiteral("commented"))->comment()->text,
                 QStringLiteral("keep me"));

        const QString updatedUrl = IniParser::replaceValue(updated, 3, QStringLiteral("https://new.test"));
        QVERIFY(updatedUrl.contains(QStringLiteral("url=https://new.test  // url note")));
    }
};

QTEST_GUILESS_MAIN(IniParserTests)
#include "IniParserTests.moc"
