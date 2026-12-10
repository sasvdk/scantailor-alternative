// Copyright (C) 2020  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_CORE_CONTENTMASK_H_
#define SCANTAILOR_CORE_CONTENTMASK_H_

#include <imageproc/BinaryImage.h>
#include <imageproc/GrayImage.h>

#include <QtGui/QTransform>
#include <memory>

#include "ImageTransformation.h"

class TaskStatus;

// The 150 dpi ink mask that "find content" (double-click in Select Content and Margins) searches.
// Built on first use (1.0.87): it used to be made on every visit to those stages and for every
// batch page, but it is only read when you double-click.
class ContentMask {
 public:
  ContentMask() = default;

  ContentMask(const imageproc::GrayImage& grayImage, const ImageTransformation& xform, const TaskStatus& status);

  QRect findContentInArea(const QRect& area) const;

  const imageproc::BinaryImage& image() const;

  const QTransform& originalToContentXform() const { return m_originalToContentXform; }

  const QTransform& contentToOriginalXform() const { return m_contentToOriginalXform; }

  bool isNull() const { return !m_lazy; }

 private:
  struct Lazy {
    imageproc::GrayImage gray;
    ImageTransformation xform150dpi;
    bool built = false;
    imageproc::BinaryImage image;
  };

  std::shared_ptr<Lazy> m_lazy;
  QTransform m_originalToContentXform;
  QTransform m_contentToOriginalXform;
};


#endif  // SCANTAILOR_CORE_CONTENTMASK_H_
