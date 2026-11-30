/*****************************************************************************
 * help.cpp : Help and About dialogs
 ****************************************************************************
 * Copyright (C) 2007 the VideoLAN team
 * $Id$
 *
 * Authors: Jean-Baptiste Kempf <jb (at) videolan.org>
 *          Rémi Duraffort <ivoire (at) via.ecp.fr>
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

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "qt.hpp"
#include "dialogs/help.hpp"
#include "dialogs_provider.hpp"
#include "util/qt_dirs.hpp"
#include "util/theme.hpp"

#include <vlc_about.h>
#include <vlc_intf_strings.h>

#include <vlc_fs.h>
#include <vlc_stream.h>

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QProgressBar>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QTextDocument>
#include <QString>
#include <QDialogButtonBox>
#include <QEvent>
#include <QDate>
#include <QPushButton>
#include <QIcon>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

#include <cassert>

HelpDialog::HelpDialog( intf_thread_t *_p_intf ) : QVLCFrame( _p_intf )

{
    setWindowTitle( qtr( "Help" ) );
    setWindowRole( "vlc-help" );
    setMinimumSize( 350, 300 );

    QVBoxLayout *layout = new QVBoxLayout( this );

    helpBrowser = new QTextBrowser( this );
    helpBrowser->setOpenExternalLinks( true );
    applyTheme();
    connect( Theme::instance(), &Theme::changed, this, &HelpDialog::applyTheme );

    QDialogButtonBox *closeButtonBox = new QDialogButtonBox( this );
    closeButtonBox->addButton(
        new QPushButton( qtr("&Close") ), QDialogButtonBox::RejectRole );
    closeButtonBox->setFocus();

    layout->addWidget( helpBrowser );
    layout->addWidget( closeButtonBox );

    connect( closeButtonBox, &QDialogButtonBox::rejected, this, &HelpDialog::close );
    restoreWidgetPosition( "Help", QSize( 500, 450 ) );
}

HelpDialog::~HelpDialog()
{
    saveWidgetPosition( "Help" );
}

/* Rich text bakes the link colour in when parsed: parse again, in the
 * theme's link colour, when the theme changes (as AboutDialog does) */
void HelpDialog::applyTheme()
{
    helpBrowser->document()->setDefaultStyleSheet( QString( "a { color: %1; }" )
        .arg( QApplication::palette().color( QPalette::Link ).name() ) );
    helpBrowser->setHtml( qtr( "<html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=utf-8\" /></head><body>"
        "<h2>Saffron media player Help</h2>"
        "<p>Saffron media player is based on VLC media player 3.0.x. Unofficial; not affiliated with or endorsed by VideoLAN.</p>"
        "<p>Saffron plays, converts and streams media with the same engine and options, so the documentation written for that player applies:</p>"
        "<ul><li><a href=\"https://wiki.videolan.org/Documentation:Documentation/\">User documentation</a></li>"
        "<li><a href=\"https://wiki.videolan.org/Hotkeys\">Keyboard shortcuts</a></li>"
        "<li><a href=\"https://wiki.videolan.org/Documentation:Streaming_HowTo/\">Converting and streaming</a></li></ul>"
        "<p>Please report problems with Saffron to the Saffron project, not to VideoLAN.</p>" )
        + QString( "<p><a href=\"%1\">%2</a></p></body></html>" )
            .arg( QLatin1String( SAFFRON_WEBSITE ), qtr( "Saffron website" ) ) );
}

/* Saffron's release number, then the engine's (what bug reports need) */
static QString versionText()
{
    return qtr( "Saffron %1 · based on VLC %2" )
        .arg( QLatin1String( SAFFRON_VERSION ), QLatin1String( PACKAGE_VERSION ) );
}

