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
#include <QtWidgets>
#include <QtSql>
#include <QTemporaryDir>

#include "borrowersdb.h"
#include "mainwindow.h"
#include "kocfilelock.h"

#ifdef Q_OS_UNIX
#include <sys/resource.h>
#include <csignal>
#endif

static QMessageBox *visibleMessageBox()
{
    for ( QWidget *widget : QApplication::topLevelWidgets() ) {
        QMessageBox *box = qobject_cast<QMessageBox *>( widget );
        if ( box && box->isVisible() ) return box;
    }

    return nullptr;
}

/* Clicks the chosen button on any message box that appears, and counts
 * the ones it answered. A modal box runs its own event loop, so a timer
 * is the only way to reach it, and stopping the timer on destruction
 * keeps a test that expected no box from arming one for the next test. */
class MessageBoxAnswer
{
    public:
        explicit MessageBoxAnswer( QMessageBox::StandardButton answer )
            : mAnswer( answer )
        {
            QObject::connect( &mTimer, &QTimer::timeout, [this]() { answerIfShown(); } );
            mTimer.start( 0 );
        }

        ~MessageBoxAnswer() { mTimer.stop(); }

        int answered() const { return mAnswered; }
        QString text() const { return mText; }

    private:
        void answerIfShown()
        {
            QMessageBox *box = visibleMessageBox();
            if ( ! box ) return;

            mAnswered++;
            mText = box->text();

            // A box with only OK, a save error say, gets OK
            QAbstractButton *button = box->button( mAnswer );
            if ( ! button ) button = box->button( QMessageBox::Ok );
            if ( button ) button->click();
        }

        QMessageBox::StandardButton mAnswer;
        int mAnswered = 0;
        QString mText;
        QTimer mTimer;
};

/* Picks a file in the next file dialog, or cancels it when the path is
 * empty. Needs Qt's own dialog, main() turns native dialogs off */
class FileDialogAnswer
{
    public:
        explicit FileDialogAnswer( const QString & path )
            : mPath( path )
        {
            QObject::connect( &mTimer, &QTimer::timeout, [this]() { answerIfShown(); } );
            mTimer.start( 0 );
        }

        ~FileDialogAnswer() { mTimer.stop(); }

    private:
        void answerIfShown()
        {
            for ( QWidget *widget : QApplication::topLevelWidgets() ) {
                QFileDialog *dialog = qobject_cast<QFileDialog *>( widget );
                if ( ! dialog || ! dialog->isVisible() ) continue;

                mTimer.stop();
                if ( mPath.isEmpty() ) {
                    dialog->reject();
                } else {
                    dialog->selectFile( mPath );
                    static_cast<QDialog *>( dialog )->accept();
                }
                return;
            }
        }

        QString mPath;
        QTimer mTimer;
};

static const QString A = "2026-12-01 09-00-00 000\treturn\t31000000000001";
static const QString B = "2026-12-01 09-05-00 000\tpayment\t23529001000463\t5.00";
static const QString C = "2026-12-01 09-10-00 000\tissue\t23529001000463\t31000000000003";
static const QString D = "2026-12-01 09-15-00 000\treturn\t31000000000004";
static const QString E = "2026-12-01 09-20-00 000\tissue\t23529001000999\t31000000000005";

static const QFileDevice::Permissions READ_ONLY =
    QFileDevice::ReadOwner | QFileDevice::ReadUser | QFileDevice::ReadGroup | QFileDevice::ReadOther;
static const QFileDevice::Permissions READ_WRITE =
    READ_ONLY | QFileDevice::WriteOwner | QFileDevice::WriteUser;

/* Widget level tests that push transactions through the real history
 * table and the real save and load paths, the part the KocFile unit
 * tests can't see. */
class TestMainWindow : public QObject
{
    Q_OBJECT

    private slots:
        // A held lock would otherwise cost each test that waits on one 3s
        void initTestCase() { MainWindow::sLockWaitMs = 200; }

        void saveLoadRoundTrip();
        void twoLoginsSharingAFileKeepEachOthersTransactions();
        void saveAsReplacesAnExistingFile();
        void patronNameFromBorrowersDb();
        void earlierSessionsGroupedNewestFirst();
        void theWindowFitsASmallScreen();
        void closingWithNothingPendingDoesNotAsk();
        void closingWithPendingBarcodesCanBeRefused();
        void closingWithPendingBarcodesCanBeConfirmed();
        void closingTheFileAsksAboutPendingBarcodesEvenAfterAnUpload();
        void aFailedSaveDoesNotAddTheOtherLoginsTransactionsTwice();
        void linesThatDoNotRoundTripAreNotDuplicated();
        void replacingTheSharedFileDoesNotDeleteTheOtherLoginsTransactions();
        void anEmptiedFileDoesNotDeleteTheOtherLoginsTransactions();
        void aFileFromAnOlderReleaseDoesNotDeleteTransactions();
        void aFileCutShortDoesNotDeleteTransactions();
        void aSaveThatCannotLockStillSaves();
        void aFailedSaveAsKeepsTheOpenFile();
        void saveAsOntoTheOpenFileMerges();
        void savingNeedsOnlyWriteAccessToTheFile();
        void bothLoginsRemovingTheSameDoubleScanLeaveOne();
        void uploadResultsFollowRowsASaveMoves();
        void ownTransactionsKeepTheirOrderWhenTheClockGoesBack();
        void aFailedSaveAfterAnAddOnlyMergeDoesNotDuplicate();
        void aSaveThatFailsPartWayPutsTheFileBack();
        void aSaveThatDiesPartWayLosesNothing();
        void aFullDiskLeavesTheFileAlone();
        void writeErrorsAreReported();
        void anOlderCopyPutBackDoesNotDeleteNewerTransactions();
        void aFileCutShortDoesNotDeleteAnotherWindowsTransactions();
        void anOlderCopyPutBackBeforeTheNewerWindowSavesDeletesNothing();
        void aDeletionOutlivesTheFileReplacingIt();
        void aDeletionOutlivesAnOldCopyPutBack();
        void theFileIsLockedWhileItIsRewritten();
        void theFileIsRewrittenInPlace();
        void aHandEditedLastLineWithoutALineBreakIsKept();
        void unicodeTextFromASpreadsheetIsRead();
        void windowsLineEndingsAndAByteOrderMarkMerge();
        void aPastedBarcodeWithALineBreakIsNotDuplicated();
        void closingAfterAFailedSaveAsks();

