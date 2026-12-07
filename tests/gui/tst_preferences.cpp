// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/appsetup.h"
#include "app/language.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTest>

#include <array>

Q_DECLARE_METATYPE(Language)

class TestPreferences : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void defaultLanguageFollowsSystemLocale_data();
    void defaultLanguageFollowsSystemLocale();
    void languageCodesAndNames();
    void installsTranslationForEachLanguage();
    void translatesQtOwnTexts();
};

void TestPreferences::initTestCase()
{
    setupApplication(*qApp);
}

void TestPreferences::init()
{
    installLanguage(Language::English);
}

void TestPreferences::defaultLanguageFollowsSystemLocale_data()
{
    QTest::addColumn<QLocale>("locale");
    QTest::addColumn<Language>("expected");
    QTest::newRow("ru_RU") << QLocale(QStringLiteral("ru_RU")) << Language::Russian;
    QTest::newRow("ru_KZ") << QLocale(QStringLiteral("ru_KZ")) << Language::Russian;
    QTest::newRow("kk_KZ") << QLocale(QStringLiteral("kk_KZ")) << Language::Kazakh;
    QTest::newRow("en_US") << QLocale(QStringLiteral("en_US")) << Language::Russian;
    QTest::newRow("de_DE") << QLocale(QStringLiteral("de_DE")) << Language::Russian;
    QTest::newRow("C") << QLocale::c() << Language::Russian;
}

void TestPreferences::defaultLanguageFollowsSystemLocale()
{
    QFETCH(QLocale, locale);
    QFETCH(Language, expected);
    QCOMPARE(defaultLanguage(locale), expected);
}

void TestPreferences::languageCodesAndNames()
{
    QCOMPARE(kAllLanguages, (std::array{ Language::Russian, Language::Kazakh, Language::English }));
    QCOMPARE(languageCode(Language::Russian), QStringLiteral("ru"));
    QCOMPARE(languageCode(Language::Kazakh), QStringLiteral("kk"));
    QCOMPARE(languageCode(Language::English), QStringLiteral("en"));
    QCOMPARE(nativeLanguageName(Language::Russian), QStringLiteral("Русский"));
    QCOMPARE(nativeLanguageName(Language::Kazakh), QStringLiteral("Қазақша"));
    QCOMPARE(nativeLanguageName(Language::English), QStringLiteral("English"));
    for (Language language : kAllLanguages)
        QCOMPARE(languageFromCode(languageCode(language)), language);
    QVERIFY(!languageFromCode(u"de"));
    QVERIFY(!languageFromCode(u"RU"));
    QVERIFY(!languageFromCode(u""));
}

void TestPreferences::installsTranslationForEachLanguage()
{
    installLanguage(Language::Kazakh);
    QCOMPARE(currentLanguage(), Language::Kazakh);
    QCOMPARE(QCoreApplication::translate("MainWindow", "Components"),
             QStringLiteral("Компоненттер"));
    installLanguage(Language::Russian);
    QCOMPARE(currentLanguage(), Language::Russian);
    QCOMPARE(QCoreApplication::translate("MainWindow", "Components"), QStringLiteral("Компоненты"));
    installLanguage(Language::English);
    QCOMPARE(currentLanguage(), Language::English);
    QCOMPARE(QCoreApplication::translate("MainWindow", "Components"), QStringLiteral("Components"));
}

void TestPreferences::translatesQtOwnTexts()
{
    installLanguage(Language::Russian);
    QCOMPARE(QCoreApplication::translate("QPlatformTheme", "Cancel"), QStringLiteral("Отмена"));
    installLanguage(Language::Kazakh);
    QCOMPARE(QCoreApplication::translate("QPlatformTheme", "Cancel"), QStringLiteral("Бас тарту"));
}

QTEST_MAIN(TestPreferences)
#include "tst_preferences.moc"
