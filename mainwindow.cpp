/*
* Copyright 2010 Kyle M Hall <kyle.m.hall@gmail.com>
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

#include <QtWidgets>
#include <QtSql>

#include <algorithm>

#include "mainwindow.h"
#include "borrowersearch.h"
#include "kocfile.h"
#include "kocfilelock.h"
#include "kohadownload.h"
#include "kohasettingsdialog.h"
#include "kohaupload.h"
#include "updatecheck.h"
#include "updateinstaller.h"
#include "credentialstore.h"

MainWindow::MainWindow(QWidget *parent)
 : QMainWindow(parent)
{
  TITLE = "Koha Offline Circulation";
  VERSION = KOC_VERSION;
  FILE_VERSION = "1.0";
  DATETIME_FORMAT = "yyyy-MM-dd hh-mm-ss zzz";

  setupUi(this);
  setupActions();
  setupIcons();

  // The stock "OK" label doesn't say what these buttons do
  buttonBoxIssues->button( QDialogButtonBox::Ok )->setText( tr("Commit") );
  buttonBoxReturns->button( QDialogButtonBox::Ok )->setText( tr("Commit") );

  mRecentFilesMenu = new QMenu( this );
  actionOpen_Recent->setMenu( mRecentFilesMenu );
  updateRecentFilesMenu();

  mKohaDownload = new KohaDownload( this );
  connect( mKohaDownload, SIGNAL( progress( const QString & ) ),
           this, SLOT( kohaDownloadProgress( const QString & ) ) );
  connect( mKohaDownload, SIGNAL( finished( bool, const QString & ) ),
           this, SLOT( kohaDownloadFinished( bool, const QString & ) ) );
  mDownloadProgress = 0;
  mDownloadRunning = false;
  mDownloadInteractive = false;

  // Check once a minute whether the configured nightly download time
  // has arrived
  mScheduleTimer = new QTimer( this );
  connect( mScheduleTimer, SIGNAL( timeout() ),
           this, SLOT( checkScheduledDownload() ) );
  mScheduleTimer->start( 60000 );

  // Give the window a moment to appear before a startup download
  QTimer::singleShot( 2000, this, SLOT( checkStartupDownload() ) );

  mUpdateCheck = new UpdateCheck( this );
  connect( mUpdateCheck, SIGNAL( finished( bool, bool, const QString &, const QString & ) ),
           this, SLOT( updateCheckFinished( bool, bool, const QString &, const QString & ) ) );
  mUpdateCheckAutomatic = false;

  // Late enough to stay out of the way of a startup download
  QTimer::singleShot( 30000, this, SLOT( checkForUpdatesAutomatically() ) );

  mUpdateInstaller = new UpdateInstaller( this );
  connect( mUpdateInstaller, SIGNAL( downloadProgress( qint64, qint64 ) ),
           this, SLOT( updateDownloadProgress( qint64, qint64 ) ) );
  connect( mUpdateInstaller, SIGNAL( ready( const QString & ) ),
           this, SLOT( updateDownloadReady( const QString & ) ) );
  connect( mUpdateInstaller, SIGNAL( failed( const QString & ) ),
           this, SLOT( updateDownloadFailed( const QString & ) ) );
  mUpdateProgress = 0;
  mUpdateCanceled = false;
  mQuittingForUpdate = false;

  mKohaUpload = new KohaUpload( this );
  connect( mKohaUpload, SIGNAL( transactionResult( int, bool, const QString & ) ),
           this, SLOT( uploadTransactionResult( int, bool, const QString & ) ) );
  connect( mKohaUpload, SIGNAL( finished( int, int ) ),
           this, SLOT( uploadFinished( int, int ) ) );
  mUploadProgress = 0;
  mUploadRunning = false;

  mStatLabel = new QLabel;
  statusBar()->addPermanentWidget(mStatLabel);

  readSettings();
  lineEditIssuesBorrowerCardnumber->setFocus();

  QSettings settings;
  borrowersDbFilePath = settings.value("borrowersDbFilePath").toString();
  defaultKocSavePath = settings.value("defaultKocSavePath").toString();
  if ( ! defaultKocSavePath.isEmpty() ) {
      mFilePath = defaultFilePath();
      this->setWindowTitle( TITLE + " - " + mFilePath );
  }

  updateSettingsDisplay();
}

void MainWindow::setupActions()
{
  /* File Menu Actions */
  // Quit via close() rather than qApp->quit() so closeEvent fires
  // and the window geometry gets saved
  connect(actionQuit, SIGNAL(triggered(bool)),
          this, SLOT(close()));
  actionQuit->setShortcut(tr("Ctrl+Q"));

  connect(actionOpen, SIGNAL(triggered(bool)),
          this, SLOT(loadFile()));
  actionOpen->setShortcut(tr("Ctrl+O"));

  connect(actionSave, SIGNAL(triggered(bool)),
          this, SLOT(saveFile()));
  actionSave->setShortcut(tr("Ctrl+S"));

  connect(actionSaveAs, SIGNAL(triggered(bool)),
          this, SLOT(saveFileAs()));
  actionSaveAs->setShortcut(tr("Ctrl+Shift+S"));

  connect(actionClose, SIGNAL(triggered(bool)),
          this, SLOT(closeFile()));
  actionClose->setShortcut(tr("Ctrl+W"));

  connect(actionNew, SIGNAL(triggered(bool)),
          this, SLOT(newFile()));
  actionNew->setShortcut(tr("Ctrl+N"));

  connect(actionMergeFiles, SIGNAL(triggered(bool)),
          this, SLOT(mergeFiles()));

  connect(actionUploadToKoha, SIGNAL(triggered(bool)),
          this, SLOT(uploadToKoha()));
  actionUploadToKoha->setShortcut(tr("Ctrl+U"));

  /* Settings Menu Actions */
  connect(actionSelectBorrowersDB, SIGNAL(triggered(bool)),
          this, SLOT(selectBorrowersDbFile()));
  connect(actionSet_Default_KOC_Save_Path, SIGNAL(triggered(bool)),
          this, SLOT(selectDefaultKocSavePath()));
  connect(actionKohaConnectionSettings, SIGNAL(triggered(bool)),
          this, SLOT(showKohaSettings()));
  connect(actionDownloadBorrowersDB, SIGNAL(triggered(bool)),
          this, SLOT(downloadBorrowersDb()));

  /* Help Menu Actions */
  connect(actionCheckForUpdates, SIGNAL(triggered(bool)),
          this, SLOT(checkForUpdates()));
  actionCheckForUpdatesAutomatically->setChecked( QSettings().value("checkForUpdates", true).toBool() );
  connect(actionCheckForUpdatesAutomatically, SIGNAL(toggled(bool)),
          this, SLOT(setAutomaticUpdateChecks(bool)));
  connect(actionAbout, SIGNAL(triggered(bool)),
          this, SLOT(about()));
          
  /* Issues Tab Actions */
  connect(pushButtonIssuesAcceptCardnumber, SIGNAL(clicked()),
          this, SLOT(issuesAcceptCardnumber()));
  connect(lineEditIssuesBorrowerCardnumber, SIGNAL(returnPressed()),
          this, SLOT(issuesAcceptCardnumber()));

  connect(pushButtonAddItemBarcode, SIGNAL(clicked()),
          this, SLOT(issuesAddItem()));
  connect(lineEditIssuesItemBarcode, SIGNAL(returnPressed()),
          this, SLOT(issuesAddItem()));

  connect(pushButtonIssuesDeleteSelectedItem, SIGNAL(clicked()),
          this, SLOT(issuesDeleteItemBarcode()));

  connect(buttonBoxIssues, SIGNAL(accepted()),
          this, SLOT(commitIssues()));
  connect(buttonBoxIssues, SIGNAL(rejected()),
          this, SLOT(cancelIssues()));

  connect(pushButtonPayFines, SIGNAL(clicked()),
          this, SLOT(issuesPayFine()));

  connect(pushButtonIssuesSearchBorrowers, SIGNAL(clicked()),
          this, SLOT(issuesSearchBorrowers()));

  /* Returns Tab Actions */
  connect(pushButtonReturnsAddItemBarcode, SIGNAL(clicked()),
          this, SLOT(returnsAddItem()));
  connect(lineEditReturnsItemBarcode, SIGNAL(returnPressed()),
          this, SLOT(returnsAddItem()));

  connect(pushButtonReturnsDeleteSelectedItem, SIGNAL(clicked()),
          this, SLOT(returnsDeleteItemBarcode()));

  connect(buttonBoxReturns, SIGNAL(accepted()),
          this, SLOT(commitReturns()));
  connect(buttonBoxReturns, SIGNAL(rejected()),
          this, SLOT(cancelReturns()));

  /* History Tab Actions */
  connect(pushButtonHistoryDeleteSelectedItem, SIGNAL(clicked()),
          this, SLOT(historyDeleteRow()));
}