    private:
        void commit( MainWindow & window, const QString & line );
        QStringList disk( const QString & path );
        void writeRaw( const QString & path, const QByteArray & bytes );
        QByteArray readRaw( const QString & path );
        KocFile::Header header( const QString & path );
        void addRow( MainWindow & window, const QString & type, const QString & cardnumber,
                     const QString & barcode, const QString & payment, const QString & date );
};

void TestMainWindow::addRow( MainWindow & window, const QString & type, const QString & cardnumber,
                             const QString & barcode, const QString & payment, const QString & date )
{
    int row = window.tableWidgetHistory->rowCount();
    window.tableWidgetHistory->insertRow( row );
    window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_TYPE, new QTableWidgetItem( type ) );
    window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_DATE, new QTableWidgetItem( date ) );
    if ( ! cardnumber.isEmpty() )
        window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_CARDNUMBER, new QTableWidgetItem( cardnumber ) );
    if ( ! barcode.isEmpty() )
        window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_BARCODE, new QTableWidgetItem( barcode ) );
    if ( ! payment.isEmpty() )
        window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_PAYMENT, new QTableWidgetItem( payment ) );
}

// What a commit leaves in the table, before its save
void TestMainWindow::commit( MainWindow & window, const QString & line )
{
    window.insertHistoryRow( window.tableWidgetHistory->rowCount(), line );
}

// The transaction lines on disk, read without the code under test. As
// text, the Windows build ends its lines with CRLF
QStringList TestMainWindow::disk( const QString & path )
{
    QFile file( path );
    if ( ! file.open( QIODevice::ReadOnly | QIODevice::Text ) ) return { "<unreadable>" };
    QStringList lines = QString::fromUtf8( file.readAll() ).split( "\n", Qt::SkipEmptyParts );
    if ( ! lines.isEmpty() ) lines.removeFirst();
    return lines;
}

void TestMainWindow::writeRaw( const QString & path, const QByteArray & bytes )
{
    QFile file( path );
    QVERIFY( file.open( QIODevice::WriteOnly ) );
    file.write( bytes );
}

QByteArray TestMainWindow::readRaw( const QString & path )
{
    QFile file( path );
    if ( ! file.open( QIODevice::ReadOnly ) ) return QByteArray();
    return file.readAll();
}

KocFile::Header TestMainWindow::header( const QString & path )
{
    return KocFile::parseHeader( QString::fromUtf8( readRaw( path ) ).section( '\n', 0, 0 ).trimmed() );
}

void TestMainWindow::saveLoadRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "roundtrip.koc" );

    MainWindow saver;
    addRow( saver, "issue", "23529001000463", "31000000123456", "", "2026-07-23 10-15-30 000" );
    addRow( saver, "return", "", "31000000654321", "", "2026-07-23 10-16-00 000" );
    addRow( saver, "payment", "23529001000463", "", "5.00", "2026-07-23 10-17-00 000" );

    saver.saveFile( path );

    // The written file is the wire format Koha parses
    QFile file( path );
    QVERIFY( file.open( QIODevice::ReadOnly | QIODevice::Text ) );
    QStringList lines = QString::fromUtf8( file.readAll() ).split( "\n", Qt::SkipEmptyParts );
    QCOMPARE( lines.count(), 4 );
    QVERIFY( lines.at( 0 ).startsWith( "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=" ) );
    QCOMPARE( lines.at( 1 ), QString( "2026-07-23 10-15-30 000\tissue\t23529001000463\t31000000123456" ) );
    QCOMPARE( lines.at( 2 ), QString( "2026-07-23 10-16-00 000\treturn\t31000000654321" ) );
    QCOMPARE( lines.at( 3 ), QString( "2026-07-23 10-17-00 000\tpayment\t23529001000463\t5.00" ) );

    // And loading it back rebuilds the same table
    MainWindow loader;
    loader.loadFile( path );

    QCOMPARE( loader.tableWidgetHistory->rowCount(), 3 );
    QCOMPARE( loader.tableWidgetHistory->item( 0, MainWindow::COLUMN_TYPE )->text(), QString( "issue" ) );
    QCOMPARE( loader.tableWidgetHistory->item( 0, MainWindow::COLUMN_CARDNUMBER )->text(), QString( "23529001000463" ) );
    QCOMPARE( loader.tableWidgetHistory->item( 0, MainWindow::COLUMN_BARCODE )->text(), QString( "31000000123456" ) );
    QCOMPARE( loader.tableWidgetHistory->item( 1, MainWindow::COLUMN_TYPE )->text(), QString( "return" ) );
    QCOMPARE( loader.tableWidgetHistory->item( 1, MainWindow::COLUMN_BARCODE )->text(), QString( "31000000654321" ) );
    QCOMPARE( loader.tableWidgetHistory->item( 2, MainWindow::COLUMN_TYPE )->text(), QString( "payment" ) );
    QCOMPARE( loader.tableWidgetHistory->item( 2, MainWindow::COLUMN_PAYMENT )->text(), QString( "5.00" ) );

    // Loaded rows have no upload status yet
    QVERIFY( ! loader.tableWidgetHistory->item( 0, MainWindow::COLUMN_STATUS ) );
}