AboutDialog::AboutDialog( intf_thread_t *_p_intf)
            : QVLCDialog( (QWidget*)_p_intf->p_sys->p_mi, _p_intf ), b_advanced( false )
{
    /* Build UI */
    ui.setupUi( this );
    setWindowTitle( qtr( "About" ) );
    setWindowRole( "vlc-about" );
    setWindowModality( Qt::WindowModal );

    /* a small modal sheet (2.6.2): Close only; the logo, the name, the
     * version in mono, the blurb, the Authors / License / Credits links,
     * and a panel footer with Close */
    setWindowFlags( sheetWindowFlags() );
    Theme *t = Theme::instance();
    /* the card's width (applyTheme); its height follows the wrapped blurb.
     * The spacing reuses the library empty state's */
    const int pad = t->px( RedesignTokens::Library::EmptyPad );
    ui.bodyLayout->setContentsMargins( pad, pad, pad, pad );
    ui.bodyLayout->setSpacing( t->px( RedesignTokens::Library::EmptyGap ) );
    ui.footer->setBackgroundRole( QPalette::AlternateBase );
    ui.footer->setAutoFillBackground( true );
    ui.title->setFont( t->font( Theme::PanelTitle ) );
    ui.title->setText( qtr( "Saffron media player" ) );
    ui.version->setFont( t->font( Theme::Mono ) );
    ui.version->setProperty( "role", "hint" );
    ui.version->setText( versionText() );
    ui.MainBlabla->setFont( t->font( Theme::Body ) );
    ui.MainBlabla->setProperty( "role", "hint" );

    ui.authorsButton->setText( qtr( "Authors" ) );
    ui.licenseButton->setText( qtr( "License" ) );
    ui.creditsButton->setText( qtr( "Credits" ) );
    QPushButton *const links[] = { ui.authorsButton, ui.licenseButton, ui.creditsButton };
    for( QPushButton *link : links )
    {
        link->setProperty( "role", "link" );
        link->setAutoDefault( false );
    }
    ui.closeButton->setText( qtr( "&Close" ) );
    /* a secondary button (2.6.2), not the accent default; Enter still
     * closes (QVLCDialog) */
    ui.closeButton->setAutoDefault( false );
    /* the keys on the sheet, not its first link (no ring on open): Tab
     * reaches the links and Close */
    setFocus( Qt::OtherFocusReason );
    connect( ui.authorsButton, &QPushButton::clicked, this, &AboutDialog::showAuthors );
    connect( ui.licenseButton, &QPushButton::clicked, this, &AboutDialog::showLicense );
    connect( ui.creditsButton, &QPushButton::clicked, this, &AboutDialog::showCredit );
    connect( ui.closeButton, &QPushButton::clicked, this, &AboutDialog::hide );

#if 0
    ifdef UPDATE_CHECK
#else
    ui.update->hide();
#endif

    /* GPL License */
    ui.licensePage->setFont( t->font( Theme::Mono ) );
    ui.licensePage->setText( qfu( psz_license ) );

    /* People who helped */
    ui.creditPage->setText( qfu( psz_thanks ) );

    /* People who wrote the software */
    ui.authorsPage->setText( qfu( psz_authors ) );

    ui.licensePage->setAccessibleName( qtr( "License" ) );
    ui.authorsPage->setAccessibleName( qtr( "Authors" ) );
    ui.creditPage->setAccessibleName( qtr( "Credits" ) );
    ui.version->installEventFilter( this );

    applyTheme();
    connect( Theme::instance(), &Theme::changed, this, &AboutDialog::applyTheme );
}

/* Rich text bakes its colours in: rebuild it when the theme changes. */
void AboutDialog::applyTheme()
{
    /* the screen's scale may have changed: Theme leaves a window's minimum */
    setMinimumWidth( Theme::instance()->px( RedesignTokens::Dialogs::AboutW ) );
    const int logo = Theme::instance()->px( RedesignTokens::Dialogs::AboutLogo );
    ui.VLCcone->setPixmap( Theme::instance()->appIcon().pixmap( logo, logo ) );
    const QString link = QApplication::palette().color( QPalette::Link ).name();
    QString translatedString = qtr( "<p>Saffron media player is a free and open source media player, encoder, and streamer. It can read almost all files, CDs, DVDs, network streams, capture cards and other media formats.</p><p>Saffron media player is based on <a href=\"https://www.videolan.org/vlc/\"><span style=\" text-decoration: underline; color:#0057ae;\">VLC media player</span></a> 3.0.x. Unofficial; not affiliated with or endorsed by VideoLAN.</p>" )
        + QString( "<p><a href=\"%1\"><span style=\" text-decoration: underline; color:#0057ae;\">%2</span></a></p>" )
            .arg( QLatin1String( SAFFRON_WEBSITE ), qtr( "Saffron website" ) )
        + QString( "<p>%1 <a href=\"mailto:%2\"><span style=\" text-decoration: underline; color:#0057ae;\">%2</span></a></p>" )
            .arg( qtr( "Contact:" ), QLatin1String( "vijaysharma9375@gmail.com" ) )
        + "<p>" + qtr( "%1 and the VLC authors. Saffron changes © Vijay Sharma." ).arg( qfu( COPYRIGHT_MESSAGE ) );
    /* the translated text names the old link colour; use the theme's */
    translatedString.replace( QLatin1String( "#0057ae" ), link );
    ui.MainBlabla->setText("<html><head/><body>" + translatedString + "</p></body> </html>");

}

