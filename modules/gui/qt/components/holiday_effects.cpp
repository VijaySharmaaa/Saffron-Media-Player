/*****************************************************************************
 * holiday_effects.cpp : the Christmas season's decorations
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

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

/* before vlc_threads.h, whose msleep macro breaks qthread.h */
#include <QThread>

#include "components/holiday_effects.hpp"

#ifdef _WIN32
# include <windows.h>
# include <d3d11.h>
# include <dcomp.h>
/* GUID_CONSOLE_DISPLAY_STATE (Windows 8): the display on, off or dimmed */
static const GUID ConsoleDisplayState =
    { 0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } };
#endif
#include "components/controller.hpp"
#include "components/overlay_host.hpp"
#include "input_manager.hpp"
#include "util/redesign_icons.hpp"
#include "util/theme.hpp"

#include <vlc_input.h>

#include <QAccessible>
#include <QApplication>
#include <QAtomicInteger>
#include <QMutex>
#include <QBoxLayout>
#include <QDir>
#include <QEvent>
#include <QHash>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QToolButton>
#include <QtMath>

#include <algorithm>
#include <climits>
#include <cmath>
#include <random>

namespace H = RedesignTokens::Holiday;

/**********************************************************************
 * The season
 **********************************************************************/
static bool s_on = false;

QDate Holiday::today()
{
    const QByteArray forced = qgetenv( "SAFFRON_HOLIDAY_DATE" );
    const QDate d = QDate::fromString( QString::fromLatin1( forced ), Qt::ISODate );
    return d.isValid() ? d : QDate::currentDate();
}

QTime Holiday::timeOfDay()
{
    const QByteArray forced = qgetenv( "SAFFRON_HOLIDAY_TIME" );
    const QTime t = QTime::fromString( QString::fromLatin1( forced ), QStringLiteral( "hh:mm" ) );
    return t.isValid() ? t : QTime::currentTime();
}

/* month * 100 + day: Dec 15 is 1215, Jan 3 is 103 */
static int monthDay( const QDate &d ) { return d.month() * 100 + d.day(); }
static const int seasonStart = H::StartMonth * 100 + H::StartDay;
static const int seasonEnd = H::EndMonth * 100 + H::EndDay;

bool Holiday::inSeason( const QDate &d )
{
    const int md = monthDay( d );
    return seasonStart <= seasonEnd ? md >= seasonStart && md <= seasonEnd
                                    : md >= seasonStart || md <= seasonEnd;   /* over the new year */
}

int Holiday::seasonYear( const QDate &d )
{
    return seasonStart > seasonEnd && monthDay( d ) < seasonStart ? d.year() - 1 : d.year();
}

int Holiday::snowFlakes( const QTime &t )
{
    const int m = t.hour() * 60 + t.minute();
    const int span = H::SnowHeavy - H::SnowLight;
    if( m >= H::LightAt && m < H::HeavyAt )         /* the day: rising */
        return H::SnowLight + span * ( m - H::LightAt ) / ( H::HeavyAt - H::LightAt );
    if( m >= H::HeavyAt || m < H::HeavyUntil )      /* the night */
        return H::SnowHeavy;
    return H::SnowHeavy - span * ( m - H::HeavyUntil ) / ( H::LightAt - H::HeavyUntil );   /* dawn */
}

bool Holiday::on() { return s_on; }
void Holiday::setOn( bool b ) { s_on = b; }

QPixmap Holiday::picture( const QString &stem, int want, int *found )
{
    static QHash<QString, QList<int> > sizes;
    static QHash<QString, QPixmap> cache;
    QList<int> &list = sizes[stem];
    if( list.isEmpty() )
    {
        const QString prefix = stem + QLatin1Char( '-' );
        const QStringList files = QDir( QStringLiteral( ":/saffron/holiday" ) )
                                      .entryList( QStringList( prefix + QStringLiteral( "*.png" ) ) );
        foreach( const QString &f, files )
        {
            bool ok;
            const int n = f.mid( prefix.size(), f.size() - prefix.size() - 4 ).toInt( &ok );
            if( ok )
                list << n;
        }
        std::sort( list.begin(), list.end() );
    }
    if( list.isEmpty() )
        return QPixmap();
    int n = list.last();
    foreach( int s, list )
        if( s >= want )
        {
            n = s;
            break;
        }
    if( found )
        *found = n;
    const QString path = QStringLiteral( ":/saffron/holiday/%1-%2.png" ).arg( stem ).arg( n );
    QHash<QString, QPixmap>::iterator it = cache.find( path );
    if( it == cache.end() )
        it = cache.insert( path, QPixmap( path ) );
    return it.value();
}

/* the motion durations are 0 with Windows animations off */
static bool reducedMotion()
{
    return Theme::instance()->duration( Theme::Toggle ) == 0;
}

static QColor alpha( QRgb rgb, qreal a )
{
    QColor c = QColor::fromRgba( rgb );
    c.setAlphaF( c.alphaF() * qBound( 0., a, 1. ) );
    return c;
}

/* the design's pseudo-random numbers (Main.dc.html's rnd()), so the pile's
 * lumps and glints are the pictures' and the design's */
static qreal designRnd( int i, int seed )
{
    const double x = std::sin( i * 12.9898 + seed * 78.233 ) * 43758.5453;
    return x - std::floor( x );
}

/* ease-in-out there and back: 0 -> 1 -> 0 over one period */
static qreal swing( qint64 now, int period )
{
    const qreal tri = 1 - qAbs( 2. * ( now % period ) / period - 1 );
    return tri * tri * ( 3 - 2 * tri );
}

namespace
{
    std::mt19937 &rng()
    {
        static std::mt19937 gen( std::random_device{}() );
        return gen;
    }
    qreal rnd( qreal a, qreal b )
    {
        return std::uniform_real_distribution<qreal>( a, b )( rng() );
    }

/**********************************************************************
 * Snow: one overlay over the whole window
 **********************************************************************/
    struct Flake
    {
        qreal x, y, d;          /* x: the sway's centre; d: diameter */
        qreal fall;             /* window heights per ms */
        qreal drift, sway, phase;
        bool parked;            /* above the window, waiting for more snow */
        int alphaPercent;
        bool soft;
        QPixmap sprite;
        bool jumped;            /* came in or left since its path was given */
    };

