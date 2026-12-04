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
#include "kocfile.h"
#include "kocfilelock.h"
#include "mainwindow.h"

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

            // A box with only OK, a warning say, gets OK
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

/* Widget level tests that push transactions through the real history
 * table and the real save and load paths, the part the KocFile unit
 * tests can't see. */
class TestMainWindow : public QObject
{
    Q_OBJECT

    private slots:
        void saveLoadRoundTrip();
        void patronNameFromBorrowersDb();
        void earlierSessionsGroupedNewestFirst();
        void theWindowFitsASmallScreen();
        void closingWithNothingPendingDoesNotAsk();
        void closingWithPendingBarcodesCanBeRefused();
        void closingWithPendingBarcodesCanBeConfirmed();
        void closingTheFileAsksAboutPendingBarcodesEvenAfterAnUpload();
        void newFilesAreNamedAfterTheLogin();
        void aFileOpenInOneWindowCannotBeOpenedInAnother();
        void aWindowCanReopenItsOwnFile();
        void saveAsOntoAFileOpenElsewhereIsRefused();
        void savingAFileOpenElsewhereIsRefused();
        void mergeFilesCombinesEachLoginsFile();
        void mergeFilesWarnsAboutFilesStillOpen();
        void mergeFilesCanOpenTheResult();
        void mergeFilesWontWriteOverAFileBeingMerged();
        void mergeFilesRefusesFilesItCannotRead();

    private:
        void saveLines( MainWindow & window, const QString & path, const QStringList & lines );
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

void TestMainWindow::saveLoadRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "roundtrip.koc" );

    // The window that saved it lets go of the file once it closes
    {
        MainWindow saver;
        addRow( saver, "issue", "23529001000463", "31000000123456", "", "2026-07-23 10-15-30 000" );
        addRow( saver, "return", "", "31000000654321", "", "2026-07-23 10-16-00 000" );
        addRow( saver, "payment", "23529001000463", "", "5.00", "2026-07-23 10-17-00 000" );

        saver.saveFile( path );
    }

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
    QVERIFY( saver.closeFile( true ) );   // lets go of the file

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
    QVERIFY( saver.closeFile( true ) );   // lets go of the file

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

static const QString A = "2026-12-01 09-00-00 000\treturn\t31000000000001";
static const QString B = "2026-12-01 09-05-00 000\treturn\t31000000000002";
static const QString C = "2026-12-01 09-10-00 000\treturn\t31000000000003";
static const QString D = "2026-12-01 09-15-00 000\treturn\t31000000000004";

// A window holding these transaction lines, saved to path
void TestMainWindow::saveLines( MainWindow & window, const QString & path, const QStringList & lines )
{
    for ( const QString & line : lines ) {
        KocTransaction transaction = KocFile::parseLine( line );
        int row = window.tableWidgetHistory->rowCount();
        window.tableWidgetHistory->insertRow( row );
        window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_TYPE, new QTableWidgetItem( transaction.type ) );
        window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_DATE, new QTableWidgetItem( transaction.date ) );
        window.tableWidgetHistory->setItem( row, MainWindow::COLUMN_BARCODE, new QTableWidgetItem( transaction.barcode ) );
    }
    window.mFilePath = path;
    window.saveFile( path );
}

static QStringList linesIn( const QString & path )
{
    QFile file( path );
    if ( ! file.open( QIODevice::ReadOnly | QIODevice::Text ) ) return { "<unreadable>" };
    return KocFile::transactionLines( QString::fromUtf8( file.readAll() ) );
}

void TestMainWindow::newFilesAreNamedAfterTheLogin()
{
    const char *variable = "USER";
#ifdef Q_OS_WIN
    variable = "USERNAME";
#endif
    QByteArray saved = qgetenv( variable );
    qputenv( variable, "kkosiec" );

    MainWindow window;
    QString name = QFileInfo( window.defaultFilePath() ).fileName();

    qputenv( variable, saved );
    QVERIFY2( name.startsWith( "koha-offline-circ-kkosiec-" ) && name.endsWith( ".koc" ), qPrintable( name ) );
}