// The ticket that prompted this: two staff, each logged in to their
// own account on one circulation computer, both have the shared file
// open. Each save used to write out only that window's rows, erasing
// what the other had committed
void TestMainWindow::twoLoginsSharingAFileKeepEachOthersTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    addRow( first, "return", "", "31000000000001", "", "2026-12-01 09-00-00 000" );
    first.saveFile( path );

    MainWindow second;
    second.loadFile( path );
    QCOMPARE( second.tableWidgetHistory->rowCount(), 1 );

    // Both commit something without seeing the other's work
    addRow( first, "return", "", "31000000000002", "", "2026-12-01 09-05-00 000" );
    first.saveFile( path );
    addRow( second, "issue", "23529001000463", "31000000000003", "", "2026-12-01 09-10-00 000" );
    second.saveFile( path );

    QFile file( path );
    QVERIFY( file.open( QIODevice::ReadOnly | QIODevice::Text ) );
    QStringList lines = QString::fromUtf8( file.readAll() ).split( "\n", Qt::SkipEmptyParts );
    file.close();
    QCOMPARE( lines.count(), 4 );
    QCOMPARE( lines.at( 1 ), QString( "2026-12-01 09-00-00 000\treturn\t31000000000001" ) );
    QCOMPARE( lines.at( 2 ), QString( "2026-12-01 09-05-00 000\treturn\t31000000000002" ) );
    QCOMPARE( lines.at( 3 ), QString( "2026-12-01 09-10-00 000\tissue\t23529001000463\t31000000000003" ) );

    // The second window now shows the first's return, in date order
    QCOMPARE( second.tableWidgetHistory->rowCount(), 3 );
    QCOMPARE( second.tableWidgetHistory->item( 1, MainWindow::COLUMN_BARCODE )->text(), QString( "31000000000002" ) );

    // A deletion in one window carries over when the other saves next
    second.tableWidgetHistory->removeRow( 0 );
    second.saveFile( path );
    addRow( first, "return", "", "31000000000004", "", "2026-12-01 09-15-00 000" );
    first.saveFile( path );

    QCOMPARE( first.historyLines(), QStringList( {
        "2026-12-01 09-05-00 000\treturn\t31000000000002",
        "2026-12-01 09-10-00 000\tissue\t23529001000463\t31000000000003",
        "2026-12-01 09-15-00 000\treturn\t31000000000004",
    } ) );

    QStringList onDisk;
    QVERIFY( first.readTransactionLines( path, onDisk ) );
    QCOMPARE( onDisk, first.historyLines() );
}

void TestMainWindow::saveAsReplacesAnExistingFile()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "replace.koc" );

    MainWindow other;
    addRow( other, "return", "", "31000000000001", "", "2026-12-01 09-00-00 000" );
    other.saveFile( path );

    MainWindow window;
    addRow( window, "return", "", "31000000000002", "", "2026-12-01 09-05-00 000" );
    window.saveFile( path, false );

    QStringList onDisk;
    QVERIFY( window.readTransactionLines( path, onDisk ) );
    QCOMPARE( onDisk, QStringList( { "2026-12-01 09-05-00 000\treturn\t31000000000002" } ) );
}

void TestMainWindow::patronNameFromBorrowersDb()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );

    // A borrowers database with a single patron in it
    QString dbPath = dir.filePath( "borrowers.db" );
    KohaPatron patron;
    patron.borrowernumber = "1";
    patron.cardnumber = "23529001000463";
    patron.firstname = "Edna";
    patron.surname = "Acosta";
    QString error;
    QVERIFY2( BorrowersDb::write( dbPath, { patron }, {}, &error ), qPrintable( error ) );

    QString path = dir.filePath( "names.koc" );
    MainWindow saver;
    addRow( saver, "issue", "23529001000463", "31000000123456", "", "2026-09-03 10-15-30 000" );
    addRow( saver, "return", "", "31000000654321", "", "2026-09-03 10-16-00 000" );
    addRow( saver, "issue", "NOSUCHCARD", "31000000111111", "", "2026-09-03 10-17-00 000" );
    saver.saveFile( path );

    // The file doesn't carry names, they come from the database on load
    MainWindow loader;
    loader.borrowersDbFilePath = dbPath;
    loader.loadFile( path );

    QCOMPARE( loader.tableWidgetHistory->item( 0, MainWindow::COLUMN_NAME )->text(), QString( "Edna Acosta" ) );
    QVERIFY( ! loader.tableWidgetHistory->item( 1, MainWindow::COLUMN_NAME ) );
    QCOMPARE( loader.tableWidgetHistory->item( 2, MainWindow::COLUMN_NAME )->text(), QString() );

    // Let go of the file so the temporary directory can be removed
    QSqlDatabase::database( QSqlDatabase::defaultConnection, false ).close();
}

void TestMainWindow::earlierSessionsGroupedNewestFirst()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "sessions.koc" );

    MainWindow saver;
    addRow( saver, "issue", "CARDA", "31000000000001", "", "2026-09-03 11-58-02 000" );
    addRow( saver, "issue", "CARDA", "31000000000002", "", "2026-09-03 11-58-02 000" );
    addRow( saver, "return", "", "31000000000003", "", "2026-09-03 12-00-00 000" );
    addRow( saver, "payment", "CARDA", "", "5.00", "2026-09-03 12-05-00 000" );
    // Stamped a few milliseconds apart, the way 2.4.0 and earlier wrote a batch
    addRow( saver, "issue", "CARDB", "31000000000004", "", "2026-09-03 12-10-30 000" );
    addRow( saver, "issue", "CARDB", "31000000000005", "", "2026-09-03 12-10-30 004" );
    addRow( saver, "issue", "CARDB", "31000000000006", "", "2026-09-03 12-10-30 009" );
    saver.saveFile( path );

    MainWindow loader;
    loader.loadFile( path );

    // Newest batch first, opened; the older one closed
    QTreeWidget *issues = loader.treeWidgetIssuesSessions;
    QCOMPARE( issues->topLevelItemCount(), 2 );
    QCOMPARE( issues->topLevelItem( 0 )->text( 0 ), QString( "2026-09-03 12:10:30" ) );
    QCOMPARE( issues->topLevelItem( 0 )->text( 1 ), QString( "CARDB" ) );
    QCOMPARE( issues->topLevelItem( 0 )->text( 3 ), QString( "3 items" ) );
    QCOMPARE( issues->topLevelItem( 0 )->childCount(), 3 );
    QCOMPARE( issues->topLevelItem( 0 )->child( 2 )->text( 0 ), QString( "31000000000006" ) );
    QVERIFY( issues->topLevelItem( 0 )->isExpanded() );
    QCOMPARE( issues->topLevelItem( 1 )->text( 1 ), QString( "CARDA" ) );
    QCOMPARE( issues->topLevelItem( 1 )->childCount(), 2 );
    QVERIFY( ! issues->topLevelItem( 1 )->isExpanded() );

    // Returns have their own list, the payment appears in neither
    QTreeWidget *returns = loader.treeWidgetReturnsSessions;
    QCOMPARE( returns->topLevelItemCount(), 1 );
    QCOMPARE( returns->topLevelItem( 0 )->text( 0 ), QString( "2026-09-03 12:00:00" ) );
    QCOMPARE( returns->topLevelItem( 0 )->childCount(), 1 );

    // Closing the file clears both lists
    loader.closeFile( true );
    QCOMPARE( issues->topLevelItemCount(), 0 );
    QCOMPARE( returns->topLevelItemCount(), 0 );
}

