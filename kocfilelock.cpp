/*
* Copyright 2026 Kyle M Hall <kyle@bywatersolutions.com>
*
* This file is part of Koha Offline Circulation.
*
* Koha Offline Circulation is free software: you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation, either version 3 of the License, or
* (at your option) any later version.
*
* Koha Offline Circulation is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with Koha Offline Circulation.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "kocfilelock.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QThread>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

static const int RETRY_MS = 20;

KocFileLock::KocFileLock( const QString & path )
    : mPath( path )
{
}

KocFileLock::~KocFileLock()
{
    unlock();
}

#ifdef Q_OS_WIN

// 4 GiB in, no .koc file comes near it
static OVERLAPPED lockedByte()
{
    OVERLAPPED overlapped = {};
    overlapped.Offset = 0;
    overlapped.OffsetHigh = 1;
    return overlapped;
}

bool KocFileLock::lock( int timeoutMs, bool create )
{
    if ( mLocked ) return true;

    if ( ! mHandle ) {
        QString native = QDir::toNativeSeparators( mPath );
        bool existed = QFile::exists( mPath );
        HANDLE handle = CreateFileW( reinterpret_cast<const wchar_t *>( native.utf16() ),
                                     GENERIC_READ,
                                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                     nullptr, create ? OPEN_ALWAYS : OPEN_EXISTING,
                                     FILE_ATTRIBUTE_NORMAL, nullptr );
        if ( handle == INVALID_HANDLE_VALUE ) return false;
        mHandle = handle;
        mCreated = create && ! existed;
    }

    QDeadlineTimer deadline( timeoutMs );
    for ( ;; ) {
        OVERLAPPED overlapped = lockedByte();
        if ( LockFileEx( mHandle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY,
                         0, 1, 0, &overlapped ) ) {
            mLocked = true;
            return true;
        }

        DWORD error = GetLastError();
        if ( error != ERROR_LOCK_VIOLATION && error != ERROR_IO_PENDING ) return false;
        if ( deadline.hasExpired() ) return false;
        QThread::msleep( RETRY_MS );
    }
}

void KocFileLock::unlock()
{
    if ( mLocked ) {
        OVERLAPPED overlapped = lockedByte();
        UnlockFileEx( mHandle, 0, 1, 0, &overlapped );
        mLocked = false;
    }

    if ( mHandle ) {
        CloseHandle( mHandle );
        mHandle = nullptr;
    }
}

bool syncFileToDisk( const QString & path )
{
    QString native = QDir::toNativeSeparators( path );
    HANDLE handle = CreateFileW( reinterpret_cast<const wchar_t *>( native.utf16() ),
                                 GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr );
    if ( handle == INVALID_HANDLE_VALUE ) return false;

    bool ok = FlushFileBuffers( handle );
    CloseHandle( handle );
    return ok;
}

#else

bool KocFileLock::lock( int timeoutMs, bool create )
{
    if ( mLocked ) return true;

    if ( mFd < 0 ) {
        QByteArray native = QFile::encodeName( mPath );
        int flags = O_RDONLY | O_CLOEXEC;
        int fd = ::open( native.constData(), flags );
        if ( fd < 0 && create && errno == ENOENT ) {
            fd = ::open( native.constData(), flags | O_CREAT | O_EXCL, 0666 );
            mCreated = fd >= 0;
            // Another window created it in between
            if ( fd < 0 && errno == EEXIST ) fd = ::open( native.constData(), flags );
        }
        if ( fd < 0 ) return false;
        mFd = fd;
    }

    QDeadlineTimer deadline( timeoutMs );
    for ( ;; ) {
        if ( ::flock( mFd, LOCK_EX | LOCK_NB ) == 0 ) {
            mLocked = true;
            return true;
        }

        // Anything but someone else holding it, a share without locks
        // say, won't change by waiting
        if ( errno != EWOULDBLOCK && errno != EINTR ) return false;
        if ( deadline.hasExpired() ) return false;
        QThread::msleep( RETRY_MS );
    }
}

void KocFileLock::unlock()
{
    if ( mLocked ) {
        ::flock( mFd, LOCK_UN );
        mLocked = false;
    }

    if ( mFd >= 0 ) {
        ::close( mFd );
        mFd = -1;
    }
}

bool syncFileToDisk( const QString & path )
{
    int fd = ::open( QFile::encodeName( path ).constData(), O_RDONLY | O_CLOEXEC );
    if ( fd < 0 ) return false;

    bool ok = ::fsync( fd ) == 0;
    ::close( fd );
    return ok;
}

#endif
