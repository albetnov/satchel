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
    qsizetype count = countType(document.preamble(), IniAstNode::Type::Setting);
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
    for (const IniAstNode& node : document.preamble()) {
        if (node.type == IniAstNode::Type::Setting && node.setting->comment())
            ++count;
    }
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
    void parsesAndEditsSectionlessSettings() {
        const QString source = QStringLiteral("\ufeffenabled=1  ; note\r\n// comment\r\nsize=42\r\n[Extra] # details\r\nvalue=ok\r\n");
        const auto document = IniParser::parse(source);
        QCOMPARE(document.get("enabled")->value(), QStringLiteral("1"));
        QCOMPARE(document.get("size")->value(), QStringLiteral("42"));
        QCOMPARE(document.get("value", "Extra")->value(), QStringLiteral("ok"));
        const auto groups = document.toVariantSections();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups.at(0).toMap().value("name").toString(), QStringLiteral("General"));
        QCOMPARE(groups.at(0).toMap().value("entries").toList().size(), 2);
        QCOMPARE(IniParser::replaceValue(source, 0, "0"),
                 QStringLiteral("\ufeffenabled=0  ; note\r\n// comment\r\nsize=42\r\n[Extra] # details\r\nvalue=ok\r\n"));
        QCOMPARE(IniParser::replaceValue(source, 2, "99"),
                 QStringLiteral("\ufeffenabled=1  ; note\r\n// comment\r\nsize=99\r\n[Extra] # details\r\nvalue=ok\r\n"));
    }

    void parsesSectionlessModConfiguration() {
        const QString source = QStringLiteral(
            "; Default is 1.0\n"
            "; Set to zero to completely disable.\n"
            "BountyHuntersSpawnChanceFactor=1.0\n\n"
            "; Default is 1.0\n"
            "RewardsScale=1.0\n\n"
            "; Setting this to 1 will allow playing music during missions.\n"
            "AllowMissionsMusic=1");
        const auto groups = IniParser::parseSections(source);
        QCOMPARE(groups.size(), 1);
        const auto entries = groups.first().toMap().value("entries").toList();
        QCOMPARE(entries.size(), 3);
        QCOMPARE(entries.first().toMap().value("key").toString(),
                 QStringLiteral("BountyHuntersSpawnChanceFactor"));
        QCOMPARE(IniParser::replaceValue(source, 5, "1.5"),
                 QString(source).replace("RewardsScale=1.0", "RewardsScale=1.5"));
    }

    void parsesTheAuthoredFixtureAndComments() {
        const QString source = fixtureText();
        QVERIFY(!source.isEmpty());

        const IniDocument document = IniParser::parse(source);
        QCOMPARE(document.sections().size(), 2);
        QCOMPARE(document.sections().first().name, QStringLiteral("Core"));
        QCOMPARE(document.sections().last().name, QStringLiteral("Paths"));
        QCOMPARE(countSettings(document), 5);
        QCOMPARE(countComments(document), 4);
        QCOMPARE(countInlineComments(document), 3);

        const IniSetting* enabled = document.get(QStringLiteral("enabled"));
        QVERIFY(enabled);
        QCOMPARE(enabled->value(), QStringLiteral("1"));
        QVERIFY(enabled->comment());
        QCOMPARE(enabled->comment()->delimiter, QStringLiteral(";"));
        QCOMPARE(enabled->comment()->text, QStringLiteral("active flag"));

        const IniSetting* hotkey = document.get(QStringLiteral("hotkey"), QStringLiteral("Core"));
        QVERIFY(hotkey);
        QCOMPARE(hotkey->leadingComments().size(), 2);
        QCOMPARE(hotkey->leadingComments().first().text, QStringLiteral("Controls"));
        QCOMPARE(hotkey->leadingComments().last().text, QStringLiteral("Keyboard input"));
        QCOMPARE(hotkey->comment()->delimiter, QStringLiteral("//"));

        const IniSetting* output = document.get(QStringLiteral("output"), QStringLiteral("Paths"));
        QVERIFY(output);
        QCOMPARE(output->value(), QStringLiteral("mods/data"));
        QCOMPARE(output->leadingComments().size(), 1);
        QCOMPARE(countType(document.sections().first().nodes, IniAstNode::Type::Other), 1);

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
