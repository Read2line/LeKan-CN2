/***************************************************************************
  reoslongitudinalprofilewidget.cpp - ReosLongitudinalProfileWidget

 ---------------------
 begin                : 11.1.2021
 copyright            : (C) 2021 by Vincent Cloarec
 email                : vcloarec at gmail dot com
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/
#include "reoslongitudinalprofilewidget.h"
#include "ui_reoslongitudinalprofilewidget.h"

#include <QLayout>
#include <QAction>
#include <QHeaderView>
#include <QPushButton>
#include <QFileDialog>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QDataStream>
#include <cmath>
#include <QGraphicsSceneMouseEvent>

#include "reoswatershed.h"
#include "reosplotwidget.h"
#include "reosprocesscontroler.h"
#include "reoseditableprofile.h"
#include "reosdigitalelevationmodel.h"
#include "reosmap.h"
#include "reosmaptool.h"
#include "reossettings.h"
#include "reosstyleregistery.h"
#include "reosguicontext.h"

ReosLongitudinalProfileWidget::ReosLongitudinalProfileWidget( const ReosGuiContext &context ) :
  ReosActionWidget( context.parent() ),
  ui( new Ui::ReosLongitudinalProfileWidget )
  , mMap( context.map() )
  , mCurrentStreamLine( context.map() )
  , mActionDrawStreamLine( new QAction( QIcon( QStringLiteral( ":/images/drawStreamLine.svg" ) ), tr( "Draw Flow Path on Map" ), this ) )
  , mActionEditStreamLine( new QAction( QIcon( QStringLiteral( ":/images/editStreamLine.svg" ) ), tr( "Edit Flow Path on Map" ), this ) )
  , mActionZoomOnDEMProfileExtent( new QAction( QIcon( QStringLiteral( ":/images/demProfileExtent.svg" ) ), tr( "Zoom on DEM Profile Extent" ), this ) )
  , mActionDrawStreamLineFromDownstream( new QAction( QIcon( QStringLiteral( ":/images/drawToUpstream.svg" ) ), tr( "Draw Longest Flow Path From Downstream" ), this ) )
  , mActionDrawStreamLineFromPointToDownstream( new QAction( QIcon( QStringLiteral( ":/images/drawToDownstream.svg" ) ), tr( "Draw Flow Path From a Upstream Point on Map" ), this ) )
  , mActionGroupStreamLineMapTool( new QActionGroup( this ) )

{
  ui->setupUi( this );
  setWindowFlag( Qt::Dialog );
  ui->mComboBoxDEM->setGisEngine( mMap->engine() );

  ui->label_2->setVisible( false );
  ui->mLabelWatershedName->setVisible( false );
  ui->line->setVisible( false );
  ui->label_5->setVisible( false );
  ui->label->setVisible( false );
  ui->mComboBoxDEM->setVisible( false );
  ui->mWidgetToolStreamLine->setVisible( false );
  ui->line_2->setVisible( false );

  ui->mSplitter->setStretchFactor( 0, 2 );
  ui->mSplitter->setStretchFactor( 1, 1 );
  ui->verticalLayoutWidget->setMinimumWidth( 460 );

//**** set up editable profile
  mDemCurve = new ReosPlotCurve( tr( "Profile on current DEM" ), QColor( 0, 155, 242 ), 3 );
  mProfile = new ReosEditableProfile();
  ui->mPlotWidget->setLegendAlignement( Qt::AlignRight );
  ui->mPlotWidget->setSettingsContext( QStringLiteral( "watershed-longitudinal-profil" ) );
  ui->mPlotWidget->addPlotItem( mProfile );
  ui->mPlotWidget->setMagnifierType( ReosPlotWidget::normalMagnifier );
  ui->mProfileTableView->setModel( mProfile->tableModel() );
  ui->mProfileTableView->horizontalHeader()->setMinimumSectionSize( 76 );
  ui->mProfileTableView->horizontalHeader()->setSectionResizeMode( QHeaderView::Stretch );

  ui->mPlotWidget->addPlotItem( mDemCurve );

  QToolBar *profileToolBar = new QToolBar;
  profileToolBar->setIconSize( ReosStyleRegistery::instance()->toolBarIconSize( this ) );
  profileToolBar->addActions( mProfile->actionsToolBar() );
  QHBoxLayout *profileBarLayout = qobject_cast<QHBoxLayout *>( ui->mWidgetToolProfile->layout() );
  profileBarLayout->addWidget( profileToolBar );
  profileBarLayout->addStretch( 1 );
  QPushButton *exportExcelBtn = new QPushButton( tr( "Export Excel" ), ui->mWidgetToolProfile );
  exportExcelBtn->setMinimumHeight( 26 );
  exportExcelBtn->setStyleSheet( QStringLiteral( "QPushButton { padding: 3px 12px; }" ) );
  profileBarLayout->addWidget( exportExcelBtn );
  connect( exportExcelBtn, &QPushButton::clicked, this, &ReosLongitudinalProfileWidget::onExportExcel );

//****** set up stream line tools
  mMapToolDrawStreamLine = new ReosMapToolDrawPolyline( mMap );
  mMapToolDrawStreamLine->setAction( mActionDrawStreamLine );
  mActionGroupStreamLineMapTool->addAction( mActionDrawStreamLine );
  mActionGroupStreamLineMapTool->addAction( mActionEditStreamLine );
  mActionGroupStreamLineMapTool->addAction( mActionDrawStreamLineFromPointToDownstream );
  mActionGroupStreamLineMapTool->addAction( mActionDrawStreamLineFromDownstream );
  mActionGroupStreamLineMapTool->setExclusive( true );

  QToolBar *streamLineToolBar = new QToolBar;
  mActionDrawStreamLine->setCheckable( true );
  streamLineToolBar->addActions( mActionGroupStreamLineMapTool->actions() );
  streamLineToolBar->addAction( mActionZoomOnDEMProfileExtent );
  streamLineToolBar->setIconSize( ReosStyleRegistery::instance()->toolBarIconSize( this ) );
  ui->mWidgetToolStreamLine->layout()->addWidget( streamLineToolBar );
  connect( mMapToolDrawStreamLine, &ReosMapToolDrawPolyline::drawn, this, &ReosLongitudinalProfileWidget::onStreamLineChanged );
  mMapToolDrawStreamLine->setColor( QColor( 0, 155, 242 ) );
  mMapToolDrawStreamLine->setSecondaryStrokeColor( Qt::white );
  mMapToolDrawStreamLine->setStrokeWidth( 3 );
  mMapToolDrawStreamLine->setLineStyle( Qt::DashLine );
  mCurrentStreamLine.activeMarker( true );
  mMapTools << mMapToolDrawStreamLine;

  ui->mPlotWidget->setTitleAxeX( tr( "Distance (meter)" ) );
  ui->mPlotWidget->setTitleAxeYLeft( tr( "Elevation" ) );

  connect( ui->mPlotWidget, &ReosPlotWidget::cursorMoved, this, &ReosLongitudinalProfileWidget::onProfileCursorMove );

  mMapToolEditStreamLine = new ReosMapToolEditMapPolyline( mMap );
  mActionEditStreamLine->setCheckable( true );
  mMapToolEditStreamLine->setAction( mActionEditStreamLine );
  mMapToolEditStreamLine->setMapPolyline( &mCurrentStreamLine );
  mMapTools << mMapToolEditStreamLine;
  connect( mMapToolEditStreamLine, &ReosMapToolEditMapPolyline::polylineEdited, this, &ReosLongitudinalProfileWidget::onStreamLineEdited );
  mCurrentStreamLine.setWidth( 3 );
  mCurrentStreamLine.setExternalWidth( 5 );
  mCurrentStreamLine.setColor( QColor( 0, 155, 242 ) );
  mCurrentStreamLine.setExternalColor( Qt::white );
  mCurrentStreamLine.setZValue( 9 );

  mMapToolSelectMapUpstreamPoint = new ReosMapToolDrawPoint( mMap );
  mMapToolSelectMapUpstreamPoint->setAction( mActionDrawStreamLineFromPointToDownstream );
  mActionDrawStreamLineFromPointToDownstream->setCheckable( true );
  mMapTools << mMapToolSelectMapUpstreamPoint;


  connect( mMapToolSelectMapUpstreamPoint, &ReosMapToolDrawPoint::drawn, this, &ReosLongitudinalProfileWidget::drawStreamLinefromPointToDownstream );
  connect( mActionDrawStreamLineFromDownstream, &QAction::triggered, this, &ReosLongitudinalProfileWidget::drawStreamLinefromPointToUpStream );
  connect( mActionZoomOnDEMProfileExtent, &QAction::triggered, this, &ReosLongitudinalProfileWidget::zoomOnDEMProfileExtent );

  mNeedUpdateDEMProfil = true;
  askForUpdateDEMProfile();

  connect( mProfile, &ReosEditableProfile::profileChanged, this, &ReosLongitudinalProfileWidget::updateProfile );
  connect( ui->mComboBoxDEM, QOverload<int>::of( &QComboBox::currentIndexChanged ), this, &ReosLongitudinalProfileWidget::askForUpdateDEMProfile );
  connect( ui->mComboBoxDEM, QOverload<int>::of( &QComboBox::currentIndexChanged ), this, &ReosLongitudinalProfileWidget::updateWithDirectionTools );
  connect( this, &ReosActionWidget::opened, this, &ReosLongitudinalProfileWidget::onOpened );
}

ReosLongitudinalProfileWidget::~ReosLongitudinalProfileWidget()
{
  delete ui;
}

void ReosLongitudinalProfileWidget::setVisibleStreamLine( bool visible )
{
  mCurrentStreamLine.setVisible( visible );
}


void ReosLongitudinalProfileWidget::setCurrentWatershed( ReosWatershed *ws )
{
  if ( ws )
    ui->mLabelWatershedName->setText( ws->watershedName()->value() );

  mCurrentWatershed = ws;

  if ( mCurrentWatershed )
  {
    mProfile->setProfile( mCurrentWatershed->profile() );
    mCurrentStreamLine.resetPolyline( mCurrentWatershed->streamPath() );
  }
  else
  {
    mCurrentStreamLine.resetPolyline();
    mProfile->setProfile( QPolygonF() );
  }

  updateWithDirectionTools();
  mNeedUpdateDEMProfil = true;
  askForUpdateDEMProfile();
}

void ReosLongitudinalProfileWidget::updateProfile()
{
  const QPolygonF &profile = mProfile->profile();
  if ( mCurrentWatershed && profile != mCurrentWatershed->profile() )
    mCurrentWatershed->setProfile( profile );

  double length = 0.0;
  double horizontalLength = 0.0;
  double numerator = 0.0;
  const double h0 = profile.isEmpty() ? 0.0 : profile.last().y();

  for ( int i = 0; i < profile.size() - 1; ++i )
  {
    const QPointF &p1 = profile.at( i );
    const QPointF &p2 = profile.at( i + 1 );
    const double dx = fabs( p2.x() - p1.x() );
    const double dy = fabs( p2.y() - p1.y() );
    const double dl = sqrt( std::pow( dx, 2 ) + pow( dy, 2 ) );
    length += dl;
    if ( dx > 0.0 )
    {
      const double h1 = p1.y() - h0;
      const double h2 = p2.y() - h0;
      numerator += ( h1 + h2 ) * dx;
      horizontalLength += dx;
    }
  }

  const double averageSlope = ( horizontalLength > 0.0 ) ? ( numerator / ( horizontalLength * horizontalLength ) ) : std::numeric_limits<double>::quiet_NaN();

  QString txtSlope;

  if ( std::isnan( averageSlope ) || std::isinf( averageSlope ) )
  {
    txtSlope = '-';
  }
  else
  {
    txtSlope = QString::number( averageSlope * 1000, 'f', 2 );
    txtSlope.append( " " );
    txtSlope.append( QChar( 0x2030 ) );
  }

  ui->mLabelAverageSlope->setText( txtSlope );

  QString txtLength;
  if ( std::isnan( horizontalLength ) || std::isinf( horizontalLength ) )
  {
    txtLength = '-';
  }
  else if ( horizontalLength >= 100000 )
  {
    txtLength = QString::number( horizontalLength / 1000, 'f', 2 );
    txtLength.append( tr( " km" ) );
  }
  else
  {
    txtLength = QString::number( horizontalLength, 'f', 0 );
    txtLength.append( tr( " m" ) );
  }

  double drop;
  QString txtDrop;
  if ( profile.size() < 2 )
  {
    drop = std::numeric_limits<double>::quiet_NaN();
    txtDrop = '-';
  }
  else
  {
    drop = profile.first().y() - profile.last().y() ;
    txtDrop = QString::number( drop, 'f', 2 );
  }

  ui->mLabelTotalLength->setText( txtLength );
  ui->mLabelDrop->setText( txtDrop );

}

void ReosLongitudinalProfileWidget::onProfileCursorMove( const QPointF &point )
{
  double d = mMap->engine()->convertLengthFromMeterToMapunit( point.x() );
  mCurrentStreamLine.setMarkerDistance( d );
}

void ReosLongitudinalProfileWidget::onStreamLineChanged( const QPolygonF &streamLine )
{
  if ( mCurrentWatershed )
    mCurrentWatershed->setStreamPath( streamLine );

  mCurrentStreamLine.resetPolyline( streamLine );
  askForUpdateDEMProfile();
}

void ReosLongitudinalProfileWidget::onStreamLineEdited()
{
  if ( mCurrentWatershed )
    mCurrentWatershed->setStreamPath( mCurrentStreamLine.mapPolyline() );

  askForUpdateDEMProfile();
}

void ReosLongitudinalProfileWidget::updateDEMProfile()
{
  if ( !mNeedUpdateDEMProfil )
    return;

  if ( !isVisible() )
    return;

  if ( !mCurrentWatershed )
  {
    mDemCurve->setData( QPolygonF() );
    return;
  }

  QPolygonF streamLine = mCurrentWatershed->streamPath();

  QPolygonF profile;
  QString currentDEmId = ui->mComboBoxDEM->currentDemLayerId();
  std::unique_ptr<ReosDigitalElevationModel> dem;

  dem.reset( mMap->engine()->getDigitalElevationModel( currentDEmId ) );
  if ( dem )
  {
    ReosElevationOnPolylineProcess pr( dem.get() );
    pr.setEntryPolyline( streamLine, mMap->engine()->crs() );
    ReosProcessControler *controler = new ReosProcessControler( &pr, this );
    controler->exec();

    profile = pr.resultProfile();//dem->elevationOnPolyline( streamLine, mMap->engine()->crs() );
    if ( profile.count() > 1 )
    {
      const QPolygonF autoProfile = ReosWatershed::buildSichuanSlopeProfile( profile );

      // 顺流单调降序滤波用于蓝线展示
      for ( int i = 1; i < profile.size(); ++i )
      {
        if ( profile[i].y() > profile[i - 1].y() )
          profile[i].setY( profile[i - 1].y() );
      }

      mDemCurve->setData( profile );
      if ( mProfile->profile().size() <= 2 && autoProfile.size() >= 2 )
      {
        mProfile->setProfile( autoProfile );
      }
    }
    else
    {
      mDemCurve->setData( QPolygonF() );
    }
  }

  updateProfile();
  mNeedUpdateDEMProfil = false;
}

void ReosLongitudinalProfileWidget::updateWithDirectionTools()
{
  // activate/deactive tools depending of direction data exist
  bool hasDirection = mCurrentWatershed && mCurrentWatershed->hasDirectiondata( ui->mComboBoxDEM->currentDemLayerId() );
  mActionDrawStreamLineFromPointToDownstream->setEnabled( hasDirection );
  mActionDrawStreamLineFromDownstream->setEnabled( hasDirection );
}

void ReosLongitudinalProfileWidget::onOpened()
{
  askForUpdateDEMProfile();
}

void ReosLongitudinalProfileWidget::askForUpdateDEMProfile()
{
  mNeedUpdateDEMProfil = true;
  updateDEMProfile();
}

void ReosLongitudinalProfileWidget::zoomOnDEMProfileExtent()
{
  if ( mDemCurve )
    mDemCurve->zoomOnExtent();

  ui->mPlotWidget->resetZoomBase();

}

void ReosLongitudinalProfileWidget::drawStreamLinefromPointToDownstream( const QPointF &point )
{
  if ( !mCurrentWatershed )
    return;

  if ( !ReosGeometryUtils::pointIsInsidePolygon( point, mCurrentWatershed->delineating() ) )
    return;

  QString demLayerId = ui->mComboBoxDEM->currentDemLayerId();

  if ( mCurrentWatershed->hasDirectiondata( demLayerId ) )
  {
    const ReosRasterExtent &rasterExtent = mCurrentWatershed->directionExtent( demLayerId );
    const ReosRasterCellPos pos = rasterExtent.mapToCellPos( point );
    std::unique_ptr<ReosRasterWatershedTraceDownstream> pr = std::make_unique<ReosRasterWatershedTraceDownstream>(
          mCurrentWatershed->directions( demLayerId ),
          mCurrentWatershed->delineating(),
          rasterExtent,
          pos );

    ReosProcessControler *controler = new ReosProcessControler( pr.get(), this );
    controler->exec();

    if ( pr->isSuccessful() )
      onStreamLineChanged( pr->resultPolyline() );

    controler->deleteLater();
  }

}

void ReosLongitudinalProfileWidget::drawStreamLinefromPointToUpStream()
{
  if ( !mCurrentWatershed )
    return;

  QString demLayerId = ui->mComboBoxDEM->currentDemLayerId();

  if ( mCurrentWatershed->hasDirectiondata( demLayerId ) && !mCurrentWatershed->downstreamLine().empty() )
  {
    const ReosRasterExtent &rasterExtent = mCurrentWatershed->directionExtent( demLayerId );
    ReosRasterLine entryLine;
    for ( const QPointF &pt : mCurrentWatershed->downstreamLine() )
      entryLine.addPoint( rasterExtent.mapToCellPos( pt ) );

    // First search the longest path;
    std::unique_ptr<ReosRasterWatershedFromDirectionAndDownStreamLine> pr_1 =
      std::make_unique<ReosRasterWatershedFromDirectionAndDownStreamLine>(
        mCurrentWatershed->directions( demLayerId ),
        entryLine,
        new ReosRasterTestingCellInPolygon( rasterExtent, mCurrentWatershed->delineating() ) );

    pr_1->setInformation( tr( "Searching for the longest path" ) );
    std::unique_ptr<ReosProcessControler> controler = std::make_unique<ReosProcessControler>( pr_1.get(), this );
    controler->exec();

    if ( pr_1->isSuccessful() )
    {
      // Now need to go downstream to obtain the polyline ...
      ReosRasterCellPos upstreamPos = pr_1->endOfLongerPath();

      pr_1.reset(); //not needd anymore

      std::unique_ptr<ReosRasterWatershedTraceDownstream> pr_2 = std::make_unique<ReosRasterWatershedTraceDownstream>(
            mCurrentWatershed->directions( demLayerId ),
            mCurrentWatershed->delineating(),
            rasterExtent,
            upstreamPos );

      pr_2->setInformation( tr( "trace longer path" ) );

      controler.reset( new ReosProcessControler( pr_2.get(), this ) );
      controler->exec();

      if ( pr_2->isSuccessful() )
        onStreamLineChanged( pr_2->resultPolyline() );

    }
  }
}

namespace
{
  quint32 zipCrc32( const QByteArray &data )
  {
    quint32 crc = 0xFFFFFFFFu;
    for ( unsigned char b : data )
    {
      crc ^= b;
      for ( int k = 0; k < 8; ++k )
        crc = ( crc & 1u ) ? ( ( crc >> 1 ) ^ 0xEDB88320u ) : ( crc >> 1 );
    }
    return crc ^ 0xFFFFFFFFu;
  }

  bool writeStoreZip( const QString &filePath, const QList<QPair<QByteArray, QByteArray>> &entries )
  {
    QFile outFile( filePath );
    if ( !outFile.open( QIODevice::WriteOnly ) )
      return false;

    QDataStream out( &outFile );
    out.setByteOrder( QDataStream::LittleEndian );

    struct CdRecord
    {
      QByteArray name;
      quint32 crc;
      quint32 size;
      quint32 offset;
    };
    QVector<CdRecord> records;
    records.reserve( entries.size() );

    for ( const auto &entry : entries )
    {
      const QByteArray &name = entry.first;
      const QByteArray &data = entry.second;
      const quint32 crc = zipCrc32( data );
      const quint32 size = static_cast<quint32>( data.size() );
      const quint32 offset = static_cast<quint32>( outFile.pos() );

      out << quint32( 0x04034B50u )
          << quint16( 20 ) << quint16( 0 ) << quint16( 0 )
          << quint16( 0 ) << quint16( 0 )
          << crc << size << size
          << quint16( name.size() ) << quint16( 0 );
      out.writeRawData( name.constData(), name.size() );
      out.writeRawData( data.constData(), data.size() );

      records.append( {name, crc, size, offset} );
    }

    const quint32 cdStart = static_cast<quint32>( outFile.pos() );
    for ( const CdRecord &rec : records )
    {
      out << quint32( 0x02014B50u )
          << quint16( 20 ) << quint16( 20 ) << quint16( 0 ) << quint16( 0 )
          << quint16( 0 ) << quint16( 0 )
          << rec.crc << rec.size << rec.size
          << quint16( rec.name.size() ) << quint16( 0 ) << quint16( 0 )
          << quint16( 0 ) << quint16( 0 ) << quint32( 0 )
          << rec.offset;
      out.writeRawData( rec.name.constData(), rec.name.size() );
    }
    const quint32 cdSize = static_cast<quint32>( outFile.pos() ) - cdStart;

    out << quint32( 0x06054B50u )
        << quint16( 0 ) << quint16( 0 )
        << quint16( records.size() ) << quint16( records.size() )
        << cdSize << cdStart << quint16( 0 );

    outFile.close();
    return true;
  }

  QString xmlEsc( const QString &s )
  {
    QString r = s;
    r.replace( '&', QStringLiteral( "&amp;" ) );
    r.replace( '<', QStringLiteral( "&lt;" ) );
    r.replace( '>', QStringLiteral( "&gt;" ) );
    return r;
  }

  QString inlineStrCell( const QString &ref, int styleId, const QString &text )
  {
    return QStringLiteral( "<c r=\"%1\" s=\"%2\" t=\"inlineStr\"><is><t>%3</t></is></c>" )
           .arg( ref ).arg( styleId ).arg( xmlEsc( text ) );
  }

  QString numCell( const QString &ref, int styleId, const QString &valStr )
  {
    return QStringLiteral( "<c r=\"%1\" s=\"%2\"><v>%3</v></c>" )
           .arg( ref ).arg( styleId ).arg( valStr );
  }

  QString formulaCell( const QString &ref, int styleId, const QString &formula, const QString &cachedVal )
  {
    return QStringLiteral( "<c r=\"%1\" s=\"%2\"><f>%3</f><v>%4</v></c>" )
           .arg( ref ).arg( styleId ).arg( xmlEsc( formula ) ).arg( cachedVal );
  }
}

void ReosLongitudinalProfileWidget::onExportExcel()
{
  const QPolygonF &profile = mProfile->profile();
  if ( profile.size() < 2 )
    return;

  ReosSettings settings;
  const QString lastDir = settings.value( QStringLiteral( "Path/ExportExcel" ) ).toString();
  QString wsName = mCurrentWatershed ? mCurrentWatershed->watershedName()->value() : tr( "Watershed" );
  wsName.replace( '/', '_' ).replace( '\\', '_' ).replace( ':', '_' );
  const QString fileSuffix = tr( "LongitudinalSlopeTable" );
  const QString defaultPath = lastDir.isEmpty()
                              ? QStringLiteral( "%1_%2.xlsx" ).arg( wsName, fileSuffix )
                              : QStringLiteral( "%1/%2_%3.xlsx" ).arg( lastDir, wsName, fileSuffix );

  QString fileName = QFileDialog::getSaveFileName( this, tr( "Export Longitudinal Profile to Excel" ), defaultPath, tr( "Excel Workbook (*.xlsx)" ) );
  if ( fileName.isEmpty() )
    return;
  if ( !fileName.endsWith( QStringLiteral( ".xlsx" ), Qt::CaseInsensitive ) )
    fileName.append( QStringLiteral( ".xlsx" ) );

  settings.setValue( QStringLiteral( "Path/ExportExcel" ), QFileInfo( fileName ).path() );

  const int n = profile.size();
  const int firstDataRow = 6;
  const int lastDataRow = firstDataRow + n - 1;
  const double h0 = profile.last().y();

  double totalLKm = 0.0;
  double sumAreaTerm = 0.0;
  for ( int i = 1; i < n; ++i )
  {
    const double liKm = std::fabs( profile.at( i ).x() - profile.at( i - 1 ).x() ) / 1000.0;
    const double hPrev = profile.at( i - 1 ).y() - h0;
    const double hCurr = profile.at( i ).y() - h0;
    totalLKm += liKm;
    sumAreaTerm += ( hPrev + hCurr ) * liKm;
  }
  const double slopePermille = ( totalLKm > 0.0 ) ? ( sumAreaTerm / ( totalLKm * totalLKm ) ) : 0.0;
  const double areaKm2 = ( mCurrentWatershed && mCurrentWatershed->area()->isValid() )
                         ? mCurrentWatershed->area()->value().valueKm2()
                         : 0.0;

  QString sheetXml;
  sheetXml += QStringLiteral( "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>" );
  sheetXml += QStringLiteral( "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">" );
  sheetXml += QStringLiteral( "<cols>"
                              "<col min=\"1\" max=\"1\" width=\"18\" customWidth=\"1\"/>"
                              "<col min=\"2\" max=\"2\" width=\"16\" customWidth=\"1\"/>"
                              "<col min=\"3\" max=\"3\" width=\"18\" customWidth=\"1\"/>"
                              "<col min=\"4\" max=\"4\" width=\"16\" customWidth=\"1\"/>"
                              "<col min=\"5\" max=\"5\" width=\"20\" customWidth=\"1\"/>"
                              "</cols>" );
  sheetXml += QStringLiteral( "<sheetData>" );

  // Row 1: Watershed summary headers
  sheetXml += QStringLiteral( "<row r=\"1\" ht=\"22\" customHeight=\"1\">" );
  sheetXml += inlineStrCell( QStringLiteral( "A1" ), 1, tr( "ExcelHeaderArea" ) );
  sheetXml += inlineStrCell( QStringLiteral( "B1" ), 1, tr( "ExcelHeaderLength" ) );
  sheetXml += inlineStrCell( QStringLiteral( "C1" ), 1, tr( "ExcelHeaderSlope" ) );
  sheetXml += QStringLiteral( "</row>" );

  // Row 2: Watershed summary values (length in km and weighted average slope in permille with Excel formulas)
  sheetXml += QStringLiteral( "<row r=\"2\" ht=\"20\" customHeight=\"1\">" );
  sheetXml += numCell( QStringLiteral( "A2" ), 4, QString::number( areaKm2, 'f', 2 ) );
  sheetXml += formulaCell( QStringLiteral( "B2" ), 5,
                           QStringLiteral( "A%1" ).arg( lastDataRow ),
                           QString::number( totalLKm, 'f', 3 ) );
  sheetXml += formulaCell( QStringLiteral( "C2" ), 4,
                           QStringLiteral( "SUM(E%1:E%2)/(A%2^2)" ).arg( firstDataRow + 1 ).arg( lastDataRow ),
                           QString::number( slopePermille, 'f', 2 ) );
  sheetXml += QStringLiteral( "</row>" );

  // Row 5: Longitudinal profile calculation table headers
  sheetXml += QStringLiteral( "<row r=\"5\" ht=\"22\" customHeight=\"1\">" );
  sheetXml += inlineStrCell( QStringLiteral( "A5" ), 1, tr( "ExcelColDistance" ) );
  sheetXml += inlineStrCell( QStringLiteral( "B5" ), 1, tr( "ExcelColAltitude" ) );
  sheetXml += inlineStrCell( QStringLiteral( "C5" ), 1, tr( "ExcelColSegLen" ) );
  sheetXml += inlineStrCell( QStringLiteral( "D5" ), 1, tr( "ExcelColRelHeight" ) );
  sheetXml += inlineStrCell( QStringLiteral( "E5" ), 1, QStringLiteral( "(hi-1+hi)*Li" ) );
  sheetXml += QStringLiteral( "</row>" );

  // Row 6+: Longitudinal profile data rows (distance and segment length in km, elevation and relative height in m)
  for ( int i = 0; i < n; ++i )
  {
    const int r = firstDataRow + i;
    const double xiKm = profile.at( i ).x() / 1000.0;
    const double Hi = profile.at( i ).y();
    const double hi = Hi - h0;

    sheetXml += QStringLiteral( "<row r=\"%1\" ht=\"19\" customHeight=\"1\">" ).arg( r );
    sheetXml += numCell( QStringLiteral( "A%1" ).arg( r ), 5, QString::number( xiKm, 'f', 3 ) );
    sheetXml += numCell( QStringLiteral( "B%1" ).arg( r ), 4, QString::number( Hi, 'f', 2 ) );

    if ( i == 0 )
    {
      sheetXml += inlineStrCell( QStringLiteral( "C%1" ).arg( r ), 2, QStringLiteral( "-" ) );
    }
    else
    {
      const double liKm = std::fabs( profile.at( i ).x() - profile.at( i - 1 ).x() ) / 1000.0;
      sheetXml += formulaCell( QStringLiteral( "C%1" ).arg( r ), 5,
                               QStringLiteral( "A%1-A%2" ).arg( r ).arg( r - 1 ),
                               QString::number( liKm, 'f', 3 ) );
    }

    sheetXml += formulaCell( QStringLiteral( "D%1" ).arg( r ), 4,
                             QStringLiteral( "B%1-$B$%2" ).arg( r ).arg( lastDataRow ),
                             QString::number( hi, 'f', 2 ) );

    if ( i == 0 )
    {
      sheetXml += inlineStrCell( QStringLiteral( "E%1" ).arg( r ), 2, QStringLiteral( "-" ) );
    }
    else
    {
      const double liKm = std::fabs( profile.at( i ).x() - profile.at( i - 1 ).x() ) / 1000.0;
      const double hPrev = profile.at( i - 1 ).y() - h0;
      sheetXml += formulaCell( QStringLiteral( "E%1" ).arg( r ), 4,
                               QStringLiteral( "(D%1+D%2)*C%2" ).arg( r - 1 ).arg( r ),
                               QString::number( ( hPrev + hi ) * liKm, 'f', 2 ) );
    }

    sheetXml += QStringLiteral( "</row>" );
  }

  sheetXml += QStringLiteral( "</sheetData></worksheet>" );

  const QByteArray contentTypesXml =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
    "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
    "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
    "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
    "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
    "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
    "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
    "</Types>";

  const QByteArray rootRelsXml =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
    "</Relationships>";

  const QByteArray workbookXml =
    QStringLiteral(
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
      "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
      "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
      "<sheets><sheet name=\"%1\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
      "</workbook>" ).arg( xmlEsc( tr( "ExcelSheetName" ) ) ).toUtf8();

  const QByteArray workbookRelsXml =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
    "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
    "</Relationships>";

  const QByteArray stylesXml =
    QStringLiteral(
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
      "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
      "<numFmts count=\"3\">"
      "<numFmt numFmtId=\"164\" formatCode=\"0\"/>"
      "<numFmt numFmtId=\"165\" formatCode=\"0.00\"/>"
      "<numFmt numFmtId=\"166\" formatCode=\"0.000\"/>"
      "</numFmts>"
      "<fonts count=\"2\">"
      "<font><sz val=\"10\"/><name val=\"Times New Roman\"/></font>"
      "<font><b/><sz val=\"10\"/><name val=\"%1\"/></font>"
      "</fonts>"
      "<fills count=\"2\">"
      "<fill><patternFill patternType=\"none\"/></fill>"
      "<fill><patternFill patternType=\"gray125\"/></fill>"
      "</fills>"
      "<borders count=\"2\">"
      "<border><left/><right/><top/><bottom/><diagonal/></border>"
      "<border>"
      "<left style=\"thin\"><color auto=\"1\"/></left>"
      "<right style=\"thin\"><color auto=\"1\"/></right>"
      "<top style=\"thin\"><color auto=\"1\"/></top>"
      "<bottom style=\"thin\"><color auto=\"1\"/></bottom>"
      "<diagonal/>"
      "</border>"
      "</borders>"
      "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
      "<cellXfs count=\"6\">"
      "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
      "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>"
      "<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyFont=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>"
      "<xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>"
      "<xf numFmtId=\"165\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>"
      "<xf numFmtId=\"166\" fontId=\"0\" fillId=\"0\" borderId=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyBorder=\"1\" applyAlignment=\"1\"><alignment horizontal=\"center\" vertical=\"center\"/></xf>"
      "</cellXfs>"
      "</styleSheet>" ).arg( xmlEsc( tr( "ExcelHeaderFont" ) ) ).toUtf8();

  QList<QPair<QByteArray, QByteArray>> entries;
  entries.append( {"[Content_Types].xml", contentTypesXml} );
  entries.append( {"_rels/.rels", rootRelsXml} );
  entries.append( {"xl/workbook.xml", workbookXml} );
  entries.append( {"xl/_rels/workbook.xml.rels", workbookRelsXml} );
  entries.append( {"xl/styles.xml", stylesXml} );
  entries.append( {"xl/worksheets/sheet1.xml", sheetXml.toUtf8()} );

  if ( !writeStoreZip( fileName, entries ) )
  {
    QMessageBox::warning( this, tr( "Export Excel" ), tr( "Failed to export Excel file." ) );
    return;
  }

  QDesktopServices::openUrl( QUrl::fromLocalFile( fileName ) );
}
