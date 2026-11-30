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
#include "util/qt_dirs.hpp"
#include "util/theme.hpp"

#include <vlc_about.h>
#include <vlc_intf_strings.h>

#ifdef UPDATE_CHECK
# include <vlc_update.h>
#endif

#include <QApplication>
#include <QTextBrowser>
#include <QTextDocument>
#include <QString>
#include <QDialogButtonBox>
#include <QEvent>
#include <QDate>
#include <QPushButton>
#include <QIcon>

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

#ifdef UPDATE_CHECK

/*****************************************************************************
 * UpdateDialog
 *****************************************************************************/
/* callback to get information from the core */
static void UpdateCallback( void *data, bool b_ret )
{
    UpdateDialog* UDialog = (UpdateDialog *)data;
    QEvent* event;

    if( b_ret )
        event = new QEvent( UpdateDialog::UDOkEvent );
    else
        event = new QEvent( UpdateDialog::UDErrorEvent );

    QApplication::postEvent( UDialog, event );
}

const QEvent::Type UpdateDialog::UDOkEvent =
        (QEvent::Type)QEvent::registerEventType();
const QEvent::Type UpdateDialog::UDErrorEvent =
        (QEvent::Type)QEvent::registerEventType();

UpdateDialog::UpdateDialog( intf_thread_t *_p_intf ) : QVLCFrame( _p_intf )
{
    /* build Ui */
    ui.setupUi( this );
    ui.updateDialogButtonBox->addButton( new QPushButton( qtr("&Close"), this ),
                                         QDialogButtonBox::RejectRole );
    QPushButton *recheckButton = new QPushButton( qtr("&Recheck version"), this );
    ui.updateDialogButtonBox->addButton( recheckButton, QDialogButtonBox::ActionRole );

    ui.updateNotifyButtonBox->addButton( new QPushButton( qtr("&Yes"), this ),
                                         QDialogButtonBox::AcceptRole );
    ui.updateNotifyButtonBox->addButton( new QPushButton( qtr("&No"), this ),
                                         QDialogButtonBox::RejectRole );

    setWindowTitle( qtr( "Saffron updates" ) );
    setWindowRole( "vlc-update" );

    BUTTONACT( recheckButton, UpdateOrDownload );
    connect( ui.updateDialogButtonBox, &QDialogButtonBox::rejected, this, &UpdateDialog::close );

    connect( ui.updateNotifyButtonBox, &QDialogButtonBox::accepted, this, &UpdateDialog::UpdateOrDownload );
    connect( ui.updateNotifyButtonBox, &QDialogButtonBox::rejected, this, &UpdateDialog::close );

    /* Create the update structure */
    p_update = update_New( p_intf );
    b_checked = false;

    setMinimumSize( 300, 300 );
    setMaximumSize( 500, 300 );

    restoreWidgetPosition( "Update", maximumSize() );

    /* Check for updates */
    UpdateOrDownload();
}

UpdateDialog::~UpdateDialog()
{
    update_Delete( p_update );
    saveWidgetPosition( "Update" );
}

/* Check for updates */
void UpdateDialog::UpdateOrDownload()
{
    if( !b_checked )
    {
        ui.stackedWidget->setCurrentWidget( ui.updateRequestPage );
        update_Check( p_update, UpdateCallback, this );
    }
    else
    {
        QString dest_dir = QDir::tempPath();
        if( !dest_dir.isEmpty() )
        {
            dest_dir = toNativeSepNoSlash( dest_dir ) + DIR_SEP;
            msg_Dbg( p_intf, "Downloading to folder: %s", qtu( dest_dir ) );
            toggleVisible();
            update_Download( p_update, qtu( dest_dir ) );
            /* FIXME: We should trigger a change to another dialog here ! */
        }
    }
}

/* Handle the events */
void UpdateDialog::customEvent( QEvent *event )
{
    if( event->type() == UDOkEvent )
        updateNotify( true );
    else
        updateNotify( false );
}

/* Notify the end of the update_Check */
void UpdateDialog::updateNotify( bool b_result )
{
    /* The update finish without errors */
    if( b_result )
    {
        if( update_NeedUpgrade( p_update ) )
        {
            ui.stackedWidget->setCurrentWidget( ui.updateNotifyPage );
            update_release_t *p_release = update_GetRelease( p_update );
            assert( p_release );
            b_checked = true;
            QString message = QString(
                    qtr( "A new version of Saffron (%1.%2.%3%4) is available." ) )
                .arg( QString::number( p_release->i_major ) )
                .arg( QString::number( p_release->i_minor ) )
                .arg( QString::number( p_release->i_revision ) )
                .arg( p_release->i_extra == 0 ? QStringLiteral("") : QStringLiteral(".") + QString::number( p_release->i_extra ) );

            ui.updateNotifyLabel->setText( message );
            message = qfu( p_release->psz_desc ).replace( "\n", "<br/>" );

            /* Try to highlight releases featuring security changes */
            int i_index = message.indexOf( "security", Qt::CaseInsensitive );
            if ( i_index >= 0 )
            {
                message.insert( i_index + 8, "</font>" );
                message.insert( i_index, "<font style=\"color:red\">" );
            }
            ui.updateNotifyTextEdit->setHtml( message );

            /* Force the dialog to be shown */
            this->show();
        }
        else
        {
            ui.stackedWidget->setCurrentWidget( ui.updateDialogPage );
            ui.updateDialogLabel->setText(
                    qtr( "You have the latest version of Saffron." ) );
        }
    }
    else
    {
        ui.stackedWidget->setCurrentWidget( ui.updateDialogPage );
        ui.updateDialogLabel->setText(
                    qtr( "An error occurred while checking for updates..." ) );
    }
}

#endif
