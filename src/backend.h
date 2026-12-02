#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

class FilePicker;
class QJsonObject;

// The scratchpad's notes. Each one loads on start, saves itself a moment after
// the last keystroke, and can live inside the app or in a text file the user
// opened or saved.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList notes READ notes NOTIFY notesChanged)
    Q_PROPERTY(int currentNote READ currentNote NOTIFY currentNoteChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentTitleChanged)
    Q_PROPERTY(QString currentText READ currentText NOTIFY currentTextChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentPathChanged)
    Q_PROPERTY(bool saved READ saved NOTIFY savedChanged)
    // A stable key ("read", "write", "picker" or empty) that QML translates.
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY errorChanged)

public:
    explicit Backend(FilePicker *picker = nullptr, const QString &storeFile = {}, QObject *parent = nullptr);

    QVariantList notes() const;
    int currentNote() const { return m_current; }
    QString currentTitle() const;
    QString currentText() const;
    QString currentPath() const;
    bool saved() const { return m_saved; }
    QString error() const { return m_error; }
    QString errorDetail() const { return m_errorDetail; }

    Q_INVOKABLE void setCurrentNote(int index);
    Q_INVOKABLE void addNote();
    Q_INVOKABLE void closeNote(int index);
    Q_INVOKABLE void setCurrentTitle(const QString &title);
    Q_INVOKABLE void setCurrentText(const QString &text);
    Q_INVOKABLE void openFile();
    Q_INVOKABLE void saveFileAs();
    Q_INVOKABLE void saveNow();

signals:
    void notesChanged();
    void currentNoteChanged();
    void currentTitleChanged();
    void currentTextChanged();
    void currentPathChanged();
    void savedChanged();
    void errorChanged();

private:
    struct Note {
        int id = 0;
        QString title;
        QString text;
        QString path;
        // The text last written to path, so an untouched file isn't rewritten.
        QString fileText;
    };

    void load();
    void loadStore(const QJsonObject &root);
    void startEmpty();
    void importLegacyNote();
    QString legacyStoreFile() const;
    void openFileAt(const QUrl &url);
    void saveFileAt(const QUrl &url);
    QString suggestedFilePath() const;
    void markDirty();
    void scheduleSave();
    bool saveStore();
    bool writeFile(Note &note);
    void setError(const QString &error, const QString &detail = {});
    void notifyCurrent();
    void notifyAll();
    Note *noteAt(int index);
    const Note *noteAt(int index) const;

    FilePicker *m_picker = nullptr;
    QList<Note> m_notes;
    int m_current = 0;
    int m_nextId = 1;
    QString m_storeFile;
    QTimer m_saveTimer;
    bool m_saved = true;
    QString m_error;
    QString m_errorDetail;
};