    /* a round dot in the theme's snow colour, soft for the large near flakes */
    QPixmap flakeSprite( qreal d, int alphaPercent, bool soft, qreal dpr )
    {
        const QRgb colour = Theme::instance()->isDark() ? H::Flake : H::FlakeLight;
        const int side = qCeil( d ) + 2;
        QPixmap pm( QSize( side, side ) * dpr );
        pm.setDevicePixelRatio( dpr );
        pm.fill( Qt::transparent );
        QPainter p( &pm );
        p.setRenderHint( QPainter::Antialiasing );
        p.setPen( Qt::NoPen );
        const QPointF c( side / 2., side / 2. );
        QRadialGradient g( c, d / 2. );
        const qreal a = alphaPercent / 100.;
        g.setColorAt( 0, alpha( colour, a ) );
        g.setColorAt( soft ? .2 : .6, alpha( colour, soft ? a * .8 : a ) );
        g.setColorAt( 1, alpha( colour, 0 ) );
        p.setBrush( g );
        p.drawEllipse( c, d / 2., d / 2. );
        return pm;
    }
}

#ifdef _WIN32
/* The falling flakes on the graphics card (DirectComposition, Windows 8+).
 * A per-pixel transparent window costs a copy of all of it on every frame,
 * however little changes (a maximised 1440p window: 14 MB, 74 times a
 * second). Here each flake is a small picture uploaded once and given its
 * path (a steady fall, a sine sway) as a compositor animation: Windows moves
 * it at the screen's rate, and the flake costs nothing until it leaves. */
class SnowGpu
{
public:
    SnowGpu() : d3d( NULL ), ctx( NULL ), dcomp( NULL ), target( NULL ), root( NULL ) {}
    ~SnowGpu() { clear(); release( root ); release( target ); release( dcomp ); release( ctx ); release( d3d ); }

    /* false: no DirectComposition here (Windows 7), or it failed */
    bool init( HWND hwnd )
    {
        typedef HRESULT (WINAPI *D3dCreateFn)( IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT,
                                               const D3D_FEATURE_LEVEL *, UINT, UINT, ID3D11Device **,
                                               D3D_FEATURE_LEVEL *, ID3D11DeviceContext ** );
        typedef HRESULT (WINAPI *DcompCreateFn)( IDXGIDevice *, REFIID, void ** );
        HMODULE d3dLib = LoadLibraryW( L"d3d11.dll" );
        HMODULE dcompLib = LoadLibraryW( L"dcomp.dll" );   /* both kept for the process */
        D3dCreateFn d3dCreate = d3dLib ? reinterpret_cast<D3dCreateFn>(
            GetProcAddress( d3dLib, "D3D11CreateDevice" ) ) : NULL;
        DcompCreateFn dcompCreate = dcompLib ? reinterpret_cast<DcompCreateFn>(
            GetProcAddress( dcompLib, "DCompositionCreateDevice" ) ) : NULL;
        if( !d3dCreate || !dcompCreate )
            return false;
        const D3D_DRIVER_TYPE drivers[] = { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP };
        for( unsigned i = 0; i < 2 && !d3d; i++ )
            d3dCreate( NULL, drivers[i], NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0,
                       D3D11_SDK_VERSION, &d3d, NULL, &ctx );
        if( !d3d )
            return false;
        IDXGIDevice *dxgi = NULL;
        bool ok = SUCCEEDED( d3d->QueryInterface( __uuidof( IDXGIDevice ), (void **)&dxgi ) )
               && SUCCEEDED( dcompCreate( dxgi, __uuidof( IDCompositionDevice ), (void **)&dcomp ) )
               && SUCCEEDED( dcomp->CreateTargetForHwnd( hwnd, TRUE, &target ) )
               && SUCCEEDED( dcomp->CreateVisual( &root ) )
               && SUCCEEDED( target->SetRoot( root ) );
        release( dxgi );
        return ok;
    }

    /* the flakes' pictures, premultiplied ARGB, one visual each */
    bool setSprites( const QVector<QImage> &sprites )
    {
        clear();
        foreach( const QImage &img, sprites )
        {
            IDCompositionSurface *surface = NULL;
            IDCompositionVisual *visual = NULL;
            IDCompositionTranslateTransform *move = NULL;
            if( FAILED( dcomp->CreateSurface( img.width(), img.height(), DXGI_FORMAT_B8G8R8A8_UNORM,
                                              DXGI_ALPHA_MODE_PREMULTIPLIED, &surface ) ) )
                return false;
            ID3D11Texture2D *tex = NULL;
            POINT at;
            if( FAILED( surface->BeginDraw( NULL, __uuidof( ID3D11Texture2D ), (void **)&tex, &at ) ) )
            {
                release( surface );
                return false;
            }
            const D3D11_BOX box = { (UINT)at.x, (UINT)at.y, 0,
                                    (UINT)( at.x + img.width() ), (UINT)( at.y + img.height() ), 1 };
            ctx->UpdateSubresource( tex, 0, &box, img.constBits(), img.bytesPerLine(), 0 );
            release( tex );
            surface->EndDraw();
            if( FAILED( dcomp->CreateVisual( &visual ) ) || FAILED( dcomp->CreateTranslateTransform( &move ) ) )
            {
                release( visual );
                release( surface );
                return false;
            }
            visual->SetContent( surface );
            /* fractional offsets resampled: a slow flake glides */
            visual->SetBitmapInterpolationMode( DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR );
            visual->SetTransform( move );
            root->AddVisual( visual, FALSE, NULL );
            surfaces << surface;
            visuals << visual;
            moves << move;
        }
        return true;
    }

    /* still, at device pixels */
    void place( int i, qreal x, qreal y )
    {
        if( i >= moves.size() )
            return;
        moves[i]->SetOffsetX( (float)x );
        moves[i]->SetOffsetY( (float)y );
    }

    /* from now on: y = y0 + vy t, x = x0 + amp sin( theta0 + omega t )
     * (device pixels, seconds, radians) */
    bool animate( int i, qreal x0, qreal y0, qreal vy, qreal amp, qreal theta0, qreal omega )
    {
        if( i >= moves.size() )
            return true;
        IDCompositionAnimation *ax = NULL, *ay = NULL;
        if( FAILED( dcomp->CreateAnimation( &ax ) ) || FAILED( dcomp->CreateAnimation( &ay ) ) )
        {
            release( ax );
            return false;
        }
        ay->AddCubic( 0, (float)y0, (float)vy, 0, 0 );
        sway( ax, x0, amp, theta0, omega );
        moves[i]->SetOffsetX( ax );
        moves[i]->SetOffsetY( ay );
        release( ax );
        release( ay );
        return true;
    }

