// SPDX-License-Identifier: GPL-3.0-or-later
// Checks that GarbageMap builds its distance map only after garbage was added, and that the cached
// map equals one built from scratch (which is what Select Content's trim() used to get every time).
#include <BinaryImage.h>
#include <SEDM.h>

#include <QRect>
#include <iostream>
#include <random>
#include <stdexcept>

#include "GarbageMap.h"

using namespace imageproc;
using namespace select_content;

namespace {
void require(bool ok, const char* why) {
  if (!ok) {
    throw std::runtime_error(why);
  }
}

BinaryImage randomBlocks(std::mt19937& random, const QSize& size, int blocks) {
  BinaryImage image(size, WHITE);
  for (int i = 0; i < blocks; ++i) {
    const int x = int(random() % unsigned(size.width()));
    const int y = int(random() % unsigned(size.height()));
    const int w = 1 + int(random() % 12);
    const int h = 1 + int(random() % 12);
    image.fill(QRect(x, y, w, h), BLACK);
  }
  return image;
}

bool sameMap(const SEDM& lhs, const SEDM& rhs) {
  if (lhs.size() != rhs.size() || lhs.stride() != rhs.stride()) {
    return false;
  }
  for (int y = 0; y < lhs.size().height(); ++y) {
    for (int x = 0; x < lhs.size().width(); ++x) {
      if (lhs.data()[y * lhs.stride() + x] != rhs.data()[y * rhs.stride() + x]) {
        return false;
      }
    }
  }
  return true;
}

SEDM::Borders bordersFor(GarbageMap::Type type) {
  return type == GarbageMap::VERT ? SEDM::DIST_TO_VERT_BORDERS : SEDM::DIST_TO_HOR_BORDERS;
}

void checkType(GarbageMap::Type type, const QSize& size, int seed) {
  std::mt19937 random(seed);
  GarbageMap garbage(type, randomBlocks(random, size, 6));
  require(garbage.buildCount() == 0, "the map is built lazily, not in the constructor");

  const SEDM* first = &garbage.sedm();
  require(garbage.buildCount() == 1, "first request builds the map");
  for (int i = 0; i < 5; ++i) {
    require(&garbage.sedm() == first, "repeated requests return the cached map");
  }
  require(garbage.buildCount() == 1, "repeated requests without new garbage do not rebuild");
  require(sameMap(garbage.sedm(), SEDM(garbage.image(), SEDM::DIST_TO_BLACK, bordersFor(type))),
          "cached map equals a map built from scratch");

  int expectedBuilds = 1;
  for (int round = 0; round < 6; ++round) {
    const int additions = round % 3;  // 0, 1 or 2 additions between requests
    for (int i = 0; i < additions; ++i) {
      const BinaryImage extra = randomBlocks(random, size, 4);
      const QRect rect(int(random() % 20), int(random() % 20), size.width() / 2, size.height() / 2);
      garbage.add(extra, rect);
    }
    const SEDM& map = garbage.sedm();
    if (additions > 0) {
      ++expectedBuilds;
    }
    require(garbage.buildCount() == expectedBuilds, "one rebuild per request that follows new garbage");
    require(sameMap(map, SEDM(garbage.image(), SEDM::DIST_TO_BLACK, bordersFor(type))),
            "map after additions equals a map built from scratch");
    garbage.sedm();
    require(garbage.buildCount() == expectedBuilds, "a second request right after does not rebuild");
  }
}
}  // namespace

int main() {
  try {
    for (const GarbageMap::Type type : {GarbageMap::HOR, GarbageMap::VERT}) {
      checkType(type, QSize(97, 61), 1);
      checkType(type, QSize(33, 130), 2);
      checkType(type, QSize(1, 40), 3);
      checkType(type, QSize(64, 64), 4);
    }
    {
      GarbageMap empty(GarbageMap::HOR, BinaryImage(QSize(40, 30), WHITE));
      require(sameMap(empty.sedm(), SEDM(empty.image(), SEDM::DIST_TO_BLACK, SEDM::DIST_TO_HOR_BORDERS)),
              "all-white garbage image");
      require(empty.buildCount() == 1, "all-white garbage builds once");
    }
  } catch (const std::exception& error) {
    std::cerr << "garbage_map_checks failed: " << error.what() << std::endl;
    return 1;
  }
  std::cout << "garbage_map_checks passed" << std::endl;
  return 0;
}
