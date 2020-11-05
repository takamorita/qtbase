/****************************************************************************
**
** Copyright (C) 2019 Volker Krause <vkrause@kde.org>
** Contact: https://www.qt.io/licensing/
**
** This file is part of the plugins of the Qt Toolkit.
**
** $QT_BEGIN_LICENSE:LGPL$
** Commercial License Usage
** Licensees holding valid commercial Qt licenses may use this file in
** accordance with the commercial license agreement provided with the
** Software or, alternatively, in accordance with the terms contained in
** a written agreement between you and The Qt Company. For licensing terms
** and conditions see https://www.qt.io/terms-conditions. For further
** information use the contact form at https://www.qt.io/contact-us.
**
** GNU Lesser General Public License Usage
** Alternatively, this file may be used under the terms of the GNU Lesser
** General Public License version 3 as published by the Free Software
** Foundation and appearing in the file LICENSE.LGPL3 included in the
** packaging of this file. Please review the following information to
** ensure the GNU Lesser General Public License version 3 requirements
** will be met: https://www.gnu.org/licenses/lgpl-3.0.html.
**
** GNU General Public License Usage
** Alternatively, this file may be used under the terms of the GNU
** General Public License version 2.0 or (at your option) the GNU General
** Public license version 3 or any later version approved by the KDE Free
** Qt Foundation. The licenses are as published by the Free Software
** Foundation and appearing in the file LICENSE.GPL2 and LICENSE.GPL3
** included in the packaging of this file. Please review the following
** information to ensure the GNU General Public License requirements will
** be met: https://www.gnu.org/licenses/gpl-2.0.html and
** https://www.gnu.org/licenses/gpl-3.0.html.
**
** $QT_END_LICENSE$
**
****************************************************************************/

#include "androidcontentfileengine.h"

#include <private/qjni_p.h>
#include <private/qjnihelpers_p.h>

#include <QDebug>

AndroidContentFileEngine::AndroidContentFileEngine(const QString &f)
    : m_fd(-1), m_file(f), m_resolvedName(QString())
{
    setFileName(f);
    setResolvedFileName(f);
}

bool AndroidContentFileEngine::open(QIODevice::OpenMode openMode)
{
    QString openModeStr;
    ProcessOpenModeResult res = processOpenModeFlags(openMode);
    if (!res.ok) {
        setError(QFileDevice::OpenError, res.error);
        return false;
    }

    // Some ContentProviders don't parse "wt" flags. We now use "rwt" since this is explicitly
    // specified in the documentation. A user on KA discovered this problem.
    // if Truncate flag is set we have to set 'r' as well, else we get inconsistent results.
    // TODO: Check if this still applies
    if ((res.openMode & QFileDevice::ReadOnly) || (res.openMode & QFileDevice::Truncate)) {
        openModeStr += QLatin1Char('r');
    }
    if (res.openMode & QFileDevice::WriteOnly) {
        openModeStr += QLatin1Char('w');
    }
    if (res.openMode & QFileDevice::Truncate) {
        openModeStr += QLatin1Char('t');
    } else if (res.openMode & QFileDevice::Append) {
        qWarning("Android doesn't support 'a' mode when accessing a ContentProvider");
        openModeStr += QLatin1Char('a');
    }

    const auto fd = QJNIObjectPrivate::callStaticMethod<jint>("org/qtproject/qt5/android/QtNative",
        "openFdForContentUrl",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)I",
        QtAndroidPrivate::context(),
        QJNIObjectPrivate::fromString(m_file).object(),
        QJNIObjectPrivate::fromString(openModeStr).object());

    if (fd < 0) {
        setError(QFileDevice::OpenError, QLatin1String("The file could not be opened."));
        return false;
    }

    setFileDescriptor(fd);
    return QFSFileEngine::open(openMode, m_fd, QFile::AutoCloseHandle);
}

bool AndroidContentFileEngine::close()
{
    return QJNIObjectPrivate::callStaticMethod<jboolean>(
        "org/qtproject/qt5/android/QtNative", "closeFd",
        "(I)Z", m_fd);
}

qint64 AndroidContentFileEngine::size() const
{
    const jlong size = QJNIObjectPrivate::callStaticMethod<jlong>(
            "org/qtproject/qt5/android/QtNative", "getSize",
            "(Landroid/content/Context;Ljava/lang/String;)J", QtAndroidPrivate::context(),
            QJNIObjectPrivate::fromString(m_file).object());
    return (qint64)size;
}

