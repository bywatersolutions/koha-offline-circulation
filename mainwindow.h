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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QDateTime>
#include <functional>
#include <QMainWindow>
#include <QPersistentModelIndex>
#include <QSqlDatabase>
#include "ui_mainwindow.h"
#include "kocfile.h"

class QLabel;
class QCloseEvent;
class QMenu;
class QProgressDialog;
class QTimer;
class KohaDownload;
class KohaUpload;
class UpdateCheck;
class UpdateInstaller;
struct UpdateAsset;

class MainWindow : public QMainWindow,
                   private Ui::MainWindow
{
    Q_OBJECT

    // The widget tests drive the private table and file methods directly
    friend class TestMainWindow;
    public:
        MainWindow(QWidget *parent = 0);
        ~MainWindow();

    protected:
        void setupActions();
        void setupIcons();

        void writeSettings();
        void readSettings();
        void updateSettingsDisplay();
        void updateReturnsCount();

        void closeEvent(QCloseEvent *event);
        int pendingBarcodeCount();
        bool confirmDiscardScannedBarcodes();

        bool saveFile( const QString & name, bool merge = true );
        void loadFile(const QString&);
        QString historyLine( int row );
        QStringList historyLines();
        void insertHistoryRow( int row, const QString & line );
        bool readTransactionLines( const QString & path, QStringList & lines, bool requireHeader = true,
                                   KocFile::Header * header = nullptr, bool * complete = nullptr );
        void applyMerge( const KocFile::Merge & merge );
        static QString recoveryPath( const QString & path );

        // What's on disk to merge with, see readSource()
        struct KocSource {
            bool read = false;
            QStringList lines;
            QStringList deleted;
        };
        bool readSource( const QString & path, bool requireHeader, KocSource & source );
        bool confirmDiscardUnsavedTransactions();
        QString defaultFilePath();

        void addRecentFile( const QString & path );
        void updateRecentFilesMenu();

        void startKohaDownload( bool interactive );
        QString borrowersDbTargetPath();

        void startUpdate( const UpdateAsset & asset );
        void offerDownloadsPage( const QString & reason );

        void clearHistory();
        void rebuildSessions();

        QSqlDatabase borrowersDb();
        QString borrowerName( const QString & cardnumber );
        void findBorrower();
        void addBorrowerPreviousIssue( const QString & itemcallnumber, const QString & itemtype, const QString & title, const QString & datedue );
        void clearBorrowerDetails();

    protected slots:
        /* File Related */
        void newFile();
        bool closeFile( bool skipConfirmation = false );
        void loadFile();
        void saveFile();
        bool saveFileAs();
        void openRecentFile();
        void selectBorrowersDbFile();
        void selectDefaultKocSavePath();
        void showKohaSettings();
        void downloadBorrowersDb();
        void kohaDownloadProgress( const QString & message );
        void kohaDownloadFinished( bool ok, const QString & message );
        void checkScheduledDownload();
        void checkStartupDownload();
        void checkForUpdates();
        void checkForUpdatesAutomatically();
        void setAutomaticUpdateChecks( bool enabled );
        void updateCheckFinished( bool ok, bool updateAvailable, const QString & latestVersion, const QString & releaseUrl );
        void updateDownloadProgress( qint64 received, qint64 total );
        void updateDownloadReady( const QString & path );
        void updateDownloadFailed( const QString & error );
        void cancelUpdateDownload();
        void uploadToKoha();
        void cancelUpload();
        void uploadTransactionResult( int index, bool ok, const QString & result );
        void uploadFinished( int sent, int failed );
        void about();

        /* Issues Related */
        void issuesAcceptCardnumber();
        void issuesAddItem();

        void issuesDeleteItemBarcode();

        void commitIssues();
        void cancelIssues();

        void issuesPayFine();

        void issuesSearchBorrowers();
        void useBorrower( const QString & );

        /* Returns Related */
        void returnsAddItem();

        void returnsDeleteItemBarcode();

        void commitReturns();
        void cancelReturns();

        /* History Related */
        void historyDeleteRow();

    private:
        QString mFilePath;
        // The transaction lines this window last read from or wrote to
        // mFilePath, so a save can tell what other windows changed since
        QStringList mSyncedLines;
        // The deletions recorded in the file this window last read or
        // wrote, or tried to, so a save puts back any a file lost
        QStringList mDeleted;
        // The table may hold transactions the file doesn't
        bool mLastSaveFailed = false;

        // How long a save or load waits for another window's save
        static int sLockWaitMs;
        // Tests only: run part way through rewriting a file, after it's
        // emptied, and false makes the write fail there
        static std::function<bool( const QString & )> sWriteHook;
        QString defaultKocSavePath;
        QLabel *mStatLabel;
        QMenu *mRecentFilesMenu;

        KohaDownload *mKohaDownload;
        QProgressDialog *mDownloadProgress;
        QString mDownloadTargetPath;
        bool mDownloadRunning;
        bool mDownloadInteractive;
        bool mDownloadWasIncremental;
        QDateTime mDownloadStartTime;
        QTimer *mScheduleTimer;
        QString mLastAutoDownloadDate;
        UpdateCheck *mUpdateCheck;
        bool mUpdateCheckAutomatic;
        UpdateInstaller *mUpdateInstaller;
        QProgressDialog *mUpdateProgress;
        QString mUpdateReleaseUrl;
        bool mUpdateCanceled;
        bool mQuittingForUpdate;

        KohaUpload *mKohaUpload;
        QProgressDialog *mUploadProgress;
        // Persistent, so rows a save adds or removes mid upload don't
        // send a result to the wrong row
        QList<QPersistentModelIndex> mUploadRowMap;
        bool mUploadRunning;

        QString borrowersDbFilePath;

    /* Private Constants */
    private:
        QString DATETIME_FORMAT;

	QString TITLE;
	QString VERSION;
	QString FILE_VERSION;

	static const int COLUMN_TYPE = 0;
	static const int COLUMN_CARDNUMBER = 1;
	static const int COLUMN_NAME = 2;
	static const int COLUMN_BARCODE = 3;
	static const int COLUMN_PAYMENT = 4;
	static const int COLUMN_DATE = 5;
	static const int COLUMN_STATUS = 6;

	static const int COLUMN_DATEDUE = 0;
	static const int COLUMN_TITLE = 1;
	static const int COLUMN_ITEMTYPE = 2;
	static const int COLUMN_CALLNUMBER = 3;
};

#endif // MAINWINDOW_H
