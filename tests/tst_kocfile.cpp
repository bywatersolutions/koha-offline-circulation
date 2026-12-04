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

#include <QtTest>

#include "kocfile.h"

/* The expected strings in these tests are the .koc format as written
 * by the 1.x releases and accepted by Koha's process_koc.pl. If a
 * change breaks one of these tests, it breaks uploads to Koha. */
class TestKocFile : public QObject
{
    Q_OBJECT

    private slots:
        void headerLine();
        void serializeIssue();
        void serializeReturn();
        void serializePayment();
        void parseIssue();
        void parseReturn();
        void parsePayment();
        void parseShortLine();
        void roundTrip();
        void formatPayment();
        void defaultFileName();
        void mergeKeepsLinesAddedByOthers();
        void mergeDropsLinesRemovedByOthers();
        void mergeKeepsOwnDeletions();
        void mergeCountsDuplicates();
        void mergeKeepsMissingLinesNobodyDeleted();
        void mergeBothRemovingOneOfTwoCopiesLeavesOne();
        void mergeRecordsOwnDeletionsOfLinesAlreadyMissing();
        void mergeDoesNotTakeBackKnownDeletions();
        void mergeKeepsOwnOrder();
        void headerLineWithDeletions();
        void parseHeader();
        void lineHash();
        void unionOfDeleted();
        void withDeletedKeepsTheLatest();
        void canonicalLine();
        void serializeDropsTabsAndLineBreaksInFields();
        void isWholeLine();
        void unionOf();
};

void TestKocFile::headerLine()
{
    QCOMPARE( KocFile::headerLine( "1.0", "2.0.0" ),
              QString("Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.0.0") );
}

void TestKocFile::serializeIssue()
{
    KocTransaction transaction;
    transaction.date = "2026-07-22 10-15-30 000";
    transaction.type = "issue";
    transaction.cardnumber = "23529001000463";
    transaction.barcode = "31000000123456";

    QCOMPARE( KocFile::serializeLine( transaction ),
              QString("2026-07-22 10-15-30 000\tissue\t23529001000463\t31000000123456") );
}

void TestKocFile::serializeReturn()
{
    KocTransaction transaction;
    transaction.date = "2026-07-22 10-16-02 000";
    transaction.type = "return";
    transaction.barcode = "31000000654321";

    QCOMPARE( KocFile::serializeLine( transaction ),
              QString("2026-07-22 10-16-02 000\treturn\t31000000654321") );
}

void TestKocFile::serializePayment()
{
    KocTransaction transaction;
    transaction.date = "2026-07-22 10-17-45 000";
    transaction.type = "payment";
    transaction.cardnumber = "23529001000463";
    transaction.payment = "5.00";

    QCOMPARE( KocFile::serializeLine( transaction ),
              QString("2026-07-22 10-17-45 000\tpayment\t23529001000463\t5.00") );
}

void TestKocFile::parseIssue()
{
    KocTransaction transaction =
        KocFile::parseLine( "2026-07-22 10-15-30 000\tissue\t23529001000463\t31000000123456" );

    QCOMPARE( transaction.date, QString("2026-07-22 10-15-30 000") );
    QCOMPARE( transaction.type, QString("issue") );
    QCOMPARE( transaction.cardnumber, QString("23529001000463") );
    QCOMPARE( transaction.barcode, QString("31000000123456") );
    QCOMPARE( transaction.payment, QString() );
}

void TestKocFile::parseReturn()
{
    KocTransaction transaction =
        KocFile::parseLine( "2026-07-22 10-16-02 000\treturn\t31000000654321" );

    QCOMPARE( transaction.date, QString("2026-07-22 10-16-02 000") );
    QCOMPARE( transaction.type, QString("return") );
    QCOMPARE( transaction.barcode, QString("31000000654321") );
    QCOMPARE( transaction.cardnumber, QString() );
    QCOMPARE( transaction.payment, QString() );
}

void TestKocFile::parsePayment()
{
    KocTransaction transaction =
        KocFile::parseLine( "2026-07-22 10-17-45 000\tpayment\t23529001000463\t5.00" );

    QCOMPARE( transaction.date, QString("2026-07-22 10-17-45 000") );
    QCOMPARE( transaction.type, QString("payment") );
    QCOMPARE( transaction.cardnumber, QString("23529001000463") );
    QCOMPARE( transaction.payment, QString("5.00") );
    QCOMPARE( transaction.barcode, QString() );
}

void TestKocFile::parseShortLine()
{
    // A truncated line shouldn't crash, missing fields stay empty
    KocTransaction transaction = KocFile::parseLine( "2026-07-22 10-15-30 000\tissue" );

    QCOMPARE( transaction.date, QString("2026-07-22 10-15-30 000") );
    QCOMPARE( transaction.type, QString("issue") );
    QCOMPARE( transaction.cardnumber, QString() );
    QCOMPARE( transaction.barcode, QString() );
}