void AboutDialog::showLicense()
{
    ui.stackedWidget->setCurrentWidget( ui.licensePage );
}

void AboutDialog::showAuthors()
{
    ui.stackedWidget->setCurrentWidget( ui.authorsPage );
}

void AboutDialog::showCredit()
{
    ui.stackedWidget->setCurrentWidget( ui.creditPage );
}

bool AboutDialog::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress )
    {
        if( obj == ui.version )
        {
            if( !b_advanced )
            {
                ui.version->setText(qfu( VLC_CompileBy() )+ "@" + qfu( VLC_CompileHost() )
                    + " " + __DATE__ + " " + __TIME__);
                b_advanced = true;
            }
            else
            {
                ui.version->setText( versionText() );
                b_advanced = false;
            }
            return true;
        }
        return false;
    }

    return QVLCDialog::eventFilter( obj, event);
}

void AboutDialog::showEvent( QShowEvent *event )
{
    ui.stackedWidget->setCurrentWidget( ui.blablaPage );
    QVLCDialog::showEvent( event );
}

/*****************************************************************************
 * UpdateDialog: Saffron's release check and download (GitHub Releases)
 *****************************************************************************/
using namespace RedesignTokens;

/* the worker: reads one URL, at most `limit` bytes, into memory or, for the
 * installer, into `file` while hashing it, and hands the result (the body, or
 * the installer's SHA-256 in hex) to the GUI thread */
void *UpdateDialog::fetchThread( void *data )
{
    UpdateDialog *self = static_cast<UpdateDialog *>( data );
    vlc_interrupt_set( self->ctx );

    QByteArray body;
    QCryptographicHash hash( QCryptographicHash::Sha256 );
    qint64 total = 0;
    bool ok = false;
    stream_t *s = vlc_stream_NewURL( VLC_OBJECT( self->p_intf ), self->url.constData() );
    if( s != NULL )
    {
        char buf[16384];
        ssize_t n;
        ok = true;
        /* each chunk as it arrives: a slow but steady line is not a stall */
        while( ( n = vlc_stream_ReadPartial( s, buf, sizeof( buf ) ) ) > 0 )
        {
            total += n;
            self->received = total;
            self->lastData = mdate();
            if( total > self->limit )
                ok = false; /* more than the release declared */
            else if( self->file == NULL )
                body.append( buf, n );
            else if( fwrite( buf, 1, n, self->file ) != (size_t)n )
                ok = false;
            else
                hash.addData( buf, n );
            if( !ok )
                break;
        }
        ok = ok && n == 0 && !vlc_killed();
        vlc_stream_Delete( s );
    }
    if( self->file != NULL )
    {
        /* the whole file, as declared, safely on disk */
        ok = ok && total == self->limit && fflush( self->file ) == 0;
        body = hash.result().toHex();
    }

    vlc_interrupt_set( NULL );
    QMetaObject::invokeMethod( self, "fetched", Qt::QueuedConnection,
                               Q_ARG( QByteArray, body ), Q_ARG( bool, ok ) );
    return NULL;
}

/* the numeric part of a release tag: "v1.1-hotfix" -> "1.1",
 * "1.2.0-rc1" -> "1.2.0"; empty when it does not start with a version. The
 * suffix keeps to file name characters: the tag names the installer */