// Another login, or another window, opening the file this one has open
// is told it's in use, and keeps the file it had
void TestMainWindow::aFileOpenInOneWindowCannotBeOpenedInAnother()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "kkosiec.koc" );

    MainWindow first;
    saveLines( first, path, { A, B } );

    MainWindow second;
    {
        MessageBoxAnswer answer( QMessageBox::Ok );
        second.loadFile( path );
        QCOMPARE( answer.answered(), 1 );
        QVERIFY2( answer.text().contains( "open in another login" ), qPrintable( answer.text() ) );
    }
    QVERIFY( second.mFilePath.isEmpty() );
    QCOMPARE( second.tableWidgetHistory->rowCount(), 0 );

    // Once the first window closes it, it's free
    QVERIFY( first.closeFile( true ) );
    {
        MessageBoxAnswer answer( QMessageBox::Ok );
        second.loadFile( path );
        QCOMPARE( answer.answered(), 0 );
    }
    QCOMPARE( second.mFilePath, path );
    QCOMPARE( second.tableWidgetHistory->rowCount(), 2 );
}

void TestMainWindow::aWindowCanReopenItsOwnFile()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "own.koc" );

    MainWindow window;
    saveLines( window, path, { A } );
    {
        MessageBoxAnswer answer( QMessageBox::Yes );
        window.loadFile( path );
        QCOMPARE( answer.answered(), 1 );   // close the current file?, and no in use warning
    }
    QCOMPARE( window.mFilePath, path );
    QCOMPARE( window.tableWidgetHistory->rowCount(), 1 );

    // Still this window's
    MainWindow other;
    MessageBoxAnswer answer( QMessageBox::Ok );
    other.loadFile( path );
    QCOMPARE( answer.answered(), 1 );
    QVERIFY( other.mFilePath.isEmpty() );
}

void TestMainWindow::saveAsOntoAFileOpenElsewhereIsRefused()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString theirs = dir.filePath( "theirs.koc" );
    QString mine = dir.filePath( "mine.koc" );

    MainWindow first;
    saveLines( first, theirs, { A } );
    MainWindow second;
    saveLines( second, mine, { B } );

    {
        FileDialogAnswer pick( theirs );
        MessageBoxAnswer answer( QMessageBox::Yes );
        second.saveFileAs();
        QCOMPARE( answer.answered(), 2 );   // replace it?, then in use
    }
    QCOMPARE( second.mFilePath, mine );
    QCOMPARE( linesIn( theirs ), QStringList( { A } ) );

    // Its own file is still its own
    MainWindow third;
    MessageBoxAnswer answer( QMessageBox::Ok );
    third.loadFile( mine );
    QCOMPARE( answer.answered(), 1 );
}

void TestMainWindow::savingAFileOpenElsewhereIsRefused()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString path = dir.filePath( "shared.koc" );

    MainWindow first;
    saveLines( first, path, { A } );

    MainWindow second;
    MessageBoxAnswer answer( QMessageBox::Ok );
    saveLines( second, path, { B } );
    QCOMPARE( answer.answered(), 1 );
    QVERIFY2( answer.text().contains( "open in another login" ), qPrintable( answer.text() ) );
    QCOMPARE( linesIn( path ), QStringList( { A } ) );
}

// Two staff at one desk, each signed in as themselves, each with a file
// of their own. At the end of the day one file has them all, in order
void TestMainWindow::mergeFilesCombinesEachLoginsFile()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString morning = dir.filePath( "morning.koc" );
    QString afternoon = dir.filePath( "afternoon.koc" );
    QString merged = dir.filePath( "merged.koc" );

    {
        MainWindow first;
        saveLines( first, morning, { A, C } );
        MainWindow second;
        saveLines( second, afternoon, { B, D } );
    }

    MainWindow admin;
    {
        MessageBoxAnswer answer( QMessageBox::No );
        QVERIFY( admin.mergeFiles( { morning, afternoon }, merged ) );
        QCOMPARE( answer.answered(), 1 );   // open it now?
        QVERIFY2( answer.text().contains( "Merged 4 transaction(s) from 2 files" ), qPrintable( answer.text() ) );
    }
    QCOMPARE( linesIn( merged ), QStringList( { A, B, C, D } ) );
    QFile file( merged );
    QVERIFY( file.open( QIODevice::ReadOnly ) );
    QVERIFY( KocFile::isHeaderLine( QString::fromUtf8( file.readLine() ) ) );

    // The files merged are left as they were
    QCOMPARE( linesIn( morning ), QStringList( { A, C } ) );
    QCOMPARE( linesIn( afternoon ), QStringList( { B, D } ) );

    // Merging the merged file again with one it came from doubles nothing
    QString again = dir.filePath( "again.koc" );
    MessageBoxAnswer answer( QMessageBox::No );
    QVERIFY( admin.mergeFiles( { merged, morning }, again ) );
    QVERIFY2( answer.text().contains( "2 transaction(s) were in more than one file" ), qPrintable( answer.text() ) );
    QCOMPARE( linesIn( again ), QStringList( { A, B, C, D } ) );
}