void TestKocFile::roundTrip()
{
    QStringList lines = {
        "2026-07-22 10-15-30 000\tissue\t23529001000463\t31000000123456",
        "2026-07-22 10-16-02 000\treturn\t31000000654321",
        "2026-07-22 10-17-45 000\tpayment\t23529001000463\t5.00",
    };

    for ( const QString &line : lines ) {
        QCOMPARE( KocFile::serializeLine( KocFile::parseLine( line ) ), line );
    }
}

void TestKocFile::formatPayment()
{
    QCOMPARE( KocFile::formatPayment( 5.0 ), QString("5.00") );
    QCOMPARE( KocFile::formatPayment( 2.5 ), QString("2.50") );
    QCOMPARE( KocFile::formatPayment( 0.1 ), QString("0.10") );
    QCOMPARE( KocFile::formatPayment( 3.999 ), QString("4.00") );
    QCOMPARE( KocFile::formatPayment( 0.0 ), QString("0.00") );

    // No grouping separators, Koha parses the amount as a number
    QCOMPARE( KocFile::formatPayment( 1234.56 ), QString("1234.56") );
}

void TestKocFile::defaultFileName()
{
    QDateTime dateTime( QDate( 2026, 9, 3 ), QTime( 12, 10, 30, 0 ) );

    QCOMPARE( KocFile::defaultFileName( dateTime ),
              QString("koha-offline-circ-2026-09-03-12-10-30-000.koc") );
}

static const QString A = "2026-12-01 09-00-00 000\treturn\t31000000000001";
static const QString B = "2026-12-01 09-05-00 000\treturn\t31000000000002";
static const QString C = "2026-12-01 09-10-00 000\tissue\t23529001000463\t31000000000003";
static const QString D = "2026-12-01 09-15-00 000\treturn\t31000000000004";

// What a file records for these lines' deletion
static QStringList recorded( const QStringList & lines )
{
    return KocFile::withDeleted( {}, lines );
}

// Two logins share a file. This one last saw A, has since committed D,
// and meanwhile the other login added B and C. All four must survive,
// in date order
void TestKocFile::mergeKeepsLinesAddedByOthers()
{
    KocFile::Merge merge = KocFile::merge( { A }, { A, D }, { A, B, C }, {}, {} );

    QCOMPARE( merge.lines, QStringList( { A, B, C, D } ) );
    QCOMPARE( merge.addedByOthers, QStringList( { B, C } ) );
    QVERIFY( merge.removedByOthers.isEmpty() );
}

void TestKocFile::mergeDropsLinesRemovedByOthers()
{
    KocFile::Merge merge = KocFile::merge( { A, B }, { A, B, D }, { A }, recorded( { B } ) , {} );

    QCOMPARE( merge.lines, QStringList( { A, D } ) );
    QCOMPARE( merge.removedByOthers, QStringList( { B } ) );
    QVERIFY( merge.addedByOthers.isEmpty() );
    QVERIFY( merge.deletedHere.isEmpty() );
}

// A line this window deleted stays deleted, it isn't added back just
// because the file still has it
void TestKocFile::mergeKeepsOwnDeletions()
{
    KocFile::Merge merge = KocFile::merge( { A, B }, { A }, { A, B, C }, {}, {} );

    QCOMPARE( merge.lines, QStringList( { A, C } ) );
    QCOMPARE( merge.addedByOthers, QStringList( { C } ) );
    QCOMPARE( merge.deletedHere, QStringList( { B } ) );
}

// The same return scanned twice in one second is two lines, and the
// other login scanning it a third time adds one more
void TestKocFile::mergeCountsDuplicates()
{
    KocFile::Merge merge = KocFile::merge( { A, A }, { A, A }, { A, A, A }, {}, {} );

    QCOMPARE( merge.lines, QStringList( { A, A, A } ) );
    QCOMPARE( merge.addedByOthers, QStringList( { A } ) );
}

// B is gone from the file, but nobody recorded deleting it: the file
// was replaced, cut short, or put back from an old copy. B stays, and
// so does a line whose deletion is recorded for one copy fewer
void TestKocFile::mergeKeepsMissingLinesNobodyDeleted()
{
    KocFile::Merge merge = KocFile::merge( { A, B }, { A, B }, { A, C }, {}, {} );

    QCOMPARE( merge.lines, QStringList( { A, B, C } ) );
    QVERIFY( merge.removedByOthers.isEmpty() );
    QVERIFY( merge.deletedHere.isEmpty() );

    merge = KocFile::merge( { A, A, B }, { A, A, B }, { B }, recorded( { C, A } ) , {} );
    QCOMPARE( merge.lines, QStringList( { A, B } ) );
    QCOMPARE( merge.removedByOthers, QStringList( { A } ) );
}

