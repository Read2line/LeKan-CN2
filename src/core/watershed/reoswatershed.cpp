/***************************************************************************
                      reoswatershed.cpp
                     --------------------------------------
Date                 : 10-2020
Copyright            : (C) 2020 by Vincent Cloarec
email                : vcloarec at gmail dot com
 ***************************************************************************
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 ***************************************************************************/

#include "reoswatershed.h"
#include "reosgisengine.h"
#include "reosrunoffmodel.h"
#include "reostransferfunction.h"
#include "reosdigitalelevationmodel.h"
#include "reossyntheticrainfall.h"
#include "reoshydrograph.h"


#include <QMessageBox>
#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>
#include <cmath>
#include <algorithm>
#include <limits>


ReosWatershed::ReosWatershed()
{
  init();
}

ReosWatershed::ReosWatershed( const QPolygonF &delineating, const QPointF &outletPoint, ReosWatershed::Type type ):
  mType( type )
  , mExtent( delineating )
  , mDelineating( delineating )
  , mOutletPoint( outletPoint )
{
  init();
}

ReosWatershed::ReosWatershed( const QPolygonF &delineating,
                              const QPointF &outletPoint,
                              ReosWatershed::Type type,
                              const QPolygonF &downstreamLine,
                              const QPolygonF &streamPath,
                              const ReosRasterWatershed::Watershed &rasterizedWatershed,
                              const ReosRasterExtent &rasterizedWatershedExtent,
                              const QString &refLayerId ):
  mType( type ),
  mExtent( delineating ),
  mDelineating( delineating ),
  mDelineatingReferenceLayer( refLayerId ),
  mOutletPoint( outletPoint ),
  mDownstreamLine( downstreamLine ),
  mStreamPath( streamPath )
{
  init();
  RasterizedWatershedData rw{rasterizedWatershed, rasterizedWatershedExtent};
  mRasterizedWatershedData.insert( {refLayerId, rw} );
}

ReosWatershed::ReosWatershed( const QPolygonF &delineating,
                              const QPointF &outletPoint,
                              ReosWatershed::Type type,
                              const QPolygonF &downstreamLine,
                              const QPolygonF &streamPath,
                              const ReosRasterWatershed::Directions &direction,
                              const ReosRasterWatershed::Watershed &rasterizedWatershed,
                              const ReosRasterExtent &rasterExtent,
                              const QString &refLayerId ):
  mType( type ),
  mExtent( delineating ),
  mDelineating( delineating ),
  mDelineatingReferenceLayer( refLayerId ),
  mOutletPoint( outletPoint ),
  mDownstreamLine( downstreamLine ),
  mStreamPath( streamPath )
{
  init();
  DirectionData dir {direction, rasterExtent};
  mDirectionData.insert( {refLayerId, dir} );

  RasterizedWatershedData rw{rasterizedWatershed, rasterExtent};
  mRasterizedWatershedData.insert( {refLayerId, rw} );
}

ReosParameterString *ReosWatershed::watershedName() const
{
  return mName;
}

void ReosWatershed::setWatershedName( const QString &name )
{
  mName->setValue( name );
  emit dataChanged();
}

ReosMapExtent ReosWatershed::extent() const
{
  return mExtent;
}

bool ReosWatershed::contain( const QPointF &point ) const
{
  if ( !mExtent.contains( point ) )
    return false;

  return ReosGeometryUtils::pointIsInsidePolygon( point, delineating() );
}

ReosInclusionType ReosWatershed::contain( const QPolygonF &line ) const
{
  return ReosGeometryUtils::polylineIsInsidePolygon( line, mDelineating );
}

bool ReosWatershed::hasDirectiondata( const QString &layerId ) const
{
  bool localDirectionPresent =  mDirectionData.find( layerId ) != mDirectionData.end();
  return localDirectionPresent || ( mDownstreamWatershed && mDownstreamWatershed->hasDirectiondata( layerId ) );
}

ReosRasterWatershed::Directions ReosWatershed::directions( const QString &layerId ) const
{
  std::map<QString, DirectionData>::const_iterator it =  mDirectionData.find( layerId );

  if ( it != mDirectionData.end() )
    return it->second.directionRaster.uncompressRaster();

  if ( mDownstreamWatershed )
    return mDownstreamWatershed->directions( layerId );

  return ReosRasterWatershed::Directions();
}

ReosRasterExtent ReosWatershed::directionExtent( const QString &layerId ) const
{
  std::map<QString, DirectionData>::const_iterator it =  mDirectionData.find( layerId );

  if ( it != mDirectionData.end() )
    return it->second.directionExtent;

  if ( mDownstreamWatershed )
    return mDownstreamWatershed->directionExtent( layerId );

  return ReosRasterExtent();
}

QPolygonF ReosWatershed::delineating() const {return mDelineating;}

void ReosWatershed::setDelineating( const QPolygonF &del )
{
  blockSignals( true );
  mDelineating = del;
  if ( mArea->isDerived() )
    calculateArea();

  mRasterizedWatershedData.clear();
  mDelineatingReferenceLayer.clear();
  mAverageElevation->setInvalid();

  if ( mType == Automatic )
    mType = Manual;
  blockSignals( false );

  emit geometryChanged();
}

QPointF ReosWatershed::outletPoint() const
{
  if ( mType == Residual && mDownstreamWatershed )
    return mDownstreamWatershed->outletPoint();

  return mOutletPoint;
}

void ReosWatershed::setOutletPoint( const QPointF &outletPoint )
{
  if ( mType == Residual && mDownstreamWatershed )
    mDownstreamWatershed->setOutletPoint( outletPoint );
  else
    mOutletPoint = outletPoint;

  emit outletPositionChanged();
}

int ReosWatershed::upstreamWatershedCount() const
{
  int count = 0;
  for ( const std::unique_ptr<ReosWatershed> &watershed : mUpstreamWatersheds )
    count += watershed->upstreamWatershedCount() + 1;

  return count;
}

int ReosWatershed::directUpstreamWatershedCount() const
{
  return static_cast<int>( mUpstreamWatersheds.size() );
}

