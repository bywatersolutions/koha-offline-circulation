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

#include <QList>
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
    QString headerLine( const QString & fileVersion, const QString & generatorVersion );
    QString serializeLine( const KocTransaction & transaction );
    KocTransaction parseLine( const QString & line );
    QString formatPayment( double amount );

    /* With login, the name of who's making the file goes in it, so each
     * staff login on a shared computer starts a file of its own and the
     * day's files say whose they are. Characters a filesystem or a
     * script might trip on become "_". */
    QString defaultFileName( const QDateTime & dateTime, const QString & login = QString() );

    // Whether a line starts a .koc file
    bool isHeaderLine( const QString & line );

    // The transaction lines in the text of a .koc file: everything after
    // the header up to the first blank line, as the 1.x releases read it
    QStringList transactionLines( const QString & text );

    /* The transactions of several files as one file, in date order.
     * Koha works through a file top to bottom, so a checkout at one desk
     * must come before the return at another. Lines on the same second
     * keep the order they came in.
     *
     * A line in more than one file is kept as many times as the file
     * with most of it has: the same file picked twice, or a file merged
     * earlier picked along with the files it came from, doesn't double
     * anything, while the same barcode scanned twice in one file stays
     * twice. Two logins can't write the very same line, it carries the
     * time to the millisecond. */
    QStringList combine( const QList<QStringList> & files );
}

#endif // KOCFILE_H