// Someone's still at the desk with their file open: what they add after
// the merge won't be in it, so ask first
void TestMainWindow::mergeFilesWarnsAboutFilesStillOpen()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString closed = dir.filePath( "closed.koc" );
    QString open = dir.filePath( "open.koc" );
    QString merged = dir.filePath( "merged.koc" );

    {
        MainWindow first;
        saveLines( first, closed, { A } );
    }
    MainWindow second;
    saveLines( second, open, { B } );

    MainWindow admin;
    {
        MessageBoxAnswer answer( QMessageBox::No );
        QVERIFY( ! admin.mergeFiles( { closed, open }, merged ) );
        QCOMPARE( answer.answered(), 1 );
        QVERIFY2( answer.text().contains( QDir::toNativeSeparators( open ) ), qPrintable( answer.text() ) );
        QVERIFY( ! answer.text().contains( QDir::toNativeSeparators( closed ) ) );
    }
    QVERIFY( ! QFile::exists( merged ) );

    {
        MessageBoxAnswer answer( QMessageBox::Yes );
        QVERIFY( admin.mergeFiles( { closed, open }, merged ) );
        QCOMPARE( answer.answered(), 2 );   // still open, merge anyway?, then open it now?
    }
    QCOMPARE( linesIn( merged ), QStringList( { A, B } ) );
}

void TestMainWindow::mergeFilesCanOpenTheResult()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString one = dir.filePath( "one.koc" );
    QString two = dir.filePath( "two.koc" );
    QString merged = dir.filePath( "merged.koc" );
    {
        MainWindow first;
        saveLines( first, one, { A } );
        MainWindow second;
        saveLines( second, two, { B } );
    }

    MainWindow admin;
    MessageBoxAnswer answer( QMessageBox::Yes );
    QVERIFY( admin.mergeFiles( { one, two }, merged ) );
    QCOMPARE( admin.mFilePath, merged );
    QCOMPARE( admin.tableWidgetHistory->rowCount(), 2 );
}

void TestMainWindow::mergeFilesWontWriteOverAFileBeingMerged()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString one = dir.filePath( "one.koc" );
    QString two = dir.filePath( "two.koc" );
    {
        MainWindow first;
        saveLines( first, one, { A } );
        MainWindow second;
        saveLines( second, two, { B } );
    }

    MainWindow admin;
    MessageBoxAnswer answer( QMessageBox::Ok );
    QVERIFY( ! admin.mergeFiles( { one, two }, two ) );
    QCOMPARE( answer.answered(), 1 );
    QCOMPARE( linesIn( two ), QStringList( { B } ) );

    // Nor over the file this window has open
    QString mine = dir.filePath( "mine.koc" );
    saveLines( admin, mine, { C } );
    QVERIFY( ! admin.mergeFiles( { one, two }, mine ) );
    QCOMPARE( answer.answered(), 2 );
    QCOMPARE( linesIn( mine ), QStringList( { C } ) );
}

void TestMainWindow::mergeFilesRefusesFilesItCannotRead()
{
    QTemporaryDir dir;
    QVERIFY( dir.isValid() );
    QString one = dir.filePath( "one.koc" );
    QString notes = dir.filePath( "notes.koc" );
    QString merged = dir.filePath( "merged.koc" );
    {
        MainWindow first;
        saveLines( first, one, { A } );
    }
    QFile file( notes );
    QVERIFY( file.open( QIODevice::WriteOnly ) );
    file.write( "shopping list\n" );
    file.close();

    MainWindow admin;
    MessageBoxAnswer answer( QMessageBox::Ok );
    QVERIFY( ! admin.mergeFiles( { one, notes }, merged ) );
    QCOMPARE( answer.answered(), 1 );
    QVERIFY2( answer.text().contains( QDir::toNativeSeparators( notes ) ), qPrintable( answer.text() ) );
    QVERIFY( ! QFile::exists( merged ) );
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