ReosWatershed *ReosWatershed::directUpstreamWatershed( int i ) const
{
  if ( i < 0 || i >= int( mUpstreamWatersheds.size() ) )
    return nullptr;
  return mUpstreamWatersheds.at( i ).get();
}

ReosWatershed *ReosWatershed::addUpstreamWatershed( ReosWatershed *newUpstreamWatershed, bool adjustIfNeeded )
{
  std::unique_ptr<ReosWatershed> ws( newUpstreamWatershed );

  // Remove direction data from upstream if it has direction data from the same layer (not need anymore)
  for ( std::map<QString, DirectionData>::const_iterator it = mDirectionData.begin(); it != mDirectionData.end(); ++it )
  {
    QString layerId = it->first;
    std::map<QString, DirectionData>::const_iterator upIt = ws->mDirectionData.find( layerId );
    if ( upIt != ws->mDirectionData.end() )
      ws->mDirectionData.erase( upIt );
  }

  const QPointF &op = ws->outletPoint();
  // Look if the added watershed is in a sub watershed
  for ( std::unique_ptr<ReosWatershed> &existingUpstream : mUpstreamWatersheds )
  {
    if ( existingUpstream->contain( op ) && existingUpstream->watershedType() != Residual )
      return existingUpstream->addUpstreamWatershed( ws.release(), adjustIfNeeded ); // let the existing watershed dealing with the new one
  }

  if ( !ws->watershedName()->isValid() && watershedName()->isValid() )
    ws->setWatershedName( watershedName()->value().append( "-%1" ).arg( mUpstreamWatersheds.size() + ( mUpstreamWatersheds.empty() ? 1 : 0 ) ) );

  ws->mDownstreamWatershed = this;
  if ( adjustIfNeeded )
    ws->fitIn( *this );

  size_t i = 1; //no consider the residual
  while ( i < mUpstreamWatersheds.size() )
  {
    std::unique_ptr<ReosWatershed> &sibling = mUpstreamWatersheds.at( i );
    if ( ws->contain( sibling->outletPoint() ) ) // the sibling is in the new watershed -> move it in the new watershed
    {
      if ( adjustIfNeeded )
        ws->extentTo( *sibling.get() );
      ws->addUpstreamWatershed( sibling.release(), false );
      mUpstreamWatersheds.erase( mUpstreamWatersheds.begin() + i );
    }
    else
    {
      if ( adjustIfNeeded )
        ws->adjust( *sibling );
      ++i;
    }
  }

  mUpstreamWatersheds.emplace_back( ws.release() );

  updateResidual();

  return mUpstreamWatersheds.back().get();
}

ReosWatershed *ReosWatershed::extractOnlyDirectUpstreamWatershed( int i )
{
  std::unique_ptr<ReosWatershed> ws( extractCompleteDirectUpstreamWatershed( i ) );

  while ( ws->directUpstreamWatershedCount() > 1 )
  {
    mUpstreamWatersheds.emplace_back( ws->extractCompleteDirectUpstreamWatershed( 1 ) );
    mUpstreamWatersheds.back()->mDownstreamWatershed = this;
  }

  ws->mUpstreamWatersheds.clear();

  updateResidual();
  return ws.release();
}

ReosWatershed *ReosWatershed::extractCompleteDirectUpstreamWatershed( int i )
{
  size_t pos = static_cast<int>( i );
  std::unique_ptr<ReosWatershed> ret;
  if ( pos > 0 && pos < mUpstreamWatersheds.size() ) // the first one is the residual watershed
  {
    ret.reset( mUpstreamWatersheds.at( i ).release() );
    mUpstreamWatersheds.erase( mUpstreamWatersheds.begin() + i );
  }

  ret->mDownstreamWatershed = nullptr;

  updateResidual();
  return ret.release();
}

ReosWatershed *ReosWatershed::upstreamWatershed( const QPolygonF &line, bool &ok ) const
{
  for ( const std::unique_ptr<ReosWatershed> &watershed : mUpstreamWatersheds )
  {
    assert( watershed );
    if ( watershed->watershedType() == Residual )
      continue;
    switch ( watershed->contain( line ) )
    {
      case ReosInclusionType::None:
        continue;
        break;
      case ReosInclusionType::Partial:
        ok = false;
        return nullptr;
        break;
      case ReosInclusionType::Total:
      {
        ReosWatershed *upstream = watershed->upstreamWatershed( line, ok );
        if ( upstream && ok )
          return upstream;
        else if ( !ok )
          return nullptr;

        ok = true;
        return watershed.get();
      }
      break;
    }
  }

  ok = true;
  return nullptr;
}

ReosWatershed *ReosWatershed::upstreamWatershed( const QPointF &point, bool excludeResidual )
{
  if ( !contain( point ) )
    return nullptr;
  for ( const std::unique_ptr<ReosWatershed> &uws : mUpstreamWatersheds )
  {
    if ( uws->contain( point ) && ( uws->watershedType() != Residual || !excludeResidual ) )
    {
      ReosWatershed *ret = uws->upstreamWatershed( point, excludeResidual );
      if ( !ret )
        return uws.get();
      return ret;
    }
  }

  return nullptr;
}

ReosWatershed *ReosWatershed::downstreamWatershed() const
{
  return mDownstreamWatershed;
}

int ReosWatershed::positionInDownstreamWatershed() const
{
  if ( !mDownstreamWatershed )
    return -1;

  for ( size_t i = 0; i < mDownstreamWatershed->mUpstreamWatersheds.size(); ++i )
  {
    if ( this == mDownstreamWatershed->mUpstreamWatersheds.at( i ).get() )
      return static_cast<int>( i );
  }

  return -1;

}

QList<ReosWatershed *> ReosWatershed::allUpstreamWatershedsFromUSToDS() const
{
  QList<ReosWatershed *> list;
  for ( const std::unique_ptr<ReosWatershed> &ws : mUpstreamWatersheds )
  {
    list.append( ws->allUpstreamWatershedsFromUSToDS() );
    list.append( ws.get() );
  }

  return list;
}

