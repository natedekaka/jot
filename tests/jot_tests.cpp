#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

#include "backend.h"
#include "filepicker.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readJson(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

// A picker that answers at once with the URL a test gives it, instead of
// going through the desktop portal.
class FakePicker : public FilePicker {
    Q_OBJECT

public:
    explicit FakePicker(QObject *parent = nullptr) : FilePicker(parent) {}

    void openText() override { emit openSelected(openUrl); }
    void saveText(const QUrl &) override { emit saveSelected(saveUrl); }

    QUrl openUrl;
    QUrl saveUrl;
};

class JotTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void oldSingleNoteIsImported() {
        QTemporaryDir dir;
        const QString legacy = dir.filePath("notes.txt");
        QVERIFY(write(legacy, "First line\nSecond line\n"));

        Backend backend(nullptr, dir.filePath("notes.json"));
        QCOMPARE(backend.notes().size(), 1);
        QCOMPARE(backend.currentText(), QString("First line\nSecond line\n"));
        QCOMPARE(backend.currentTitle(), QString());
        QCOMPARE(backend.currentPath(), legacy);
        QVERIFY(backend.saved());
        QCOMPARE(backend.error(), QString());
    }

    void noteSavesAfterTheLastKeystroke() {
        QTemporaryDir dir;
        // The folder doesn't exist yet: saving creates it.
        const QString store = dir.filePath("state/jot/notes.json");
        Backend backend(nullptr, store);
        QVERIFY(backend.saved());

        backend.setCurrentText("A quick thought");
        QVERIFY(!backend.saved());
        QCOMPARE(backend.error(), QString());

        // Debounced: the store appears once typing pauses.
        QTRY_VERIFY(backend.saved());
        const QJsonArray notes = readJson(store).value("notes").toArray();
        QCOMPARE(notes.size(), 1);
        QCOMPARE(notes.first().toObject().value("text").toString(), QString("A quick thought"));
        QCOMPARE(backend.error(), QString());
    }

    void settingTheSameNoteChangesNothing() {
        QTemporaryDir dir;
        Backend backend(nullptr, dir.filePath("notes.json"));

        QSignalSpy saved(&backend, &Backend::savedChanged);
        backend.setCurrentText(backend.currentText());
        QCOMPARE(saved.count(), 0);
        QVERIFY(backend.saved());
    }

    void anUnreadableStoreIsReported() {
        QTemporaryDir dir;
        // A directory where the store should be can't be opened as a file.
        QVERIFY(QDir(dir.path()).mkpath("notes.json"));
        Backend backend(nullptr, dir.filePath("notes.json"));
        QCOMPARE(backend.error(), QString("read"));
        QCOMPARE(backend.errorDetail(), dir.filePath("notes.json"));
        QVERIFY(backend.currentText().isEmpty());
    }

    void anUnwritableFolderIsReported() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("readonly");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
        Backend backend(nullptr, folder + "/notes.json");

        backend.setCurrentText("Can't land");
        backend.saveNow();
        QCOMPARE(backend.error(), QString("write"));
        QVERIFY(!backend.saved());
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    void manyNotesAreKeptAcrossRestarts() {
        QTemporaryDir dir;
        const QString store = dir.filePath("notes.json");
        {
            Backend backend(nullptr, store);
            backend.setCurrentTitle("Ideas");
            backend.setCurrentText("First");
            backend.addNote();
            backend.setCurrentTitle("Later");
            backend.setCurrentText("Second");
            backend.saveNow();
            QCOMPARE(backend.notes().size(), 2);
        }

        Backend backend(nullptr, store);
        QCOMPARE(backend.notes().size(), 2);
        QCOMPARE(backend.currentNote(), 1);
        QCOMPARE(backend.currentTitle(), QString("Later"));
        QCOMPARE(backend.currentText(), QString("Second"));
        QVERIFY(backend.saved());

        backend.setCurrentNote(0);
        QCOMPARE(backend.currentTitle(), QString("Ideas"));
        QCOMPARE(backend.currentText(), QString("First"));
    }

    void openingATextFileAddsANote() {
        QTemporaryDir dir;
        const QString store = dir.filePath("notes.json");
        const QString textFile = dir.filePath("shopping.txt");
        QVERIFY(write(textFile, "Milk\nEggs\n"));

        FakePicker picker;
        Backend backend(&picker, store);
        picker.openUrl = QUrl::fromLocalFile(textFile);
        backend.openFile();

        QCOMPARE(backend.notes().size(), 2);
        QCOMPARE(backend.currentTitle(), QString("shopping"));
        QCOMPARE(backend.currentText(), QString("Milk\nEggs\n"));
        QCOMPARE(backend.currentPath(), textFile);
        QTRY_VERIFY(backend.saved());

        // The note keeps working in the file it came from.
        backend.setCurrentText("Milk\nEggs\nButter\n");
        QTRY_VERIFY(backend.saved());
        QFile file(textFile);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()), QString("Milk\nEggs\nButter\n"));
    }

    void openingTheSameFileTwiceShowsTheSameNote() {
        QTemporaryDir dir;
        const QString textFile = dir.filePath("shopping.txt");
        QVERIFY(write(textFile, "Milk\n"));

        FakePicker picker;
        Backend backend(&picker, dir.filePath("notes.json"));
        picker.openUrl = QUrl::fromLocalFile(textFile);
        backend.openFile();
        QCOMPARE(backend.notes().size(), 2);

        backend.setCurrentNote(0);
        backend.openFile();
        QCOMPARE(backend.notes().size(), 2);
        QCOMPARE(backend.currentNote(), 1);
        QCOMPARE(backend.currentPath(), textFile);
    }

    void anUnreadableTextFileIsReported() {
        QTemporaryDir dir;
        const QString textFile = dir.filePath("not-a-file.txt");
        QVERIFY(QDir(dir.path()).mkpath("not-a-file.txt"));

        FakePicker picker;
        Backend backend(&picker, dir.filePath("notes.json"));
        picker.openUrl = QUrl::fromLocalFile(textFile);
        backend.openFile();

        QCOMPARE(backend.error(), QString("read"));
        QCOMPARE(backend.errorDetail(), textFile);
        QCOMPARE(backend.notes().size(), 1);
    }

    void savingAsWritesTheTextAndRemembersTheFile() {
        QTemporaryDir dir;
        const QString store = dir.filePath("notes.json");
        const QString saved = dir.filePath("plan.txt");

        FakePicker picker;
        Backend backend(&picker, store);
        backend.setCurrentTitle("Plan");
        backend.setCurrentText("One\n");
        picker.saveUrl = QUrl::fromLocalFile(saved);
        backend.saveFileAs();

        QFile file(saved);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()), QString("One\n"));
        QCOMPARE(backend.currentPath(), saved);
        QCOMPARE(backend.currentTitle(), QString("Plan"));
        QTRY_VERIFY(backend.saved());

        Backend reopened(nullptr, store);
        QCOMPARE(reopened.currentTitle(), QString("Plan"));
        QCOMPARE(reopened.currentText(), QString("One\n"));
        QCOMPARE(reopened.currentPath(), saved);
    }

    void savingAsReportsAnUnwritableFile() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("readonly");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));

        FakePicker picker;
        Backend backend(&picker, dir.filePath("notes.json"));
        backend.setCurrentText("Can't land");
        picker.saveUrl = QUrl::fromLocalFile(folder + "/note.txt");
        backend.saveFileAs();

        QCOMPARE(backend.error(), QString("write"));
        QVERIFY(!backend.saved());
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    void closingANoteKeepsTheOthers() {
        QTemporaryDir dir;
        Backend backend(nullptr, dir.filePath("notes.json"));
        backend.setCurrentTitle("First");
        backend.setCurrentText("One");
        backend.addNote();
        backend.setCurrentTitle("Second");
        backend.setCurrentText("Two");

        backend.closeNote(0);
        QCOMPARE(backend.notes().size(), 1);
        QCOMPARE(backend.currentTitle(), QString("Second"));
        QCOMPARE(backend.currentText(), QString("Two"));

        // Closing the last note leaves a fresh blank one, never an empty window.
        backend.closeNote(0);
        QCOMPARE(backend.notes().size(), 1);
        QVERIFY(backend.currentTitle().isEmpty());
        QVERIFY(backend.currentText().isEmpty());
    }

    void aNoteThatCannotBeSavedIsNotClosed() {
        QTemporaryDir dir;
        const QString folder = dir.filePath("readonly");
        QVERIFY(QDir().mkpath(folder));
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner));
        Backend backend(nullptr, folder + "/notes.json");
        backend.setCurrentText("Unsaved but still here");

        backend.closeNote(0);
        QCOMPARE(backend.notes().size(), 1);
        QCOMPARE(backend.currentText(), QString("Unsaved but still here"));
        QCOMPARE(backend.error(), QString("write"));
        QVERIFY(QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
        QCOMPARE(theme.textSize(), 12);
    }

    void themeFollowsTheTextSize() {
        QTemporaryDir dir;
        const QString shell = dir.filePath("shell.toml");
        QVERIFY(write(shell, "[font]\nbase-size = 18 # larger type\n"));
        Theme theme(dir.path(), nullptr, {}, {}, shell);
        QCOMPARE(theme.textSize(), 18);

        QVERIFY(write(shell, "[font]\nbase-size = 14\n"));
        QTRY_COMPARE(theme.textSize(), 14);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readJson(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readJson(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readJson(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language, theme, store, and files, so the test never depends
        // on the desktop's or the user's own.
        QTemporaryDir dir;
        const QString store = dir.filePath("notes.json");
        QVERIFY(write(store, R"({"version":1,"current":1,"notes":[{"id":1,"title":"Trip plan",
            "text":"A saved thought\n","path":"","fileText":"A saved thought\n"}]})"));
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakePicker picker;
        Backend backend(&picker, store);

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // The note and its title are on screen, with the cursor at the end and
        // the keyboard in the editor.
        auto *editor = item(window->contentItem(), "editor");
        auto *titleField = item(window->contentItem(), "titleField");
        auto *tabs = item(window->contentItem(), "tabs");
        QVERIFY(editor);
        QVERIFY(titleField);
        QVERIFY(tabs);
        QCOMPARE(editor->property("text").toString(), QString("A saved thought\n"));
        QCOMPARE(titleField->property("text").toString(), QString("Trip plan"));
        QCOMPARE(tabs->property("count").toInt(), 1);
        QTRY_VERIFY(editor->hasActiveFocus());

        // Typing goes into the note, which saves itself after a pause and says so.
        for (const char *letter = "Hello"; *letter; ++letter)
            QTest::keyClick(window, *letter);
        QTRY_COMPARE(backend.currentText(), QString("A saved thought\nHello"));
        QTRY_VERIFY(backend.saved());
        auto *status = item(window->contentItem(), "status");
        QVERIFY(status);
        QTRY_COMPARE(status->property("text").toString(), QString("Saved"));

        // The title is editable too.
        titleField->forceActiveFocus();
        QTRY_VERIFY(titleField->hasActiveFocus());
        titleField->setProperty("cursorPosition", 9);
        for (const char *letter = "Ideas"; *letter; ++letter)
            QTest::keyClick(window, *letter);
        QTRY_COMPARE(backend.currentTitle(), QString("Trip planIdeas"));

        // Ctrl+N makes another note and puts the keyboard back in the editor.
        QTest::keyClick(window, Qt::Key_N, Qt::ControlModifier);
        QTRY_COMPARE(backend.notes().size(), 2);
        QCOMPARE(backend.currentNote(), 1);
        QTRY_COMPARE(editor->property("text").toString(), QString());
        QTRY_VERIFY(editor->hasActiveFocus());
        QCOMPARE(tabs->property("count").toInt(), 2);

        // Ctrl+Tab moves to the next note, wrapping around.
        QTest::keyClick(window, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(backend.currentNote(), 0);
        QTRY_COMPARE(editor->property("text").toString(), QString("A saved thought\nHello"));

        // Ctrl+O opens a text file as its own note, and Ctrl+Shift+S writes it
        // somewhere else.
        const QString opened = dir.filePath("opened.txt");
        QVERIFY(write(opened, "From disk\n"));
        picker.openUrl = QUrl::fromLocalFile(opened);
        QTest::keyClick(window, Qt::Key_O, Qt::ControlModifier);
        QTRY_COMPARE(backend.currentText(), QString("From disk\n"));
        QCOMPARE(backend.currentTitle(), QString("opened"));
        QCOMPARE(backend.notes().size(), 3);

        const QString saved = dir.filePath("saved.txt");
        picker.saveUrl = QUrl::fromLocalFile(saved);
        QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(backend.saved());
        QFile file(saved);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()), QString("From disk\n"));
        QCOMPARE(backend.currentPath(), saved);

        // Ctrl+W asks before removing a note, and Escape keeps it.
        auto *closeDialog = window->findChild<QObject *>("closeNoteDialog");
        QVERIFY(closeDialog);
        QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier);
        QTRY_VERIFY(closeDialog->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!closeDialog->property("visible").toBool());
        QCOMPARE(backend.notes().size(), 3);

        // F1 shows the shortcuts, and Escape closes them.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(JotTests)
#include "jot_tests.moc"