AndroidContentFileEngine::FileFlags AndroidContentFileEngine::fileFlags(FileFlags type) const
{
    FileFlags commonFlags(ReadOwnerPerm|ReadUserPerm|ReadGroupPerm|ReadOtherPerm|ExistsFlag);
    FileFlags flags;
    const bool isDir = QJNIObjectPrivate::callStaticMethod<jboolean>(
            "org/qtproject/qt5/android/QtNative", "checkIfDir",
            "(Landroid/content/Context;Ljava/lang/String;)Z", QtAndroidPrivate::context(),
            QJNIObjectPrivate::fromString(fileName(DefaultName)).object());
    // If it is a directory then we know it exists so there is no reason to explicitly check
    const bool exists = isDir ? true : QJNIObjectPrivate::callStaticMethod<jboolean>(
            "org/qtproject/qt5/android/QtNative", "checkFileExists",
            "(Landroid/content/Context;Ljava/lang/String;)Z", QtAndroidPrivate::context(),
            QJNIObjectPrivate::fromString(m_file).object());
    if (!exists)
        return flags;
    if (isDir) {
        flags = DirectoryType | commonFlags;
    } else {
        flags = FileType | commonFlags;
        const bool writable = QJNIObjectPrivate::callStaticMethod<jboolean>(
            "org/qtproject/qt5/android/QtNative", "checkIfWritable",
            "(Landroid/content/Context;Ljava/lang/String;)Z", QtAndroidPrivate::context(),
            QJNIObjectPrivate::fromString(fileName(DefaultName)).object());
        if (writable)
            flags |= WriteOwnerPerm|WriteUserPerm|WriteGroupPerm|WriteOtherPerm;
    }
    return type & flags;
}

QString AndroidContentFileEngine::fileName(FileName f) const
{
    switch (f) {
        case DefaultName: {
            return m_resolvedName;
        }
        case PathName:
        case AbsoluteName:
        case AbsolutePathName:
        case CanonicalName:
        case CanonicalPathName:
            return m_file;

        case BaseName: {
            const int pos = m_resolvedName.lastIndexOf(QChar(QLatin1Char('/')));
            return m_resolvedName.mid(pos);
        }
        default:
            return QString();
    }
}

bool AndroidContentFileEngine::isRelativePath() const
{
    if (m_file.startsWith(QLatin1String("content://"))) {
        return false;
    } else {
        // well then it's just a Unix path
        return m_file.length() ? m_file.at(0) != QLatin1Char('/') : true;
    }
}

void AndroidContentFileEngine::setResolvedFileName(const QString& uri)
{
    QJNIObjectPrivate resolvedName = QJNIObjectPrivate::callStaticObjectMethod(
        "org/qtproject/qt5/android/QtNative",
        "getFileNameFromUri",
        "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
        QtAndroidPrivate::context(),
        QJNIObjectPrivate::fromString(uri).object());

    if (resolvedName.isValid()) {
        m_resolvedName = resolvedName.toString();
    } else {
        qWarning("setResolvedFileName: Couldn't resolve the URI");
    }
}

QAbstractFileEngine::Iterator *AndroidContentFileEngine::beginEntryList(QDir::Filters filters, const QStringList &filterNames)
{
    return new AndroidContentFileEngineIterator(filters, filterNames);
}

QAbstractFileEngine::Iterator *AndroidContentFileEngine::endEntryList()
{
    return nullptr;
}


void AndroidContentFileEngine::setFileDescriptor(const int fd)
{
    m_fd = fd;
}


AndroidContentFileEngineHandler::AndroidContentFileEngineHandler() = default;
AndroidContentFileEngineHandler::~AndroidContentFileEngineHandler() = default;

QAbstractFileEngine* AndroidContentFileEngineHandler::create(const QString &fileName) const
{
    if (!fileName.startsWith(QLatin1String("content"))) {
        return nullptr;
    }

    return new AndroidContentFileEngine(fileName);
}

AndroidContentFileEngineIterator::AndroidContentFileEngineIterator(QDir::Filters filters,
                                                                   const QStringList &filterNames)
    : QAbstractFileEngineIterator(filters, filterNames)
{
}

AndroidContentFileEngineIterator::~AndroidContentFileEngineIterator()
{
}

QString AndroidContentFileEngineIterator::next()
{
    if (!hasNext())
        return QString();
    ++m_index;
    return currentFilePath();
}

bool AndroidContentFileEngineIterator::hasNext() const
{
    if (m_index == -1) {
        if (path().isEmpty())
            return false;
        const bool isDir = QJNIObjectPrivate::callStaticMethod<jboolean>(
                             "org/qtproject/qt5/android/QtNative", "checkIfDir",
                             "(Landroid/content/Context;Ljava/lang/String;)Z",
                             QtAndroidPrivate::context(),
                             QJNIObjectPrivate::fromString(path()).object());
        if (isDir) {
            QJNIObjectPrivate objArray = QJNIObjectPrivate::callStaticObjectMethod("org/qtproject/qt5/android/QtNative",
                                           "listContentsFromTreeUri",
                                           "(Landroid/content/Context;Ljava/lang/String;)[Ljava/lang/String;",
                                           QtAndroidPrivate::context(),
                                           QJNIObjectPrivate::fromString(path()).object());
            if (objArray.isValid()) {
                QJNIEnvironmentPrivate env;
                const jsize length = env->GetArrayLength(static_cast<jarray>(objArray.object()));
                for (int i = 0; i != length; ++i) {
                    m_entries << QJNIObjectPrivate(env->GetObjectArrayElement(
                                static_cast<jobjectArray>(objArray.object()), i)).toString();
                }
            }
        }
        m_index = 0;
    }
    return m_index < m_entries.size();
}

QString AndroidContentFileEngineIterator::currentFileName() const
{
    if (m_index <= 0 || m_index > m_entries.size())
        return QString();
    return m_entries.at(m_index - 1);
}