QList<ReosWatershed *> ReosWatershed::allUpstreamWatershedsFromDSToUS() const
{
  QList<ReosWatershed *> list;
  for ( const std::unique_ptr<ReosWatershed> &ws : mUpstreamWatersheds )
  {
    list.append( ws.get() );
    list.append( ws->allUpstreamWatershedsFromDSToUS() );
  }

  return list;
}

ReosInclusionType ReosWatershed::isContainedBy( const ReosWatershed &other ) const
{
  return ReosGeometryUtils::polygonIsInsidePolygon( delineating(), other.delineating() );
}

void ReosWatershed::removeDirectionData()
{
  mDirectionData.clear();
  for ( size_t i = 0; i < mUpstreamWatersheds.size(); ++i )
    mUpstreamWatersheds.at( i )->removeDirectionData();
}

void ReosWatershed::fitIn( const ReosWatershed &other )
{
  if ( ReosGeometryUtils::polygonIsInsidePolygon( mDelineating, other.mDelineating ) == ReosInclusionType::Partial )
  {
    QPolygonF newDelinetating = ReosGeometryUtils::polygonFitInPolygon( mDelineating, other.mDelineating );
    mDelineating = newDelinetating;
  }

  //remove intersection with other sub watershed
  for ( const std::unique_ptr<ReosWatershed> &sibling : mUpstreamWatersheds )
  {
    if ( sibling->watershedType() != Residual )
      adjust( *sibling.get() );
  }
}

void ReosWatershed::adjust( const ReosWatershed &other )
{
  if ( ReosInclusionType::Partial == isContainedBy( other ) )
  {
    QPolygonF newDelinetating = ReosGeometryUtils::polygonCutByPolygon( mDelineating, other.mDelineating );
    mDelineating = newDelinetating;
  }
}

void ReosWatershed::extentTo( const ReosWatershed &other )
{
  if ( ReosInclusionType::Partial == other.isContainedBy( *this ) )
  {
    QPolygonF newDelinetating = ReosGeometryUtils::polygonUnion( mDelineating, other.mDelineating );
    mDelineating = newDelinetating;
  }
}

QPolygonF ReosWatershed::streamPath() const
{
  return mStreamPath;
}

void ReosWatershed::setStreamPath( const QPolygonF &streamPath )
{
  mStreamPath = streamPath;
  emit dataChanged();
}

ReosWatershed *ReosWatershed::residualWatershed() const
{
  if ( mUpstreamWatersheds.size() > 1 )
    return mUpstreamWatersheds.at( 0 ).get();

  return nullptr;
}

QPolygonF ReosWatershed::profile() const
{
  return mProfile;
}

void ReosWatershed::setProfile( const QPolygonF &profile )
{
  mProfile = profile;
  mSlope->updateIfNecessary();
  mDrop->updateIfNecessary();
  mLongestStreamPath->updateIfNecessary();

  emit dataChanged();
}

QPolygonF ReosWatershed::buildSichuanSlopeProfile( const QPolygonF &rawDemProfile )
{
  // 1. 过滤无效值及反坡点（严格保证顺流里程递增且高程单调不增）
  QPolygonF mono;
  mono.reserve( rawDemProfile.size() );
  double lastValidX = -1.0;
  double minY = std::numeric_limits<double>::max();
  bool hasLastPoint = false;
  QPointF rawLast;

  for ( const QPointF &pt : rawDemProfile )
  {
    if ( std::isnan( pt.x() ) || std::isnan( pt.y() ) || std::isinf( pt.x() ) || std::isinf( pt.y() ) )
      continue;

    rawLast = pt;
    hasLastPoint = true;

    if ( mono.isEmpty() )
    {
      mono.append( pt );
      lastValidX = pt.x();
      minY = pt.y();
      continue;
    }

    if ( pt.x() <= lastValidX )
      continue;

    // 过滤反坡点：若下游某点高程高于上游已达最低高程，则直接剔除该反坡噪声点
    if ( pt.y() > minY )
      continue;

    mono.append( pt );
    lastValidX = pt.x();
    minY = pt.y();
  }

  // 保留出口断面里程（若终点本身为局部反坡，则以已达最低高程封尾）
  if ( hasLastPoint && !mono.isEmpty() && rawLast.x() > mono.last().x() )
  {
    mono.append( QPointF( rawLast.x(), std::min( rawLast.y(), minY ) ) );
  }

  if ( mono.size() < 2 )
    return mono;

  // 2. 在 [1000 m, 1500 m] 区间内优先选取真实 DEM 坡度变化最显著的转折点
  const double x0 = mono.first().x();
  const double totalL = mono.last().x() - x0;
  if ( totalL <= 0.0 )
    return mono;

  if ( totalL <= 1500.0 )
  {
    if ( mono.size() <= 8 )
      return mono;
    // 短河道（≤1.5km）按约 6 段取真实转折点
    const double step = totalL / 6.0;
    QPolygonF shortRes;
    shortRes.append( mono.first() );
    int cur = 0;
    for ( int k = 1; k < 6; ++k )
    {
      const double targetX = x0 + k * step;
      while ( cur + 1 < mono.size() - 1 && mono.at( cur + 1 ).x() < targetX )
        ++cur;
      if ( cur > 0 && mono.at( cur ).x() > shortRes.last().x() )
        shortRes.append( mono.at( cur ) );
    }
    if ( mono.last().x() > shortRes.last().x() )
      shortRes.append( mono.last() );
    return shortRes;
  }

  const double minStep = 1000.0;
  const double maxStep = 1500.0;
  const double lastX = mono.last().x();

  QPolygonF result;
  result.append( mono.first() );

  int curIdx = 0;
  while ( curIdx < mono.size() - 1 )
  {
    const double curX = mono.at( curIdx ).x();
    const double rem = lastX - curX;
    if ( rem <= maxStep )
    {
      break;
    }

    // 若剩余长度在 1500~2000m 之间，避免末段过短，将窗口收缩为 [rem*0.42, rem*0.58]
    double winMin = curX + minStep;
    double winMax = curX + maxStep;
    if ( rem < 2000.0 )
    {
      winMin = curX + rem * 0.42;
      winMax = curX + rem * 0.58;
    }

    int candStart = -1;
    int candEnd = -1;
    for ( int i = curIdx + 1; i < mono.size() - 1; ++i )
    {
      const double x = mono.at( i ).x();
      if ( x >= winMin && candStart < 0 )
        candStart = i;
      if ( x <= winMax )
        candEnd = i;
      else
        break;
    }

    int chosenIdx = -1;
    if ( candStart >= 0 && candEnd >= candStart )
    {
      // 在窗口内寻找坡度转折最明显的真实 DEM 采样点（相对前后锚点连线的垂直高程偏离最大）
      const int lookAheadIdx = std::min( mono.size() - 1, candEnd + std::max( 1, ( candEnd - candStart ) / 2 ) );
      const QPointF &pStart = mono.at( curIdx );
      const QPointF &pAhead = mono.at( lookAheadIdx );
      const double spanX = pAhead.x() - pStart.x();

      double bestScore = -1.0;
      for ( int i = candStart; i <= candEnd; ++i )
      {
        const QPointF &p = mono.at( i );
        double dev = 0.0;
        if ( spanX > 0.0 )
        {
          const double expectedY = pStart.y() + ( pAhead.y() - pStart.y() ) * ( ( p.x() - pStart.x() ) / spanX );
          dev = std::fabs( p.y() - expectedY );
        }
        // 微弱偏好窗口中部（约 1250m），避免在完全平直段永远贴边
        const double centerX = 0.5 * ( winMin + winMax );
        const double centerBonus = 1.0 - 0.15 * std::fabs( p.x() - centerX ) / std::max( 1.0, winMax - winMin );
        const double score = dev + 0.05 * centerBonus;
        if ( score > bestScore )
        {
          bestScore = score;
          chosenIdx = i;
        }
      }
    }

    if ( chosenIdx > curIdx )
    {
      result.append( mono.at( chosenIdx ) );
      curIdx = chosenIdx;
    }
    else
    {
      // 若 DEM 点极稀疏（两点间距 > 1500m），取下一个真实点或按 1250m 插值
      const double targetX = curX + 1250.0;
      int nextIdx = curIdx + 1;
      while ( nextIdx < mono.size() - 1 && mono.at( nextIdx ).x() < targetX )
        ++nextIdx;
      const QPointF &p1 = mono.at( nextIdx - 1 );
      const QPointF &p2 = mono.at( nextIdx );
      double interpY = p1.y();
      const double segDx = p2.x() - p1.x();
      if ( segDx > 0.0 )
      {
        const double t = std::clamp( ( targetX - p1.x() ) / segDx, 0.0, 1.0 );
        interpY = p1.y() + t * ( p2.y() - p1.y() );
      }
      if ( interpY > result.last().y() )
        interpY = result.last().y();
      result.append( QPointF( targetX, interpY ) );
      curIdx = nextIdx;
      if ( mono.at( curIdx ).x() <= targetX )
        ++curIdx;
    }
  }

  if ( mono.last().x() > result.last().x() )
    result.append( mono.last() );

  return result;
}