static QString tagVersion( const QString &tag )
{
    const QRegularExpressionMatch m = QRegularExpression(
        "^[vV]?(\\d{1,5}(?:\\.\\d{1,5}){0,3})(?:[-+_A-Za-z][-+_.0-9A-Za-z]{0,39})?$" ).match( tag );
    return m.hasMatch() ? m.captured( 1 ) : QString();
}

/* a release number newer than this build's, part by part ("1.10" > "1.9") */
static bool isNewerVersion( const QString &version )
{
    const QStringList a = version.split( '.' );
    const QStringList b = QString( SAFFRON_VERSION ).split( '.' );
    for( int i = 0; i < qMax( a.size(), b.size() ); i++ )
    {
        const int x = i < a.size() ? a[i].toInt() : 0;
        const int y = i < b.size() ? b[i].toInt() : 0;
        if( x != y )
            return x > y;
    }
    return false;
}

static bool isWebUrl( const QUrl &url )
{
    return url.isValid() && ( url.scheme() == "https" || url.scheme() == "http" );
}

UpdateDialog::UpdateDialog( intf_thread_t *_p_intf )
            : QVLCDialog( (QWidget*)_p_intf->p_sys->p_mi, _p_intf ),
              ctx( NULL ), received( 0 ), lastData( 0 ), limit( 0 ), file( NULL ),
              job( Lookup ), action( Retry ), state( Message ),
              cancelled( false ), manual( false )
{
    setWindowTitle( qtr( "Saffron updates" ) );
    setWindowRole( "vlc-update" );
    /* a sheet like Errors and About: Close only, not modal */
    setWindowFlags( sheetWindowFlags() );

    Theme *t = Theme::instance();
    title = new QLabel;
    title->setFont( t->font( Theme::PanelTitle ) );
    title->setWordWrap( true );
    title->setTextFormat( Qt::PlainText );
    detail = new QLabel;
    detail->setFont( t->font( Theme::Body ) );
    detail->setProperty( "role", "hint" );
    detail->setWordWrap( true );
    detail->setTextFormat( Qt::PlainText ); /* text from the release: no markup */
    /* a few lines only (UpdateNotesLines): a label, sized to them */
    notes = new QLabel;
    notes->setFont( t->font( Theme::Body ) );
    notes->setWordWrap( true );
    notes->setTextFormat( Qt::PlainText );
    notes->setTextInteractionFlags( Qt::TextSelectableByMouse );
    progress = new QProgressBar;
    progress->setAccessibleName( qtr( "Download progress" ) );

    closeButton = new QPushButton( this );
    closeButton->setAutoDefault( false ); /* Enter closes (QVLCDialog) */
    folderButton = new QPushButton( qtr( "Show in &folder" ), this );
    folderButton->setAutoDefault( false );
    folderButton->setToolTip( qtr( "Show the downloaded installer in File Explorer" ) );
    /* Download, Install now, Retry or Open release page; Enter clicks it */
    primary = new QPushButton( this );
    primary->setProperty( "role", "primary" );
    primary->setAutoDefault( true );

    QHBoxLayout *foot = new QHBoxLayout;
    foot->addStretch( 1 );
    foot->addWidget( closeButton );
    foot->addWidget( folderButton );
    foot->addWidget( primary );
    QVBoxLayout *layout = new QVBoxLayout( this );
    layout->addWidget( title );
    layout->addWidget( detail );
    layout->addWidget( notes );
    layout->addWidget( progress );
    layout->addStretch( 1 );
    layout->addLayout( foot );
    setTabOrder( closeButton, folderButton );
    setTabOrder( folderButton, primary );
    setMinimumWidth( t->px( Dialogs::ErrorW ) );

    tick = new QTimer( this );
    tick->setInterval( Dialogs::UpdateTickMs );
    connect( tick, &QTimer::timeout, this, &UpdateDialog::ticked );
    BUTTONACT( primary, primaryClicked );
    BUTTONACT( closeButton, closeClicked );
    BUTTONACT( folderButton, showInFolder );
}

/* runs before the main window (its parent) goes (qt.cpp), so the worker is
 * stopped while everything it uses still exists */
