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

#ifndef KOCFILE_H
#define KOCFILE_H

#include <QString>
#include <QStringList>

class QDateTime;

struct KocTransaction {
    QString date;
    QString type;
    QString cardnumber;
    QString barcode;
    QString payment;
};

/* The .koc file format, tab separated, one transaction per line.
 * The format is fixed by what Koha's process_koc.pl accepts, lines
 * written by this module must stay identical to those written by the
 * 1.x releases. */
namespace KocFile {
    /* Koha reads only Version from the header and ignores the other
     * fields, so Transactions and Deleted ride along without affecting
     * uploads. Each is left off when unset, as the 1.x and 2.x releases
     * wrote it. Koha splits each field on "=", so no value may contain
     * one.
     *   Transactions - how many lines the writer wrote, so a file cut
     *                  short can be told from a whole one
     *   Deleted      - a hash of each line a window deleted, one per
     *                  copy, see merge() */
    QString headerLine( const QString & fileVersion, const QString & generatorVersion,
                        int transactions = -1, const QStringList & deleted = QStringList() );

    // What a header line says about the file under it
    struct Header {
        bool valid = false;     // starts like a .koc header at all
        int transactions = -1;  // -1 when the writer didn't record it
        QStringList deleted;    // lineHash() of each deleted line
    };
    Header parseHeader( const QString & line );

    // What the header records a deleted line as. Short, a file can
    // record a good many, and never containing "=" or ","
    QString lineHash( const QString & line );

    // Every hash of a and every hash of b, each as many times as the
    // list with more of it has, so records two windows both had count
    // once. Keeps only the last maxDeleted, see withDeleted()
    QStringList unionOfDeleted( const QStringList & a, const QStringList & b );

    // deleted with a record of each of lines added. A file records the
    // last maxDeleted only: a window that hasn't saved since that many
    // later deletions puts back the ones it no longer sees recorded
    QStringList withDeleted( const QStringList & deleted, const QStringList & lines );
    const int maxDeleted = 1000;

    QString serializeLine( const KocTransaction & transaction );
    KocTransaction parseLine( const QString & line );

    // A line as this program would write it back, so lines read from disk
    // compare equal to the same transaction read back out of the table
    QString canonicalLine( const QString & line );

    // Whether a line has everything its type needs, for telling a whole
    // last line from one cut off part way
    bool isWholeLine( const QString & line );

    // Every line of a and every line of b, each as many times as the
    // list with more of it has, b's extras placed by insertPosition()
    QStringList unionOf( const QStringList & a, const QStringList & b );

    QString formatPayment( double amount );
    QString defaultFileName( const QDateTime & dateTime );

    /* Several windows can have the same file open, one per staff
     * login on a shared circulation computer, each holding its own copy
     * of the transactions. A save merges rather than overwrites:
     *   base    - the lines this window last read from or wrote to disk
     *   ours    - the lines in this window now
     *   theirs  - the lines on disk now
     *   deleted - the hashes of deleted lines the file on disk records,
     *             with those this window knows of
     *   known   - the hashes of deleted lines this window knew of before
     *             it read the file
     * Lines on disk that weren't in base were added by another window
     * and are kept, unless known says they were deleted: they're back
     * because an old copy was put back, or a window that never saw the
     * deletion wrote them. Only known counts for that, as deleted may
     * record the other copy of a double scan that the file still has
     * and this window has yet to see. A line in base gone from disk is
     * dropped from ours
     * only when deleted records it. A line can go missing without anyone
     * deleting it: Save As or an older release replacing the file, a
     * write cut short, an old copy put back. Then ours keeps it and the
     * save writes it back. Only a deletion is ever recorded, so whatever
     * happened to the file, no window drops a line nobody deleted.
     *
     * Lines are compared whole and counted, the same transaction can
     * legitimately appear twice. Two windows removing a copy of the same
     * line count as one removal, not two. Ours keeps its own order, and
     * each line added by others goes in before the first line dated
     * after it, which is date order for any file this program wrote.
     *
     * deletedHere is each copy this window deleted that the file doesn't
     * already record, for the save to record. */
    struct Merge {
        QStringList lines;
        QStringList addedByOthers;
        QStringList removedByOthers;
        QStringList deletedHere;
    };
    Merge merge( const QStringList & base, const QStringList & ours,
                 const QStringList & theirs, const QStringList & deleted,
                 const QStringList & known );

    // Where merge() puts a line it adds to lines
    int insertPosition( const QStringList & lines, const QString & line );
}

#endif // KOCFILE_H