    bool commit() { return SUCCEEDED( dcomp->Commit() ); }

private:
    template <typename T> static void release( T *&p ) { if( p ) p->Release(); p = NULL; }

    /* the sine as cubic pieces, one per quarter turn (Hermite: the value and
     * the slope match at each joint; off by under 0.1 % of the sway), the
     * first full turn repeated for good */
    static void sway( IDCompositionAnimation *a, qreal x0, qreal amp, qreal theta0, qreal omega )
    {
        if( amp == 0 || omega <= 0 )
        {
            a->AddCubic( 0, (float)x0, 0, 0, 0 );
            return;
        }
        const qreal quarter = M_PI / 2;
        qreal theta = theta0, t = 0;
        qreal next = ( std::floor( theta0 / quarter ) + 1 ) * quarter;
        for( int k = 0; k < 5; k++, next += quarter )
        {
            const qreal T = ( next - theta ) / omega;
            if( T > 1e-6 )
            {
                const qreal pa = x0 + amp * std::sin( theta ), pb = x0 + amp * std::sin( next );
                const qreal ma = amp * omega * std::cos( theta ), mb = amp * omega * std::cos( next );
                const qreal c = ( 3 * ( pb - pa ) / T - 2 * ma - mb ) / T;
                const qreal d = ( 2 * ( pa - pb ) / T + ma + mb ) / ( T * T );
                a->AddCubic( t, (float)pa, (float)ma, (float)c, (float)d );
                t += T;
            }
            theta = next;
        }
        const qreal turn = 2 * M_PI / omega;
        a->AddRepeat( t, turn );
    }

    void clear()
    {
        if( root )
            root->RemoveAllVisuals();
        for( int i = 0; i < moves.size(); i++ )
            release( moves[i] );
        for( int i = 0; i < visuals.size(); i++ )
            release( visuals[i] );
        for( int i = 0; i < surfaces.size(); i++ )
            release( surfaces[i] );
        moves.clear();
        visuals.clear();
        surfaces.clear();
    }

    ID3D11Device *d3d;
    ID3D11DeviceContext *ctx;
    IDCompositionDevice *dcomp;
    IDCompositionTarget *target;
    IDCompositionVisual *root;
    QVector<IDCompositionSurface *> surfaces;
    QVector<IDCompositionVisual *> visuals;
    QVector<IDCompositionTranslateTransform *> moves;
};
#endif

class SnowOverlay : public OverlayWindow
{
public:
    explicit SnowOverlay( QWidget *owner )
        : OverlayWindow( owner ), level( H::SnowLight ), target( H::SnowLight ), clock( 0 )
#ifdef _WIN32
        , gpu( NULL ), gpuTried( false ), gpuSprites( false ), animated( false ), pathSpeed( 1 ),
          pendingDt( 0 )
#endif
    {
        setAttribute( Qt::WA_TransparentForMouseEvents );
        /* the snow's colour follows the theme, also while it falls */
        connect( Theme::instance(), &Theme::changed, this, [this]() {
            const qreal dpr = devicePixelRatioF();
            for( int i = 0; i < flakes.size(); i++ )
                flakes[i].sprite = flakeSprite( flakes[i].d, flakes[i].alphaPercent, flakes[i].soft, dpr );
#ifdef _WIN32
            gpuSprites = false;
#endif
            update();
        } );
    }

#ifdef _WIN32
    ~SnowOverlay() { delete gpu; }
#endif

    /* flakes per 1200 x 720; eases there, or at once */
    void setTarget( int flakes, bool now )
    {
        target = flakes;
        if( now )
        {
            level = flakes;
            unparkAll();
        }
    }

#ifdef _WIN32
    /* moved by the compositor: no frames needed for it */
    bool onCard() const { return gpu && gpuSprites && animated && hole.isEmpty(); }
#else
    bool onCard() const { return false; }
#endif

    /* what stays clear: a video playing outside the player page */
    void setHole( const QRegion &_hole )
    {
        if( _hole == hole )
            return;
        hole = _hole;
#ifdef _WIN32
        if( gpu && gpuSprites )
            placeAll();     /* none on the card while a hole needs cutting */
#endif
        update();
    }

    void advance( int dt, qint64 now )
    {
#ifdef _WIN32
        /* the compositor moves the flakes: only their coming and going is
         * looked at here, a few times a second */
        if( gpu && animated && hole.isEmpty() )
        {
            pendingDt += dt;
            if( pendingDt < H::PathStep )
                return;
            dt = pendingDt;
        }
        pendingDt = 0;
#endif
        clock = now;
        /* a change of the hour's amount eases in (98 % in SnowEase) */
        level += ( target - level ) * qMin( 1., dt * 4. / H::SnowEase );
        const int active = activeCount();
        const qreal heavy = qBound( 0., ( level - H::SnowLight ) / ( H::SnowHeavy - H::SnowLight ), 1. );
        const qreal speed = 1 / ( 1 - ( 1 - H::HeavySpeedPercent / 100. ) * heavy );
        const qreal h = height();
        for( int i = 0; i < flakes.size(); i++ )
        {
            Flake &f = flakes[i];
            if( f.parked )
            {
                if( i >= active )
                    continue;
                f.parked = false;   /* more snow: in from above, not all at once */
                f.jumped = true;
                f.y = -f.d - rnd( 0, h / 4 );
                f.x = rnd( 0, width() );
            }
            f.y += dt * f.fall * speed * h;
            if( f.y - f.d > h )
            {
                f.y = -f.d;
                f.x = rnd( 0, width() );
                f.parked = i >= active;     /* less snow: it falls out, then waits */
                f.jumped = true;
            }
        }
#ifdef _WIN32
        if( gpuReady() )
        {
            setPaths( speed );
            return;
        }
#endif
        update();
    }

protected:
    void resizeEvent( QResizeEvent *e ) Q_DECL_OVERRIDE
    {
        OverlayWindow::resizeEvent( e );
        fill();
    }

