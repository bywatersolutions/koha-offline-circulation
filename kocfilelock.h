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

#ifndef KOCFILELOCK_H
#define KOCFILELOCK_H

#include <QString>

/* An exclusive lock on a .koc file, held while one window reads, merges
 * and writes it, so no other window reads it half written or writes
 * over a save it never saw.
 *
 * The lock is the operating system's own lock on the file itself
 * (flock, or LockFileEx on a byte far past the end of the file), not a
 * separate lock file. A lock file left behind by a window that died
 * can't be cleared by another login in a shared folder that only lets
 * each login delete its own files. The system drops this lock when the
 * process holding it ends, however it ends, and leaves nothing behind.
 * Other logins on the same computer see it, being the same file.
 *
 * Windows enforces byte range locks on reads and writes, which is why
 * the locked byte lies beyond anything a .koc file will ever hold. */
class KocFileLock
{
    public:
        explicit KocFileLock( const QString & path );
        ~KocFileLock();

        KocFileLock( const KocFileLock & ) = delete;
        KocFileLock & operator=( const KocFileLock & ) = delete;

        /* Waits up to timeoutMs for the lock. With create, a missing file
         * is created empty, as a save is about to write it. False when
         * the file can't be opened, the filesystem has no locks, or
         * another window still holds it when the time is up. */
        bool lock( int timeoutMs, bool create );
        void unlock();

        bool isLocked() const { return mLocked; }

        // Whether lock() created the file
        bool createdFile() const { return mCreated; }

    private:
        QString mPath;
        bool mLocked = false;
        bool mCreated = false;
#ifdef Q_OS_WIN
        void *mHandle = nullptr;
#else
        int mFd = -1;
#endif
};

/* Asks the system to put what's been written to the file on the disk
 * itself, so a power cut just after a save doesn't take it back. */
bool syncFileToDisk( const QString & path );

#endif // KOCFILELOCK_H