void MainWindow::setupIcons()
{
  // Prefer the platform's native icons ( SF Symbols on macOS, Segoe
  // Fluent on Windows 11, the icon theme on Linux ), falling back to
  // the bundled PNGs where the platform has no equivalent
  actionNew->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::DocumentNew,
                                        QIcon(":/icons/images/icons/filenew.png") ) );
  actionOpen->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::DocumentOpen,
                                         QIcon(":/icons/images/icons/fileopen.png") ) );
  actionOpen_Recent->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::DocumentOpenRecent ) );
  actionSave->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::DocumentSave,
                                         QIcon(":/icons/images/icons/filesave.png") ) );
  actionSaveAs->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::DocumentSaveAs,
                                           QIcon(":/icons/images/icons/filesaveas.png") ) );
  actionClose->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::WindowClose,
                                          QIcon(":/icons/images/icons/fileclose.png") ) );
  actionQuit->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::ApplicationExit,
                                         QIcon(":/icons/images/icons/application_exit.png") ) );
  actionAbout->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::HelpAbout,
                                          QIcon(":/icons/images/icons/help_about.png") ) );
  actionDownloadBorrowersDB->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::ViewRefresh,
                                                        QIcon(":/icons/images/icons/database.png") ) );
  actionUploadToKoha->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::DocumentSend ) );

  pushButtonIssuesSearchBorrowers->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::SystemSearch,
                                                              QIcon(":/icons/images/icons/system-search.png") ) );
  pushButtonAddItemBarcode->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::ListAdd,
                                                       QIcon(":/icons/images/icons/add.png") ) );
  pushButtonReturnsAddItemBarcode->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::ListAdd,
                                                              QIcon(":/icons/images/icons/add.png") ) );
  pushButtonIssuesDeleteSelectedItem->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::EditDelete,
                                                                 QIcon(":/icons/images/icons/editdelete.png") ) );
  pushButtonReturnsDeleteSelectedItem->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::EditDelete,
                                                                  QIcon(":/icons/images/icons/editdelete.png") ) );
  pushButtonHistoryDeleteSelectedItem->setIcon( QIcon::fromTheme( QIcon::ThemeIcon::EditDelete,
                                                                  QIcon(":/icons/images/icons/editdelete.png") ) );
}

MainWindow::~MainWindow(){}

/* Issues Related Functions */
void MainWindow::issuesAcceptCardnumber() {
  findBorrower();
  lineEditIssuesItemBarcode->setFocus();
}

void MainWindow::issuesAddItem() {
  QString itemBarcode = lineEditIssuesItemBarcode->text();

  if ( itemBarcode.isEmpty() ) {
    commitIssues();
  } else {
    listWidgetIssuesScannedBarcodes->addItem( itemBarcode );
    lineEditIssuesItemBarcode->clear();
    lineEditIssuesItemBarcode->setFocus();
  }
}

void MainWindow::issuesDeleteItemBarcode() {
  qDeleteAll(listWidgetIssuesScannedBarcodes->selectedItems());
  lineEditIssuesItemBarcode->setFocus();
}

void MainWindow::commitIssues() {
  // Refuse to commit scanned items without a cardnumber, Koha can't
  // process transactions that have no borrower
  if ( lineEditIssuesBorrowerCardnumber->text().isEmpty()
       && listWidgetIssuesScannedBarcodes->count() > 0 ) {
    QMessageBox::warning(this, tr("No Borrower Cardnumber"),
                         tr("These items cannot be committed without a borrower cardnumber.\n"
                            "Enter or search for the borrower's cardnumber first."),
                         QMessageBox::Ok);
    lineEditIssuesBorrowerCardnumber->setFocus();
    return;
  }

  QString name = borrowerName( lineEditIssuesBorrowerCardnumber->text() );

  // One timestamp for the whole batch, so it stays one session
  QString batchTime = QDateTime::currentDateTime().toString( DATETIME_FORMAT );

  while ( QListWidgetItem *item = listWidgetIssuesScannedBarcodes->takeItem(0) ) {
    QTableWidgetItem *borrowerCardnumber = new QTableWidgetItem( lineEditIssuesBorrowerCardnumber->text() );
    QTableWidgetItem *type = new QTableWidgetItem("issue");
    QTableWidgetItem *dateTime = new QTableWidgetItem( batchTime );
    QTableWidgetItem *itemBarcode = new QTableWidgetItem( item->text() );

    int row = tableWidgetHistory->rowCount();

	tableWidgetHistory->insertRow(row);
	tableWidgetHistory->setItem(row, COLUMN_TYPE, type);
	tableWidgetHistory->setItem(row, COLUMN_CARDNUMBER, borrowerCardnumber);
	tableWidgetHistory->setItem(row, COLUMN_NAME, new QTableWidgetItem( name ));
	tableWidgetHistory->setItem(row, COLUMN_BARCODE, itemBarcode);
	tableWidgetHistory->setItem(row, COLUMN_DATE, dateTime);
  }

  rebuildSessions();
  cancelIssues();
  saveFile();
}

void MainWindow::cancelIssues() {
  lineEditIssuesItemBarcode->clear();
  lineEditIssuesBorrowerCardnumber->clear();
  listWidgetIssuesScannedBarcodes->clear();

  clearBorrowerDetails();

  lineEditIssuesBorrowerCardnumber->setFocus();
}

void MainWindow::clearBorrowerDetails() {

	borrowerDetailsName->setText( "" );
	borrowerDetailsAddress->setText( "" );
	borrowerDetailsPhone->setText( "" );
	borrowerDetailsDOB->setText( "" );
	borrowerDetailsFines->setText( "" );

	int rowCount = borrowerDetailsCurrentIssues->rowCount();
	for ( int row = 0; row < rowCount; row++ ) {
		borrowerDetailsCurrentIssues->removeRow( 0 );
	}
}

void MainWindow::issuesPayFine() {
	// A payment without a cardnumber can't be processed by Koha
	if ( lineEditIssuesBorrowerCardnumber->text().isEmpty() ) {
		QMessageBox::warning(this, tr("No Borrower Cardnumber"),
							tr("A payment cannot be recorded without a borrower cardnumber.\n"
								"Enter or search for the borrower's cardnumber first."),
							QMessageBox::Ok);
		lineEditIssuesBorrowerCardnumber->setFocus();
		return;
	}

	bool ok;
	QString paymentString = QInputDialog::getText(this, tr("Pay Fines") + " - " + TITLE,
                                             tr("Amount:"), QLineEdit::Normal,
                                             "0.00", &ok);
	if ( ok ) {
		float finePayment = paymentString.toFloat(&ok);
		if ( ok ) {
			paymentString = KocFile::formatPayment( finePayment );

			QTableWidgetItem *borrowerCardnumber = new QTableWidgetItem( lineEditIssuesBorrowerCardnumber->text() );
	    	QTableWidgetItem *type = new QTableWidgetItem("payment");
		    QTableWidgetItem *dateTime = new QTableWidgetItem( QDateTime::currentDateTime().toString( DATETIME_FORMAT ) );
	    	QTableWidgetItem *payment = new QTableWidgetItem( paymentString );

    		int row = tableWidgetHistory->rowCount();

			tableWidgetHistory->insertRow(row);
			tableWidgetHistory->setItem(row, COLUMN_TYPE, type);
			tableWidgetHistory->setItem(row, COLUMN_CARDNUMBER, borrowerCardnumber);
			tableWidgetHistory->setItem(row, COLUMN_NAME, new QTableWidgetItem( borrowerName( borrowerCardnumber->text() ) ));
			tableWidgetHistory->setItem(row, COLUMN_PAYMENT, payment);
			tableWidgetHistory->setItem(row, COLUMN_DATE, dateTime);

			saveFile();
		} else {
			QMessageBox::warning(this, tr("Invalid Payment Amount"),
                                    tr("The payment amount was not a valid number.\nPlease try again."),
                                    QMessageBox::Ok);
			issuesPayFine();
		}
	}
}