void TestMainWindow::theWindowFitsASmallScreen()
{
    MainWindow window;

    // A 300 pixel floor here used to set the minimum height of the whole
    // window, leaving the buttons off the bottom of a small screen
    QCOMPARE( window.borrowerDetailsCurrentIssues->minimumHeight(), 0 );

    // The borrower details are six stacked group boxes and will always want
    // more height than a small screen has, so they scroll rather than hold
    // the window open
    QScrollArea *area = window.findChild<QScrollArea *>( "scrollAreaBorrowerDetails" );
    QVERIFY2( area, "the borrower details column has to stay inside a scroll area" );
    QVERIFY( area->isAncestorOf( window.groupBoxBorrowerDetails ) );

    // A maximized window on a 1280x720 screen gets about 649 pixels once the
    // taskbar and the caption are gone. This measures 619, and the bound is
    // loose because font metrics differ between the three CI runners.
    int minimum = window.minimumSizeHint().height();
    QVERIFY2( minimum < 700, qPrintable( QString("window minimum height is %1").arg( minimum ) ) );
}

void TestMainWindow::closingWithNothingPendingDoesNotAsk()
{
    MainWindow window;
    window.show();

    // Set to answer No, so an unexpected prompt can't slip past
    MessageBoxAnswer answer( QMessageBox::No );

    QVERIFY( window.close() );
    QCOMPARE( answer.answered(), 0 );
}

void TestMainWindow::closingWithPendingBarcodesCanBeRefused()
{
    MainWindow window;
    window.show();
    window.listWidgetIssuesScannedBarcodes->addItem( "31000000000001" );
    window.listWidgetReturnsScannedBarcodes->addItem( "31000000000002" );

    MessageBoxAnswer answer( QMessageBox::No );

    QVERIFY( ! window.close() );
    QCOMPARE( answer.answered(), 1 );

    // Both tabs count toward the total, not just the one in front
    QVERIFY2( answer.text().contains( "2" ), qPrintable( answer.text() ) );

    // Refusing leaves the window and the barcodes exactly as they were
    QVERIFY( window.isVisible() );
    QCOMPARE( window.listWidgetIssuesScannedBarcodes->count(), 1 );
    QCOMPARE( window.listWidgetReturnsScannedBarcodes->count(), 1 );
}

void TestMainWindow::closingWithPendingBarcodesCanBeConfirmed()
{
    MainWindow window;
    window.show();
    window.listWidgetReturnsScannedBarcodes->addItem( "31000000000003" );

    MessageBoxAnswer answer( QMessageBox::Yes );

    QVERIFY( window.close() );
    QCOMPARE( answer.answered(), 1 );
}

void TestMainWindow::closingTheFileAsksAboutPendingBarcodesEvenAfterAnUpload()
{
    // A finished upload closes the file with the confirmation skipped,
    // because the transactions it uploaded are already on disk. Barcodes
    // scanned since then are not, so they still get a question
    MainWindow window;
    addRow( window, "issue", "CARDA", "31000000000001", "", "2026-09-03 11-58-02 000" );
    window.listWidgetReturnsScannedBarcodes->addItem( "31000000000009" );

    MessageBoxAnswer answer( QMessageBox::No );

    QVERIFY( ! window.closeFile( true ) );
    QCOMPARE( answer.answered(), 1 );
    QCOMPARE( window.tableWidgetHistory->rowCount(), 1 );
    QCOMPARE( window.listWidgetReturnsScannedBarcodes->count(), 1 );

    // With nothing scanned it stays silent, the way the upload flow needs
    window.listWidgetReturnsScannedBarcodes->clear();
    MessageBoxAnswer again( QMessageBox::No );

    QVERIFY( window.closeFile( true ) );
    QCOMPARE( again.answered(), 0 );
    QCOMPARE( window.tableWidgetHistory->rowCount(), 0 );
}

// A save reads the file and merges in what the other login added before
// it writes. When the write then fails, the next save must not take
// those lines for new and add them again: a payment taken three times
void TestMainWindow::aFailedSaveDoesNotAddTheOtherLoginsTransactionsTwice()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    QVERIFY( first.saveFile( path ) );

    MainWindow second;
    second.loadFile( path );

    commit( first, B );
    QVERIFY( first.saveFile( path ) );

    // The second login can read the file but not write it
    QVERIFY( QFile::setPermissions( path, READ_ONLY ) );
    commit( second, C );
    for ( int attempt = 0; attempt < 2; attempt++ ) {
        MessageBoxAnswer answer( QMessageBox::Ok );
        QVERIFY( ! second.saveFile( path ) );
        QCOMPARE( answer.answered(), 1 );
    }
    QCOMPARE( second.historyLines(), QStringList( { A, B, C } ) );

    QVERIFY( QFile::setPermissions( path, READ_WRITE ) );
    commit( second, D );
    QVERIFY( second.saveFile( path ) );

    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
    QCOMPARE( second.historyLines(), QStringList( { A, B, C, D } ) );
}

// A line with a trailing tab, as a spreadsheet leaves a short row when
// someone fixes the file up in one. The table writes it back without
// the tab, and each window must see that as the same transaction
void TestMainWindow::linesThatDoNotRoundTripAreNotDuplicated()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "edited.koc" );
    writeRaw( path, "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0\r\n" + ( A + "\t\r\n" ).toUtf8() );

    MainWindow first;
    first.loadFile( path );
    MainWindow second;
    second.loadFile( path );

    commit( first, B );
    QVERIFY( first.saveFile( path ) );
    commit( second, C );
    QVERIFY( second.saveFile( path ) );
    QVERIFY( first.saveFile( path ) );

    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C } ) );
    QCOMPARE( second.historyLines(), QStringList( { A, B, C } ) );
}