    void paintEvent( QPaintEvent * ) Q_DECL_OVERRIDE
    {
#ifdef _WIN32
        if( gpuReady() )
        {
            placeAll();     /* the layer itself stays clear */
            return;
        }
#endif
        QPainter p( this );
        /* at fractional positions, not snapped to whole pixels: a slow flake
         * glides instead of stepping a pixel at a time */
        p.setRenderHint( QPainter::SmoothPixmapTransform );
        if( !hole.isEmpty() )
            p.setClipRegion( QRegion( rect() ) - hole );
        foreach( const Flake &f, flakes )
            if( !f.parked )
                p.drawPixmap( topLeft( f ), f.sprite );
    }

private:
    QPointF topLeft( const Flake &f ) const
    {
        const qreal x = f.x + f.drift * qSin( f.phase + clock * 2 * M_PI / f.sway );
        const qreal half = f.sprite.width() / ( 2 * f.sprite.devicePixelRatio() );
        return QPointF( x - half, f.y - half );
    }

#ifdef _WIN32
    /* the card draws the snow: set up on first use, the pictures sent again
     * when they change; not while a playing video's hole must stay clear
     * (DirectComposition clips to rectangles only) */
    bool gpuReady()
    {
        if( !gpuTried && isVisible() )
        {
            gpuTried = true;
            gpu = new SnowGpu;
            if( !gpu->init( (HWND)winId() ) )
                dropGpu();
        }
        if( gpu && !gpuSprites )
        {
            QVector<QImage> sprites;
            sprites.reserve( flakes.size() );
            foreach( const Flake &f, flakes )
                sprites << f.sprite.toImage().convertToFormat( QImage::Format_ARGB32_Premultiplied );
            if( !gpu->setSprites( sprites ) )
                dropGpu();
            else
            {
                gpuSprites = true;
                update();   /* clears what Qt drew before */
            }
        }
        return gpu && hole.isEmpty();
    }

    /* the compositor's paths for the flakes that need one: all of them when
     * the snow starts moving or its speed has changed, else the ones that
     * came in or fell out */
    void setPaths( qreal speed )
    {
        const bool all = !animated || qAbs( speed - pathSpeed ) > pathSpeed * H::PathSlackPercent / 100.;
        const qreal dpr = devicePixelRatioF();
        const qreal h = height();
        bool changed = false;
        for( int i = 0; i < flakes.size(); i++ )
        {
            Flake &f = flakes[i];
            if( !all && !f.jumped )
                continue;
            f.jumped = false;
            changed = true;
            if( f.parked )
            {
                gpu->place( i, -H::OffCanvas, -H::OffCanvas );
                continue;
            }
            const qreal half = f.sprite.width() / ( 2 * f.sprite.devicePixelRatio() );
            const qreal omega = 2 * M_PI / f.sway;      /* per ms */
            if( !gpu->animate( i, ( f.x - half ) * dpr, ( f.y - half ) * dpr,
                               f.fall * speed * h * dpr * 1000, f.drift * dpr,
                               f.phase + clock * omega, omega * 1000 ) )
            {
                dropGpu();
                update();
                return;
            }
        }
        animated = true;
        pathSpeed = speed;
        if( changed && !gpu->commit() )
        {
            dropGpu();
            update();
        }
    }

    /* still: where the flakes are now */
    void placeAll()
    {
        animated = false;
        const qreal dpr = devicePixelRatioF();
        const bool shown = hole.isEmpty();
        for( int i = 0; i < flakes.size(); i++ )
        {
            const Flake &f = flakes[i];
            if( f.parked || !shown )
                gpu->place( i, -H::OffCanvas, -H::OffCanvas );
            else
            {
                const QPointF at = topLeft( f ) * dpr;
                gpu->place( i, at.x(), at.y() );
            }
        }
        if( !gpu->commit() )
        {
            dropGpu();      /* the device lost: Qt paints from now on */
            update();
        }
    }

    void dropGpu()
    {
        delete gpu;
        gpu = NULL;
    }
#endif
    qreal area() const
    {
        const Theme *t = Theme::instance();
        const qreal a = qreal( width() ) * height() / ( t->px( H::RefW ) * qreal( t->px( H::RefH ) ) );
        return qMin( a, H::AreaMaxPercent / 100. );
    }

    int activeCount() const { return qMin( flakes.size(), qRound( level * area() ) ); }

    /* the share of the hour, spread over the window (no easing to show) */
    void unparkAll()
    {
        const int active = activeCount();
        for( int i = 0; i < flakes.size(); i++ )
        {
            flakes[i].parked = i >= active;
            flakes[i].y = rnd( 0, height() );
        }
    }

    /* every flake heavy snow needs at this size; the hour's share falls */
    void fill()
    {
        if( width() <= 0 || height() <= 0 )
            return;
        const int n = qRound( H::SnowHeavy * area() );
        if( flakes.size() == n )
            return;
        const Theme *t = Theme::instance();
        const qreal k = t->px( 1000 ) / 1000.;     /* the screen's scale */
        const qreal dpr = devicePixelRatioF();
#ifdef _WIN32
        gpuSprites = false;
#endif
        flakes.clear();
        flakes.reserve( n );
        for( int i = 0; i < n; i++ )
        {
            /* the layer by chance, so any number of them keeps the mix */
            const qreal layer = rnd( 0, 100 );
            Flake f;
            int alphaPercent;
            qreal fallMs;
            bool soft = false;
            if( layer < H::SmallPercent )
            {
                f.d = k * rnd( H::SmallMin, H::SmallMax ) / 10.;
                fallMs = rnd( H::SmallFallMin, H::SmallFallMax );
                alphaPercent = H::SmallAlpha;
            }
            else if( layer < H::SmallPercent + H::MidPercent )
            {
                f.d = k * rnd( H::MidMin, H::MidMax ) / 10.;
                fallMs = rnd( H::MidFallMin, H::MidFallMax );
                alphaPercent = H::MidAlpha;
            }
            else
            {
                f.d = k * rnd( H::LargeMin, H::LargeMax ) / 10.;
                fallMs = rnd( H::LargeFallMin, H::LargeFallMax );
                alphaPercent = H::LargeAlpha;
                soft = true;
            }
            f.fall = 1. / fallMs;
            f.x = rnd( 0, width() );
            f.y = 0;
            f.parked = true;
            f.jumped = true;
            f.drift = k * rnd( H::DriftMin, H::DriftMax ) / 2.;
            f.sway = rnd( H::SwayMin, H::SwayMax );
            f.phase = rnd( 0, 2 * M_PI );
            f.alphaPercent = alphaPercent;
            f.soft = soft;
            f.sprite = flakeSprite( f.d, alphaPercent, soft, dpr );
            flakes << f;
        }
        unparkAll();
    }

    QVector<Flake> flakes;
    qreal level;
    int target;
    qint64 clock;
    QRegion hole;
#ifdef _WIN32
    SnowGpu *gpu;
    bool gpuTried, gpuSprites, animated;
    qreal pathSpeed;
    int pendingDt;
#endif
};