void MainWindow::issuesSearchBorrowers() {
	BorrowerSearch *dialog = new BorrowerSearch( this );

	connect( dialog, SIGNAL( useBorrower( const QString & ) ),
		this, SLOT( useBorrower( const QString & ) ) );

//	dialog->setModal(true);
	dialog->show();
	dialog->raise();
	dialog->activateWindow();
}

void MainWindow::useBorrower( const QString &borrowerCardnumber ) {
	lineEditIssuesBorrowerCardnumber->setText( borrowerCardnumber );
	issuesAcceptCardnumber();
}

/* Returns Related Functions */
void MainWindow::returnsAddItem() {
  QString itemBarcode = lineEditReturnsItemBarcode->text();

  if ( itemBarcode.isEmpty() ) {
    commitReturns();
  } else {
    listWidgetReturnsScannedBarcodes->addItem( itemBarcode );
    lineEditReturnsItemBarcode->clear();
    lineEditReturnsItemBarcode->setFocus();

    updateReturnsCount();
  }
}

void MainWindow::returnsDeleteItemBarcode() {
  qDeleteAll(listWidgetReturnsScannedBarcodes->selectedItems());
  lineEditReturnsItemBarcode->setFocus();

  updateReturnsCount();
}

void MainWindow::commitReturns() {
  // One timestamp for the whole batch, so it stays one session
  QString batchTime = QDateTime::currentDateTime().toString( DATETIME_FORMAT );

  while ( QListWidgetItem *item = listWidgetReturnsScannedBarcodes->takeItem(0) ) {
    QTableWidgetItem *type = new QTableWidgetItem("return");
    QTableWidgetItem *dateTime = new QTableWidgetItem( batchTime );
    QTableWidgetItem *itemBarcode = new QTableWidgetItem( item->text() );

    int row = tableWidgetHistory->rowCount();

	tableWidgetHistory->insertRow(row);
	tableWidgetHistory->setItem(row, COLUMN_TYPE, type);
	tableWidgetHistory->setItem(row, COLUMN_BARCODE, itemBarcode);
	tableWidgetHistory->setItem(row, COLUMN_DATE, dateTime);
  }

  rebuildSessions();
  cancelReturns();
  saveFile();
}

void MainWindow::cancelReturns() {
  lineEditReturnsItemBarcode->clear();
  listWidgetReturnsScannedBarcodes->clear();

  updateReturnsCount();

  lineEditReturnsItemBarcode->setFocus();
}

/* History Related Functions */
void MainWindow::historyDeleteRow() {
	QList<QTableWidgetItem *> selectedItems = tableWidgetHistory->selectedItems();

	QListIterator<QTableWidgetItem *> i(selectedItems);
	while ( i.hasNext() ) {
		QTableWidgetItem *item = i.next();

		if ( tableWidgetHistory->column(item) == COLUMN_DATE ) {
			int row = tableWidgetHistory->row(item);
			tableWidgetHistory->removeRow( row );
		}
	}

	rebuildSessions();
	saveFile();
}

void MainWindow::clearHistory() {
	int rowCount = tableWidgetHistory->rowCount();
	for ( int row = 0; row < rowCount; row++ ) {
		tableWidgetHistory->removeRow( 0 );
	}

	treeWidgetIssuesSessions->clear();
	treeWidgetReturnsSessions->clear();
}

// A cell's text, or nothing where the row has no item in that column
static QString cellText( QTableWidget *table, int row, int column )
{
	QTableWidgetItem *item = table->item( row, column );
	return item ? item->text() : QString();
}

/* The Issues and Returns tabs list this file's earlier batches beneath
 * the one being scanned, newest first. A batch is a run of history rows
 * committed together: same type, same timestamp, and for issues the
 * same cardnumber. Payments aren't barcodes, they stay in the History
 * tab only. */
void MainWindow::rebuildSessions() {
	struct Session {
		QString type;
		QString date;
		QString cardnumber;
		QString name;
		QStringList barcodes;
	};
	QList<Session> sessions;

	for ( int row = 0; row < tableWidgetHistory->rowCount(); row++ ) {
		QString type = cellText( tableWidgetHistory, row, COLUMN_TYPE );
		if ( type == "payment" ) continue;

		// Files from 2.4.0 and earlier stamped each row separately, so
		// compare timestamps without the milliseconds
		QString date = cellText( tableWidgetHistory, row, COLUMN_DATE ).left( 19 );
		QString cardnumber = type == "issue" ? cellText( tableWidgetHistory, row, COLUMN_CARDNUMBER ) : QString();

		if ( sessions.isEmpty() || sessions.last().type != type
		     || sessions.last().date != date || sessions.last().cardnumber != cardnumber ) {
			Session session;
			session.type = type;
			session.date = date;
			session.cardnumber = cardnumber;
			session.name = cellText( tableWidgetHistory, row, COLUMN_NAME );
			sessions.append( session );
		}
		sessions.last().barcodes.append( cellText( tableWidgetHistory, row, COLUMN_BARCODE ) );
	}

	// The timestamp format sorts chronologically as plain text
	std::stable_sort( sessions.begin(), sessions.end(),
	                  []( const Session & a, const Session & b ) { return a.date > b.date; } );

	treeWidgetIssuesSessions->clear();
	treeWidgetReturnsSessions->clear();

	for ( const Session & session : sessions ) {
		QDateTime parsed = QDateTime::fromString( session.date, "yyyy-MM-dd hh-mm-ss" );
		QString time = parsed.isValid() ? parsed.toString( "yyyy-MM-dd hh:mm:ss" ) : session.date;
		QString count = tr("%1 items").arg( session.barcodes.count() );

		QTreeWidget *tree = session.type == "issue" ? treeWidgetIssuesSessions : treeWidgetReturnsSessions;
		QStringList columns = session.type == "issue"
		    ? QStringList{ time, session.cardnumber, session.name, count }
		    : QStringList{ time, count };

		QTreeWidgetItem *item = new QTreeWidgetItem( tree, columns );
		for ( const QString & barcode : session.barcodes ) {
			new QTreeWidgetItem( item, QStringList{ barcode } );
		}
	}

	// Only the newest batch starts opened, that's the one just committed
	for ( QTreeWidget *tree : { treeWidgetIssuesSessions, treeWidgetReturnsSessions } ) {
		if ( tree->topLevelItemCount() > 0 ) tree->topLevelItem( 0 )->setExpanded( true );
		for ( int column = 0; column < tree->columnCount(); column++ ) tree->resizeColumnToContents( column );
	}
}

/* File Related Functions */
void MainWindow::newFile()
{
  if ( ! closeFile() ) return;

  saveFileAs();

  statusBar()->showMessage(tr("Starting new file."), 3000);
}

bool MainWindow::closeFile( bool skipConfirmation )
{
  // Committed transactions are on disk already, so a caller that just
  // uploaded them can skip that question. Barcodes scanned but not
  // committed are not on disk, so they are always worth asking about
  if ( ! confirmDiscardScannedBarcodes() ) return false;

  // Transactions are saved to disk as they're committed, but confirm
  // anyway in case the last save failed
  if ( ! skipConfirmation && tableWidgetHistory->rowCount() > 0 ) {
      int ret = QMessageBox::question(this, tr("Close File"),
                                      tr("Close the current file? The transaction list will be cleared."),
                                      QMessageBox::Yes | QMessageBox::No);
      if ( ret != QMessageBox::Yes ) return false;
  }

  mFilePath = "";
  mFileLock.reset();

  clearHistory();
  cancelReturns();
  cancelIssues();

  statusBar()->showMessage(tr("File closed."), 3000);

  return true;
}

void MainWindow::loadFile()
{
  QString filename = QFileDialog::getOpenFileName(this, tr("Open File"),
                                                 "",
                                                 tr("Koha Offline Circulation Files (*.koc)"));
  if ( filename.isEmpty() ) return;

  loadFile( filename );
}