// Save As over the shared file writes only that window's rows. To the
// windows that still have the file open those are not deletions: their
// next save puts back what they had
void TestMainWindow::replacingTheSharedFileDoesNotDeleteTheOtherLoginsTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );

    MainWindow other;
    commit( other, C );
    QVERIFY( other.saveFile( path, false ) );
    QCOMPARE( disk( path ), QStringList( { C } ) );

    commit( first, D );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D } ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );

    // From here the two are in step again, so a deletion carries over
    QVERIFY( other.saveFile( path ) );
    QCOMPARE( other.historyLines(), QStringList( { A, B, C, D } ) );
    other.tableWidgetHistory->removeRow( 0 );
    QVERIFY( other.saveFile( path ) );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { B, C, D } ) );
    QVERIFY2( first.statusBar()->currentMessage().contains( "1 transaction(s) another login deleted" ),
              qPrintable( first.statusBar()->currentMessage() ) );
}

void TestMainWindow::anEmptiedFileDoesNotDeleteTheOtherLoginsTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );

    // Found empty, the way an interrupted write leaves it
    writeRaw( path, QByteArray() );

    commit( second, C );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, C } ) );

    commit( first, D );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D } ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
}

// A window still running 2.6.0 overwrites the file without merging and
// records no deletions. This release can't stop it, but mustn't follow it
void TestMainWindow::aFileFromAnOlderReleaseDoesNotDeleteTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    commit( window, B );
    QVERIFY( window.saveFile( path ) );

    writeRaw( path, "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0\n" + ( C + "\n" ).toUtf8() );

    QVERIFY( window.saveFile( path ) );
    QCOMPARE( window.historyLines(), QStringList( { A, B, C } ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );
}

// Lines missing from a file that wasn't written out completely weren't
// deleted, whether the header's count gives it away or the last line
// stops mid way
void TestMainWindow::aFileCutShortDoesNotDeleteTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    commit( window, B );
    commit( window, C );
    QVERIFY( window.saveFile( path ) );

    QFile file( path );
    QVERIFY( file.open( QIODevice::ReadOnly ) );
    QByteArray whole = file.readAll();
    file.close();

    // Ends after A
    writeRaw( path, whole.left( whole.indexOf( B.toUtf8() ) ) );
    QVERIFY( window.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );

    // Ends part way through C, which mustn't come back as a transaction
    QVERIFY( file.open( QIODevice::ReadOnly ) );
    whole = file.readAll();
    file.close();
    writeRaw( path, whole.left( whole.indexOf( C.toUtf8() ) + 12 ) );
    QVERIFY( window.saveFile( path ) );
    QCOMPARE( window.historyLines(), QStringList( { A, B, C } ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );
}

// Another window's save holds the lock. Rather than refuse to save, the
// save goes ahead. Reading that save half done can't make it drop a
// line, only a recorded deletion does that
void TestMainWindow::aSaveThatCannotLockStillSaves()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    second.tableWidgetHistory->removeRow( 1 );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A } ) );

    {
        KocFileLock held( path );
        QVERIFY( held.lock( 0, false ) );
        commit( first, C );
        QVERIFY( first.saveFile( path ) );
        QCOMPARE( disk( path ), QStringList( { A, C } ) );

        // What a read part way through another window's write sees
        QByteArray whole = readRaw( path );
        writeRaw( path, whole.left( whole.indexOf( C.toUtf8() ) ) );
        commit( first, D );
        QVERIFY( first.saveFile( path ) );
    }
    QCOMPARE( disk( path ), QStringList( { A, C, D } ) );
    QCOMPARE( first.historyLines(), QStringList( { A, C, D } ) );

    // A deletion still carries over
    QVERIFY( second.saveFile( path ) );
    second.tableWidgetHistory->removeRow( 1 );
    QVERIFY( second.saveFile( path ) );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, D } ) );
    QCOMPARE( disk( path ), QStringList( { A, D } ) );
}

// The Save As write fails, so the window carries on with the file it had
void TestMainWindow::aFailedSaveAsKeepsTheOpenFile()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString shared = dir.filePath( "shared.koc" );
    QString yesterday = dir.filePath( "yesterday.koc" );

    MainWindow old;
    commit( old, E );
    QVERIFY( old.saveFile( yesterday ) );

    MainWindow window;
    commit( window, A );
    QVERIFY( window.saveFile( shared ) );
    window.mFilePath = shared;
    commit( window, B );
    QVERIFY( window.saveFile( shared ) );

    QVERIFY( QFile::setPermissions( yesterday, READ_ONLY ) );
    {
        FileDialogAnswer pick( yesterday );
        MessageBoxAnswer answer( QMessageBox::Yes );
        window.saveFileAs();
        QCOMPARE( answer.answered(), 2 );   // replace it?, then the error
    }
    QVERIFY( QFile::setPermissions( yesterday, READ_WRITE ) );
    QCOMPARE( window.mFilePath, shared );
    QCOMPARE( disk( yesterday ), QStringList( { E } ) );
    QVERIFY( ! QFile::exists( yesterday + ".saving" ) );

    commit( window, C );
    window.saveFile();
    QCOMPARE( window.historyLines(), QStringList( { A, B, C } ) );
    QCOMPARE( disk( shared ), QStringList( { A, B, C } ) );

    // Cancelling the dialog leaves the file alone too
    {
        FileDialogAnswer cancel{ QString() };
        window.saveFileAs();
    }
    QCOMPARE( window.mFilePath, shared );
}

// The failed save message says to use Save As. Once the drive is back,
// picking the same file again is a save like any other
void TestMainWindow::saveAsOntoTheOpenFileMerges()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );

    commit( second, C );
    {
        FileDialogAnswer pick( path );
        MessageBoxAnswer answer( QMessageBox::Yes );
        second.saveFileAs();
    }
    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );

    commit( first, D );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D } ) );
}

