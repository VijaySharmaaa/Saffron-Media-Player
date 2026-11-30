/*****************************************************************************
 * help.hpp : Help and About dialogs
 ****************************************************************************
 * Copyright (C) 2007 the VideoLAN team
 * $Id$
 *
 * Authors: Jean-Baptiste Kempf <jb (at) videolan.org>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

#ifndef QVLC_HELP_DIALOG_H_
#define QVLC_HELP_DIALOG_H_ 1

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "qt.hpp"

#include "util/qvlcframe.hpp"
#include "util/singleton.hpp"
#include "ui/about.h"

#include <QUrl>

#include <vlc_interrupt.h>

#include <atomic>

class QEvent;
class QLabel;
class QProgressBar;
class QPushButton;
class QTextBrowser;
class QTimer;

class HelpDialog : public QVLCFrame, public Singleton<HelpDialog>
{
    Q_OBJECT
private:
    HelpDialog( intf_thread_t * );
    virtual ~HelpDialog();
    QTextBrowser *helpBrowser;
    void applyTheme();

public slots:
    void close() Q_DECL_OVERRIDE { toggleVisible(); }

    friend class    Singleton<HelpDialog>;
};

class AboutDialog : public QVLCDialog, public Singleton<AboutDialog>
{
    Q_OBJECT
private:
    AboutDialog( intf_thread_t * );
    Ui::aboutWidget ui;

public slots:
    friend class    Singleton<AboutDialog>;

protected:
    bool eventFilter(QObject *obj, QEvent *event) Q_DECL_OVERRIDE;
    void showEvent ( QShowEvent * ) Q_DECL_OVERRIDE;

private:
    bool b_advanced;
    void applyTheme();

private slots:
    void showLicense();
    void showAuthors();
    void showCredit();
};

class UpdateDialog : public QVLCDialog, public Singleton<UpdateDialog>
{
    Q_OBJECT
public:
    static void checkAtStart( intf_thread_t * );
    void checkNow();

private:
    enum Job { Lookup, Installer, Sums };
    enum Action { Retry, Download, OpenPage, Install };
    enum State { Message, Available, Downloading, Ready };

    UpdateDialog( intf_thread_t * );
    virtual ~UpdateDialog();
    void check();
    bool startFetch( const QByteArray &url, qint64 limit, FILE *file );
    void lookedUp( const QByteArray &json, bool ok );
    void startDownload();
    void downloaded( const QByteArray &digest, bool ok );
    void verified( const QByteArray &sums, bool ok );
    void downloadFailed( const QString &why );
    void cancelDownload();
    void dropPartial();
    QString partPath() const;
    void showState( const QString &title, const QString &detail );
    void showAvailable( const QString &note );
    void showPrimary( Action, const QString &text, const QString &tip = QString() );

    /* one fetch at a time on a VLC thread (QThread clashes with vlc_threads.h
     * here): the release JSON, the installer or SHA256SUMS.txt; its
     * interrupt context ends it on a stall, Cancel or close */
    static void *fetchThread( void * );
    vlc_thread_t thread;
    vlc_interrupt_t *ctx; /* non-NULL while a fetch runs */
    /* what the worker read so far, and when its last bytes came (mdate) */
    std::atomic<qint64> received;
    std::atomic<mtime_t> lastData;
    QByteArray url;
    qint64 limit;
    FILE *file; /* the installer being written, or NULL */
    Job job;
    Action action; /* of the primary button */
    State state;
    bool cancelled;
    bool manual;
    QTimer *tick; /* progress and the stall check, while a fetch runs */
    QLabel *title, *detail, *notes;
    QProgressBar *progress;
    QPushButton *primary, *folderButton, *closeButton;
    QUrl releaseUrl;
    QString releaseTag, aboutText;
    QString assetName, filePath;
    QByteArray assetUrl, sumsUrl, digest;
    qint64 assetSize;

private slots:
    void fetched( const QByteArray &data, bool ok );
    void ticked();
    void primaryClicked();
    void closeClicked();
    void showInFolder();

protected:
    void hideEvent( QHideEvent * ) Q_DECL_OVERRIDE;

    friend class    Singleton<UpdateDialog>;
};

#endif