/**********************************************************************
 * The snowman and the snow pile: pictures under the deck's controls
 **********************************************************************/
class DeckDecor : public QWidget
{
public:
    explicit DeckDecor( QWidget *deck )
        : QWidget( deck ), moving( false ), clock( 0 ), lastClock( 0 ), lastWave( 0 ), lastSway( 0 )
    {
        setAttribute( Qt::WA_TransparentForMouseEvents );
        setFocusPolicy( Qt::NoFocus );
        deck->installEventFilter( this );
        setGeometry( deck->rect() );
        lower();
    }

    void setClock( qint64 now, bool _moving )
    {
        clock = now;
        if( moving != _moving )
        {
            moving = _moving;
            lastWave = waveDeg();
            lastSway = swayDeg();
            lastClock = now;
            update();
            return;
        }
        if( !moving || !isVisible() )
            return;
        /* only what changes: a glint while lit, the snowman once its arm or
         * scarf has turned enough to show */
        QRegion dirty;
        const qreal step = H::TurnStepCentiDeg / 100.;
        if( qAbs( waveDeg() - lastWave ) >= step || qAbs( swayDeg() - lastSway ) >= step )
        {
            dirty = snowmanRect().toAlignedRect();
            lastWave = waveDeg();
            lastSway = swayDeg();
        }
        for( int i = 0; i < H::Glints; i++ )
            if( glintPhase( i, now ) >= H::GlintFromPercent || glintPhase( i, lastClock ) >= H::GlintFromPercent )
                dirty += glintRect( i ).toAlignedRect();
        lastClock = now;
        if( !dirty.isEmpty() )
            update( dirty );
    }

protected:
    bool eventFilter( QObject *o, QEvent *e ) Q_DECL_OVERRIDE
    {
        if( o == parent() && ( e->type() == QEvent::Resize || e->type() == QEvent::LayoutRequest ) )
        {
            setGeometry( parentWidget()->rect() );
            lower();
            update();
        }
        return QWidget::eventFilter( o, e );
    }

    void paintEvent( QPaintEvent * ) Q_DECL_OVERRIDE
    {
        QPainter p( this );
        p.setRenderHints( QPainter::Antialiasing | QPainter::SmoothPixmapTransform );
        paintPile( &p );
        if( moving )
            for( int i = 0; i < H::Glints; i++ )
                paintGlint( &p, i );
        paintSnowman( &p );
    }

private:
    qreal unit() const { return Theme::instance()->px( 1000 ) / 1000.; }   /* px per design px */

    /* the design's strip, cut at a lump's end so its right cap meets the
     * deck's right edge: the lumps keep their width (within one lump's
     * share of the deck), the caps theirs */
    void paintPile( QPainter *p )
    {
        const qreal u = unit();
        int pct = 100;
        const QPixmap strip = Holiday::picture( QStringLiteral( "pile" ),
                                                qCeil( u * devicePixelRatioF() * 100 ), &pct );
        if( strip.isNull() )
            return;
        const qreal k = pct / 100.;     /* picture px per unit */
        const qreal room = width() / u - H::PileCap;
        qreal cut = H::PileCap;
        qreal x = H::PileCap;
        for( int i = 0; x < H::PileLen - H::PileCap; i++ )
        {
            x = qMin<qreal>( H::PileLen - H::PileCap,
                             x + H::PileLumpMin + designRnd( i, H::PileSeed ) * H::PileLumpRange );
            if( x > room )
                break;
            cut = x;
        }
        const qreal h = ( H::PileH + H::PileGlow ) * u;
        const qreal top = height() - h;
        p->drawPixmap( QRectF( 0, top, room * u, h ), strip, QRectF( 0, 0, cut * k, strip.height() ) );
        p->drawPixmap( QRectF( room * u, top, H::PileCap * u, h ), strip,
                       QRectF( ( H::PileLen - H::PileCap ) * k, 0, H::PileCap * k, strip.height() ) );
    }

    /* the design's glints: a white spark flashing once per cycle */
    QRectF glintRect( int i ) const
    {
        const qreal u = unit(), r = H::GlintGlow * u;
        const QPointF c( width() * ( 1 + designRnd( i, 32 ) * 98 ) / 100,
                         height() - ( H::GlintBottomMin + designRnd( i, 33 ) * H::GlintBottomRange ) * u );
        return QRectF( c - QPointF( r, r ), QSizeF( 2 * r, 2 * r ) );
    }

    /* where glint i is in its cycle at t, in % (lit from GlintFromPercent) */
    static qreal glintPhase( int i, qint64 t )
    {
        const int period = H::GlintEveryMin + int( designRnd( i, 31 ) * H::GlintEveryRange );
        return ( ( t + qint64( designRnd( i, 34 ) * period ) ) % period ) * 100. / period;
    }

    qreal waveDeg() const { return moving ? -H::WaveDeg * swing( clock, H::Wave ) : 0; }
    qreal swayDeg() const { return moving ? H::SwayDeg * swing( clock, H::Sway ) : 0; }

    void paintGlint( QPainter *p, int i )
    {
        const qreal phase = glintPhase( i, clock );
        if( phase < H::GlintFromPercent )
            return;
        const qreal a = phase < H::GlintPeakPercent
                      ? ( phase - H::GlintFromPercent ) / ( H::GlintPeakPercent - H::GlintFromPercent )
                      : ( 100 - phase ) / ( 100 - H::GlintPeakPercent );
        const QRectF r = glintRect( i );
        const qreal radius = r.width() / 2 * ( .3 + .7 * a );
        QRadialGradient g( r.center(), radius );
        g.setColorAt( 0, alpha( H::Flake, a ) );
        g.setColorAt( qreal( H::GlintSize ) / H::GlintGlow / 2, alpha( H::Flake, a ) );
        g.setColorAt( 1, alpha( H::Flake, 0 ) );
        p->setPen( Qt::NoPen );
        p->setBrush( g );
        p->drawEllipse( r.center(), radius, radius );
    }