void MainWindow::loadFile(const QString &filename)
{
  // Another login or window with the file open would save over anything
  // this one added. Opening the file this window already has is fine
  bool reopening = holdsLockOn( filename );
  std::unique_ptr<KocFileLock> lock;
  if ( ! reopening ) {
    bool inUse = false;
    lock = lockFile( filename, false, &inUse );
    if ( inUse ) {
      reportFileInUse( filename );
      return;
    }
  }

  if ( ! closeFile() ) return;

  if ( reopening ) {
    bool inUse = false;
    lock = lockFile( filename, false, &inUse );
  }

  QFile file(filename);
  if (file.open(QIODevice::ReadOnly|QIODevice::Text)) {
    mFilePath = filename;
    mFileLock = std::move( lock );

	QTextStream stream( &file );
	stream.readLine(); // Ignore the header line
	
	QString line = stream.readLine();
	while( !line.isEmpty() ) {

		KocTransaction transaction = KocFile::parseLine( line );

	    int row = tableWidgetHistory->rowCount();
		tableWidgetHistory->insertRow(row);
		tableWidgetHistory->setItem(row, COLUMN_TYPE, new QTableWidgetItem(transaction.type));
		tableWidgetHistory->setItem(row, COLUMN_DATE, new QTableWidgetItem(transaction.date));

		// The file doesn't carry names, look them up again from the database
		if ( transaction.type == "issue" ) {
			tableWidgetHistory->setItem(row, COLUMN_CARDNUMBER, new QTableWidgetItem(transaction.cardnumber));
			tableWidgetHistory->setItem(row, COLUMN_NAME, new QTableWidgetItem( borrowerName( transaction.cardnumber ) ));
			tableWidgetHistory->setItem(row, COLUMN_BARCODE, new QTableWidgetItem(transaction.barcode));
		} else if ( transaction.type == "return" ) {
			tableWidgetHistory->setItem(row, COLUMN_BARCODE, new QTableWidgetItem(transaction.barcode));
		} else if ( transaction.type == "payment" ) {
			tableWidgetHistory->setItem(row, COLUMN_CARDNUMBER, new QTableWidgetItem(transaction.cardnumber));
			tableWidgetHistory->setItem(row, COLUMN_NAME, new QTableWidgetItem( borrowerName( transaction.cardnumber ) ));
			tableWidgetHistory->setItem(row, COLUMN_PAYMENT, new QTableWidgetItem(transaction.payment));
		}

		line = stream.readLine();
	}

	rebuildSessions();

	file.close();
    statusBar()->showMessage(tr("File successfully loaded."), 3000);
	this->setWindowTitle( TITLE + " - " + mFilePath );

	addRecentFile( filename );
  }
}

void MainWindow::saveFile()
{
  if(mFilePath.isEmpty()) 
    saveFileAs();
  else
    saveFile(mFilePath);
}

void MainWindow::saveFile(const QString &name)
{
  // A new file becomes this window's on its first save
  if ( ! holdsLockOn( name ) ) {
    bool inUse = false;
    std::unique_ptr<KocFileLock> lock = lockFile( name, true, &inUse );
    if ( inUse ) {
      statusBar()->showMessage(tr("Failed to save file."), 3000);
      QMessageBox::critical(this, tr("Failed to Save File"),
                            tr("Could not write the file:\n%1\n\n"
                               "It's open in another login or window. "
                               "Transactions are not being saved! "
                               "Use File, Save As to save them to a file of your own.")
                                .arg( QDir::toNativeSeparators( name ) ));
      return;
    }
    if ( lock ) mFileLock = std::move( lock );
  }

  QFile file(name);

  if ( file.open(QIODevice::WriteOnly|QIODevice::Text) ) {
	QTextStream ts( &file );
    ts << KocFile::headerLine( FILE_VERSION, VERSION ) << Qt::endl;

	int rowCount = tableWidgetHistory->rowCount();

	for ( int row = 0; row < rowCount; row++ ) {

		KocTransaction transaction;
		transaction.type = tableWidgetHistory->item( row, COLUMN_TYPE )->text();
		transaction.date = tableWidgetHistory->item( row, COLUMN_DATE )->text();

		if ( transaction.type == "issue" ) {
			transaction.cardnumber = tableWidgetHistory->item( row, COLUMN_CARDNUMBER )->text();
			transaction.barcode = tableWidgetHistory->item( row, COLUMN_BARCODE )->text();
		} else if ( transaction.type == "return" ) {
			transaction.barcode = tableWidgetHistory->item( row, COLUMN_BARCODE )->text();
		} else if ( transaction.type == "payment" ) {
			transaction.cardnumber = tableWidgetHistory->item( row, COLUMN_CARDNUMBER )->text();
			transaction.payment = tableWidgetHistory->item( row, COLUMN_PAYMENT )->text();
		}

		ts << KocFile::serializeLine( transaction ) << Qt::endl;
	}

	file.close();
    statusBar()->showMessage(tr("File saved successfully."), 3000);
  } else {
    statusBar()->showMessage(tr("Failed to save file."), 3000);

    QMessageBox::critical(this, tr("Failed to Save File"),
                          tr("Could not write the file:\n%1\n\n%2\n\n"
                             "Transactions are not being saved! "
                             "Check the drive and use File, Save As to pick a working location.")
                              .arg(name, file.errorString()));
  }
}

// The name for a new file, in the default KOC save path when one is
// set, otherwise bare so a Save As dialog opens in the working directory
QString MainWindow::defaultFilePath()
{
  QString fileName = KocFile::defaultFileName( QDateTime::currentDateTime(), loginName() );
  if ( defaultKocSavePath.isEmpty() ) return fileName;

  return defaultKocSavePath + "/" + fileName;
}

// Who's signed in to the computer, for naming their file
QString MainWindow::loginName()
{
#ifdef Q_OS_WIN
  QString name = qEnvironmentVariable( "USERNAME" );
#else
  QString name = qEnvironmentVariable( "USER" );
#endif
  if ( name.isEmpty() ) name = QDir::home().dirName();
  return name;
}

/* A lock on path for this window to hold while it has the file open.
 * inUse says another login or window holds it already. Where the
 * folder can't be locked at all the result is empty and inUse false:
 * better to open the file unguarded than not at all. */
std::unique_ptr<KocFileLock> MainWindow::lockFile( const QString & path, bool create, bool * inUse )
{
  *inUse = false;

  auto lock = std::make_unique<KocFileLock>( path );
  if ( lock->lock( 0, create ) ) return lock;

  *inUse = lock->heldElsewhere();
  if ( ! *inUse ) qWarning() << "Could not lock" << path;
  return nullptr;
}

bool MainWindow::holdsLockOn( const QString & path ) const
{
  return mFileLock && QFileInfo( mFileLock->path() ) == QFileInfo( path );
}

void MainWindow::reportFileInUse( const QString & path )
{
  QMessageBox::warning(this, tr("File In Use"),
                       tr("This file is open in another login or window:\n%1\n\n"
                          "Each login keeps a file of its own, so nobody saves over "
                          "anyone else's transactions. At the end of the day, use "
                          "File, Merge Files to combine everyone's files into one.")
                           .arg( QDir::toNativeSeparators( path ) ));
}

void MainWindow::mergeFiles()
{
  QString filter = tr("Koha Offline Circulation Files (*.koc)");
  QString folder = defaultKocSavePath.isEmpty() ? QDir::homePath() : defaultKocSavePath;

  QStringList inputs = QFileDialog::getOpenFileNames(this, TITLE + " - " + tr("Merge Files"),
                                                     folder, filter);
  if ( inputs.isEmpty() ) return;
  if ( inputs.count() < 2 ) {
    QMessageBox::information(this, tr("Merge Files"), tr("Choose two or more files to merge."));
    return;
  }

  QString name = KocFile::defaultFileName( QDateTime::currentDateTime(), "merged" );
  QString output = QFileDialog::getSaveFileName(this, TITLE + " - " + tr("Save Merged File"),
                                                QFileInfo( inputs.first() ).absolutePath() + "/" + name,
                                                filter);
  if ( output.isEmpty() ) return;
  if ( ! output.endsWith( ".koc" ) ) output += ".koc";

  mergeFiles( inputs, output );
}

/* Every transaction in inputs, written to output as one file in date
 * order, ready to upload. See KocFile::combine() for how lines in more
 * than one file are counted. The inputs are left as they are. */