// The same return scanned twice is two identical lines. Each login
// deletes the extra one: that's one deletion, the real return stays
void TestKocFile::mergeBothRemovingOneOfTwoCopiesLeavesOne()
{
    KocFile::Merge merge = KocFile::merge( { A, A }, { A }, { A }, recorded( { A } ) , {} );

    QCOMPARE( merge.lines, QStringList( { A } ) );
    QVERIFY( merge.removedByOthers.isEmpty() );
    QVERIFY( merge.deletedHere.isEmpty() );

    // Where the other login removed both, both go
    merge = KocFile::merge( { A, A, B }, { A, B }, { B }, recorded( { A, A } ) , {} );
    QCOMPARE( merge.lines, QStringList( { B } ) );
    QCOMPARE( merge.removedByOthers, QStringList( { A } ) );
    QVERIFY( merge.deletedHere.isEmpty() );
}

// The file lost B, and this window deleted B. The file doesn't record
// it, so the deletion is this window's to record, or every other window
// would put B back
void TestKocFile::mergeRecordsOwnDeletionsOfLinesAlreadyMissing()
{
    KocFile::Merge merge = KocFile::merge( { A, B }, { A }, { A }, {}, {} );

    QCOMPARE( merge.lines, QStringList( { A } ) );
    QCOMPARE( merge.deletedHere, QStringList( { B } ) );
}

// B comes back from an old copy put back. This window knew B was
// deleted, so it stays deleted. A window that didn't know takes it, and
// so does one that only now reads that a copy of a double scan was
// deleted, the file still having the other
void TestKocFile::mergeDoesNotTakeBackKnownDeletions()
{
    KocFile::Merge merge = KocFile::merge( { A }, { A, C }, { A, B }, {}, recorded( { B } ) );
    QCOMPARE( merge.lines, QStringList( { A, C } ) );
    QVERIFY( merge.addedByOthers.isEmpty() );

    merge = KocFile::merge( { A }, { A, C }, { A, B }, {}, {} );
    QCOMPARE( merge.lines, QStringList( { A, B, C } ) );

    merge = KocFile::merge( {}, {}, { B }, recorded( { B } ), {} );
    QCOMPARE( merge.lines, QStringList( { B } ) );

    // Both copies of a double scan back, one known deleted
    merge = KocFile::merge( {}, {}, { B, B }, {}, recorded( { B } ) );
    QCOMPARE( merge.lines, QStringList( { B } ) );
}

// The clock went back between this window's two commits. The file keeps
// them in the order they happened, lines from others slot in by date
void TestKocFile::mergeKeepsOwnOrder()
{
    const QString returned = "2026-12-01 10-03-00 000\treturn\t31000000000001";
    const QString issued = "2026-12-01 10-01-00 000\tissue\t23529001000463\t31000000000001";

    KocFile::Merge merge = KocFile::merge( { returned }, { returned, issued }, { returned }, {}, {} );
    QCOMPARE( merge.lines, QStringList( { returned, issued } ) );

    const QString later = "2026-12-01 10-05-00 000\treturn\t31000000000009";
    merge = KocFile::merge( { returned }, { returned, issued }, { returned, later }, {}, {} );
    QCOMPARE( merge.lines, QStringList( { returned, issued, later } ) );

    merge = KocFile::merge( { returned }, { returned, issued }, { A, returned }, {}, {} );
    QCOMPARE( merge.lines, QStringList( { A, returned, issued } ) );
}

// Koha reads only Version and splits fields on "=", the extra fields
// can't change how it reads the file
void TestKocFile::headerLineWithDeletions()
{
    QCOMPARE( KocFile::headerLine( "1.0", "2.0.0", 3, { "0123456789abcdef", "fedcba9876543210" } ),
              QString("Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.0.0"
                      "\tTransactions=3\tDeleted=0123456789abcdef,fedcba9876543210") );
    QCOMPARE( KocFile::headerLine( "1.0", "2.0.0", 0 ),
              QString("Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.0.0\tTransactions=0") );
}

