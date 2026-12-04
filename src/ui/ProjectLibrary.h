#pragma once

#include <QImage>
#include <QString>
#include <QStringList>

/// The start window's memory of projects: the files opened recently and the
/// preview picture shown for each one. Kept out of MainWindow so the start
/// window and the shell record projects through the same list.

/// Recent project files, newest first, from QSettings ("recentProjects").
/// Files that no longer exist are dropped as the list is read, so a project
/// deleted from disk does not leave a dead card behind.
QStringList recentProjects();

/// Moves `path` to the front of the recent list, creating the list when needed,
/// and caps it at eight entries. A path that does not exist is ignored.
void noteRecentProject(const QString& path);

/// Drops `path` from the recent list and deletes its cached preview. The file
/// on disk is left alone; the start window's "Delete File" removes that first.
void forgetRecentProject(const QString& path);

/// Preview for the start window's 16:10 card. The cached capture is used when
/// it is at least as new as the project file; otherwise the project is loaded
/// and its geometry rendered offscreen, and the result is cached. Returns a
/// null image when the file cannot be read or no OpenGL 3.3 context is
/// available, so callers show a placeholder instead.
QImage projectPreview(const QString& projectPath);

/// Stores `image` as the preview for `projectPath`, cropped to the card shape.
/// MainWindow calls this with a live viewport grab right after a save.
void storeProjectPreview(const QString& projectPath, const QImage& image);

/// Size every preview is cached at, in pixels.
constexpr int kPreviewWidth = 640;
constexpr int kPreviewHeight = 400;