bool MainWindow::mergeFiles( const QStringList & inputs, const QString & output )
{
  // Writing over a file being merged, or one a window has open, would
  // lose what's in it
  for ( const QString & input : inputs ) {
    if ( QFileInfo( input ) == QFileInfo( output ) ) {
      QMessageBox::warning(this, tr("Merge Files"),
                           tr("Save the merged file as a new file, not one of the files being merged."));
      return false;
    }
  }
  {
    bool inUse = false;
    std::unique_ptr<KocFileLock> lock = QFile::exists( output ) ? lockFile( output, false, &inUse ) : nullptr;
    if ( inUse || holdsLockOn( output ) ) {
      reportFileInUse( output );
      return false;
    }
  }

  QList<QStringList> files;
  QStringList unreadable;
  QStringList stillOpen;
  int read = 0;
  for ( const QString & input : inputs ) {
    QFile file( input );
    QString text;
    if ( file.open( QIODevice::ReadOnly ) ) text = QString::fromUtf8( file.readAll() );
    if ( ! KocFile::isHeaderLine( text.section( '\n', 0, 0 ) ) ) {
      unreadable.append( QDir::toNativeSeparators( input ) );
      continue;
    }

    QStringList lines = KocFile::transactionLines( text );
    files.append( lines );
    read += lines.count();

    // Saved on every commit, so complete, but more may come
    bool inUse = holdsLockOn( input );
    if ( ! inUse ) lockFile( input, false, &inUse );
    if ( inUse ) stillOpen.append( QDir::toNativeSeparators( input ) );
  }

  if ( ! unreadable.isEmpty() ) {
    QMessageBox::warning(this, tr("Merge Files"),
                         tr("These aren't Koha offline circulation files, or can't be read:\n\n%1\n\n"
                            "Nothing was merged.").arg( unreadable.join( "\n" ) ));
    return false;
  }

  if ( ! stillOpen.isEmpty() ) {
    int ret = QMessageBox::question(this, tr("Merge Files"),
                                    tr("These files are still open, in this or another login:\n\n%1\n\n"
                                       "Anything added to them from now on won't be in the merged file. "
                                       "Merge anyway?").arg( stillOpen.join( "\n" ) ),
                                    QMessageBox::Yes | QMessageBox::No);
    if ( ret != QMessageBox::Yes ) return false;
  }

  QStringList lines = KocFile::combine( files );
  QString text = KocFile::headerLine( FILE_VERSION, VERSION ) + "\n";
  for ( const QString & line : lines ) text += line + "\n";

  QSaveFile file( output );
  bool ok = file.open( QIODevice::WriteOnly | QIODevice::Text );
  if ( ok ) {
    QByteArray content = text.toUtf8();
    ok = file.write( content ) == content.size() && file.commit();
  }
  if ( ! ok ) {
    QMessageBox::critical(this, tr("Merge Files"),
                          tr("Could not write the merged file:\n%1\n\n%2")
                              .arg( QDir::toNativeSeparators( output ), file.errorString() ));
    return false;
  }

  QString message = tr("Merged %n transaction(s) from %1 files into:\n%2", "", lines.count())
                        .arg( inputs.count() ).arg( QDir::toNativeSeparators( output ) );
  if ( read > lines.count() ) {
    message += "\n\n" + tr("%n transaction(s) were in more than one file and are in the merged file once.",
                            "", read - lines.count());
  }
  message += "\n\n" + tr("Open the merged file now?");

  statusBar()->showMessage( tr("Merged %n transaction(s).", "", lines.count()), 5000 );
  if ( QMessageBox::question(this, tr("Merge Files"), message, QMessageBox::Yes | QMessageBox::No)
       == QMessageBox::Yes ) {
    loadFile( output );
  }

  return true;
}

void MainWindow::saveFileAs()
{
  QString path = QFileDialog::getSaveFileName(this, TITLE + " - " + tr("Save File"),
                            defaultFilePath(),
                            tr("Koha Offline Circulation Files (*.koc)"));
  if ( path.isEmpty() ) return;

  if ( ! path.endsWith( ".koc" ) ) path += ".koc";

  // Another login's file stays theirs
  if ( ! holdsLockOn( path ) ) {
    bool inUse = false;
    std::unique_ptr<KocFileLock> lock = lockFile( path, true, &inUse );
    if ( inUse ) {
      reportFileInUse( path );
      return;
    }
    mFileLock = std::move( lock );
  }
  mFilePath = path;

  this->setWindowTitle( TITLE + " - " + mFilePath );

  addRecentFile( mFilePath );

  saveFile(mFilePath);
}

void MainWindow::addRecentFile( const QString &path )
{
  QSettings settings;
  QStringList recentFiles = settings.value("recentFiles").toStringList();

  recentFiles.removeAll( path );
  recentFiles.prepend( path );
  while ( recentFiles.count() > 10 ) recentFiles.removeLast();

  settings.setValue("recentFiles", recentFiles);

  updateRecentFilesMenu();
}

void MainWindow::updateRecentFilesMenu()
{
  QSettings settings;
  QStringList recentFiles = settings.value("recentFiles").toStringList();

  mRecentFilesMenu->clear();
  for ( const QString &path : recentFiles ) {
      QAction *action = mRecentFilesMenu->addAction( path );
      action->setData( path );
      connect( action, SIGNAL(triggered(bool)),
               this, SLOT(openRecentFile()) );
  }

  actionOpen_Recent->setEnabled( ! recentFiles.isEmpty() );
}

void MainWindow::openRecentFile()
{
  QAction *action = qobject_cast<QAction *>( sender() );
  if ( ! action ) return;

  QString path = action->data().toString();

  if ( ! QFile::exists( path ) ) {
      QMessageBox::warning(this, tr("File Not Found"),
                           tr("This file no longer exists:\n%1").arg( path ),
                           QMessageBox::Ok);

      QSettings settings;
      QStringList recentFiles = settings.value("recentFiles").toStringList();
      recentFiles.removeAll( path );
      settings.setValue("recentFiles", recentFiles);

      updateRecentFilesMenu();

      return;
  }

  loadFile( path );
}

void MainWindow::selectBorrowersDbFile() {
    qDebug() << "MainWindow::selectBorrowersDbFile()";

    QString selectedFile = QFileDialog::getOpenFileName(this, tr("Open File"),
                                                       "",
                                                       tr("KOC Borrowers DB Files (*.db)"));

    // Cancelling the dialog returns an empty string, don't wipe out the stored path
    if ( selectedFile.isEmpty() ) return;

    borrowersDbFilePath = selectedFile;

    QSettings settings;
    settings.setValue("borrowersDbFilePath", borrowersDbFilePath);

    updateSettingsDisplay();

    qDebug() << "Borrowers DB File Select: " + borrowersDbFilePath;

    statusBar()->showMessage(tr("Borrowers DB File Selected: ") + borrowersDbFilePath, 3000);
}

void MainWindow::selectDefaultKocSavePath() {
    qDebug() << "MainWindow::selectDefaultKocSavePath()";

    QString startPath = defaultKocSavePath.isEmpty() ? QDir::homePath() : defaultKocSavePath;
    QString selectedPath = QFileDialog::getExistingDirectory(this, tr("Select Directory"),
                                                       startPath,
                                                       QFileDialog::ShowDirsOnly);

    // Cancelling the dialog returns an empty string, don't wipe out the stored path
    if ( selectedPath.isEmpty() ) return;

    defaultKocSavePath = selectedPath;

    QSettings settings;
    settings.setValue("defaultKocSavePath", defaultKocSavePath);

    updateSettingsDisplay();

    // Use the new path immediately if the current file has never been saved,
    // otherwise it wouldn't take effect until the next launch
    if ( mFilePath.isEmpty() || ! QFile::exists( mFilePath ) ) {
        mFilePath = defaultFilePath();
        this->setWindowTitle( TITLE + " - " + mFilePath );
    }

    qDebug() << "Default KOC Save Path: " + defaultKocSavePath;

    statusBar()->showMessage(tr("Default KOC Save Path Selected: ") + defaultKocSavePath, 3000);
}

void MainWindow::showKohaSettings() {
    KohaSettingsDialog dialog( this );
    dialog.exec();
}

void MainWindow::downloadBorrowersDb() {
    startKohaDownload( true );
}

// The pre plugin releases stored the download method as a boolean
static QString downloadMethodSetting( QSettings & settings )
{
    QString method = settings.value("kohaDownloadMethod").toString();
    if ( method.isEmpty() ) {
        method = settings.value("kohaUseReports", true).toBool() ? "reports" : "rest";
    }

    return method;
}