// A folder staff can write the file in but not add files to or delete
// them from, as a shared folder with the sticky bit is to every login
// but the file's owner. The save still works, and leaves the file's
// permissions as they were set
void TestMainWindow::savingNeedsOnlyWriteAccessToTheFile()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    QVERIFY( window.saveFile( path ) );

    QFileDevice::Permissions shared = READ_WRITE | QFileDevice::WriteGroup | QFileDevice::WriteOther;
    QVERIFY( QFile::setPermissions( path, shared ) );
    QFileDevice::Permissions folder = QFile::permissions( dir.path() );
    QVERIFY( QFile::setPermissions( dir.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner
                                                | QFileDevice::ReadUser | QFileDevice::ExeUser ) );

    commit( window, B );
    bool saved = window.saveFile( path );
    QFileDevice::Permissions after = QFile::permissions( path );
    QStringList lines = disk( path );
    QVERIFY( QFile::setPermissions( dir.path(), folder ) );

    QVERIFY( saved );
    QCOMPARE( lines, QStringList( { A, B } ) );
    QCOMPARE( after, shared );
}

void TestMainWindow::bothLoginsRemovingTheSameDoubleScanLeaveOne()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, A );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );

    second.tableWidgetHistory->removeRow( 1 );
    QVERIFY( second.saveFile( path ) );
    first.tableWidgetHistory->removeRow( 1 );
    QVERIFY( first.saveFile( path ) );

    QCOMPARE( disk( path ), QStringList( { A } ) );
    QCOMPARE( first.historyLines(), QStringList( { A } ) );
}

// An upload is under way when a save adds a row above the ones it
// tracks and removes another. Each result still lands on its own row
void TestMainWindow::uploadResultsFollowRowsASaveMoves()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, B );
    commit( first, C );
    commit( first, D );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    second.tableWidgetHistory->removeRow( 1 );   // C
    commit( second, A );                       // dated before them all
    QVERIFY( second.saveFile( path ) );

    // As uploadToKoha() maps B, C and D
    for ( int row = 0; row < 3; row++ ) {
        first.mUploadRowMap.append( QPersistentModelIndex( first.tableWidgetHistory->model()->index( row, 0 ) ) );
    }
    first.mUploadRunning = true;

    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, D } ) );

    first.uploadTransactionResult( 0, true, QString() );
    first.uploadTransactionResult( 1, true, QString() );
    first.uploadTransactionResult( 2, false, "Item not found" );
    first.mUploadRunning = false;

    QVERIFY( ! first.tableWidgetHistory->item( 0, MainWindow::COLUMN_STATUS ) );
    QCOMPARE( first.tableWidgetHistory->item( 1, MainWindow::COLUMN_STATUS )->text(), QString( "sent" ) );
    QCOMPARE( first.tableWidgetHistory->item( 2, MainWindow::COLUMN_STATUS )->text(), QString( "Item not found" ) );
}

// The clock is set back a few minutes between a return and the checkout
// that followed it. The file keeps the order they happened in
void TestMainWindow::ownTransactionsKeepTheirOrderWhenTheClockGoesBack()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "solo.koc" );

    const QString returned = "2026-12-01 10-03-00 000\treturn\t31000000000001";
    const QString issued = "2026-12-01 10-01-00 000\tissue\t23529001000463\t31000000000001";

    MainWindow window;
    commit( window, returned );
    QVERIFY( window.saveFile( path ) );
    commit( window, issued );
    QVERIFY( window.saveFile( path ) );

    QCOMPARE( disk( path ), QStringList( { returned, issued } ) );
}

// The save before this one only added, a 2.6.0 window having rewritten
// the file, and then couldn't write. The next save mustn't take lines
// this window already has for ones another login added
void TestMainWindow::aFailedSaveAfterAnAddOnlyMergeDoesNotDuplicate()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );

    writeRaw( path, "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0\n" + ( A + "\n" ).toUtf8() );

    QVERIFY( QFile::setPermissions( path, READ_ONLY ) );
    commit( first, C );
    {
        MessageBoxAnswer answer( QMessageBox::Ok );
        QVERIFY( ! first.saveFile( path ) );
    }
    QVERIFY( QFile::setPermissions( path, READ_WRITE ) );

    QVERIFY( second.saveFile( path ) );
    commit( first, D );
    QVERIFY( first.saveFile( path ) );

    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D } ) );
}

// The file is emptied and the write then fails, a full disk or a share
// dropping. What the file held goes back, nothing is added twice after,
// and the other window still gets the new line from the copy beside it
void TestMainWindow::aSaveThatFailsPartWayPutsTheFileBack()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    QByteArray before = readRaw( path );

    commit( first, C );
    MainWindow::sWriteHook = []( const QString & ) { return false; };
    {
        MessageBoxAnswer answer( QMessageBox::Ok );
        QVERIFY( ! first.saveFile( path ) );
        QCOMPARE( answer.answered(), 1 );
    }
    MainWindow::sWriteHook = nullptr;
    QCOMPARE( readRaw( path ), before );

    commit( second, D );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
    QVERIFY( ! QFile::exists( path + ".saving" ) );

    commit( first, E );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D, E } ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D, E } ) );
}

// The process dies, or the power goes, after the file is emptied and
// before it's rewritten. Lines a login that has since closed saved
// earlier, and the dead window's new ones, all come back
void TestMainWindow::aSaveThatDiesPartWayLosesNothing()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    {
        MainWindow closed;
        commit( closed, A );
        commit( closed, B );
        QVERIFY( closed.saveFile( path ) );
    }
    MainWindow other;
    other.loadFile( path );

    // What a crash at that point leaves on disk
    QByteArray copy;
    {
        MainWindow dies;
        dies.loadFile( path );
        commit( dies, C );
        MainWindow::sWriteHook = [&copy]( const QString & name ) {
            copy = QFile( name + ".saving" ).exists() ? QByteArray() : QByteArray( "missing" );
            QFile saving( name + ".saving" );
            if ( saving.open( QIODevice::ReadOnly ) ) copy = saving.readAll();
            return true;
        };
        QVERIFY( dies.saveFile( path ) );
        MainWindow::sWriteHook = nullptr;
    }
    QVERIFY( copy.contains( C.toUtf8() ) );
    writeRaw( path, QByteArray() );
    writeRaw( path + ".saving", copy );

    // A window opening the file now sees all of it
    MainWindow opening;
    opening.loadFile( path );
    QCOMPARE( opening.historyLines(), QStringList( { A, B, C } ) );

    commit( other, D );
    QVERIFY( other.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
    QVERIFY( ! QFile::exists( path + ".saving" ) );

    // And the windows are back in step: a deletion carries over
    QVERIFY( opening.saveFile( path ) );
    opening.tableWidgetHistory->removeRow( 0 );
    QVERIFY( opening.saveFile( path ) );
    QVERIFY( other.saveFile( path ) );
    QCOMPARE( other.historyLines(), QStringList( { B, C, D } ) );
}

