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

/* An exclusive lock on a .koc file, held the whole time a window has
 * the file open. Each staff login on a shared computer keeps a file of
 * its own, and the lock stops a second login, or a second window,
 * opening the same one and saving over it.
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
 * the locked byte lies beyond anything a .koc file will ever hold, so
 * the window holding the lock still writes the file as usual and
 * anyone can still read it. */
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

        // After lock() failed, whether that was another window holding it
        // rather than a file or filesystem that can't be locked at all
        bool heldElsewhere() const { return mHeldElsewhere; }

        QString path() const { return mPath; }

    private:
        QString mPath;
        bool mLocked = false;
        bool mHeldElsewhere = false;
#ifdef Q_OS_WIN
        void *mHandle = nullptr;
#else
        int mFd = -1;
#endif
};

#endif // KOCFILELOCK_H