UpdateDialog::~UpdateDialog()
{
    if( ctx != NULL )
    {
        vlc_interrupt_kill( ctx );
        vlc_join( thread, NULL );
        vlc_interrupt_destroy( ctx );
        ctx = NULL;
    }
    dropPartial();
}

/* at start, when the option is on: at most once every qt-update-check-days */
void UpdateDialog::checkAtStart( intf_thread_t *p_intf )
{
    if( !var_InheritBool( p_intf, "qt-update-check" )
     || var_InheritBool( p_intf, "qt-privacy-ask" ) )
        return;
    const int days = var_InheritInteger( p_intf, "qt-update-check-days" );
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QDateTime last = getSettings()->value( "UpdateCheck/last" ).toDateTime();
    /* a time ahead of the clock (the clock was set back) counts as never */
    if( last.isValid() && last <= now && last.addDays( qMax( days, 1 ) ) > now )
        return;
    getSettings()->setValue( "UpdateCheck/last", now );
    getInstance( p_intf )->check();
}

/* Help > Check for updates */
void UpdateDialog::checkNow()
{
    /* a download under way: show it instead of starting over */
    if( state != Downloading )
    {
        manual = true;
        check();
    }
    show();
    raise();
    activateWindow();
}

bool UpdateDialog::startFetch( const QByteArray &u, qint64 max, FILE *out )
{
    url = u;
    limit = max;
    file = out;
    cancelled = false;
    received = 0;
    lastData = mdate();
    ctx = vlc_interrupt_create();
    if( ctx == NULL )
        return false;
    if( vlc_clone( &thread, fetchThread, this, VLC_THREAD_PRIORITY_LOW ) )
    {
        vlc_interrupt_destroy( ctx );
        ctx = NULL;
        return false;
    }
    tick->start();
    return true;
}

void UpdateDialog::check()
{
    cancelled = false; /* wanted again, if a closed check is still under way */
    if( manual )
        showState( qtr( "Checking for updates..." ),
                   qtr( "Looking up the latest Saffron release." ) );
    if( ctx != NULL )
        return; /* a check is under way: its answer comes (and shows, if manual) */
    /* tests point this at a local server to drive every state */
    QString u = QString::fromLocal8Bit( qgetenv( "SAFFRON_UPDATE_URL" ) );
    if( u.isEmpty() )
        u = QString( SAFFRON_WEBSITE ).replace( "https://github.com/",
                "https://api.github.com/repos/" ) + "/releases/latest";
    job = Lookup;
    if( !startFetch( u.toUtf8(), Dialogs::UpdateMaxBytes, NULL ) )
        lookedUp( QByteArray(), false );
}

void UpdateDialog::showState( const QString &t, const QString &d )
{
    state = Message;
    title->setText( t );
    detail->setText( d );
    detail->setVisible( !d.isEmpty() );
    notes->hide();
    progress->hide();
    folderButton->hide();
    primary->hide();
    primary->setToolTip( QString() );
    closeButton->setText( qtr( "&Close" ) );
    closeButton->setToolTip( QString() );
    closeButton->setFocus();
    adjustSize();
}

/* the primary button: what it does and says */
void UpdateDialog::showPrimary( Action a, const QString &text, const QString &tip )
{
    action = a;
    primary->setText( text );
    primary->setToolTip( tip );
    primary->show();
    primary->setFocus();
    adjustSize();
}

void UpdateDialog::fetched( const QByteArray &data, bool ok )
{
    tick->stop();
    if( ctx != NULL )
    {
        vlc_join( thread, NULL ); /* it ends right after handing over */
        vlc_interrupt_destroy( ctx );
        ctx = NULL;
    }
    if( job == Lookup )
        lookedUp( data, ok );
    else if( job == Installer )
        downloaded( data, ok );
    else
        verified( data, ok );
}

/* a fetch that gets no first byte for UpdateConnectMs (lookup, connection,
 * TLS, redirects), or no byte for UpdateStallMs after that, is ended: it then
 * fails at its next network wait */
void UpdateDialog::ticked()
{
    const qint64 got = received;
    if( job == Installer )
        progress->setValue( (int)got );
    const mtime_t idle = mdate() - lastData;
    if( ctx != NULL && idle > CLOCK_FREQ / 1000 *
            ( got == 0 ? Dialogs::UpdateConnectMs : Dialogs::UpdateStallMs ) )
    {
        tick->stop();
        vlc_interrupt_kill( ctx );
    }
}

