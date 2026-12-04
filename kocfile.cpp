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

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QStringList>

QString KocFile::headerLine( const QString & fileVersion, const QString & generatorVersion,
                            int transactions, const QStringList & deleted )
{
    QString line = "Version=" + fileVersion + "\tGenerator=kocDesktop\tGeneratorVersion=" + generatorVersion;
    if ( transactions >= 0 ) line += "\tTransactions=" + QString::number( transactions );
    if ( ! deleted.isEmpty() ) line += "\tDeleted=" + deleted.join( ',' );
    return line;
}

// 16 hex digits, the length lineHash() gives
static bool isLineHash( const QString & value )
{
    if ( value.length() != 16 ) return false;
    for ( QChar c : value ) {
        if ( ! ( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) ) ) return false;
    }
    return true;
}

KocFile::Header KocFile::parseHeader( const QString & line )
{
    Header header;
    if ( ! line.startsWith( "Version=" ) ) return header;
    header.valid = true;

    for ( const QString & field : line.split( '\t' ) ) {
        QString key = field.section( '=', 0, 0 );
        QString value = field.section( '=', 1 );
        if ( key == "Transactions" ) {
            bool ok = false;
            int count = value.toInt( &ok );
            header.transactions = ok && count >= 0 ? count : -1;
        } else if ( key == "Deleted" ) {
            // A header cut off part way leaves a piece of a hash, which
            // matches nothing and is dropped
            for ( const QString & hash : value.split( ',' ) ) {
                if ( isLineHash( hash ) ) header.deleted.append( hash );
            }
        }
    }

    return header;
}

QString KocFile::lineHash( const QString & line )
{
    QByteArray digest = QCryptographicHash::hash( line.toUtf8(), QCryptographicHash::Sha256 );
    return QString::fromLatin1( digest.left( 8 ).toHex() );
}

QStringList KocFile::unionOfDeleted( const QStringList & a, const QStringList & b )
{
    QHash<QString, int> counts;
    for ( const QString & hash : a ) counts[hash]++;

    QStringList hashes = a;
    for ( const QString & hash : b ) {
        int & count = counts[hash];
        if ( count > 0 ) count--;
        else hashes.append( hash );
    }

    return withDeleted( hashes, {} );
}

QStringList KocFile::withDeleted( const QStringList & deleted, const QStringList & lines )
{
    QStringList hashes = deleted;
    for ( const QString & line : lines ) hashes.append( lineHash( line ) );

    if ( hashes.count() > maxDeleted ) hashes = hashes.mid( hashes.count() - maxDeleted );
    return hashes;
}

// A tab or line break inside a field, from a pasted barcode say, would
// split the transaction into fields or lines Koha reads differently
static QString field( const QString & value )
{
    QString cleaned = value;
    cleaned.remove( '\t' );
    cleaned.remove( '\r' );
    cleaned.remove( '\n' );
    return cleaned;
}

QString KocFile::serializeLine( const KocTransaction & transaction )
{
    QString date = field( transaction.date );
    QString type = field( transaction.type );

    if ( type == "issue" ) {
        return date + "\t" + type + "\t" + field( transaction.cardnumber ) + "\t" + field( transaction.barcode );
    } else if ( type == "return" ) {
        return date + "\t" + type + "\t" + field( transaction.barcode );
    } else if ( type == "payment" ) {
        return date + "\t" + type + "\t" + field( transaction.cardnumber ) + "\t" + field( transaction.payment );
    }

    return date + "\t" + type;
}

QString KocFile::formatPayment( double amount )
{
    return QString::number( amount, 'f', 2 );
}

// Hyphens throughout, so the name survives scripts and USB drives
// with odd filesystems as well as it survives a human reading it
QString KocFile::defaultFileName( const QDateTime & dateTime )
{
    return "koha-offline-circ-" + dateTime.toString( "yyyy-MM-dd-hh-mm-ss-zzz" ) + ".koc";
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

QString KocFile::canonicalLine( const QString & line )
{
    return serializeLine( parseLine( line ) );
}

bool KocFile::isWholeLine( const QString & line )
{
    KocTransaction transaction = parseLine( line );

    // yyyy-MM-dd hh-mm-ss zzz
    if ( transaction.date.length() != 23 ) return false;

    if ( transaction.type == "issue" ) {
        return ! transaction.cardnumber.isEmpty() && ! transaction.barcode.isEmpty();
    } else if ( transaction.type == "return" ) {
        return ! transaction.barcode.isEmpty();
    } else if ( transaction.type == "payment" ) {
        return ! transaction.cardnumber.isEmpty() && ! transaction.payment.isEmpty();
    }

    return false;
}

// Each line in from that isn't matched by one in minus, as many times
// over as it's unmatched, keeping from's order
static QStringList multisetDifference( const QStringList & from, const QStringList & minus )
{
    QHash<QString, int> counts;
    for ( const QString & line : minus ) counts[line]++;

    QStringList difference;
    for ( const QString & line : from ) {
        int & count = counts[line];
        if ( count > 0 ) count--;
        else difference.append( line );
    }

    return difference;
}

static QString dateOf( const QString & line )
{
    return line.section( '\t', 0, 0 );
}

// Before the first line dated after this one, so a file in date order
// stays that way, without moving any line already there
int KocFile::insertPosition( const QStringList & lines, const QString & line )
{
    QString date = dateOf( line );
    for ( int i = 0; i < lines.count(); i++ ) {
        if ( dateOf( lines.at( i ) ) > date ) return i;
    }
    return lines.count();
}

QStringList KocFile::unionOf( const QStringList & a, const QStringList & b )
{
    QStringList lines = a;
    for ( const QString & line : multisetDifference( b, a ) ) {
        lines.insert( insertPosition( lines, line ), line );
    }
    return lines;
}

KocFile::Merge KocFile::merge( const QStringList & base, const QStringList & ours,
                               const QStringList & theirs, const QStringList & deleted,
                               const QStringList & known )
{
    Merge result;
    result.lines = ours;

    QHash<QString, int> knownCounts;
    for ( const QString & hash : known ) knownCounts[hash]++;
    for ( const QString & line : multisetDifference( theirs, base ) ) {
        int & count = knownCounts[lineHash( line )];
        if ( count > 0 ) count--;
        else result.addedByOthers.append( line );
    }

    QStringList missing = multisetDifference( base, theirs );
    QStringList removedHere = multisetDifference( base, ours );

    QHash<QString, int> recorded;
    for ( const QString & hash : deleted ) recorded[hash]++;

    // Copies gone from disk that this window still has, deleted by
    // another window only where the file records it
    for ( const QString & line : multisetDifference( missing, removedHere ) ) {
        int & count = recorded[lineHash( line )];
        if ( count > 0 && result.lines.removeOne( line ) ) {
            count--;
            result.removedByOthers.append( line );
        }
    }

    // Copies this window deleted. One gone from disk as well that the
    // file records is the same removal made by another window too, so
    // with two identical lines and each window removing one, one is left.
    // Any other, gone from disk or not, is a deletion to record
    QHash<QString, int> gone;
    for ( const QString & line : missing ) gone[line]++;
    for ( const QString & line : removedHere ) {
        int & goneCount = gone[line];
        bool alsoGone = goneCount > 0;
        if ( alsoGone ) goneCount--;

        int & count = recorded[lineHash( line )];
        if ( alsoGone && count > 0 ) count--;
        else result.deletedHere.append( line );
    }

    for ( const QString & line : result.addedByOthers ) {
        result.lines.insert( insertPosition( result.lines, line ), line );
    }

    return result;
}