    /* the picture's rect: in the free stretch nearest the design's place
     * (380 px of 1200) on the deck's bottom, or none */
    QRectF snowmanRect() const
    {
        const Theme *t = Theme::instance();
        const int w = t->px( H::SnowmanW ), gap = t->px( H::SnowmanGap );
        const qreal s = w / 100.;   /* px per unit */
        if( height() < H::SnowmanUnitsH * s )
            return QRectF();
        QList<QRect> taken;
        foreach( QWidget *c, parentWidget()->findChildren<QWidget *>( QString(), Qt::FindDirectChildrenOnly ) )
            if( c != this && !c->isWindow() && c->isVisible() && !c->geometry().isEmpty() )
                taken << c->geometry();
        std::sort( taken.begin(), taken.end(), []( const QRect &a, const QRect &b ) { return a.left() < b.left(); } );
        QList<int> edges;       /* left, right of each free stretch */
        int x = 0;
        foreach( const QRect &c, taken )
        {
            edges << x << c.left();
            x = qMax( x, c.right() + 1 );
        }
        edges << x << width();
        const int want = width() * H::SnowmanAtPermille / 1000 - w / 2;
        int best = -1, bestDist = INT_MAX;
        for( int i = 0; i + 1 < edges.count(); i += 2 )
        {
            const int lo = edges[i] + gap, hi = edges[i + 1] - gap - w;
            if( hi < lo )
                continue;
            const int at = qBound( lo, want, hi );
            if( qAbs( at - want ) < bestDist )
            {
                bestDist = qAbs( at - want );
                best = at;
            }
        }
        if( best < 0 )
            return QRectF();
        return QRectF( best - H::SnowmanPadX * s, height() - ( H::SnowmanUnitsH + H::SnowmanPadY ) * s,
                       H::SnowmanViewW * s, H::SnowmanViewH * s );
    }

    void paintSnowman( QPainter *p )
    {
        const QRectF r = snowmanRect();
        if( r.isEmpty() )
            return;
        const qreal s = r.width() / H::SnowmanViewW;
        /* the pictures are SnowmanW px per 100 units at 100 % */
        const int want = qCeil( s * devicePixelRatioF() * 100 * 100 / H::SnowmanW );
        const auto layer = [p, &r, want]( const char *name ) {
            const QPixmap pm = Holiday::picture( QStringLiteral( "snowman-%1" ).arg( QLatin1String( name ) ), want );
            p->drawPixmap( r, pm, QRectF( pm.rect() ) );
        };
        const auto turned = [p, &r, s, &layer]( const char *name, int ox, int oy, qreal deg ) {
            const QPointF o = r.topLeft() + QPointF( ( H::SnowmanPadX + ox ) * s, ( H::SnowmanPadY + oy ) * s );
            p->save();
            p->translate( o );
            p->rotate( deg );
            p->translate( -o );
            layer( name );
            p->restore();
        };
        /* the arm behind the body, the scarf's end in front */
        turned( "wave", H::WaveX, H::WaveY, lastWave );
        layer( "body" );
        turned( "sway", H::SwayX, H::SwayY, lastSway );
    }

    bool moving;
    qint64 clock, lastClock;
    qreal lastWave, lastSway;     /* the angles drawn */
};

/**********************************************************************
 * The greeting: once a season, on the first start in it
 **********************************************************************/
class GreetingToast : public OverlayWindow
{
public:
    GreetingToast( QWidget *owner, QWidget *content )
        : OverlayWindow( owner, TakeInput )
    {
        const Theme *t = Theme::instance();
        host = new OverlayHost( content, this );
        connect( host, &OverlayHost::changed, this, [this]() { place(); } );
        QHBoxLayout *row = new QHBoxLayout( this );
        const int padX = t->px( RedesignTokens::Overlay::ToastPadX );
        const int padY = t->px( RedesignTokens::Overlay::ToastPadY );
        row->setContentsMargins( padX, padY, padX / 2, padY );
        row->setSpacing( t->px( RedesignTokens::Overlay::ToastGap ) );
        icon = new QLabel( this );
        row->addWidget( icon );
        text = new QLabel( qtr( "Season's greetings \xE2\x80\x94 holiday effects are on" ), this );
        text->setFont( t->font( Theme::Body ) );
        row->addWidget( text, 1 );
        settings = new QPushButton( qtr( "Settings" ), this );
        settings->setProperty( "role", "outline" );
        row->addWidget( settings );
        close = new QToolButton( this );
        close->setAccessibleName( qtr( "Close" ) );
        close->setToolTip( qtr( "Close" ) );
        close->setAutoRaise( true );
        row->addWidget( close );
        connect( close, &QToolButton::clicked, this, &GreetingToast::dismiss );
        setAccessibleName( text->text() );
        hold.setSingleShot( true );
        hold.setInterval( H::ToastHold );
        connect( &hold, &QTimer::timeout, this, &QWidget::hide );
        connect( Theme::instance(), &Theme::changed, this, [this]() { restyle(); } );
        restyle();
    }

    QPushButton *settingsButton() const { return settings; }
    void dismiss() { hold.stop(); hide(); }

    void showMessage()
    {
        shown = true;
        hold.start();
        place();
#ifndef QT_NO_ACCESSIBILITY
        QAccessibleEvent alertEvent( this, QAccessible::Alert );
        QAccessible::updateAccessibility( &alertEvent );
#endif
    }

protected:
    void paintEvent( QPaintEvent * ) Q_DECL_OVERRIDE
    {
        Theme *theme = Theme::instance();
        const int radius = theme->metric( Theme::RadiusLg );
        QPainter p( this );
        p.setRenderHint( QPainter::Antialiasing );
        p.setPen( theme->ink( RedesignTokens::Overlay::ToastBorderAlpha ) );
        p.setBrush( theme->color( Theme::Hover ) );
        p.drawRoundedRect( QRectF( rect() ).adjusted( .5, .5, -.5, -.5 ), radius, radius );
    }

private:
    void restyle()
    {
        const Theme *t = Theme::instance();
        const int px = t->px( RedesignTokens::Overlay::ToastIcon );
        icon->setPixmap( Theme::instance()->icon( RedesignIcons::IconHoliday, Theme::Accent,
                                                  QSize( px, px ) ).pixmap( QSize( px, px ) ) );
        const int glyph = t->px( H::ToastCloseGlyph );
        close->setIconSize( QSize( glyph, glyph ) );
        close->setIcon( Theme::instance()->icon( RedesignIcons::IconClose, Theme::Text2, QSize( glyph, glyph ) ) );
        close->setFixedSize( t->px( H::ToastClose ), t->px( H::ToastClose ) );
        place();
    }