void UpdateDialog::lookedUp( const QByteArray &json, bool ok )
{
    const bool shows = manual;
    manual = false;
    if( cancelled )
        return; /* closed while checking: a later check shows it again */
    if( !ok )
    {
        msg_Dbg( p_intf, "update check: no reply" );
        if( !shows )
            return;
        showState( qtr( "Could not check for updates" ),
                   qtr( "Saffron could not reach its release page. Check the "
                        "network connection, then try again." ) );
        showPrimary( Retry, qtr( "&Retry" ) );
        return;
    }

    /* the answer of a third party: only a version, web links, plain text */
    const QJsonObject release = QJsonDocument::fromJson( json ).object();
    QString tag = release.value( "tag_name" ).toString();
    const QString version = tagVersion( tag );
    if( version.isEmpty() )
    {
        msg_Dbg( p_intf, "update check: unexpected reply" );
        if( !shows )
            return;
        showState( qtr( "Could not check for updates" ),
                   qtr( "Saffron reached its release page, but did not understand "
                        "the reply. Try again later." ) );
        showPrimary( Retry, qtr( "&Retry" ) );
        return;
    }
    if( tag.startsWith( 'v' ) || tag.startsWith( 'V' ) )
        tag.remove( 0, 1 );

    if( !isNewerVersion( version ) )
    {
        if( shows )
            showState( qtr( "You have the latest version, Saffron %1" )
                           .arg( QLatin1String( SAFFRON_VERSION ) ), QString() );
        return;
    }
    /* on its own, a version put off with Later is not offered again */
    if( !shows && getSettings()->value( "UpdateCheck/dismissed" ).toString() == tag )
        return;

    releaseTag = tag;
    releaseUrl = QUrl( release.value( "html_url" ).toString(), QUrl::StrictMode );
    if( !isWebUrl( releaseUrl ) )
        releaseUrl = QUrl( QString( SAFFRON_WEBSITE ) + "/releases" );

    /* the installer and the checksums, from the release's own assets */
    const QStringList names = QStringList()
        << QString( "saffron-%1-win64.exe" ).arg( tag )
        << QString( "saffron-%1-win64.exe" ).arg( version );
    assetName.clear();
    assetUrl.clear();
    sumsUrl.clear();
    assetSize = 0;
    foreach( const QJsonValue &v, release.value( "assets" ).toArray() )
    {
        const QJsonObject a = v.toObject();
        const QString name = a.value( "name" ).toString();
        const QUrl u( a.value( "browser_download_url" ).toString(), QUrl::StrictMode );
        if( !isWebUrl( u ) )
            continue;
        if( assetName.isEmpty() && names.contains( name ) )
        {
            assetName = name;
            assetUrl = u.toEncoded();
            assetSize = (qint64)a.value( "size" ).toDouble();
        }
        else if( name == "SHA256SUMS.txt" )
            sumsUrl = u.toEncoded();
    }
    /* only a file that can be checked, of a sane declared size */
    if( sumsUrl.isEmpty() || assetSize <= 0 || assetSize > Dialogs::UpdateMaxInstaller )
        assetName.clear();

    QString about = release.value( "name" ).toString().trimmed();
    const QDateTime date = QDateTime::fromString(
            release.value( "published_at" ).toString(), Qt::ISODate );
    if( date.isValid() )
        about += ( about.isEmpty() ? QString()
                                   : QString( " %1 " ).arg( QChar( 0x00B7 ) ) )
               +QLocale().toString( date.toLocalTime().date(), QLocale::ShortFormat );
    if( !about.isEmpty() )
        about += '\n';
    aboutText = about + qtr( "You have Saffron %1." ).arg( QLatin1String( SAFFRON_VERSION ) );

    /* the first lines of the notes (Markdown), as plain text */
    QStringList lines;
    foreach( QString line, release.value( "body" ).toString().split( '\n' ) )
    {
        line = line.trimmed().remove( QRegularExpression( "^#+\\s*" ) ).remove( "**" );
        if( !line.isEmpty() )
            lines << line;
        if( lines.size() >= Dialogs::UpdateNotesLines )
            break;
    }
    notes->setText( lines.join( '\n' ) );

    showAvailable( QString() );
    show();
    raise();
}