void MainWindow::startKohaDownload( bool interactive )
{
    if ( mDownloadRunning ) return;

    QSettings settings;

    KohaDownload::Config config;
    config.baseUrl = settings.value("kohaBaseUrl").toString();
    config.userid = settings.value("kohaUserid").toString();
    config.password = CredentialStore::read("kohaPassword");

    QString method = downloadMethodSetting( settings );
    config.method = method == "plugin"  ? KohaDownload::Config::MethodPlugin
                  : method == "reports" ? KohaDownload::Config::MethodReports
                                        : KohaDownload::Config::MethodRest;

    config.borrowersReportId = settings.value("kohaBorrowersReportId").toInt();
    config.issuesReportId = settings.value("kohaIssuesReportId").toInt();

    // API tokens work with the plugin and REST methods, report mode
    // keeps using the username and password
    config.useOAuth = settings.value("kohaUseToken", false).toBool()
        && config.method != KohaDownload::Config::MethodReports;
    if ( config.useOAuth ) {
        config.clientId = settings.value("kohaClientId").toString();
        config.clientSecret = CredentialStore::read("kohaClientSecret");
    }

    bool configured = ! config.baseUrl.isEmpty()
        && ( config.useOAuth ? ! config.clientId.isEmpty() : ! config.userid.isEmpty() )
        && ( config.method != KohaDownload::Config::MethodReports
             || ( config.borrowersReportId > 0 && config.issuesReportId > 0 ) );

    if ( ! configured ) {
        if ( interactive ) {
            QMessageBox::information(this, tr("Koha Connection Not Configured"),
                                     tr("Set the Koha staff URL, credentials, and download method first."));
            showKohaSettings();
        }
        return;
    }

    mDownloadRunning = true;
    mDownloadInteractive = interactive;
    mDownloadTargetPath = borrowersDbTargetPath();

    // In REST mode, fetch only the patrons changed since the last sync
    // when there's a recent full download to merge into. A weekly full
    // download picks up patrons deleted in Koha, and the hour of overlap
    // absorbs clock drift, reapplying a patron update is harmless.
    mDownloadWasIncremental = false;
    if ( config.method == KohaDownload::Config::MethodRest ) {
        QDateTime lastSync = QDateTime::fromString( settings.value("kohaLastSyncTime").toString(), Qt::ISODate );
        QDateTime lastFull = QDateTime::fromString( settings.value("kohaLastFullSyncTime").toString(), Qt::ISODate );

        if ( lastSync.isValid() && lastFull.isValid()
             && lastFull.secsTo( QDateTime::currentDateTime() ) < 7 * 24 * 3600
             && QFile::exists( mDownloadTargetPath ) ) {
            config.updatedSince = lastSync.addSecs( -3600 ).toString( Qt::ISODate );
            mDownloadWasIncremental = true;
        }
    }
    mDownloadStartTime = QDateTime::currentDateTime();

    if ( interactive ) {
        // Range 0,0 shows a busy indicator, there's no meaningful total
        mDownloadProgress = new QProgressDialog( tr("Contacting Koha..."), QString(), 0, 0, this );
        mDownloadProgress->setWindowModality( Qt::WindowModal );
        mDownloadProgress->setMinimumDuration( 0 );
        mDownloadProgress->setValue( 0 );
    }

    statusBar()->showMessage( tr("Downloading borrowers database from Koha...") );

    mKohaDownload->start( config, mDownloadTargetPath );
}

QString MainWindow::borrowersDbTargetPath()
{
    if ( ! borrowersDbFilePath.isEmpty() ) return borrowersDbFilePath;

    QString dir = QStandardPaths::writableLocation( QStandardPaths::AppDataLocation );
    QDir().mkpath( dir );

    return dir + "/borrowers.db";
}

void MainWindow::kohaDownloadProgress( const QString & message )
{
    if ( mDownloadProgress ) mDownloadProgress->setLabelText( message );

    statusBar()->showMessage( message );
}

void MainWindow::kohaDownloadFinished( bool ok, const QString & message )
{
    mDownloadRunning = false;

    if ( mDownloadProgress ) {
        mDownloadProgress->close();
        mDownloadProgress->deleteLater();
        mDownloadProgress = 0;
    }

    if ( ok ) {
        QSettings settings;

        settings.setValue( "kohaLastSyncTime", mDownloadStartTime.toString( Qt::ISODate ) );
        if ( ! mDownloadWasIncremental ) {
            settings.setValue( "kohaLastFullSyncTime", mDownloadStartTime.toString( Qt::ISODate ) );
        }

        // Remember the path so the lookups and the search dialog find it
        if ( borrowersDbFilePath.isEmpty() ) {
            borrowersDbFilePath = mDownloadTargetPath;
            settings.setValue("borrowersDbFilePath", borrowersDbFilePath);
        }

        // The lookup connection may still have the replaced file open,
        // close it so the next lookup reopens the fresh database
        if ( QSqlDatabase::contains() ) {
            QSqlDatabase::database( QSqlDatabase::defaultConnection, false ).close();
        }

        updateSettingsDisplay();

        statusBar()->showMessage( message, 5000 );
        if ( mDownloadInteractive ) {
            QMessageBox::information(this, tr("Download Complete"), message);
        }
    } else {
        statusBar()->showMessage( tr("Koha download failed."), 5000 );
        if ( mDownloadInteractive ) {
            QMessageBox::critical(this, tr("Download Failed"), message);
        }
    }
}

void MainWindow::uploadToKoha()
{
    if ( mUploadRunning ) return;

    if ( tableWidgetHistory->rowCount() == 0 ) {
        QMessageBox::information(this, tr("Upload to Koha"),
                                 tr("There are no transactions to upload."));
        return;
    }

    QSettings settings;

    KohaUpload::Config config;
    config.baseUrl = settings.value("kohaBaseUrl").toString();
    config.userid = settings.value("kohaUserid").toString();
    config.password = CredentialStore::read("kohaPassword");
    config.branchcode = settings.value("kohaBranchcode").toString();
    config.pending = settings.value("kohaUploadPending", true).toBool();

    // With the companion plugin, uploads go through it too, one
    // request with server side duplicate protection and token support
    config.usePlugin = downloadMethodSetting( settings ) == "plugin";
    if ( config.usePlugin && settings.value("kohaUseToken", false).toBool() ) {
        config.useOAuth = true;
        config.clientId = settings.value("kohaClientId").toString();
        config.clientSecret = CredentialStore::read("kohaClientSecret");
    }

    bool haveCredentials = config.useOAuth ? ! config.clientId.isEmpty() : ! config.userid.isEmpty();
    if ( config.baseUrl.isEmpty() || ! haveCredentials || config.branchcode.isEmpty() ) {
        QMessageBox::information(this, tr("Koha Connection Not Configured"),
                                 tr("Set the Koha staff URL, credentials, and branch code first."));
        showKohaSettings();
        return;
    }

    // Skip rows already marked sent so retrying after a partial upload
    // can't process a transaction twice
    QList<KocTransaction> transactions;
    mUploadRowMap.clear();
    for ( int row = 0; row < tableWidgetHistory->rowCount(); row++ ) {
        QTableWidgetItem *status = tableWidgetHistory->item( row, COLUMN_STATUS );
        if ( status && status->text() == tr("sent") ) continue;

        KocTransaction transaction;
        transaction.type = tableWidgetHistory->item( row, COLUMN_TYPE )->text();
        transaction.date = tableWidgetHistory->item( row, COLUMN_DATE )->text();

        if ( transaction.type == "issue" ) {
            transaction.cardnumber = tableWidgetHistory->item( row, COLUMN_CARDNUMBER )->text();
            transaction.barcode = tableWidgetHistory->item( row, COLUMN_BARCODE )->text();
        } else if ( transaction.type == "return" ) {
            transaction.barcode = tableWidgetHistory->item( row, COLUMN_BARCODE )->text();
        } else if ( transaction.type == "payment" ) {
            transaction.cardnumber = tableWidgetHistory->item( row, COLUMN_CARDNUMBER )->text();
            transaction.payment = tableWidgetHistory->item( row, COLUMN_PAYMENT )->text();
        }

        transactions.append( transaction );
        mUploadRowMap.append( row );
    }

    if ( transactions.isEmpty() ) {
        QMessageBox::information(this, tr("Upload to Koha"),
                                 tr("Every transaction has already been sent."));
        return;
    }

    mUploadRunning = true;

    mUploadProgress = new QProgressDialog( tr("Uploading to Koha..."), tr("Cancel"), 0, transactions.count(), this );
    mUploadProgress->setWindowModality( Qt::WindowModal );
    mUploadProgress->setMinimumDuration( 0 );
    connect( mUploadProgress, SIGNAL( canceled() ),
             this, SLOT( cancelUpload() ) );

    mKohaUpload->start( config, transactions );
}