void ReosWatershed::setGeographicalContext( ReosGisEngine *gisEngine )
{
  mGisEngine = gisEngine;
}

ReosParameterArea *ReosWatershed::area() const
{
  return mArea;
}

ReosParameterSlope *ReosWatershed::slope() const
{
  return mSlope;
}

ReosParameterDouble *ReosWatershed::drop() const
{
  return mDrop;
}

ReosParameterDouble *ReosWatershed::longestPath() const
{
  return mLongestStreamPath;
}

ReosParameterDuration *ReosWatershed::concentrationTime() const
{
  return mConcentrationTimeValue;
}

ReosEncodedElement ReosWatershed::encode( const ReosEncodeContext &context ) const
{
  ReosEncodedElement ret( QStringLiteral( "watershed" ) );

  ret.addData( QStringLiteral( "type" ), mType );
  ret.addEncodedData( QStringLiteral( "extent" ), mExtent.encode() );
  ret.addData( QStringLiteral( "delineating" ), mDelineating );
  ret.addData( QStringLiteral( "outlet-point" ), mOutletPoint );
  ret.addData( QStringLiteral( "downstream-line" ), mDownstreamLine );
  ret.addData( QStringLiteral( "stream-path" ), mStreamPath );
  ret.addData( QStringLiteral( "profile" ), mProfile );

  QList<QString> directionKeys;
  QList<QByteArray> directionExtents;
  QList<QByteArray> directionData;

  for ( auto it : mDirectionData )
  {
    directionKeys.append( it.first );
    directionExtents.append( it.second.directionExtent.encode().bytes() );
    directionData.append( it.second.directionRaster.encode().bytes() );
  }

  ret.addData( QStringLiteral( "direction-keys" ), directionKeys );
  ret.addData( QStringLiteral( "direction-extents" ), directionExtents );
  ret.addData( QStringLiteral( "direction-data" ), directionData );

  QList<QString> rasterizedKeys;
  QList<QByteArray> rasterizedExtents;
  QList<QByteArray> rasterizedData;

  for ( auto it : mRasterizedWatershedData )
  {
    rasterizedKeys.append( it.first );
    rasterizedExtents.append( it.second.rasterizedWatershedExtent.encode().bytes() );
    rasterizedData.append( it.second.rasterizedWatershed.encode().bytes() );
  }

  ret.addData( QStringLiteral( "rasterized-keys" ), rasterizedKeys );
  ret.addData( QStringLiteral( "rasterized-extents" ), rasterizedExtents );
  ret.addData( QStringLiteral( "rasterized-data" ), rasterizedData );

  ret.addData( QStringLiteral( "delineating-reference-layer" ), mDelineatingReferenceLayer );

  QList<QByteArray> upstreamWatersheds;
  for ( const std::unique_ptr<ReosWatershed> &ws : mUpstreamWatersheds )
    upstreamWatersheds.append( ws->encode( context ).bytes() );

  ret.addData( QStringLiteral( "upstream-watersheds" ), upstreamWatersheds );

  ret.addEncodedData( QStringLiteral( "name" ), mName->encode() );
  ret.addEncodedData( QStringLiteral( "area-parameter" ), mArea->encode() );
  ret.addEncodedData( QStringLiteral( "slope-parameter" ), mSlope->encode() );
  ret.addEncodedData( QStringLiteral( "longer-stream-length-parameter" ), mLongestStreamPath->encode() );
  ret.addEncodedData( QStringLiteral( "drop-parameter" ), mDrop->encode() );
  ret.addEncodedData( QStringLiteral( "average-elevation" ), mAverageElevation->encode() );

  ret.addEncodedData( QStringLiteral( "concentration-time-value" ), mConcentrationTimeValue->encode() );
  ret.addEncodedData( QStringLiteral( "concentration-time-calculation" ), mConcentrationTimeCalculation.encode() );

  ret.addEncodedData( QStringLiteral( "runoff-models" ), mRunoffModels->encode() );

  QList<ReosEncodedElement> encodedTransferFunctions;
  for ( const QString &key : mTransferFunctions.keys() )
  {
    ReosTransferFunction *tf = mTransferFunctions.value( key );
    encodedTransferFunctions.append( tf->encode() );
  }
  ret.addListEncodedData( QStringLiteral( "transfer-functions" ), encodedTransferFunctions );
  ret.addData( QStringLiteral( "current-transfer-function" ), mCurrentTransferFuntion );

  ret.addData( QStringLiteral( "used-fixed-time-step-output-hydrograph" ), mUsedConstantTimeStepForOutputHydrograph );
  ret.addEncodedData( QStringLiteral( "time-step-for-output-hydrograph" ), mTimeStepForOutputHydrograph.encode() );

  ret.addEncodedData( QStringLiteral( "gauged-hydrographs" ), mGaugedHydrographs->encode( context ) );

  return ret;
}