    /* bottom-centre of the content area, as the other toasts */
    void place()
    {
        if( !shown || !hold.isActive() )
            return;
        if( !host->targetShown() )
        {
            hide();     /* back with the window, while its time lasts */
            return;
        }
        adjustSize();
        const QRect r = host->targetRect();
        const QRect free = uncovered( r );
        resize( qMin( width(), free.width() - 2 * Theme::instance()->px( RedesignTokens::Overlay::ToastMargin ) ),
                height() );
        move( free.center().x() - width() / 2,
              r.bottom() + 1 - Theme::instance()->px( RedesignTokens::Overlay::ToastMargin ) - height() );
        show();
    }

    OverlayHost *host;
    QLabel *icon, *text;
    QPushButton *settings;
    QToolButton *close;
    QTimer hold;
    bool shown = false;
};

/**********************************************************************
 * HolidayEffects
 **********************************************************************/
/* Wakes the GUI once per screen refresh: a timer of any period drifts
 * against the display (16 ms on a 74 Hz screen showed one frame in six
 * twice, a steady judder). DwmFlush (Vista+) returns at each composition;
 * without it, or while it fails or returns at once, a plain frame period. */
/* now, in the monotonic clock's ms (as VblankThread's stamps) */
static qint64 nowMs()
{
    QElapsedTimer t;
    t.start();
    return t.msecsSinceReference();
}

class VblankThread : public QThread
{
public:
    explicit VblankThread( QObject *_target ) : QThread( _target ), target( _target ), stopping( false )
    {
        every.store( 1 );
    }

    /* a tick on every n-th refresh only: still in step with the screen */
    void setEvery( int n ) { every.store( n ); }

    void stop()
    {
        QMutexLocker lock( &mutex );
        stopping = true;
    }

    /* the time of the latest refresh (ms, the monotonic clock's); the next one may post */
    qint64 takeFrame()
    {
        pending.store( 0 );
        return stamp.load();
    }

protected:
    void run() Q_DECL_OVERRIDE
    {
#ifdef _WIN32
        typedef HRESULT (WINAPI *DwmFlushFn)( void );
        HMODULE dwm = LoadLibraryW( L"dwmapi.dll" );
        DwmFlushFn flush = dwm ? reinterpret_cast<DwmFlushFn>( GetProcAddress( dwm, "DwmFlush" ) ) : NULL;
#endif
        QElapsedTimer t;
        t.start();
        int quick = 0;
        unsigned count = 0;
        for( ;; )
        {
            const qint64 before = t.elapsed();
            bool synced = false;
#ifdef _WIN32
            synced = flush && SUCCEEDED( flush() );
#endif
            /* returning at once again and again: no composition to wait for */
            quick = synced && t.elapsed() - before < 1 ? quick + 1 : 0;
            if( !synced || quick > 2 )
#ifdef _WIN32
                Sleep( H::Frame );
#else
                QThread::usleep( H::Frame * 1000 );
#endif
            QMutexLocker lock( &mutex );
            if( stopping )
                break;
            if( ++count % every.load() )
                continue;
            stamp.store( t.msecsSinceReference() + t.elapsed() );
            if( pending.testAndSetOrdered( 0, 1 ) )    /* one tick queued at most */
                QMetaObject::invokeMethod( target, "tick", Qt::QueuedConnection );
        }
#ifdef _WIN32
        if( dwm )
            FreeLibrary( dwm );
#endif
    }

private:
    QObject *target;
    QMutex mutex;
    bool stopping;
    QAtomicInt pending, every;
    QAtomicInteger<qint64> stamp;
};

HolidayEffects::HolidayEffects( intf_thread_t *_p_intf, QWidget *_window,
                                QStackedWidget *_content, QWidget *_video )
    : QObject( _window ), p_intf( _p_intf ), window( _window ), content( _content ),
      video( _video ), toast( NULL ), elapsed( 0 ), lastTick( 0 ), greetPending( false ),
      displayOn( true ), locked( false ), displayNotify( NULL ), vblank( NULL ),
      wantMoving( false ), decorMoving( false )
{
#ifdef _WIN32
    /* Vista and later; looked up, the build targets XP */
    HWND hwnd = (HWND)window->winId();
    typedef HANDLE (WINAPI *RegisterPowerFn)( HANDLE, LPCGUID, DWORD );
    RegisterPowerFn registerPower = reinterpret_cast<RegisterPowerFn>(
        GetProcAddress( GetModuleHandleW( L"user32.dll" ), "RegisterPowerSettingNotification" ) );
    if( registerPower )
        displayNotify = registerPower( hwnd, &ConsoleDisplayState, 0 /* DEVICE_NOTIFY_WINDOW_HANDLE */ );
    typedef BOOL (WINAPI *RegisterSessionFn)( HWND, DWORD );
    HMODULE wts = LoadLibraryW( L"wtsapi32.dll" );
    RegisterSessionFn registerSession = wts ? reinterpret_cast<RegisterSessionFn>(
        GetProcAddress( wts, "WTSRegisterSessionNotification" ) ) : NULL;
    if( registerSession )
        registerSession( hwnd, 0 /* NOTIFY_FOR_THIS_SESSION */ );
    qApp->installNativeEventFilter( this );
#endif
    host = new OverlayHost( window, this );
    snow = new SnowOverlay( window );
    snow->setTarget( Holiday::snowFlakes( Holiday::timeOfDay() ), true );
    /* the snow on the graphics card, nothing else moving: a few looks a second */
    slow.setInterval( H::PathStep );
    connect( &slow, &QTimer::timeout, this, [this]() { step( nowMs() ); } );
    minute.setInterval( H::SnowCheck );
    connect( &minute, &QTimer::timeout, this, &HolidayEffects::checkSnow );
    connect( host, &OverlayHost::changed, this, &HolidayEffects::refresh );
    connect( content, &QStackedWidget::currentChanged, this, &HolidayEffects::refresh );
    connect( THEMIM->getIM(), &InputManager::playingStatusChanged, this, &HolidayEffects::refresh );
    connect( THEMIM->getIM(), &InputManager::voutChanged, this, &HolidayEffects::refresh );
    /* Windows animations switched on or off */
    connect( Theme::instance(), &Theme::changed, this, &HolidayEffects::refresh );

    /* once a season: its year, from Dec 15, in the settings */
    greetPending = Holiday::on()
                && getSettings()->value( "Holiday/greeted", 0 ).toInt() != Holiday::seasonYear( Holiday::today() );
    reload();
}

void HolidayEffects::reload()
{
    if( decor )
        decor->setVisible( Holiday::on() );
    if( Holiday::on() )
        minute.start();
    else
    {
        minute.stop();
        /* its "holiday effects are on" is no longer true */
        greetPending = false;
        if( toast )
            toast->dismiss();
    }
    refresh();
}

