#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

// The scratchpad's one note. It loads on start and writes itself back
// atomically a moment after the last keystroke, so nothing is lost on a quit.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString noteText READ noteText NOTIFY noteTextChanged)
    Q_PROPERTY(bool saved READ saved NOTIFY savedChanged)
    // A stable key ("read", "write" or empty) that QML translates where shown.
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit Backend(const QString &notesFile = {}, QObject *parent = nullptr);

    QString noteText() const { return m_noteText; }
    bool saved() const { return m_saved; }
    QString error() const { return m_error; }

    Q_INVOKABLE void setNoteText(const QString &text);
    Q_INVOKABLE void saveNow();

signals:
    void noteTextChanged();
    void savedChanged();
    void errorChanged();

private:
    void load();
    void setError(const QString &error);

    QString m_notesFile;
    QString m_noteText;
    QString m_error;
    bool m_saved = true;
    QTimer m_saveTimer;
};