ReosWatershed *ReosWatershed::decode( const ReosEncodedElement &element, const ReosEncodeContext &context )
{
  if ( element.description() != QStringLiteral( "watershed" ) )
    return nullptr;

  std::unique_ptr<ReosWatershed> ws = std::make_unique<ReosWatershed>();
  int intType;
  if ( !element.getData( QStringLiteral( "type" ), intType ) )
    return nullptr;
  ws->mType = static_cast<ReosWatershed::Type>( intType );

  ws->mExtent = ReosMapExtent::decode( element.getEncodedData( QStringLiteral( "extent" ) ) );

  if ( !element.getData( QStringLiteral( "delineating" ), ws->mDelineating ) )
    return nullptr;
  if ( !element.getData( QStringLiteral( "outlet-point" ), ws->mOutletPoint ) )
    return nullptr;
  if ( !element.getData( QStringLiteral( "downstream-line" ), ws->mDownstreamLine ) )
    return nullptr;
  if ( !element.getData( QStringLiteral( "stream-path" ), ws->mStreamPath ) )
    return nullptr;
  if ( !element.getData( QStringLiteral( "profile" ), ws->mProfile ) )
    return nullptr;

  QList<QString> directionKeys;
  QList<QByteArray> directionExtents;
  QList<QByteArray> directionData;
  bool directionDataPresent = true;
  directionDataPresent &= element.getData( QStringLiteral( "direction-keys" ), directionKeys );
  directionDataPresent &= element.getData( QStringLiteral( "direction-extents" ), directionExtents );
  directionDataPresent &= element.getData( QStringLiteral( "direction-data" ), directionData );

  directionDataPresent &= ( directionKeys.count() == directionExtents.count() &&
                            directionExtents.count() == directionData.count() );

  if ( directionDataPresent )
  {
    for ( int i = 0; i < directionKeys.count(); ++i )
    {
      DirectionData dirData{ReosRasterByteCompressed::decode( ReosEncodedElement( directionData.at( i ) ) ),
                            ReosRasterExtent::decode( ReosEncodedElement( directionExtents.at( i ) ) )};
      ws->mDirectionData.insert( {directionKeys.at( i ), dirData} );
    }
  }

  QList<QString> rasterizedKeys;
  QList<QByteArray> rasterizedExtents;
  QList<QByteArray> rasterizedData;
  bool rasterizedDataPresent = true;
  rasterizedDataPresent &= element.getData( QStringLiteral( "rasterized-keys" ), rasterizedKeys );
  rasterizedDataPresent &= element.getData( QStringLiteral( "rasterized-extents" ), rasterizedExtents );
  rasterizedDataPresent &= element.getData( QStringLiteral( "rasterized-data" ), rasterizedData );

  rasterizedDataPresent &= ( rasterizedKeys.count() == rasterizedExtents.count() &&
                             rasterizedExtents.count() == rasterizedData.count() );

  if ( rasterizedDataPresent )
  {
    for ( int i = 0; i < rasterizedKeys.count(); ++i )
    {
      RasterizedWatershedData rasterWsData{ReosRasterByteCompressed::decode( ReosEncodedElement( rasterizedData.at( i ) ) ),
                                           ReosRasterExtent::decode( ReosEncodedElement( rasterizedExtents.at( i ) ) )};
      ws->mRasterizedWatershedData.insert( {rasterizedKeys.at( i ), rasterWsData} );
    }
  }

  element.getData( QStringLiteral( "delineating-reference-layer" ), ws->mDelineatingReferenceLayer );

  QList<QByteArray> upstreamWatersheds;

  if ( !element.getData( QStringLiteral( "upstream-watersheds" ), upstreamWatersheds ) )
    return nullptr;

  for ( const QByteArray &ba : upstreamWatersheds )
  {
    std::unique_ptr<ReosWatershed> uws( ReosWatershed::decode( ReosEncodedElement( ba ), context ) );
    if ( uws )
    {
      uws->mDownstreamWatershed = ws.get();
      ws->mUpstreamWatersheds.emplace_back( uws.release() );
    }
  }

  if ( ws->mArea )
  {
    ws->mArea->deleteLater();
    ws->mArea = ReosParameterArea::decode( element.getEncodedData( QStringLiteral( "area-parameter" ) ), true, ws->mArea->name(), ws.get() );
  }

  if ( ws->mSlope )
  {
    ws->mSlope->deleteLater();
    ws->mSlope = ReosParameterSlope::decode( element.getEncodedData( QStringLiteral( "slope-parameter" ) ), true, ws->slope()->name(), ws.get() );
  }

  if ( ws->mLongestStreamPath )
  {
    ws->mLongestStreamPath->deleteLater();
    ws->mLongestStreamPath = ReosParameterDouble::decode( element.getEncodedData( QStringLiteral( "longer-stream-length-parameter" ) ), true, ws->mLongestStreamPath->name(), ws.get() );
  }

  if ( ws->mDrop )
  {
    ws->mDrop->deleteLater();
    ws->mDrop = ReosParameterDouble::decode( element.getEncodedData( QStringLiteral( "drop-parameter" ) ), true, ws->mDrop->name(), ws.get() );
  }

  if ( ws->mAverageElevation )
  {
    ws->mAverageElevation->deleteLater();
    ws->mAverageElevation = ReosParameterDouble::decode( element.getEncodedData( QStringLiteral( "average-elevation" ) ), true, ws->mAverageElevation->name(), ws.get() );
  }

  if ( ws->mName )
  {
    ws->mName->deleteLater();
    ws->mName = ReosParameterString::decode( element.getEncodedData( QStringLiteral( "name" ) ), false, ws->mName->name(), ws.get() );
  }

  if ( ws->mConcentrationTimeValue )
  {
    ws->mConcentrationTimeValue->deleteLater();
    ws->mConcentrationTimeValue = ReosParameterDuration::decode( element.getEncodedData( QStringLiteral( "concentration-time-value" ) ), true, ws->mConcentrationTimeValue->name(), ws.get() );
  }

  ws->mConcentrationTimeCalculation = ReosConcentrationTimeCalculation::decode( element.getEncodedData( QStringLiteral( "concentration-time-calculation" ) ) );

  ws->mRunoffModels->decode( element.getEncodedData( QStringLiteral( "runoff-models" ) ) );

  if ( ReosTransferFunctionFactories::isInstantiate() )
  {
    const QList<ReosEncodedElement> encodedTransferFunctions = element.getListEncodedData( QStringLiteral( "transfer-functions" ) );
    for ( const ReosEncodedElement &elem : encodedTransferFunctions )
    {
      std::unique_ptr<ReosTransferFunction> tf( ReosTransferFunctionFactories::instance()->createTransferFunction( elem, ws.get() ) );
      if ( tf )
      {
        QString type = tf->type();
        ws->mTransferFunctions[type] = tf.release();
      }
    }
  }

  element.getData( QStringLiteral( "current-transfer-function" ), ws->mCurrentTransferFuntion );

  //* to ensure backward compatibility with version 2.2
  if ( ws->mCurrentTransferFuntion == QStringLiteral( "transfer-function-nash-unit-hydrograph" ) )
    ws->mCurrentTransferFuntion = ReosTransferFunctionNashUnitHydrograph::staticType();
  else if ( ws->mCurrentTransferFuntion == QStringLiteral( "transfer-function-scs-unit-hydrograph" ) )
    ws->mCurrentTransferFuntion = ReosTransferFunctionSCSUnitHydrograph::staticType();
  else if ( ws->mCurrentTransferFuntion == QStringLiteral( "transfer-function-generalized-rational-method" ) )
    ws->mCurrentTransferFuntion = ReosTransferFunctionGeneralizedRationalMethod::staticType();
  else if ( ws->mCurrentTransferFuntion == QStringLiteral( "transfer-function-linear-reservoir" ) )
    ws->mCurrentTransferFuntion = ReosTransferFunctionLinearReservoir::staticType();
  //***

  element.getData( QStringLiteral( "used-fixed-time-step-output-hydrograph" ), ws->mUsedConstantTimeStepForOutputHydrograph );
  ws->mTimeStepForOutputHydrograph = ReosDuration::decode( element.getEncodedData( QStringLiteral( "time-step-for-output-hydrograph" ) ) );

  ws->mGaugedHydrographs->decode( element.getEncodedData( QStringLiteral( "gauged-hydrographs" ) ), context );

  ws->connectParameters();

  return ws.release();
}