void HolidayEffects::checkSnow()
{
    /* still with Windows animations off: the new amount at once */
    snow->setTarget( Holiday::snowFlakes( Holiday::timeOfDay() ), reducedMotion() );
    if( reducedMotion() )
        snow->update();
}

void HolidayEffects::setDeck( ControlsWidget *deck )
{
    delete decor;
    if( Holiday::on() && deck )
        decor = new DeckDecor( deck );
    refresh();
}

void HolidayEffects::refresh()
{
    const bool on = Holiday::on();
    const bool shown = host->targetShown() && !window->isFullScreen() && displayOn && !locked;
    InputManager *im = THEMIM->getIM();
    const bool videoPlays = video && im->hasVideo() && im->playingStatus() == PLAYING_S;
    const bool onPlayer = video && content->currentWidget() == video;
    /* around the video, never on it while it plays */
    const bool overlay = on && shown && !( videoPlays && onPlayer );
    if( overlay )
    {
        const QRect area = host->targetRect();
        if( snow->geometry() != area )
            snow->setGeometry( area );
        /* a video playing elsewhere (the now-playing bar's thumb) stays clear */
        QRegion hole;
        if( videoPlays && video->isVisible() )
            hole = QRect( snow->mapFromGlobal( video->mapToGlobal( QPoint( 0, 0 ) ) ), video->size() );
        snow->setHole( hole );
    }
    if( snow->isVisible() != overlay )
        snow->setVisible( overlay );

    const bool deckShown = decor && decor->isVisible() && decor->parentWidget()->isVisible();
    const bool moving = on && shown && !reducedMotion() && !( videoPlays && onPlayer )
                     && ( overlay || deckShown );
    wantMoving = moving;
    decorMoving = moving && deckShown;
    pace();
    if( decor )
        decor->setClock( elapsed, moving );
    if( !moving )
        snow->update();     /* drawn still */

    if( greetPending && shown )
    {
        greetPending = false;
        greet();
    }
}

HolidayEffects::~HolidayEffects()
{
    stopFrames();
#ifdef _WIN32
    qApp->removeNativeEventFilter( this );
    typedef BOOL (WINAPI *UnregisterPowerFn)( HANDLE );
    UnregisterPowerFn unregisterPower = reinterpret_cast<UnregisterPowerFn>(
        GetProcAddress( GetModuleHandleW( L"user32.dll" ), "UnregisterPowerSettingNotification" ) );
    if( unregisterPower && displayNotify )
        unregisterPower( displayNotify );
    typedef BOOL (WINAPI *UnregisterSessionFn)( HWND );
    HMODULE wts = GetModuleHandleW( L"wtsapi32.dll" );
    UnregisterSessionFn unregisterSession = wts ? reinterpret_cast<UnregisterSessionFn>(
        GetProcAddress( wts, "WTSUnRegisterSessionNotification" ) ) : NULL;
    if( unregisterSession )
        unregisterSession( (HWND)window->winId() );
#endif
}

bool HolidayEffects::nativeEventFilter( const QByteArray &, void *message, long * )
{
#ifdef _WIN32
    const MSG *msg = static_cast<const MSG *>( message );
    if( msg->message == WM_POWERBROADCAST && msg->wParam == 0x8013 /* PBT_POWERSETTINGCHANGE */ )
    {
        const POWERBROADCAST_SETTING *s = reinterpret_cast<const POWERBROADCAST_SETTING *>( msg->lParam );
        if( s && IsEqualGUID( s->PowerSetting, ConsoleDisplayState ) && s->DataLength >= sizeof( DWORD ) )
        {
            displayOn = *reinterpret_cast<const DWORD *>( s->Data ) != 0;   /* 0 off, 1 on, 2 dimmed */
            refresh();
        }
    }
    else if( msg->message == 0x02B1 /* WM_WTSSESSION_CHANGE */
          && ( msg->wParam == 7 /* WTS_SESSION_LOCK */ || msg->wParam == 8 /* UNLOCK */ ) )
    {
        locked = msg->wParam == 7;
        refresh();
    }
#else
    Q_UNUSED( message );
#endif
    return false;
}

void HolidayEffects::stopFrames()
{
    if( !vblank )
        return;
    /* not waited for: it may sit in DwmFlush until the next refresh. After
     * stop() it calls nothing here, and deletes itself when it ends. */
    vblank->stop();
    connect( vblank, &QThread::finished, vblank, &QObject::deleteLater );
    vblank->setParent( NULL );
    vblank = NULL;
}

/* every screen refresh while something is drawn frame by frame (the deck's
 * snowman and glints, or the snow without the graphics card), else the
 * slow timer, else nothing */
void HolidayEffects::pace()
{
    const bool fast = wantMoving && ( decorMoving || !snow->onCard() );
    const bool slowly = wantMoving && !fast;
    if( ( fast || slowly ) && !vblank && !slow.isActive() )
        lastTick = nowMs();
    if( fast && !vblank )
    {
        vblank = new VblankThread( this );
        vblank->start();
    }
    else if( !fast && vblank )
        stopFrames();
    /* the deck's slow motions alone (the snow on the card): every other refresh */
    if( vblank )
        vblank->setEvery( snow->onCard() || !snow->isVisible() ? H::DecorEvery : 1 );
    if( slowly && !slow.isActive() )
        slow.start();
    else if( !slowly && slow.isActive() )
        slow.stop();
}

void HolidayEffects::tick()
{
    if( !vblank )
        return;     /* posted by a thread since stopped */
    step( vblank->takeFrame() );
}

void HolidayEffects::step( qint64 now )
{
    /* after a stall, no jump */
    const int dt = (int)qBound<qint64>( 0, now - lastTick, 4 * H::PathStep );
    lastTick = now;
    elapsed += dt;
    if( snow->isVisible() )
        snow->advance( dt, elapsed );
    if( decor && decorMoving )
        decor->setClock( elapsed, true );
    pace();     /* the snow may have gone to the card, or come back */
}

void HolidayEffects::greet()
{
    getSettings()->setValue( "Holiday/greeted", Holiday::seasonYear( Holiday::today() ) );
    toast = new GreetingToast( window, content );
    connect( toast->settingsButton(), &QPushButton::clicked, this, [this]() {
        toast->dismiss();
        emit preferencesRequested();
    } );
    toast->showMessage();
}
