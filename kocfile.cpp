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

#include "kocfile.h"

#include <QDateTime>
#include <QHash>
#include <QStringList>

#include <algorithm>

QString KocFile::headerLine( const QString & fileVersion, const QString & generatorVersion )
{
    return "Version=" + fileVersion + "\tGenerator=kocDesktop\tGeneratorVersion=" + generatorVersion;
}

QString KocFile::serializeLine( const KocTransaction & transaction )
{
    if ( transaction.type == "issue" ) {
        return transaction.date + "\t" + transaction.type + "\t" + transaction.cardnumber + "\t" + transaction.barcode;
    } else if ( transaction.type == "return" ) {
        return transaction.date + "\t" + transaction.type + "\t" + transaction.barcode;
    } else if ( transaction.type == "payment" ) {
        return transaction.date + "\t" + transaction.type + "\t" + transaction.cardnumber + "\t" + transaction.payment;
    }

    return transaction.date + "\t" + transaction.type;
}

QString KocFile::formatPayment( double amount )
{
    return QString::number( amount, 'f', 2 );
}

// Hyphens throughout, so the name survives scripts and USB drives
// with odd filesystems as well as it survives a human reading it
QString KocFile::defaultFileName( const QDateTime & dateTime, const QString & login )
{
    QString who;
    for ( QChar c : login ) {
        bool safe = ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' )
                    || c == '.' || c == '_' || c == '-';
        who += safe ? c : QChar( '_' );
    }

    QString prefix = who.isEmpty() ? "koha-offline-circ-" : "koha-offline-circ-" + who + "-";
    return prefix + dateTime.toString( "yyyy-MM-dd-hh-mm-ss-zzz" ) + ".koc";
}

bool KocFile::isHeaderLine( const QString & line )
{
    return line.startsWith( "Version=" );
}

QStringList KocFile::transactionLines( const QString & text )
{
    QStringList lines;
    QStringList fileLines = text.split( '\n' );

    for ( int i = 1; i < fileLines.count(); i++ ) {
        QString line = fileLines.at( i );
        if ( line.endsWith( '\r' ) ) line.chop( 1 );
        if ( line.isEmpty() ) break;
        lines.append( line );
    }

    return lines;
}

QStringList KocFile::combine( const QList<QStringList> & files )
{
    QStringList lines;
    QHash<QString, int> kept;

    for ( const QStringList & file : files ) {
        QHash<QString, int> inFile;
        for ( const QString & line : file ) {
            // Past what an earlier file already brought
            if ( ++inFile[line] > kept.value( line ) ) {
                kept[line] = inFile[line];
                lines.append( line );
            }
        }
    }

    std::stable_sort( lines.begin(), lines.end(), []( const QString & a, const QString & b ) {
        return a.section( '\t', 0, 0 ) < b.section( '\t', 0, 0 );
    } );

    return lines;
}

KocTransaction KocFile::parseLine( const QString & line )
{
    KocTransaction transaction;

    QStringList parts = line.split("\t");

    transaction.date = parts.takeFirst();
    if ( ! parts.isEmpty() ) transaction.type = parts.takeFirst();

    if ( transaction.type == "issue" ) {
        if ( ! parts.isEmpty() ) transaction.cardnumber = parts.takeFirst();
        if ( ! parts.isEmpty() ) transaction.barcode = parts.takeFirst();
    } else if ( transaction.type == "return" ) {
        if ( ! parts.isEmpty() ) transaction.barcode = parts.takeFirst();
    } else if ( transaction.type == "payment" ) {
        if ( ! parts.isEmpty() ) transaction.cardnumber = parts.takeFirst();
        if ( ! parts.isEmpty() ) transaction.payment = parts.takeFirst();
    }

    return transaction;
}