bool ReosWatershed::operator==( const ReosWatershed &other ) const
{
  if ( mType != other.mType )
    return false;

  if ( mName->value() != other.mName->value() )
    return false;

  if ( mExtent != other.mExtent )
    return false;
  if ( mDelineating != other.mDelineating )
    return false;
  if ( mOutletPoint != other.mOutletPoint )
    return false;
  if ( mDownstreamLine != other.mDownstreamLine )
    return false;
  if ( mStreamPath != other.mStreamPath )
    return false;

  if ( mProfile != other.mProfile )
    return false;

  if ( mDirectionData.size() != other.mDirectionData.size() )
    return false;

  for ( auto it : mDirectionData )
  {
    QString key = it.first;

    if ( other.mDirectionData.find( key ) == other.mDirectionData.end() )
      return false;

    auto otherIt = other.mDirectionData.find( key );

    if ( it.second.directionExtent != otherIt->second.directionExtent )
      return false;

    if ( it.second.directionRaster != otherIt->second.directionRaster )
      return false;
  }

  return true;
}

void ReosWatershed::init()
{
  mName = new ReosParameterString( tr( "Watershed name" ), false, this );
  mArea = new ReosParameterArea( tr( "Watershed area" ), true, this );
  mSlope = new ReosParameterSlope( tr( "Average slope" ), true, this );
  mDrop = new ReosParameterDouble( tr( "Drop" ), true, this );
  mLongestStreamPath = new ReosParameterDouble( tr( "Longest stream path" ), true, this );
  mAverageElevation = new ReosParameterDouble( tr( "Average elevation" ), true, this );
  mConcentrationTimeValue = new ReosParameterDuration( tr( "Concentration time" ), true, this );

  mRunoffModels = new ReosRunoffModelsGroup( this );
  connect( mRunoffModels, &ReosRunoffModelsGroup::dataChanged, this, &ReosDataObject::dataChanged );

  mGaugedHydrographs = new ReosHydrographsStore( this );
  connect( mGaugedHydrographs, &ReosHydrographsStore::hydrographChanged, this, &ReosDataObject::dataChanged );
  connect( mGaugedHydrographs, &ReosHydrographsStore::dataChanged, this, &ReosDataObject::dataChanged );
  connectParameters();
}