// Too little room even for the copy: the file isn't touched at all
void TestMainWindow::aFullDiskLeavesTheFileAlone()
{
#ifndef Q_OS_UNIX
    QSKIP( "needs a file size limit" );
#else
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    commit( window, B );
    QVERIFY( window.saveFile( path ) );
    QByteArray before = readRaw( path );

    commit( window, C );
    struct rlimit saved;
    QVERIFY( getrlimit( RLIMIT_FSIZE, &saved ) == 0 );
    struct rlimit limit = saved;
    limit.rlim_cur = before.size();
    void ( *previous )( int ) = std::signal( SIGXFSZ, SIG_IGN );
    QVERIFY( setrlimit( RLIMIT_FSIZE, &limit ) == 0 );
    bool ok;
    {
        MessageBoxAnswer answer( QMessageBox::Ok );
        ok = window.saveFile( path );
    }
    setrlimit( RLIMIT_FSIZE, &saved );
    std::signal( SIGXFSZ, previous );

    QVERIFY( ! ok );
    QCOMPARE( readRaw( path ), before );

    QVERIFY( window.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );
#endif
}

void TestMainWindow::writeErrorsAreReported()
{
#ifndef Q_OS_LINUX
    QSKIP( "needs /dev/full" );
#else
    MainWindow window;
    commit( window, A );
    MessageBoxAnswer answer( QMessageBox::Ok );
    QVERIFY( ! window.saveFile( "/dev/full", false ) );
    QCOMPARE( answer.answered(), 1 );
#endif
}

// Someone copies the file to a USB stick, and later copies it back over
// the shared one. Nothing committed since was deleted
void TestMainWindow::anOlderCopyPutBackDoesNotDeleteNewerTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    QByteArray copy = readRaw( path );

    commit( first, B );
    commit( first, C );
    QVERIFY( first.saveFile( path ) );
    commit( second, D );
    QVERIFY( second.saveFile( path ) );

    writeRaw( path, copy );

    commit( first, E );
    QVERIFY( first.saveFile( path ) );
    QVERIFY( second.saveFile( path ) );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D, E } ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D, E } ) );
    QCOMPARE( second.historyLines(), QStringList( { A, B, C, D, E } ) );
}

// One window finds the file cut short and puts back what it lacks. The
// other window, which saved more since, loses nothing either
void TestMainWindow::aFileCutShortDoesNotDeleteAnotherWindowsTransactions()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    commit( first, C );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    commit( second, D );
    QVERIFY( second.saveFile( path ) );

    QByteArray whole = readRaw( path );
    writeRaw( path, whole.left( whole.indexOf( B.toUtf8() ) ) );

    QVERIFY( first.saveFile( path ) );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
    QCOMPARE( second.historyLines(), QStringList( { A, B, C, D } ) );
}

// An old copy is put back, and the window that last saw that copy saves
// first. To it nothing is amiss, but the window that saved after the
// copy was taken mustn't take what the copy lacks as deleted
void TestMainWindow::anOlderCopyPutBackBeforeTheNewerWindowSavesDeletesNothing()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    MainWindow second;
    commit( first, A );
    QVERIFY( first.saveFile( path ) );
    QByteArray copy = readRaw( path );
    commit( second, B );
    QVERIFY( second.saveFile( path ) );

    writeRaw( path, copy );

    commit( first, C );
    QVERIFY( first.saveFile( path ) );
    commit( second, D );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( second.historyLines(), QStringList( { A, B, C, D } ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C, D } ) );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, B, C, D } ) );
}

// A deletion recorded in a file that's then replaced lives on in the
// windows that saw it, and their next save records it again
void TestMainWindow::aDeletionOutlivesTheFileReplacingIt()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );
    MainWindow third;
    third.loadFile( path );

    first.tableWidgetHistory->removeRow( 1 );
    QVERIFY( first.saveFile( path ) );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( second.historyLines(), QStringList( { A } ) );

    // Gone, B and the record of its deletion with it
    writeRaw( path, "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0\n" + ( A + "\n" ).toUtf8() );
    QVERIFY( header( path ).deleted.isEmpty() );

    QVERIFY( second.saveFile( path ) );
    QCOMPARE( header( path ).deleted, KocFile::withDeleted( {}, { B } ) );
    QVERIFY( third.saveFile( path ) );
    QCOMPARE( third.historyLines(), QStringList( { A } ) );
    QCOMPARE( disk( path ), QStringList( { A } ) );
}

// The window that deleted B doesn't take it back from an old copy put
// back. The other window, which never saw the deletion, does until the
// first one's next save records it again
void TestMainWindow::aDeletionOutlivesAnOldCopyPutBack()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, B );
    QVERIFY( first.saveFile( path ) );
    QByteArray copy = readRaw( path );
    MainWindow second;
    second.loadFile( path );

    first.tableWidgetHistory->removeRow( 1 );
    QVERIFY( first.saveFile( path ) );
    writeRaw( path, copy );

    commit( second, C );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, B, C } ) );

    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { A, C } ) );
    QCOMPARE( disk( path ), QStringList( { A, C } ) );
    QVERIFY( second.saveFile( path ) );
    QCOMPARE( second.historyLines(), QStringList( { A, C } ) );
}

// While the file is emptied and rewritten no other window can lock it,
// so none reads it half written
void TestMainWindow::theFileIsLockedWhileItIsRewritten()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    QVERIFY( window.saveFile( path ) );

    bool lockedOut = false;
    MainWindow::sWriteHook = [&lockedOut]( const QString & name ) {
        KocFileLock other( name );
        lockedOut = ! other.lock( 0, false );
        return true;
    };
    commit( window, B );
    QVERIFY( window.saveFile( path ) );
    MainWindow::sWriteHook = nullptr;

    QVERIFY( lockedOut );

    // And once the save is over, it's free
    KocFileLock after( path );
    QVERIFY( after.lock( 0, false ) );
}