/* a newer version: Later and Download (or the release page, when the release
 * has no installer Saffron can check) */
void UpdateDialog::showAvailable( const QString &note )
{
    showState( qtr( "Saffron %1 is available" ).arg( releaseTag ),
               note.isEmpty() ? aboutText : note + '\n' + aboutText );
    state = Available;
    notes->setVisible( !notes->text().isEmpty() );
    closeButton->setText( qtr( "&Later" ) );
    closeButton->setToolTip( qtr( "Do not offer this version again" ) );
    if( !assetName.isEmpty() )
        showPrimary( Download, qtr( "&Download" ),
                     qtr( "Download and check the installer" ) );
    else
        showPrimary( OpenPage, qtr( "&Open release page" ),
                     qtr( "Open the release page in the browser" ) );
}

/* where the installer goes: Downloads\Saffron, else %TEMP%\saffron-update */
static QString downloadFolder()
{
    const QString downloads =
        QStandardPaths::writableLocation( QStandardPaths::DownloadLocation );
    if( !downloads.isEmpty() && QDir().mkpath( downloads + "/Saffron" ) )
        return downloads + "/Saffron";
    const QString temp = QDir::tempPath() + "/saffron-update";
    return QDir().mkpath( temp ) ? temp : QString();
}

void UpdateDialog::startDownload()
{
    const QString folder = downloadFolder();
    filePath = folder.isEmpty() ? QString() : folder + '/' + assetName;
    FILE *out = filePath.isEmpty() ? NULL
              : vlc_fopen( qtu( partPath() ), "wb" );
    if( out == NULL )
    {
        downloadFailed( qtr( "Saffron could not save the installer. Check that "
                             "the Downloads folder can be written to." ) );
        return;
    }
    job = Installer;
    if( !startFetch( assetUrl, assetSize, out ) )
    {
        fclose( out );
        file = NULL;
        QFile::remove( partPath() );
        downloadFailed( qtr( "Saffron could not start the download." ) );
        return;
    }
    showState( qtr( "Downloading Saffron %1" ).arg( releaseTag ),
               QDir::toNativeSeparators( filePath ) );
    state = Downloading;
    progress->setRange( 0, (int)assetSize );
    progress->setValue( 0 );
    progress->show();
    closeButton->setText( qtr( "&Cancel" ) );
    closeButton->setToolTip( qtr( "Stop the download and delete the partial file" ) );
    adjustSize();
}

QString UpdateDialog::partPath() const
{
    return filePath + ".part";
}

/* close and delete an unfinished or rejected installer */
void UpdateDialog::dropPartial()
{
    if( file != NULL )
    {
        fclose( file );
        file = NULL;
    }
    if( !filePath.isEmpty() )
        QFile::remove( partPath() );
}

void UpdateDialog::downloadFailed( const QString &why )
{
    dropPartial();
    showState( qtr( "Download failed" ), why );
    showPrimary( Download, qtr( "&Retry" ), qtr( "Download the installer again" ) );
}

void UpdateDialog::downloaded( const QByteArray &digest, bool ok )
{
    fclose( file );
    file = NULL;
    if( cancelled || !ok )
    {
        dropPartial();
        if( cancelled )
            showAvailable( qtr( "Download cancelled." ) );
        else
            downloadFailed( qtr( "The connection was lost or the file was not the "
                                 "size the release states. Nothing was kept." ) );
        return;
    }
    progress->setValue( (int)assetSize );
    detail->setText( qtr( "Checking the download..." ) );
    this->digest = digest;
    job = Sums;
    if( !startFetch( sumsUrl, Dialogs::UpdateMaxBytes, NULL ) )
        verified( QByteArray(), false );
}

