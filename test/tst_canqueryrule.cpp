#include "tst_canqueryrule.h"
#include "src/query/canqueryrule.h"

// Qt headers
#include <QByteArray>
#include <QtTest>

using namespace CanQuery;

namespace {

QByteArray bytes(std::initializer_list<unsigned char> vals)
{
    QByteArray out;
    out.reserve(static_cast<int>(vals.size()));
    for (unsigned char v : vals) {
        out.append(static_cast<char>(v));
    }
    return out;
}

} // namespace

void TestCanQueryRule::parseEmptyAndWhitespace()
{
    for (const QString &input : {QString(), QStringLiteral("   "), QStringLiteral("\n  \r\n ")}) {
        const ParseResult res = parseRules(input);
        QVERIFY(res.ok);
        QVERIFY(res.ruleSet.isEmpty());
        QVERIFY(res.ruleSet.matches(0x448, bytes({0x01, 0x02})));
    }
}

void TestCanQueryRule::parsePlainWildcardPatterns()
{
    // Wildcard subsequence: 00 00 ** 12
    {
        const ParseResult res = parseRules(QStringLiteral("00 00 ** 12"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules.size(), 1);
        const Rule &r = res.ruleSet.rules[0];
        QVERIFY(!r.hasCanId());
        QVERIFY(!r.negated);
        QCOMPARE(r.payloadPattern, (QVector<int>{0x00, 0x00, -1, 0x12}));

        QVERIFY(res.ruleSet.matches(0x100, bytes({0xAA, 0x00, 0x00, 0x77, 0x12, 0xBB})));
        QVERIFY(!res.ruleSet.matches(0x100, bytes({0x00, 0x00, 0x77, 0x13})));
    }

    // 0x-prefixed bytes with ?? wildcard: 0x12 ?? FF
    {
        const ParseResult res = parseRules(QStringLiteral("0x12 ?? FF"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules.size(), 1);
        QVERIFY(!res.ruleSet.rules[0].hasCanId());
        QCOMPARE(res.ruleSet.rules[0].payloadPattern, (QVector<int>{0x12, -1, 0xFF}));
        QVERIFY(res.ruleSet.matches(0x200, bytes({0x12, 0x34, 0xFF})));
    }

    // All wildcard aliases: *, **, ?, ??, X, XX, x, xx
    {
        const ParseResult res = parseRules(QStringLiteral("* ** ? ?? X XX x xx"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules[0].payloadPattern,
                 (QVector<int>{-1, -1, -1, -1, -1, -1, -1, -1}));
        QVERIFY(res.ruleSet.matches(0x123, bytes({1, 2, 3, 4, 5, 6, 7, 8})));
        QVERIFY(!res.ruleSet.matches(0x123, bytes({1, 2, 3, 4, 5, 6, 7})));
    }

    // Contiguous even-length hex splits into bytes: DEADBEEF
    {
        const ParseResult res = parseRules(QStringLiteral("DEADBEEF"));
        QVERIFY(res.ok);
        QVERIFY(!res.ruleSet.rules[0].hasCanId());
        QCOMPARE(res.ruleSet.rules[0].payloadPattern, (QVector<int>{0xDE, 0xAD, 0xBE, 0xEF}));
        QVERIFY(res.ruleSet.matches(0x123, bytes({0x00, 0xDE, 0xAD, 0xBE, 0xEF})));
    }

    // Plain 1-byte and 2-byte patterns (00, 00 FF, 00 D4 FF) must not be confused with CAN IDs
    {
        const ParseResult r1 = parseRules(QStringLiteral("00"));
        QVERIFY(r1.ok);
        QVERIFY(!r1.ruleSet.rules[0].hasCanId());
        QCOMPARE(r1.ruleSet.rules[0].payloadPattern, (QVector<int>{0x00}));

        const ParseResult r2 = parseRules(QStringLiteral("00 FF"));
        QVERIFY(r2.ok);
        QVERIFY(!r2.ruleSet.rules[0].hasCanId());
        QCOMPARE(r2.ruleSet.rules[0].payloadPattern, (QVector<int>{0x00, 0xFF}));

        const ParseResult r3 = parseRules(QStringLiteral("00 D4 FF"));
        QVERIFY(r3.ok);
        QVERIFY(!r3.ruleSet.rules[0].hasCanId());
        QCOMPARE(r3.ruleSet.rules[0].payloadPattern, (QVector<int>{0x00, 0xD4, 0xFF}));
    }
}

void TestCanQueryRule::parseOneIndexedByteBoundsAndZeroCanId()
{
    // D1 -> index 0, D4 -> index 3, d64 -> index 63, D* -> index -1
    {
        const ParseResult res = parseRules(QStringLiteral("0x448 D1:0A D4:00 d64:FF D*:55"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules.size(), 1);
        const Rule &r = res.ruleSet.rules[0];
        QVERIFY(r.hasCanId());
        QCOMPARE(*r.canId, 0x448u);
        QCOMPARE(r.clauses.size(), 4);

        QCOMPARE(r.clauses[0].kind, ClauseKind::StaticByte);
        QCOMPARE(r.clauses[0].byteIndex, 0);
        QCOMPARE(r.clauses[0].value, 0x0A);

        QCOMPARE(r.clauses[1].byteIndex, 3);
        QCOMPARE(r.clauses[1].value, 0x00);

        QCOMPARE(r.clauses[2].byteIndex, 63);
        QCOMPARE(r.clauses[2].value, 0xFF);

        QCOMPARE(r.clauses[3].byteIndex, -1);
        QCOMPARE(r.clauses[3].value, 0x55);

        QByteArray fdPayload(64, '\x00');
        fdPayload[0] = '\x0A';
        fdPayload[3] = '\x00';
        fdPayload[10] = '\x55';
        fdPayload[63] = static_cast<char>(0xFF);
        QVERIFY(res.ruleSet.matches(0x448, fdPayload));
        QVERIFY(!res.ruleSet.matches(0x449, fdPayload));
    }

    // D0 and D65 must be rejected with actionable error + position
    {
        const ParseResult r0 = parseRules(QStringLiteral("0x448 D0:00"));
        QVERIFY(!r0.ok);
        QVERIFY(!r0.error.message.isEmpty());
        QCOMPARE(r0.error.position, 6);

        const ParseResult r65 = parseRules(QStringLiteral("D65:FF"));
        QVERIFY(!r65.ok);
        QVERIFY(!r65.error.message.isEmpty());
        QCOMPARE(r65.error.position, 0);
    }

    // 0x000 must be accepted as a valid CAN ID (standalone, id:0x000, and with clauses)
    {
        const ParseResult standalone = parseRules(QStringLiteral("0x000"));
        QVERIFY(standalone.ok);
        QVERIFY(standalone.ruleSet.rules[0].hasCanId());
        QCOMPARE(*standalone.ruleSet.rules[0].canId, 0x000u);
        QVERIFY(standalone.ruleSet.matches(0x000, bytes({0x11})));
        QVERIFY(!standalone.ruleSet.matches(0x001, bytes({0x11})));

        const ParseResult explicitId = parseRules(QStringLiteral("id:0x000 D1:FF"));
        QVERIFY(explicitId.ok);
        QVERIFY(explicitId.ruleSet.rules[0].hasCanId());
        QCOMPARE(*explicitId.ruleSet.rules[0].canId, 0x000u);
        QCOMPARE(explicitId.ruleSet.rules[0].clauses[0].byteIndex, 0);
        QCOMPARE(explicitId.ruleSet.rules[0].clauses[0].value, 0xFF);

        const ParseResult scoped = parseRules(QStringLiteral("0x000 D4:00"));
        QVERIFY(scoped.ok);
        QVERIFY(scoped.ruleSet.rules[0].hasCanId());
        QCOMPARE(*scoped.ruleSet.rules[0].canId, 0x000u);
        QCOMPARE(scoped.ruleSet.rules[0].clauses[0].byteIndex, 3);
    }
}

void TestCanQueryRule::parseAllTransitionCombinations()
{
    const QByteArray prev = bytes({0x10, 0x20, 0x30, 0x40, 0x01});
    const QByteArray curr = bytes({0x10, 0x20, 0x30, 0x00, 0x01});
    const QByteArray sameZero = bytes({0x10, 0x20, 0x30, 0x00, 0x01});
    const QByteArray sameForty = bytes({0x10, 0x20, 0x30, 0x40, 0x01});

    // 1. Specific ID + specific Dn: 0x448 D4:40->00 (and bare hex ID 448 D4:40->00)
    {
        const ParseResult res = parseRules(QStringLiteral("0x448 D4:40->00"));
        QVERIFY(res.ok);
        const Rule &r = res.ruleSet.rules[0];
        QCOMPARE(*r.canId, 0x448u);
        QCOMPARE(r.clauses.size(), 1);
        QCOMPARE(r.clauses[0].kind, ClauseKind::ByteTransition);
        QCOMPARE(r.clauses[0].byteIndex, 3);
        QCOMPARE(r.clauses[0].fromValue, 0x40);
        QCOMPARE(r.clauses[0].toValue, 0x00);

        QVERIFY(res.ruleSet.matches(0x448, curr, &prev));
        QVERIFY(!res.ruleSet.matches(0x449, curr, &prev));
        QVERIFY(!res.ruleSet.matches(0x448, curr, nullptr));

        const ParseResult bare = parseRules(QStringLiteral("448 D4:40->00"));
        QVERIFY(bare.ok);
        QCOMPARE(*bare.ruleSet.rules[0].canId, 0x448u);
        QCOMPARE(bare.ruleSet.rules[0].clauses[0].byteIndex, 3);
    }

    // 2. All IDs + specific Dn: D4:*->00 (non-00 -> 00)
    {
        const ParseResult res = parseRules(QStringLiteral("D4:*->00"));
        QVERIFY(res.ok);
        const Rule &r = res.ruleSet.rules[0];
        QVERIFY(!r.hasCanId());
        QCOMPARE(r.clauses[0].byteIndex, 3);
        QCOMPARE(r.clauses[0].fromValue, -1);
        QCOMPARE(r.clauses[0].toValue, 0x00);

        QVERIFY(res.ruleSet.matches(0x111, curr, &prev));
        QVERIFY(!res.ruleSet.matches(0x111, curr, &sameZero)); // 00->00 is NOT a transition
    }

    // 3. Specific ID + any byte: 0x448 *->00
    {
        const ParseResult res = parseRules(QStringLiteral("0x448 *->00"));
        QVERIFY(res.ok);
        const Rule &r = res.ruleSet.rules[0];
        QCOMPARE(*r.canId, 0x448u);
        QCOMPARE(r.clauses[0].byteIndex, -1);
        QCOMPARE(r.clauses[0].fromValue, -1);
        QCOMPARE(r.clauses[0].toValue, 0x00);

        QVERIFY(res.ruleSet.matches(0x448, curr, &prev));
        QVERIFY(!res.ruleSet.matches(0x448, curr, &sameZero));
        QVERIFY(!res.ruleSet.matches(0x449, curr, &prev));
    }

    // 4. All IDs + any byte: *->00, *->FF
    {
        const ParseResult res = parseRules(QStringLiteral("*->00, *->FF"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules.size(), 2);
        QVERIFY(!res.ruleSet.rules[0].hasCanId());
        QCOMPARE(res.ruleSet.rules[0].clauses[0].byteIndex, -1);
        QCOMPARE(res.ruleSet.rules[0].clauses[0].toValue, 0x00);
        QCOMPARE(res.ruleSet.rules[1].clauses[0].toValue, 0xFF);

        const QByteArray toFF = bytes({0x10, 0xFF, 0x30, 0x40, 0x01});
        QVERIFY(res.ruleSet.matches(0x222, curr, &prev));
        QVERIFY(res.ruleSet.matches(0x333, toFF, &prev));
        QVERIFY(!res.ruleSet.matches(0x333, prev, &prev));
    }

    // 5. From fixed to wildcard: 0x448 D4:40->* (0x40 -> non-0x40)
    {
        const ParseResult res = parseRules(QStringLiteral("0x448 D4:40->*"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules[0].clauses[0].fromValue, 0x40);
        QCOMPARE(res.ruleSet.rules[0].clauses[0].toValue, -1);

        QVERIFY(res.ruleSet.matches(0x448, curr, &prev));
        QVERIFY(!res.ruleSet.matches(0x448, sameForty, &prev)); // 40->40 is NOT a transition
    }
}

void TestCanQueryRule::parseMultiClauseAnd()
{
    const ParseResult res = parseRules(QStringLiteral("0x448 D4:40->00 D5:01"));
    QVERIFY(res.ok);
    QCOMPARE(res.ruleSet.rules.size(), 1);
    const Rule &r = res.ruleSet.rules[0];
    QCOMPARE(*r.canId, 0x448u);
    QCOMPARE(r.clauses.size(), 2);

    const QByteArray prev = bytes({0x00, 0x00, 0x00, 0x40, 0x00});
    const QByteArray matchBoth = bytes({0x00, 0x00, 0x00, 0x00, 0x01});
    const QByteArray wrongD5 = bytes({0x00, 0x00, 0x00, 0x00, 0x02});
    const QByteArray wrongD4 = bytes({0x00, 0x00, 0x00, 0x40, 0x01});

    QVERIFY(res.ruleSet.matches(0x448, matchBoth, &prev));
    QVERIFY(!res.ruleSet.matches(0x448, wrongD5, &prev));
    QVERIFY(!res.ruleSet.matches(0x448, wrongD4, &prev));
    QVERIFY(!res.ruleSet.matches(0x449, matchBoth, &prev));
}

void TestCanQueryRule::parseMultiRuleSeparators()
{
    const ParseResult res = parseRules(
        QStringLiteral("0x100 D1:AA, 0x200 D2:BB;\n\n0x300 D3:CC\r\n"));
    QVERIFY(res.ok);
    QCOMPARE(res.ruleSet.rules.size(), 3);
    QCOMPARE(*res.ruleSet.rules[0].canId, 0x100u);
    QCOMPARE(*res.ruleSet.rules[1].canId, 0x200u);
    QCOMPARE(*res.ruleSet.rules[2].canId, 0x300u);

    QVERIFY(res.ruleSet.matches(0x100, bytes({0xAA, 0x00, 0x00})));
    QVERIFY(res.ruleSet.matches(0x200, bytes({0x00, 0xBB, 0x00})));
    QVERIFY(res.ruleSet.matches(0x300, bytes({0x00, 0x00, 0xCC})));
    QVERIFY(!res.ruleSet.matches(0x400, bytes({0xAA, 0xBB, 0xCC})));
}

void TestCanQueryRule::parseNegationForms()
{
    // Leading '!' on single rule
    {
        const ParseResult res = parseRules(QStringLiteral("!0x448"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules.size(), 1);
        QVERIFY(res.ruleSet.rules[0].negated);
        QVERIFY(!res.ruleSet.matches(0x448, bytes({0x00})));
        QVERIFY(res.ruleSet.matches(0x449, bytes({0x00})));
    }

    // Leading '-' on single rule
    {
        const ParseResult res = parseRules(QStringLiteral("-0x448 D4:00"));
        QVERIFY(res.ok);
        QVERIFY(res.ruleSet.rules[0].negated);
        QVERIFY(!res.ruleSet.matches(0x448, bytes({0x01, 0x02, 0x03, 0x00})));
        QVERIFY(res.ruleSet.matches(0x448, bytes({0x01, 0x02, 0x03, 0x01})));
    }

    // Mixed include + per-rule exclude (matches MainWindow placeholder syntax)
    {
        const ParseResult res = parseRules(QStringLiteral("00 00 ** 12, !FF"));
        QVERIFY(res.ok);
        QCOMPARE(res.ruleSet.rules.size(), 2);
        QVERIFY(!res.ruleSet.rules[0].negated);
        QVERIFY(res.ruleSet.rules[1].negated);
        QVERIFY(res.ruleSet.matches(0x100, bytes({0x00, 0x00, 0x55, 0x12})));
        QVERIFY(!res.ruleSet.matches(0x100, bytes({0x00, 0x00, 0xFF, 0x12})));
        QVERIFY(!res.ruleSet.matches(0x100, bytes({0x11, 0x22, 0x33, 0x44})));
    }

    // Multiple excluded rules
    {
        const ParseResult res = parseRules(QStringLiteral("!0x448, !0x123"));
        QVERIFY(res.ok);
        QVERIFY(!res.ruleSet.matches(0x448, bytes({0x00})));
        QVERIFY(!res.ruleSet.matches(0x123, bytes({0x00})));
        QVERIFY(res.ruleSet.matches(0x200, bytes({0x00})));
    }

    // Whole-query wrapped negation: !(0x448, 0x123)
    {
        const ParseResult res = parseRules(QStringLiteral("!(0x448, 0x123)"));
        QVERIFY(res.ok);
        QVERIFY(res.ruleSet.queryNegated);
        QVERIFY(!res.ruleSet.matches(0x448, bytes({0x00})));
        QVERIFY(!res.ruleSet.matches(0x123, bytes({0x00})));
        QVERIFY(res.ruleSet.matches(0x200, bytes({0x00})));
    }
}

void TestCanQueryRule::rejectMalformedSyntax()
{
    const QStringList invalidInputs = {
        QStringLiteral("D0:00"),
        QStringLiteral("D65:00"),
        QStringLiteral("D4:"),
        QStringLiteral("D4:GG"),
        QStringLiteral("D4:0x1FF"),
        QStringLiteral("D4:*"),
        QStringLiteral("40->"),
        QStringLiteral("->00"),
        QStringLiteral("40->00->01"),
        QStringLiteral("id:"),
        QStringLiteral("id:0x20000000"),
        QStringLiteral("0x"),
        QStringLiteral("0x12G"),
        QStringLiteral("448"),
        QStringLiteral("!"),
        QStringLiteral("0x448, !"),
        QStringLiteral("0x448,"),
        QStringLiteral(", 0x448"),
        QStringLiteral("00 FF D4:00"),
        QStringLiteral("D*"),
        QStringLiteral("D*->00"),
        QStringLiteral("0x448 @ D4:00")
    };

    for (const QString &input : invalidInputs) {
        const ParseResult res = parseRules(input);
        QVERIFY2(!res.ok, qPrintable(QStringLiteral("Expected failure for: %1").arg(input)));
        QVERIFY2(!res.error.message.isEmpty(),
                 qPrintable(QStringLiteral("Expected error message for: %1").arg(input)));
        QVERIFY2(res.error.position >= 0,
                 qPrintable(QStringLiteral("Expected valid error position for: %1").arg(input)));
    }
}