void TestKocFile::parseHeader()
{
    QStringList deleted = recorded( { A, B, A } );
    KocFile::Header header = KocFile::parseHeader( KocFile::headerLine( "1.0", "2.0.0", 12, deleted ) );
    QVERIFY( header.valid );
    QCOMPARE( header.transactions, 12 );
    QCOMPARE( header.deleted, deleted );

    // As the 1.x and 2.x releases wrote it
    header = KocFile::parseHeader( "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0" );
    QVERIFY( header.valid );
    QCOMPARE( header.transactions, -1 );
    QVERIFY( header.deleted.isEmpty() );

    header = KocFile::parseHeader( "Version=1.0\tTransactions=many" );
    QCOMPARE( header.transactions, -1 );

    // Cut off part way through a hash, the piece matches nothing
    header = KocFile::parseHeader( "Version=1.0\tDeleted=" + deleted.at( 0 ) + "," + deleted.at( 1 ).left( 5 ) );
    QCOMPARE( header.deleted, QStringList( { deleted.at( 0 ) } ) );

    QVERIFY( ! KocFile::parseHeader( A ).valid );
    QVERIFY( ! KocFile::parseHeader( QString() ).valid );
}

void TestKocFile::lineHash()
{
    QString hash = KocFile::lineHash( A );
    QCOMPARE( hash.length(), 16 );
    QVERIFY( ! hash.contains( '=' ) && ! hash.contains( ',' ) );
    QCOMPARE( KocFile::lineHash( A ), hash );
    QVERIFY( KocFile::lineHash( B ) != hash );
}

// Two windows that both know of a deletion count it once, a second
// deletion of the same line counts twice
void TestKocFile::unionOfDeleted()
{
    QCOMPARE( KocFile::unionOfDeleted( recorded( { A, A, B } ), recorded( { A, C } ) ),
              recorded( { A, A, B, C } ) );
    QCOMPARE( KocFile::unionOfDeleted( {}, recorded( { B } ) ), recorded( { B } ) );
}

void TestKocFile::withDeletedKeepsTheLatest()
{
    QStringList lines;
    for ( int i = 0; i <= KocFile::maxDeleted; i++ ) {
        lines.append( "2026-12-01 09-00-00 000\treturn\t" + QString::number( i ) );
    }

    QStringList deleted = KocFile::withDeleted( {}, lines );
    QCOMPARE( deleted.count(), KocFile::maxDeleted );
    QCOMPARE( deleted.first(), KocFile::lineHash( lines.at( 1 ) ) );
    QCOMPARE( deleted.last(), KocFile::lineHash( lines.last() ) );
}

// A line from a file someone fixed up in a spreadsheet, as the table
// will write it back
void TestKocFile::canonicalLine()
{
    QCOMPARE( KocFile::canonicalLine( A + "\t" ), A );
    QCOMPARE( KocFile::canonicalLine( C + "\textra" ), C );
    QCOMPARE( KocFile::canonicalLine( A ), A );
    QCOMPARE( KocFile::canonicalLine( KocFile::canonicalLine( "2026-12-01 09-00-00 000\tissue\tCARD" ) ),
              KocFile::canonicalLine( "2026-12-01 09-00-00 000\tissue\tCARD" ) );
}

// A barcode pasted with a line break in it would otherwise write two
// lines, and a tab would shift every field after it
void TestKocFile::serializeDropsTabsAndLineBreaksInFields()
{
    KocTransaction transaction;
    transaction.date = "2026-12-01 09-00-00 000";
    transaction.type = "issue";
    transaction.cardnumber = "23529001000463\t";
    transaction.barcode = "31000000000001\r\n";

    QCOMPARE( KocFile::serializeLine( transaction ),
              QString("2026-12-01 09-00-00 000\tissue\t23529001000463\t31000000000001") );
}

void TestKocFile::isWholeLine()
{
    QVERIFY( KocFile::isWholeLine( A ) );
    QVERIFY( KocFile::isWholeLine( C ) );
    QVERIFY( KocFile::isWholeLine( "2026-12-01 09-05-00 000\tpayment\t23529001000463\t5.00" ) );

    // Cut off at each point a write could stop
    QVERIFY( ! KocFile::isWholeLine( "2026-12-01 09-0" ) );
    QVERIFY( ! KocFile::isWholeLine( "2026-12-01 09-00-00 000\tiss" ) );
    QVERIFY( ! KocFile::isWholeLine( "2026-12-01 09-00-00 000\tissue\t23529001000463" ) );
    QVERIFY( ! KocFile::isWholeLine( "2026-12-01 09-00-00 000\treturn\t" ) );
    QVERIFY( ! KocFile::isWholeLine( "2026-12-01 09-05-00 000\tpayment\t23529001000463" ) );
}

void TestKocFile::unionOf()
{
    QCOMPARE( KocFile::unionOf( { A, C }, { B, C } ), QStringList( { A, B, C } ) );
    QCOMPARE( KocFile::unionOf( { A, A }, { A } ), QStringList( { A, A } ) );
    QCOMPARE( KocFile::unionOf( { A }, { A, A, D } ), QStringList( { A, A, D } ) );
    QCOMPARE( KocFile::unionOf( {}, { B } ), QStringList( { B } ) );
}

QTEST_APPLESS_MAIN(TestKocFile)

#include "tst_kocfile.moc"
