/*****************************************************************************
 * holiday_effects.hpp : the Christmas season's decorations
 *****************************************************************************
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

#ifndef VLC_QT_HOLIDAY_EFFECTS_HPP_
#define VLC_QT_HOLIDAY_EFFECTS_HPP_

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "qt.hpp"

#include <QDate>
#include <QElapsedTimer>
#include <QObject>
#include <QAbstractNativeEventFilter>
#include <QPixmap>
#include <QPointer>
#include <QTime>
#include <QTimer>

class QStackedWidget;
class ControlsWidget;
class OverlayHost;
class SnowOverlay;
class DeckDecor;
class GreetingToast;

/* The season (redesign/docs/HOLIDAY_SPEC.md): Dec 15 through Jan 3, local
 * date. For tests the date and the time of day can be forced with the
 * environment variables SAFFRON_HOLIDAY_DATE=yyyy-MM-dd and
 * SAFFRON_HOLIDAY_TIME=hh:mm; they only move the season and the snow. */
namespace Holiday
{
    QDate today();
    QTime timeOfDay();
    bool inSeason( const QDate & );
    /* the year of the season's Dec 15: Dec 2026 and Jan 2027 are one season */
    int seasonYear( const QDate & );
    /* flakes per 1200 x 720 at that time: light in the morning, heavy at night */
    int snowFlakes( const QTime & );
    /* In season with qt-holiday on: the seek bar dresses up and the title
     * bar shows Santa. MainInterface sets it at startup and after
     * Preferences. */
    bool on();
    void setOn( bool );
    /* The holiday picture ":/saffron/holiday/<stem>-<n>.png" with the
     * smallest n >= want (else the largest); n in *found. Cached. */
    QPixmap picture( const QString &stem, int want, int *found = NULL );
}

/* The decorations of the main window: snow in an overlay above it (the
 * video is a native window), the snowman and the snow pile under the
 * deck's controls, and the once-a-season greeting. One timer drives every
 * motion; it stops while nothing may move: minimised or hidden, full
 * screen, a video playing on the player page (nothing then covers the
 * picture) and with Windows animations off (everything stays, still).
 * Nothing exists while Holiday::on() is false. */
class VblankThread;

class HolidayEffects : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    HolidayEffects( intf_thread_t *, QWidget *window, QStackedWidget *content, QWidget *video );
    virtual ~HolidayEffects();

    /* the display going off or on, the session locked or unlocked (Windows):
     * the snow only moves while there is a screen to see it */
    bool nativeEventFilter( const QByteArray &, void *, long * ) Q_DECL_OVERRIDE;

    /* a new deck (startup, toolbar rebuild): its decorations */
    void setDeck( ControlsWidget * );
    /* qt-holiday may have changed (Preferences saved) */
    void reload();

signals:
    /* the greeting's Settings: Preferences, at the Seasonal effects switch */
    void preferencesRequested();

private:
    void refresh();
    Q_INVOKABLE void tick();   /* once per screen refresh, from VblankThread */
    void stopFrames();
    void step( qint64 now );
    void pace();
    void greet();
    void checkSnow();

    intf_thread_t *p_intf;
    QWidget *window;
    QStackedWidget *content;
    QPointer<QWidget> video;
    OverlayHost *host;
    SnowOverlay *snow;
    QPointer<DeckDecor> decor;
    GreetingToast *toast;
    QTimer minute, slow;
    VblankThread *vblank;
    bool wantMoving, decorMoving;
    qint64 elapsed, lastTick;
    bool greetPending;
    bool displayOn, locked;
    void *displayNotify;   /* HPOWERNOTIFY */
};

#endif