void MainWindow::cancelUpload()
{
    mKohaUpload->cancel();
}

void MainWindow::uploadTransactionResult( int index, bool ok, const QString & result )
{
    int row = mUploadRowMap.value( index, -1 );
    if ( row >= 0 ) {
        tableWidgetHistory->setItem( row, COLUMN_STATUS,
                                     new QTableWidgetItem( ok ? tr("sent") : result.left( 120 ) ) );
    }

    if ( mUploadProgress ) mUploadProgress->setValue( index + 1 );
}

void MainWindow::uploadFinished( int sent, int failed )
{
    mUploadRunning = false;

    if ( mUploadProgress ) {
        mUploadProgress->close();
        mUploadProgress->deleteLater();
        mUploadProgress = 0;
    }

    if ( failed == 0 && sent > 0 ) {
        int ret = QMessageBox::question(this, tr("Upload Complete"),
                                        tr("%1 transactions uploaded to Koha.\n\n"
                                           "Close the file and start a new one?").arg( sent ),
                                        QMessageBox::Yes | QMessageBox::No);
        if ( ret == QMessageBox::Yes ) closeFile( true );
    } else {
        QMessageBox::warning(this, tr("Upload Problems"),
                             tr("%1 transactions uploaded, %2 failed.\n\n"
                                "Failed rows show the reason in the History tab's Status column. "
                                "Retrying skips the rows already marked sent.").arg( sent ).arg( failed ));
    }
}

void MainWindow::checkScheduledDownload()
{
    QSettings settings;
    if ( ! settings.value("kohaNightlyEnabled", false).toBool() ) return;

    if ( QTime::currentTime().toString( "HH:mm" ) != settings.value("kohaNightlyTime", "22:00").toString() ) return;

    // Only fire once for the scheduled minute, not once per timer tick
    QString today = QDate::currentDate().toString( "yyyy-MM-dd" );
    if ( mLastAutoDownloadDate == today ) return;
    mLastAutoDownloadDate = today;

    startKohaDownload( false );
}

void MainWindow::checkStartupDownload()
{
    QSettings settings;
    if ( ! settings.value("kohaDownloadOnLaunch", false).toBool() ) return;

    // Deep Freeze machines lose the nightly download on reboot, so
    // refresh at startup when the database is missing or stale
    QFileInfo info( borrowersDbTargetPath() );
    if ( info.exists() && info.lastModified() > QDateTime::currentDateTime().addSecs( -24 * 60 * 60 ) ) return;

    startKohaDownload( false );
}


// Reuse the existing connection, calling addDatabase repeatedly
// adds a duplicate connection and Qt warns about it every time
QSqlDatabase MainWindow::borrowersDb() {
    QSqlDatabase db = QSqlDatabase::contains()
        ? QSqlDatabase::database( QSqlDatabase::defaultConnection, false )
        : QSqlDatabase::addDatabase( "QSQLITE" );

    if ( db.databaseName() != borrowersDbFilePath ) {
        db.close();
        db.setDatabaseName( borrowersDbFilePath );
    }

    return db;
}

// The patron's name for the history, empty when there is no borrowers
// database or the cardnumber isn't in it
QString MainWindow::borrowerName( const QString & cardnumber ) {
    // SQLite creates a missing file on open, don't leave one behind
    if ( borrowersDbFilePath.isEmpty() || ! QFile::exists( borrowersDbFilePath ) ) return QString();

    QSqlDatabase db = borrowersDb();
    if ( ! db.isOpen() && ! db.open() ) return QString();

    QSqlQuery query( db );
    query.prepare( "SELECT firstname, surname FROM borrowers WHERE cardnumber = ?" );
    query.addBindValue( cardnumber );
    query.exec();
    if ( ! query.next() ) return QString();

    return ( query.value( 0 ).toString() + " " + query.value( 1 ).toString() ).trimmed();
}

void MainWindow::findBorrower() {
    qDebug() << "MainWindow::findBorrower()";
    qDebug() << "Using Borrowers DB File: " + borrowersDbFilePath;

    // Clear the previous borrower first so a failed lookup can't leave
    // the last borrower's details displayed next to the new cardnumber
    clearBorrowerDetails();

    QSqlDatabase db = borrowersDb();

	if ( db.isOpen() || db.open() ) {
		QString borrowerCardnumber = lineEditIssuesBorrowerCardnumber->text();

		/* Get Borrower Details */
		// Bind the cardnumber rather than concatenating it into the SQL,
		// values containing a quote broke the query
		QSqlQuery query( db );
		query.prepare( "SELECT * FROM borrowers WHERE cardnumber = ?" );
		query.addBindValue( borrowerCardnumber );
		query.exec();

		QSqlRecord record = query.record();
		if ( ! query.next() ) {
			borrowerDetailsName->setText( tr("( no borrower found )") );
			statusBar()->showMessage( tr("No borrower found with cardnumber ") + borrowerCardnumber, 5000 );
			return;
		}
		QString borrowernumber = query.value(record.indexOf("borrowernumber")).toString();
		QString lastname = query.value(record.indexOf("surname")).toString();
		QString firstname = query.value(record.indexOf("firstname")).toString();
		QString dateofbirth = query.value(record.indexOf("dateofbirth")).toString();
		QString phone = query.value(record.indexOf("phone")).toString();
		QString streetaddress = query.value(record.indexOf("address")).toString();
		QString city = query.value(record.indexOf("city")).toString();
		QString state = query.value(record.indexOf("state")).toString();
		QString zipcode = query.value(record.indexOf("zipcode")).toString();
		QString total_fines = query.value(record.indexOf("total_fines")).toString();

		QString name = firstname + " " + lastname;

		// Koha's create_koc_db.pl doesn't export state or zipcode, skip
		// empty parts so the address doesn't show dangling separators
		QString cityLine = city;
		if ( ! state.isEmpty() ) cityLine += ", " + state;

		QStringList addressParts;
		if ( ! streetaddress.isEmpty() ) addressParts << streetaddress;
		if ( ! cityLine.isEmpty() ) addressParts << cityLine;
		if ( ! zipcode.isEmpty() ) addressParts << zipcode;
		QString address = addressParts.join( "\n" );
	
		borrowerDetailsName->setText( name );
		borrowerDetailsAddress->setText( address );
		borrowerDetailsPhone->setText( phone );
		borrowerDetailsDOB->setText( dateofbirth );
		borrowerDetailsFines->setText( total_fines );

		/* Get Borrower's Previous Issues */
		QSqlQuery query2( db );
		query2.prepare( "SELECT * FROM issues WHERE borrowernumber = ?" );
		query2.addBindValue( borrowernumber );
		query2.exec();

		record = query2.record();
		while (query2.next()) {
			QString itemcallnumber = query2.value(record.indexOf("itemcallnumber")).toString();
			QString itemtype = query2.value(record.indexOf("itemtype")).toString();
			QString title = query2.value(record.indexOf("title")).toString();
			QString date_due = query2.value(record.indexOf("date_due")).toString();

			addBorrowerPreviousIssue( itemcallnumber, itemtype, title, date_due );
		}

	}
}

void MainWindow::addBorrowerPreviousIssue( const QString & itemcallnumber, const QString & itemtype, const QString & title, const QString & datedue ) {

    QTableWidgetItem *itemcallnumberItem = new QTableWidgetItem( itemcallnumber );
    QTableWidgetItem *itemtypeItem = new QTableWidgetItem( itemtype );
    QTableWidgetItem *titleItem = new QTableWidgetItem( title );
    QTableWidgetItem *datedueItem = new QTableWidgetItem( datedue );

    int row = borrowerDetailsCurrentIssues->rowCount();

	borrowerDetailsCurrentIssues->insertRow(row);
	borrowerDetailsCurrentIssues->setItem(row, COLUMN_DATEDUE, datedueItem);
	borrowerDetailsCurrentIssues->setItem(row, COLUMN_TITLE, titleItem);
	borrowerDetailsCurrentIssues->setItem(row, COLUMN_ITEMTYPE, itemtypeItem);
	borrowerDetailsCurrentIssues->setItem(row, COLUMN_CALLNUMBER, itemcallnumberItem);

}

/* Help Related Functions */
void MainWindow::checkForUpdates()
{
  statusBar()->showMessage( tr("Checking for updates...") );

  mUpdateCheckAutomatic = false;
  mUpdateCheck->start( VERSION );
}

