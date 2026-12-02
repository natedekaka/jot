#pragma once

#include <QObject>
#include <QUrl>

// The app's file dialogs, behind an interface so tests can answer at once
// instead of going through the desktop portal.
// Adapted from Omacut (MIT, David Heinemeier Hansson).
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~FilePicker() = default;

    virtual void openText() = 0;
    virtual void saveText(const QUrl &suggestedUrl) = 0;

signals:
    void openSelected(const QUrl &url);
    void saveSelected(const QUrl &url);
    void failed(const QString &message);
};
