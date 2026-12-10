// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QSize>
#include <algorithm>
#include <cmath>
#include <vector>

namespace output {
namespace fill_coverage {
inline QPainterPath zonePath(const QPolygonF& poly){QPainterPath path;path.setFillRule(Qt::WindingFill);path.addPolygon(poly);path.closeSubpath();return path;}
// Square erosion of a 0/255 mask by r pixels; outside the page counts as set, so a fill that
// runs to the page edge keeps its full strength there.
inline void erode(QImage& mask,int r){
  if(r<=0)return;const int w=mask.width(),h=mask.height();std::vector<int> run(std::max(w,h));
  auto pass=[&](int count,int length,auto at){
    for(int i=0;i<count;++i){
      // distance to the nearest unset pixel, forwards and backwards
      int d=1<<20;for(int j=0;j<length;++j){d=*at(i,j)?d+1:0;run[j]=d;}
      d=1<<20;for(int j=length-1;j>=0;--j){d=*at(i,j)?d+1:0;run[j]=std::min(run[j],d);}
      for(int j=0;j<length;++j)if(run[j]<=r)*at(i,j)=0;
    }};
  pass(h,w,[&](int y,int x){return mask.scanLine(y)+x;});
  pass(w,h,[&](int x,int y){return mask.scanLine(y)+x;});
}
}  // namespace fill_coverage

// Fill zones that later zones cover completely (1.0.79). Zones are painted in order, so a zone
// whose area, with its feathered edge, lies inside the fully painted part of the zones after it
// does not show in the result and need not be rendered. Stacked presets (a wider frame thrown
// over one that missed a bit) then cost one render, not one per preset.
// polys: the zones in page pixels; feathers: each zone's feather width in pixels (0 for solid).
inline std::vector<bool> fillZonesHiddenByLater(const std::vector<QPolygonF>& polys,const std::vector<double>& feathers,const QSize& size){
  using namespace fill_coverage;
  std::vector<bool> hidden(polys.size(),false);
  if(polys.size()<2||size.isEmpty())return hidden;
  QImage covered(size,QImage::Format_Grayscale8);covered.fill(0);
  QImage scratch(size,QImage::Format_Grayscale8);
  for(size_t k=polys.size();k-->0;){
    const QPainterPath path=zonePath(polys[k]);const double feather=std::max(0.0,feathers[k]);
    if(k+1<polys.size()){
      // This zone's reach: its area plus its feathered edge and two pixels of margin.
      const QRect box=polys[k].boundingRect().adjusted(-feather-3,-feather-3,feather+3,feather+3).toAlignedRect().intersected(covered.rect());
      if(box.isEmpty()){hidden[k]=true;continue;}
      scratch.fill(0);
      {QPainter p(&scratch);p.setRenderHint(QPainter::Antialiasing,false);p.setBrush(Qt::white);
       QPen pen(Qt::white,2*feather+4);pen.setJoinStyle(Qt::RoundJoin);pen.setCapStyle(Qt::RoundCap);p.setPen(pen);p.drawPath(path);}
      bool visible=false;
      for(int y=box.top();y<=box.bottom()&&!visible;++y){const uchar* a=scratch.constScanLine(y);const uchar* c=covered.constScanLine(y);
        for(int x=box.left();x<=box.right();++x)if(a[x]&&!c[x]){visible=true;break;}}
      if(!visible){hidden[k]=true;continue;}
    }
    // Add the part this zone paints at full strength: its area less the feathered band.
    scratch.fill(0);
    {QPainter p(&scratch);p.setRenderHint(QPainter::Antialiasing,false);p.setPen(Qt::NoPen);p.setBrush(Qt::white);p.drawPath(path);}
    erode(scratch,int(std::ceil(feather))+2);
    for(int y=0;y<size.height();++y){uchar* c=covered.scanLine(y);const uchar* s=scratch.constScanLine(y);for(int x=0;x<size.width();++x)c[x]|=s[x];}
  }
  return hidden;
}
}  // namespace output