void MainWindow::checkForUpdatesAutomatically()
{
    QSettings settings;
    if ( ! settings.value("checkForUpdates", true).toBool() ) return;

    // Once a day is plenty, and keeps a building full of desks well under
    // GitHub's limit of 60 requests an hour from one address
    QDateTime lastCheck = settings.value("updateLastCheck").toDateTime();
    if ( lastCheck.isValid() && lastCheck > QDateTime::currentDateTime().addDays( -1 ) ) return;
    settings.setValue( "updateLastCheck", QDateTime::currentDateTime() );

    mUpdateCheckAutomatic = true;
    mUpdateCheck->start( VERSION );
}

void MainWindow::setAutomaticUpdateChecks( bool enabled )
{
    QSettings settings;
    settings.setValue( "checkForUpdates", enabled );
}

void MainWindow::updateCheckFinished( bool ok, bool updateAvailable, const QString & latestVersion, const QString & releaseUrl )
{
  // An automatic check only speaks up about an update. When it couldn't
  // reach GitHub, or a dialog is already open, it tries again next launch
  if ( mUpdateCheckAutomatic ) {
      mUpdateCheckAutomatic = false;
      if ( ! ok || QApplication::activeModalWidget() ) {
          QSettings().remove( "updateLastCheck" );
          return;
      }
      if ( ! updateAvailable ) return;
  } else {
      statusBar()->clearMessage();
  }

  if ( ! ok ) {
      QMessageBox::warning(this, tr("Check for Updates"),
                           tr("Could not check for updates. Try again later."));
      return;
  }

  if ( ! updateAvailable ) {
      QMessageBox::information(this, tr("Check for Updates"),
                               tr("You are running the latest version, %1.").arg( VERSION ));
      return;
  }

  mUpdateReleaseUrl = releaseUrl;

  // The portable zip and the Flatpak bundle can't update themselves, nor
  // can anything when the release lacks this platform's package
  int assetIndex = UpdateInstaller::pickAsset( mUpdateCheck->assets(), UpdateInstaller::installKind() );
  if ( assetIndex < 0 ) {
      int ret = QMessageBox::question(this, tr("Update Available"),
                                      tr("Version %1 is available, you are running %2.\n\n"
                                         "Open the downloads page?").arg( latestVersion, VERSION ),
                                      QMessageBox::Yes | QMessageBox::No);
      if ( ret == QMessageBox::Yes ) {
          QDesktopServices::openUrl( QUrl( releaseUrl ) );
      }
      return;
  }

  QMessageBox box( QMessageBox::Question, tr("Update Available"),
                   tr("Version %1 is available, you are running %2.").arg( latestVersion, VERSION ),
                   QMessageBox::NoButton, this );
  QPushButton *updateButton = box.addButton( tr("Update Now"), QMessageBox::AcceptRole );
  QPushButton *notesButton = box.addButton( tr("Release Notes"), QMessageBox::HelpRole );
  box.addButton( tr("Not Now"), QMessageBox::RejectRole );
  box.setDefaultButton( updateButton );
  box.exec();

  if ( box.clickedButton() == notesButton ) {
      QDesktopServices::openUrl( QUrl( releaseUrl ) );
  } else if ( box.clickedButton() == updateButton ) {
      startUpdate( mUpdateCheck->assets().at( assetIndex ) );
  }
}

void MainWindow::startUpdate( const UpdateAsset & asset )
{
    mUpdateCanceled = false;

    mUpdateProgress = new QProgressDialog( tr("Downloading the update..."), tr("Cancel"), 0, 0, this );
    mUpdateProgress->setWindowModality( Qt::WindowModal );
    mUpdateProgress->setMinimumDuration( 0 );
    connect( mUpdateProgress, SIGNAL( canceled() ),
             this, SLOT( cancelUpdateDownload() ) );

    mUpdateInstaller->download( asset );
}

void MainWindow::cancelUpdateDownload()
{
    mUpdateCanceled = true;
    mUpdateInstaller->cancel();
}

void MainWindow::updateDownloadProgress( qint64 received, qint64 total )
{
    if ( ! mUpdateProgress || total <= 0 ) return;

    mUpdateProgress->setMaximum( int( total ) );
    mUpdateProgress->setValue( int( received ) );
}

void MainWindow::updateDownloadFailed( const QString & error )
{
    if ( mUpdateProgress ) {
        mUpdateProgress->close();
        mUpdateProgress->deleteLater();
        mUpdateProgress = 0;
    }

    if ( mUpdateCanceled ) return;

    offerDownloadsPage( error );
}

void MainWindow::updateDownloadReady( const QString & path )
{
    if ( mUpdateProgress ) {
        mUpdateProgress->close();
        mUpdateProgress->deleteLater();
        mUpdateProgress = 0;
    }

    // Installing quits the app, ask about scanned barcodes first and only once
    if ( ! confirmDiscardScannedBarcodes() ) {
        QFile::remove( path );
        return;
    }

    QString error;
    if ( ! mUpdateInstaller->install( path, &error ) ) {
        QFile::remove( path );
        offerDownloadsPage( error );
        return;
    }

    mQuittingForUpdate = true;
    close();
}

void MainWindow::offerDownloadsPage( const QString & reason )
{
    int ret = QMessageBox::question(this, tr("Update Failed"),
                                    tr("%1\n\nOpen the downloads page to update by hand?").arg( reason ),
                                    QMessageBox::Yes | QMessageBox::No);
    if ( ret == QMessageBox::Yes ) {
        QDesktopServices::openUrl( QUrl( mUpdateReleaseUrl ) );
    }
}

void MainWindow::about()
{
  QMessageBox::about(this, tr("About Koha Offline Circulation"),
                                        TITLE + " " + VERSION + ".\n\n"
                                                "(c) 2010-2026 Kyle M Hall\n\n"
                                                "http://kylehall.info/"
	);
}

/* Settings Related Functions */
void MainWindow::writeSettings()
{
  QSettings settings;
  settings.setValue("MainWindow/Geometry", saveGeometry());
  settings.setValue("MainWindow/Properties", saveState());
}

void MainWindow::readSettings()
{
  QSettings settings;

  // Restore the window size and position from the last run,
  // fall back to maximized on the first run
  if ( settings.contains("MainWindow/Geometry") ) {
      restoreGeometry(settings.value("MainWindow/Geometry").toByteArray());
  } else {
      this->showMaximized();
  }

  restoreState(settings.value("MainWindow/Properties").toByteArray());
}

// Barcodes scanned into either tab but not yet committed. They only
// live in the list widgets, where a commit would write them to disk
int MainWindow::pendingBarcodeCount()
{
  return listWidgetIssuesScannedBarcodes->count() + listWidgetReturnsScannedBarcodes->count();
}

bool MainWindow::confirmDiscardScannedBarcodes()
{
  int pending = pendingBarcodeCount();
  if ( pending == 0 ) return true;

  int ret = QMessageBox::question(this, tr("Barcodes Not Committed"),
                                  tr("Scanned barcodes not yet committed: %1\n\n"
                                     "They will be lost. Close anyway?").arg( pending ),
                                  QMessageBox::Yes | QMessageBox::No);

  return ret == QMessageBox::Yes;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
  // Ask before the geometry is saved, the window may be staying open. An
  // update already asked before it installed
  if ( ! mQuittingForUpdate && ! confirmDiscardScannedBarcodes() ) {
      event->ignore();
      return;
  }

  writeSettings();

  QMainWindow::closeEvent(event);
}

void MainWindow::updateReturnsCount()
{
  labelReturnsCount->setText( tr("Items scanned: %1").arg( listWidgetReturnsScannedBarcodes->count() ) );
}

void MainWindow::updateSettingsDisplay()
{
  QString kocPath = defaultKocSavePath.isEmpty() ? tr("not set") : defaultKocSavePath;

  QString dbPath = borrowersDbFilePath.isEmpty() ? tr("not set") : borrowersDbFilePath;

  // Offline patron data is stale by definition, show how stale
  QFileInfo dbInfo( borrowersDbFilePath );
  if ( ! borrowersDbFilePath.isEmpty() && dbInfo.exists() ) {
      dbPath += tr(" (updated %1)").arg( dbInfo.lastModified().toString( "yyyy-MM-dd hh:mm" ) );
  }

  mStatLabel->setText( tr("KOC save path: %1  |  Borrowers DB: %2").arg( kocPath, dbPath ) );
}

