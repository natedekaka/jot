#include "backend.h"

#include "filepicker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVariantMap>

namespace {

// Writes beside the target and renames it into place, so a failed save cannot
// truncate the note that is already there.
bool atomicWrite(const QString &path, const QByteArray &contents) {
    const QString directory = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(directory))
        return false;

    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(contents) != contents.size())
        return false;
    return file.commit();
}

QString fileTitle(const QString &path) {
    return QFileInfo(path).completeBaseName();
}

} // namespace

Backend::Backend(FilePicker *picker, const QString &storeFile, QObject *parent)
    : QObject(parent),
      m_picker(picker),
      // StateLocation already ends in the app's name (~/.local/state/jot).
      m_storeFile(storeFile.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::StateLocation) + "/notes.json"
                                      : storeFile) {
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::saveNow);

    if (m_picker) {
        connect(m_picker, &FilePicker::openSelected, this, &Backend::openFileAt);
        connect(m_picker, &FilePicker::saveSelected, this, &Backend::saveFileAt);
        connect(m_picker, &FilePicker::failed, this, [this](const QString &message) { setError("picker", message); });
    }

    load();
}

QVariantList Backend::notes() const {
    QVariantList list;
    for (const Note &note : m_notes) {
        QVariantMap item;
        item.insert("id", note.id);
        item.insert("title", note.title);
        item.insert("path", note.path);
        list.append(item);
    }
    return list;
}

QString Backend::currentTitle() const {
    const Note *note = noteAt(m_current);
    return note ? note->title : QString();
}

QString Backend::currentText() const {
    const Note *note = noteAt(m_current);
    return note ? note->text : QString();
}

QString Backend::currentPath() const {
    const Note *note = noteAt(m_current);
    return note ? note->path : QString();
}

// A note that can't be opened is reported instead of being silently replaced.
void Backend::load() {
    QFile file(m_storeFile);
    if (file.exists() && !file.open(QIODevice::ReadOnly)) {
        setError("read", m_storeFile);
        startEmpty();
        return;
    }
    if (file.isOpen()) {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            setError("read", m_storeFile);
            startEmpty();
            return;
        }
        loadStore(document.object());
        return;
    }

    // Before Jot had several notes it kept one note in notes.txt. Bring that
    // note along, still tied to its file, so upgrading keeps the text.
    if (QFile::exists(legacyStoreFile())) {
        importLegacyNote();
        return;
    }

    startEmpty();
}

void Backend::loadStore(const QJsonObject &root) {
    const QJsonArray saved = root.value(QStringLiteral("notes")).toArray();
    for (const QJsonValue &value : saved) {
        const QJsonObject object = value.toObject();
        Note note;
        note.id = object.value(QStringLiteral("id")).toInt(m_nextId);
        note.title = object.value(QStringLiteral("title")).toString();
        note.text = object.value(QStringLiteral("text")).toString();
        note.path = object.value(QStringLiteral("path")).toString();
        note.fileText = object.value(QStringLiteral("fileText")).toString(note.text);
        m_nextId = qMax(m_nextId, note.id + 1);
        m_notes.append(note);
    }

    if (m_notes.isEmpty()) {
        startEmpty();
        return;
    }

    const int wanted = root.value(QStringLiteral("current")).toInt();
    m_current = 0;
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes[i].id == wanted) {
            m_current = i;
            break;
        }
    }
    notifyAll();
}

void Backend::startEmpty() {
    Note note;
    note.id = m_nextId++;
    m_notes = {note};
    m_current = 0;
    notifyAll();
}

void Backend::importLegacyNote() {
    const QString path = legacyStoreFile();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError("read", path);
        startEmpty();
        return;
    }

    Note note;
    note.id = m_nextId++;
    note.text = QString::fromUtf8(file.readAll());
    note.path = path;
    note.fileText = note.text;
    m_notes = {note};
    m_current = 0;
    notifyAll();
}

QString Backend::legacyStoreFile() const {
    return QFileInfo(m_storeFile).absolutePath() + "/notes.txt";
}

void Backend::setCurrentNote(int index) {
    if (index == m_current || !noteAt(index))
        return;

    // Finish the note being left behind before showing another one.
    saveNow();
    m_current = index;
    notifyCurrent();
}

void Backend::addNote() {
    saveNow();

    Note note;
    note.id = m_nextId++;
    m_notes.append(note);
    m_current = m_notes.size() - 1;
    notifyAll();
    markDirty();
}

void Backend::closeNote(int index) {
    if (!noteAt(index))
        return;

    // Never drop a note that could not first be written out.
    saveNow();
    if (!m_saved)
        return;
    m_notes.removeAt(index);
    if (m_notes.isEmpty()) {
        Note note;
        note.id = m_nextId++;
        m_notes.append(note);
    }
    m_current = qBound(0, m_current >= index ? m_current - 1 : m_current, m_notes.size() - 1);
    notifyAll();
    markDirty();
}