// A file renamed into place is a new file, owned by whoever saved it and
// without the permissions the old one was given. Something holding the
// file open sees the new content only if it's the same file
void TestMainWindow::theFileIsRewrittenInPlace()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    QVERIFY( window.saveFile( path ) );

    QFile held( path );
    QVERIFY( held.open( QIODevice::ReadOnly ) );

    commit( window, B );
    QVERIFY( window.saveFile( path ) );

    QVERIFY( held.seek( 0 ) );
    QVERIFY( held.readAll().contains( B.toUtf8() ) );
}

// Fixed up by hand, the last line typed without pressing Enter after it
void TestMainWindow::aHandEditedLastLineWithoutALineBreakIsKept()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "edited.koc" );
    writeRaw( path, "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0\n" + ( A + "\n" + C ).toUtf8() );

    MainWindow window;
    window.loadFile( path );
    QCOMPARE( window.historyLines(), QStringList( { A, C } ) );

    commit( window, D );
    QVERIFY( window.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, C, D } ) );
}

void TestMainWindow::unicodeTextFromASpreadsheetIsRead()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "unicode.koc" );

    QString text = "Version=1.0\tGenerator=kocDesktop\tGeneratorVersion=2.6.0\r\n" + A + "\r\n" + C + "\r\n";
    QStringEncoder encoder( QStringConverter::Utf16LE, QStringConverter::Flag::WriteBom );
    writeRaw( path, encoder.encode( text ) );

    MainWindow window;
    window.loadFile( path );
    QCOMPARE( window.historyLines(), QStringList( { A, C } ) );

    QVERIFY( window.saveFile( path ) );
    QCOMPARE( disk( path ), QStringList( { A, C } ) );
}

// As the Windows build writes every file, and as an editor that adds a
// byte order mark leaves one
void TestMainWindow::windowsLineEndingsAndAByteOrderMarkMerge()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    commit( first, A );
    commit( first, C );
    QVERIFY( first.saveFile( path ) );
    MainWindow second;
    second.loadFile( path );

    QByteArray raw = readRaw( path );
    raw.replace( "\r\n", "\n" ).replace( "\n", "\r\n" );
    writeRaw( path, "\xEF\xBB\xBF" + raw );

    // A deletion still carries over, and nothing doubles
    second.tableWidgetHistory->removeRow( 0 );
    QVERIFY( second.saveFile( path ) );
    commit( first, D );
    QVERIFY( first.saveFile( path ) );
    QCOMPARE( first.historyLines(), QStringList( { C, D } ) );
    QCOMPARE( disk( path ), QStringList( { C, D } ) );
}

// A barcode pasted with a line break in it
void TestMainWindow::aPastedBarcodeWithALineBreakIsNotDuplicated()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "solo.koc" );

    MainWindow window;
    addRow( window, "return", "", "31000000000001\n31000000000002", "", "2026-12-01 09-00-00 000" );
    QVERIFY( window.saveFile( path ) );
    commit( window, D );
    QVERIFY( window.saveFile( path ) );
    commit( window, E );
    QVERIFY( window.saveFile( path ) );

    QCOMPARE( disk( path ), QStringList( { "2026-12-01 09-00-00 000\treturn\t3100000000000131000000000002", D, E } ) );
    QCOMPARE( window.tableWidgetHistory->rowCount(), 3 );
    QCOMPARE( window.statusBar()->currentMessage(), QString( "File saved successfully." ) );
}

// Committed transactions are on disk, so closing usually needn't ask.
// Not when the last save failed
void TestMainWindow::closingAfterAFailedSaveAsks()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow window;
    commit( window, A );
    QVERIFY( window.saveFile( path ) );
    QVERIFY( QFile::setPermissions( path, READ_ONLY ) );
    commit( window, B );
    {
        MessageBoxAnswer answer( QMessageBox::Ok );
        QVERIFY( ! window.saveFile( path ) );
    }
    QVERIFY( QFile::setPermissions( path, READ_WRITE ) );

    {
        MessageBoxAnswer answer( QMessageBox::No );
        QVERIFY( ! window.closeFile( true ) );
        QCOMPARE( answer.answered(), 1 );
    }
    QCOMPARE( window.tableWidgetHistory->rowCount(), 2 );

    window.show();
    {
        MessageBoxAnswer answer( QMessageBox::No );
        QVERIFY( ! window.close() );
        QCOMPARE( answer.answered(), 1 );
    }

    // A save that works settles it
    QVERIFY( window.saveFile( path ) );
    MessageBoxAnswer answer( QMessageBox::No );
    QVERIFY( window.closeFile( true ) );
    QCOMPARE( answer.answered(), 0 );
}

int main( int argc, char *argv[] )
{
    // No window system needed, and keep the test's QSettings away from
    // the real application's
    if ( qEnvironmentVariable( "QT_QPA_PLATFORM" ).isEmpty() ) {
        qputenv( "QT_QPA_PLATFORM", "offscreen" );
    }

    // The Save As tests answer Qt's own file dialog
    QApplication::setAttribute( Qt::AA_DontUseNativeDialogs );

    QApplication app( argc, argv );

    // Closing a window in a test must not take the whole application
    // down with it, the close tests do exactly that
    app.setQuitOnLastWindowClosed( false );

    QCoreApplication::setOrganizationName( "Koha Offline Circulation Tests" );
    QCoreApplication::setApplicationName( "tst_mainwindow" );

    // The close tests reach writeSettings(), keep the window geometry it
    // saves in a scratch directory so runs can't affect one another
    QTemporaryDir settingsDir;
    QSettings::setDefaultFormat( QSettings::IniFormat );
    QSettings::setPath( QSettings::IniFormat, QSettings::UserScope, settingsDir.path() );

    TestMainWindow test;
    return QTest::qExec( &test, argc, argv );
}

#include "tst_mainwindow.moc"
