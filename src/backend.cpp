#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

Backend::Backend(const QString &notesFile, QObject *parent)
    : QObject(parent),
      // StateLocation already ends in the app's name (~/.local/state/jot).
      m_notesFile(notesFile.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::StateLocation) + "/notes.txt"
                                      : notesFile) {
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::saveNow);
    load();
}

// A note that can't be opened is reported instead of being silently replaced.
void Backend::load() {
    QFile file(m_notesFile);
    if (file.exists() && !file.open(QIODevice::ReadOnly)) {
        setError("read");
        return;
    }
    if (!file.isOpen())
        return;
    m_noteText = QString::fromUtf8(file.readAll());
    emit noteTextChanged();
}

void Backend::setNoteText(const QString &text) {
    if (text == m_noteText)
        return;
    m_noteText = text;
    emit noteTextChanged();
    if (m_saved) {
        m_saved = false;
        emit savedChanged();
    }
    m_saveTimer.start();
}

// QSaveFile writes a temporary file beside the note and only replaces the
// original once the whole note is there, so a failed write can't truncate it.
void Backend::saveNow() {
    m_saveTimer.stop();
    if (m_saved)
        return;
    const QString directory = QFileInfo(m_notesFile).absolutePath();
    if (!QDir().mkpath(directory)) {
        setError("write");
        return;
    }
    QSaveFile file(m_notesFile);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        setError("write");
        return;
    }
    file.write(m_noteText.toUtf8());
    if (!file.commit()) {
        setError("write");
        return;
    }
    m_saved = true;
    emit savedChanged();
    setError({});
}

void Backend::setError(const QString &error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}