void Backend::setCurrentTitle(const QString &title) {
    Note *note = noteAt(m_current);
    if (!note || note->title == title)
        return;

    note->title = title;
    emit currentTitleChanged();
    emit notesChanged();
    markDirty();
}

void Backend::setCurrentText(const QString &text) {
    Note *note = noteAt(m_current);
    if (!note || note->text == text)
        return;

    note->text = text;
    emit currentTextChanged();
    markDirty();
}

void Backend::openFile() {
    if (!m_picker) {
        setError("picker", tr("The file picker is not available."));
        return;
    }
    m_picker->openText();
}

void Backend::saveFileAs() {
    if (!m_picker) {
        setError("picker", tr("The file picker is not available."));
        return;
    }
    m_picker->saveText(QUrl::fromLocalFile(suggestedFilePath()));
}

QString Backend::suggestedFilePath() const {
    const Note *note = noteAt(m_current);
    QString name = note ? note->title.trimmed() : QString();
    if (name.isEmpty())
        name = QStringLiteral("note");
    // Keep the suggested name one file name, not a path of the user's making.
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    name.replace(QLatin1Char('\\'), QLatin1Char('-'));

    QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (folder.isEmpty() || !QDir(folder).exists())
        folder = QDir::homePath();
    return folder + "/" + name + ".txt";
}

void Backend::openFileAt(const QUrl &url) {
    const QString path = url.toLocalFile();
    if (path.isEmpty()) {
        setError("read", url.toString());
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError("read", path);
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());

    // Opening the same file twice should show the note already in Jot, not a
    // second copy whose edits could overwrite the first.
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes[i].path == path) {
            m_current = i;
            setError({});
            notifyCurrent();
            return;
        }
    }

    saveNow();
    Note note;
    note.id = m_nextId++;
    note.title = fileTitle(path);
    note.text = text;
    note.path = path;
    note.fileText = text;
    m_notes.append(note);
    m_current = m_notes.size() - 1;
    setError({});
    notifyAll();
    markDirty();
}

void Backend::saveFileAt(const QUrl &url) {
    const QString path = url.toLocalFile();
    Note *note = noteAt(m_current);
    if (!note)
        return;
    if (path.isEmpty() || !atomicWrite(path, note->text.toUtf8())) {
        setError("write", path);
        return;
    }

    note->path = path;
    note->fileText = note->text;
    if (note->title.isEmpty())
        note->title = fileTitle(path);
    setError({});
    emit currentPathChanged();
    emit currentTitleChanged();
    emit notesChanged();
    markDirty();
}

void Backend::saveNow() {
    m_saveTimer.stop();
    if (m_saved)
        return;

    for (Note &note : m_notes) {
        if (!note.path.isEmpty() && note.text != note.fileText) {
            if (!writeFile(note)) {
                setError("write", note.path);
                return;
            }
        }
    }

    if (!saveStore()) {
        setError("write", m_storeFile);
        return;
    }

    m_saved = true;
    setError({});
    emit savedChanged();
}

bool Backend::saveStore() {
    QJsonArray saved;
    for (const Note &note : m_notes) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), note.id);
        object.insert(QStringLiteral("title"), note.title);
        object.insert(QStringLiteral("text"), note.text);
        object.insert(QStringLiteral("path"), note.path);
        object.insert(QStringLiteral("fileText"), note.fileText);
        saved.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("current"), noteAt(m_current) ? noteAt(m_current)->id : 0);
    root.insert(QStringLiteral("notes"), saved);

    return atomicWrite(m_storeFile, QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool Backend::writeFile(Note &note) {
    if (!atomicWrite(note.path, note.text.toUtf8()))
        return false;
    note.fileText = note.text;
    return true;
}

void Backend::markDirty() {
    if (m_saved) {
        m_saved = false;
        emit savedChanged();
    }
    scheduleSave();
}

void Backend::scheduleSave() {
    m_saveTimer.start();
}

void Backend::setError(const QString &error, const QString &detail) {
    if (m_error == error && m_errorDetail == detail)
        return;
    m_error = error;
    m_errorDetail = detail;
    emit errorChanged();
}

void Backend::notifyCurrent() {
    emit currentNoteChanged();
    emit currentTitleChanged();
    emit currentTextChanged();
    emit currentPathChanged();
}

void Backend::notifyAll() {
    emit notesChanged();
    notifyCurrent();
}

Backend::Note *Backend::noteAt(int index) {
    return index >= 0 && index < m_notes.size() ? &m_notes[index] : nullptr;
}

const Backend::Note *Backend::noteAt(int index) const {
    return index >= 0 && index < m_notes.size() ? &m_notes[index] : nullptr;
}