/* the installer's SHA-256 against its line in SHA256SUMS.txt */
void UpdateDialog::verified( const QByteArray &sums, bool ok )
{
    if( cancelled )
    {
        dropPartial();
        showAvailable( qtr( "Download cancelled." ) );
        return;
    }
    if( !ok )
    {
        downloadFailed( qtr( "Saffron could not get the release checksums, so the "
                             "installer was deleted unchecked." ) );
        return;
    }
    QByteArray expected;
    foreach( const QByteArray &line, sums.split( '\n' ) )
    {
        /* "<64 hex>  <name>" or "<64 hex> *<name>" (binary mode) */
        const QList<QByteArray> f = line.trimmed().split( ' ' );
        QByteArray name = f.last();
        if( name.startsWith( '*' ) )
            name.remove( 0, 1 );
        if( f.size() >= 2 && f.first().size() == 64 && name == assetName.toUtf8() )
            expected = f.first().toLower();
    }
    if( expected.isEmpty() || expected != digest )
    {
        msg_Warn( p_intf, "update: %s: SHA-256 %s, expected %s", qtu( assetName ),
                  digest.constData(), expected.isEmpty() ? "none" : expected.constData() );
        downloadFailed( qtr( "The downloaded installer does not match the "
                             "checksum of the release, so it was deleted. "
                             "Try again later." ) );
        return;
    }
    QFile::remove( filePath );
    if( !QFile::rename( partPath(), filePath ) )
    {
        downloadFailed( qtr( "Saffron could not save the installer. Check that "
                             "the Downloads folder can be written to." ) );
        return;
    }
    showState( qtr( "Saffron %1 is ready to install" ).arg( releaseTag ),
               qtr( "The installer was downloaded and checked:\n%1\n"
                    "Install now closes Saffron and starts it." )
                   .arg( QDir::toNativeSeparators( filePath ) ) );
    state = Ready;
    folderButton->show();
    showPrimary( Install, qtr( "&Install now" ),
                 qtr( "Close Saffron and start the installer" ) );
}

/* tests set SAFFRON_UPDATE_DRYRUN=1: log what would start, start nothing */
static bool dryRun()
{
    return qgetenv( "SAFFRON_UPDATE_DRYRUN" ) == "1";
}

void UpdateDialog::primaryClicked()
{
    switch( action )
    {
    case Retry:
        manual = true;
        check();
        break;
    case Download:
        startDownload();
        break;
    case OpenPage:
        QDesktopServices::openUrl( releaseUrl );
        hide();
        break;
    case Install:
    {
        const QString path = QDir::toNativeSeparators( filePath );
        if( dryRun() )
            msg_Info( p_intf, "update: dry run: would start %s", qtu( path ) );
        /* the default verb: the installer asks for elevation itself */
        else if( !QDesktopServices::openUrl( QUrl::fromLocalFile( filePath ) ) )
        {
            msg_Err( p_intf, "update: could not start %s", qtu( path ) );
            detail->setText( qtr( "Saffron could not start the installer:\n%1" ).arg( path ) );
            return;
        }
        THEDP->quit();
        break;
    }
    }
}

void UpdateDialog::showInFolder()
{
    const QString path = QDir::toNativeSeparators( filePath );
    if( dryRun() )
    {
        msg_Info( p_intf, "update: dry run: would run explorer /select,%s", qtu( path ) );
        return;
    }
#ifdef _WIN32
    QProcess::startDetached( "explorer.exe", QStringList() << "/select," << path );
#else
    QDesktopServices::openUrl( QUrl::fromLocalFile( QFileInfo( filePath ).path() ) );
#endif
}

void UpdateDialog::cancelDownload()
{
    if( state == Downloading && ctx != NULL )
    {
        cancelled = true;
        vlc_interrupt_kill( ctx ); /* fetched() then deletes the partial file */
    }
}

/* Later puts this version off for the automatic check; Cancel stops the
 * download; otherwise Close */
void UpdateDialog::closeClicked()
{
    if( state == Downloading )
    {
        cancelDownload();
        return;
    }
    if( state == Available )
        getSettings()->setValue( "UpdateCheck/dismissed", releaseTag );
    hide();
}

/* X and Esc close only (a version is not put off), stop a download, and
 * drop the reply of a check under way */
void UpdateDialog::hideEvent( QHideEvent *event )
{
    cancelDownload();
    if( ctx != NULL && job == Lookup )
        cancelled = true;
    QVLCDialog::hideEvent( event );
}