void ReosWatershed::connectParameters()
{
  // calculation of parameters
  connect( mArea, &ReosParameter::needCalculation, this, &ReosWatershed::calculateArea );
  connect( mSlope, &ReosParameter::needCalculation, this, &ReosWatershed::calculateSlope );
  connect( mDrop, &ReosParameter::needCalculation, this, &ReosWatershed::calculateDrop );
  connect( mLongestStreamPath, &ReosParameter::needCalculation, this, &ReosWatershed::calculateLongerPath );
  connect( mConcentrationTimeValue, &ReosParameterDuration::needCalculation, this, &ReosWatershed::calculateConcentrationTime );
  connect( mAverageElevation, &ReosParameterDuration::needCalculation, this, &ReosWatershed::calculateAverageElevation );

  // updating concentration time after parameters changed
  connect( mArea, &ReosParameter::valueChanged, mConcentrationTimeValue, &ReosParameter::updateIfNecessary );
  connect( mSlope, &ReosParameter::valueChanged, mConcentrationTimeValue, &ReosParameter::updateIfNecessary );
  connect( mDrop, &ReosParameter::valueChanged, mConcentrationTimeValue, &ReosParameter::updateIfNecessary );
  connect( mLongestStreamPath, &ReosParameter::valueChanged, mConcentrationTimeValue, &ReosParameter::updateIfNecessary );
  connect( mAverageElevation, &ReosParameter::valueChanged, mConcentrationTimeValue, &ReosParameter::updateIfNecessary );


  // Propagate change outside the watershed
  connect( mArea, &ReosParameter::valueChanged, this, &ReosWatershed::geometryChanged );
  connect( mSlope, &ReosParameter::valueChanged, this, &ReosWatershed::geometryChanged );
  connect( mDrop, &ReosParameter::valueChanged, this, &ReosWatershed::geometryChanged );
  connect( mLongestStreamPath, &ReosParameter::valueChanged, this, &ReosWatershed::geometryChanged );
  connect( mAverageElevation, &ReosParameter::valueChanged, this, &ReosWatershed::geometryChanged );
  connect( mConcentrationTimeValue, &ReosParameterDuration::valueChanged, this, &ReosDataObject::dataChanged );
}

QPolygonF ReosWatershed::downstreamLine() const
{
  return mDownstreamLine;
}

void ReosWatershed::updateResidual()
{
  if ( mUpstreamWatersheds.empty() )
    return;

  if ( mUpstreamWatersheds.size() == 1 &&  mUpstreamWatersheds.at( 0 )->watershedType() == ReosWatershed::Residual )
  {
    mUpstreamWatersheds.clear(); //only one, the residual completly alone --> remove
    return;
  }

  if ( mUpstreamWatersheds.at( 0 )->watershedType() != ReosWatershed::Residual )
  {
    mUpstreamWatersheds.emplace( mUpstreamWatersheds.begin(), new ReosWatershed( QPolygonF(), QPointF(), Residual ) );
    mUpstreamWatersheds[0]->mDownstreamWatershed = this;
  }

  //Calculate the residual delineating
  QList<QPolygonF> upstreamDelineatings;
  for ( size_t i = 1 ; i < mUpstreamWatersheds.size(); ++i )
    upstreamDelineatings.append( mUpstreamWatersheds[i]->delineating() );

  QPolygonF residualDelineating = ReosGeometryUtils::polygonCutByPolygons( mDelineating, upstreamDelineatings );


  mUpstreamWatersheds[0]->setDelineating( residualDelineating );
  mUpstreamWatersheds[0]->mExtent = ReosMapExtent( residualDelineating );
  mUpstreamWatersheds[0]->mName->setValue( mName->value() + QObject::tr( " residual" ) );
  mUpstreamWatersheds[0]->mDownstreamWatershed = this;
  mUpstreamWatersheds[0]->mDownstreamLine = mDownstreamLine;

  if ( mUpstreamWatersheds[0]->mArea->isDerived() )
    mUpstreamWatersheds[0]->mArea->askForDerivation();
}

void ReosWatershed::calculateArea()
{
  ReosGisEngine *engine = geographicalContext();

  if ( engine )
  {
    mArea->setDerivedValue( engine->polygonArea( mDelineating ) );
  }
}

void ReosWatershed::calculateSlope()
{
  if ( mProfile.count() < 2 )
  {
    mSlope->setInvalid();
    return;
  }

  // 《四川省水文手册》式(5-7)/(5-8):
  // J = sum((h_{i-1} + h_i) * l_i) / L^2
  // 其中 H_0 为出口断面高程 (m), h_i = H_i - H_0 (m), l_i 为相邻转折点水平间距 (m), L = sum(l_i) (m)
  // h_i 与 l_i、L 同以米计时，结果为绝对比值 (m/m)；千分率 (‰) 为该值乘以 1000
  const double h0 = mProfile.last().y();
  double totalLength = 0.0;
  double numerator = 0.0;

  for ( int i = 0; i < mProfile.size() - 1; ++i )
  {
    const QPointF &p1 = mProfile.at( i );
    const QPointF &p2 = mProfile.at( i + 1 );
    const double li = fabs( p2.x() - p1.x() );
    if ( li <= 0.0 )
      continue;
    const double h1 = p1.y() - h0;
    const double h2 = p2.y() - h0;
    numerator += ( h1 + h2 ) * li;
    totalLength += li;
  }

  if ( totalLength <= 0.0 )
  {
    mSlope->setInvalid();
    return;
  }

  const double averageSlope = numerator / ( totalLength * totalLength );

  mSlope->setDerivedValue( averageSlope );
}

void ReosWatershed::calculateLongerPath()
{
  if ( mProfile.count() < 2 )
  {
    mLongestStreamPath->setInvalid();
    return;
  }

  double length = 0;
  for ( int i = 0; i < mProfile.size() - 1; ++i )
  {
    const QPointF &p1 = mProfile.at( i );
    const QPointF &p2 = mProfile.at( i + 1 );
    length += fabs( p2.x() - p1.x() );
  }

  mLongestStreamPath->setDerivedValue( length );
}

void ReosWatershed::calculateDrop()
{
  if ( mProfile.count() > 1 )
    mDrop->setDerivedValue( std::abs( mProfile.first().y() - mProfile.last().y() ) );
  else
    mDrop->setInvalid();
}

void ReosWatershed::calculateConcentrationTime()
{
  if ( !ReosConcentrationTimeFormulasRegistery::isInstantiate() )
    return;

  blockSignals( true );

  ReosConcentrationTimeFormula::Parameters param;
  param.area = mArea->value();
  param.drop = mDrop->value();
  param.length = longestPath()->value();
  param.slope = slope()->value();
  if ( mProfile.isEmpty() )
    param.relativeAverageElevation = averageElevation()->value();
  else
    param.relativeAverageElevation = averageElevation()->value() - mProfile.last().y();

  if ( !mConcentrationTimeCalculation.alreadyCalculated() && mConcentrationTimeCalculation.activeFormulas().isEmpty() )
  {
    QStringList allFormulas = ReosConcentrationTimeFormulasRegistery::instance()->formulasList();
    QStringList selectedFormulas;
    for ( const QString &f : allFormulas )
    {
      if ( ReosConcentrationTimeFormulasRegistery::instance()->formula( f )->isInValidityDomain( param ) )
        selectedFormulas.append( f );
    }
    mConcentrationTimeCalculation.setActiveFormula( selectedFormulas );
  }

  ReosDuration::Unit unit = ReosDuration::hour;
  bool keepUnit = mConcentrationTimeValue->isValid();
  if ( keepUnit )
    unit = mConcentrationTimeValue->value().unit();

  blockSignals( false );
  ReosDuration time = mConcentrationTimeCalculation.concentrationTime( param );
  mConcentrationTimeValue->setDerivedValue( time );
  if ( time == ReosDuration() )
    mConcentrationTimeValue->setInvalid();
  if ( keepUnit )
    mConcentrationTimeValue->changeUnit( unit );

  if ( mConcentrationTimeValue->isValid() )
    mConcentrationTimeCalculation.setAlreadyCalculated( true );
}

void ReosWatershed::calculateAverageElevation()
{
  ReosGisEngine *gisEngine = geographicalContext();
  std::unique_ptr<ReosDigitalElevationModel> dem;
  dem.reset( gisEngine->getTopDigitalElevationModel() );

  if ( !dem )
    gisEngine->error( tr( "Unable to calculate average elevation for watershed \"%1\" : no DEM available" ).arg( watershedName()->value() ) );
  else
    gisEngine->message( tr( "Average elevation calculation for watershed \"%1\" with DEM \"%2\"" ).arg( watershedName()->value(), gisEngine->layerName( dem->source() ) ) );

  double gridResult = 0;

  if ( mType == Automatic && dem && !mDelineatingReferenceLayer.isEmpty() && mDelineatingReferenceLayer == dem->source() )
  {
    auto it = mRasterizedWatershedData.find( mDelineatingReferenceLayer );
    if ( it != mRasterizedWatershedData.end() )
    {
      ReosRasterWatershed::Watershed rasterizedWatershed = it->second.rasterizedWatershed.uncompressRaster();
      gridResult = dem->averageElevationOnGrid( rasterizedWatershed, it->second.rasterizedWatershedExtent );
    }

    mAverageElevation->setDerivedValue( gridResult );
  }
  else if ( dem )
  {
    mAverageElevation->setDerivedValue( dem->averageElevationInPolygon( mDelineating, QString() ) );
  }
  else
  {
    mAverageElevation->setInvalid();
  }
}

ReosParameterDouble *ReosWatershed::averageElevation() const
{
  return mAverageElevation;
}

ReosConcentrationTimeCalculation ReosWatershed::concentrationTimeCalculation() const
{
  return mConcentrationTimeCalculation;
}

void ReosWatershed::setConcentrationTimeCalculation( const ReosConcentrationTimeCalculation &concentrationTimeCalculation )
{
  mConcentrationTimeCalculation = concentrationTimeCalculation;
}

ReosGisEngine *ReosWatershed::geographicalContext() const
{
  if ( mGisEngine )
    return mGisEngine;

  if ( mDownstreamWatershed )
    return mDownstreamWatershed->geographicalContext();

  return nullptr;
}

ReosHydrographsStore *ReosWatershed::gaugedHydrographs() const
{
  return mGaugedHydrographs;
}

QString ReosWatershed::crs() const
{
  /// TODO : we need to make the watershed crs independant from the general crs.
  if ( mGisEngine )
    return mGisEngine->crs();

  if ( mDownstreamWatershed )
    return mDownstreamWatershed->geographicalContext()->crs();

  return QString();
}

ReosDuration ReosWatershed::timeStepForOutputHydrograph() const
{
  return mTimeStepForOutputHydrograph;
}

void ReosWatershed::setTimeStepForOutputHydrograph( const ReosDuration &timeStepForOutputHydrograph )
{
  mTimeStepForOutputHydrograph = timeStepForOutputHydrograph;
}

bool ReosWatershed::usedConstantTimeStepForOutputHydrograph() const
{
  return mUsedConstantTimeStepForOutputHydrograph;
}

void ReosWatershed::setUsedConstantTimeStepForOutputHydrograph( bool usedFixedTimeStepForOutputHydrograph )
{
  mUsedConstantTimeStepForOutputHydrograph = usedFixedTimeStepForOutputHydrograph;
}

ReosRunoffModelsGroup *ReosWatershed::runoffModels() const
{
  return mRunoffModels;
}

ReosTransferFunction *ReosWatershed::currentTransferFunction() const
{
  if ( !mTransferFunctions.contains( mCurrentTransferFuntion ) )
    return nullptr;

  return mTransferFunctions[mCurrentTransferFuntion];
}

void ReosWatershed::setCurrentTransferFunction( const QString &type )
{
  if ( !mTransferFunctions.contains( type ) )
  {
    if ( ReosTransferFunctionFactories::isInstantiate() )
      mTransferFunctions[type] = ReosTransferFunctionFactories::instance()->createTransferFunction( type, this );
  }

  if ( type != mCurrentTransferFuntion )
  {
    mCurrentTransferFuntion = type;
    emit dataChanged();
  }
}
